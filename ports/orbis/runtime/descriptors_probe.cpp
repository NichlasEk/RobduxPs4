#include "providers.h"
#include "paths.h"
#include "stat_abi.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <sys/mman.h>
#include <cstdint>
#include <filesystem>
#ifndef CORDIAL_ORBIS
#include <sys/wait.h>
#include <sys/resource.h>
#include <signal.h>
#endif
static int ignored_advice(void*,size_t,int){return 0;}
#ifndef CORDIAL_ORBIS
static int (*real_advice)(void*,size_t,int);
static int writable_advice(void* address,size_t length,int advice){
    int rc=real_advice(address,length,advice);
    if(!rc&&length)::mprotect(address,(length+16383)&~size_t(16383),PROT_READ|PROT_WRITE);
    return rc;
}
#endif
int main(int argc,char** argv) {
    FILE* out=stdout;
    std::string root;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-descriptors-probe.log","w");if(!out)return 1;
    root="/data";
#else
    char temp[]="/tmp/cordial-fd-XXXXXX";char* base=mkdtemp(temp);if(!base)return 1;root=base;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    if(!cordial::set_initial_guest_directory(root.c_str())){std::fprintf(out,"FAIL initialise guest directory errno=%d\n",errno);return 1;}
    const auto dir=root+"/work",path=dir+"/payload",moved=dir+"/renamed";
    linker::init();auto symbols=cordial::libc_symbols();auto stdio=cordial::stdio_symbols();symbols.insert(stdio.begin(),stdio.end());
    if(std::getenv("CORDIAL_ADVICE_NEGATIVE_NOOP"))symbols["madvise"]=reinterpret_cast<void*>(&ignored_advice);
#ifndef CORDIAL_ORBIS
    if(std::getenv("CORDIAL_ADVICE_NEGATIVE_WRITABLE")){
        real_advice=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("madvise"));
        symbols["madvise"]=reinterpret_cast<void*>(&writable_advice);
    }
#endif
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_descriptors_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL descriptors load %s\n",linker::dlerror());return 1;}
    bool readonly=argc>2&&!std::strcmp(argv[2],"--readonly");
#ifdef CORDIAL_ORBIS
    FILE* flag=std::fopen("/app0/fd-readonly","r");readonly=flag!=nullptr;if(flag)std::fclose(flag);
#endif
    auto run=reinterpret_cast<int(*)(const char*,const char*,const char*)>(linker::dlsym(guest,"cordial_descriptors_test"));
    auto ro=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_descriptors_readonly_test"));
    if(readonly) {
        const auto native_path=root+"/native-readonly";
        int descriptor=::open(native_path.c_str(),O_CREAT|O_TRUNC|O_RDWR,0600);
        if(descriptor<0)return 1;
        ::close(descriptor);descriptor=::open(native_path.c_str(),O_RDONLY);
        if(descriptor<0)return 1;
        errno=0;ssize_t count=::write(descriptor,"x",1);int native_error=errno;
        ::close(descriptor);::unlink(native_path.c_str());
        std::fprintf(out,"OBSERVE native read-only write result=%lld errno=%d\n",static_cast<long long>(count),native_error);
    }
    struct stat seed{};
    seed.st_dev=0xf1234567u;seed.st_ino=0xfedcba98u;seed.st_nlink=0x7654;
    seed.st_mode=S_IFREG|0640;seed.st_uid=123456789;seed.st_gid=987654321;seed.st_rdev=0xe1234567u;
    seed.st_size=0x20000007bLL;seed.st_blksize=65536;seed.st_blocks=0x100000003LL;
    seed.st_atim={-123456789,123456789};seed.st_mtim={0x100000001LL,987654321};seed.st_ctim={3141592653LL,246813579};
    auto converted=cordial::android_stat(seed);
    auto layout=reinterpret_cast<int(*)(const void*)>(linker::dlsym(guest,"cordial_stat_layout_test"));
    int layout_result=layout?layout(&converted):-1;
    if(layout_result){std::fprintf(out,"FAIL Android stat layout %d\n",layout_result);return 1;}
    errno=1234;int result=readonly?(ro?ro((root+"/readonly").c_str()):-1):(run?run(dir.c_str(),path.c_str(),moved.c_str()):-1);
    if(errno!=1234)result=-2;
    auto ownership=reinterpret_cast<int(*)(const char*,int)>(linker::dlsym(guest,"cordial_ownership_test"));
#ifdef CORDIAL_ORBIS
    constexpr int ownership_unavailable=1;
#else
    constexpr int ownership_unavailable=0;
#endif
    if(!result){
        errno=1234;result=ownership?ownership((root+"/ownership").c_str(),ownership_unavailable):-4;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,ownership_unavailable?"PASS native ownership unavailable with Android ENOSYS; no ownership change claimed\n":"PASS host ownership unchanged/current-owner calls and EBADF\n");
    }
    if(!result){
        auto identity=reinterpret_cast<int(*)(uint32_t,uint32_t,int32_t,int32_t)>(linker::dlsym(guest,"cordial_identity_test"));
        const uid_t real=::getuid(),effective=::geteuid();const pid_t process=::getpid(),parent=::getppid();
        std::fprintf(out,"IDENTITY uid=%u euid=%u pid=%d ppid=%d\n",real,effective,process,parent);
        errno=1234;result=identity?identity(real,effective,process,parent):-5;
        if(errno!=1234)result=-2;
    }
    if(!result){
        auto pages=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_page_size_test"));
        errno=1234;result=pages?pages():-6;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android getpagesize/sysconf aliases report 16384; unsupported selectors EINVAL\n");
    }
    if(!result){
        auto mapping=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_mapping_test"));
        errno=1234;result=mapping?mapping():-7;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android anonymous mmap alignment/zero-fill/fixed replacement/protection/munmap/errors\n");
    }
    if(!result){
        auto advice=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_advice_test"));
        errno=1234;result=advice?advice():-20;if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android madvise zero pages/rounding/protection/owners/neighbours/errors\n");
    }
    if(!result){
        void* native=::mmap(nullptr,32768,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(native==MAP_FAILED)return 1;
        auto* aligned=reinterpret_cast<unsigned char*>((reinterpret_cast<uintptr_t>(native)+16383)&~uintptr_t(16383));
        aligned[0]=0x73;
        auto advice=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("madvise"));
        auto guest_errno=reinterpret_cast<int*(*)()>(symbols.at("__errno"));
        errno=1234;int rc=advice(aligned,16384,4);
        if(rc!=-1||*guest_errno()!=12||errno!=1234||aligned[0]!=0x73)result=-22;
        ::munmap(native,32768);
        if(!result)std::fprintf(out,"PASS madvise refuses native-owned mapping without mutation\n");
    }
#ifndef CORDIAL_ORBIS
    if(!result){
        auto fault=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_advice_fault_test"));
        pid_t child=fork();
        if(child==0){struct rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);_exit(fault?fault():4);}
        int status=0;
        if(child<0||waitpid(child,&status,0)!=child||!WIFSIGNALED(status)||WTERMSIG(status)!=SIGSEGV)result=-21;
        else std::fprintf(out,"PASS host advised read-only guest page raises SIGSEGV\n");
    }
#endif
#ifndef CORDIAL_ORBIS
    if(!result){
        auto fault=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_mapping_fault_test"));
        pid_t child=fork();
        if(child==0){struct rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);_exit(fault?fault():4);}
        int status=0;
        if(child<0||waitpid(child,&status,0)!=child||!WIFSIGNALED(status)||WTERMSIG(status)!=SIGSEGV)result=-8;
        else std::fprintf(out,"PASS host protected guest write raises SIGSEGV\n");
    }
#endif
    if(!result){
        auto remap=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_remap_test"));
        errno=1234;result=remap?remap():-9;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android mremap shrink/move/contents/zero-tail/neighbour/hole/ownership/errors\n");
    }
#ifndef CORDIAL_ORBIS
    if(!result){
        auto fault=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_remap_fault_test"));
        pid_t child=fork();
        if(child==0){struct rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);_exit(fault?fault():5);}
        int status=0;
        if(child<0||waitpid(child,&status,0)!=child||!WIFSIGNALED(status)||WTERMSIG(status)!=SIGSEGV)result=-10;
        else std::fprintf(out,"PASS host remapped read-only guest page raises SIGSEGV\n");
    }
#endif
    if(!result){
        auto concurrent=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_remap_threads_test"));
        errno=1234;result=concurrent?concurrent():-11;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android concurrent mapping/remap/advice contents/neighbours/errno\n");
    }
#ifndef CORDIAL_ORBIS
    if(!result){
        auto failure=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_protect_failure_test"));
        errno=1234;result=failure?failure():-12;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS host failed partial mprotect restores tracked permissions\n");
    }
#endif
    if(!result){
        auto links=reinterpret_cast<int(*)(const char*,const char*,int)>(linker::dlsym(guest,"cordial_readlink_test"));
        const auto alias=root+"/readlink-alias";
#ifdef CORDIAL_ORBIS
        const std::string executable="/app0/eboot.bin";
        constexpr int unavailable=1;
#else
        char executable_buffer[4096];ssize_t count=::readlink("/proc/self/exe",executable_buffer,sizeof(executable_buffer));
        if(count<=0||count>=static_cast<ssize_t>(sizeof(executable_buffer)))return 1;
        const std::string executable(executable_buffer,count);
        constexpr int unavailable=0;
        if(::symlink("missing/../target with space",alias.c_str()))return 1;
#endif
        errno=1234;result=links?links(executable.c_str(),alias.c_str(),unavailable):-13;
        if(errno!=1234)result=-2;
#ifndef CORDIAL_ORBIS
        ::unlink(alias.c_str());
#endif
        if(!result)std::fprintf(out,unavailable?"PASS Android virtual proc/self/exe readlink/truncation/no-terminator/errors; native symlinks ENOSYS\n":"PASS Android host readlink real process/symlink/relative/truncation/no-terminator/errors\n");
    }
    if(!result){
        const auto fixture=root+"/lstat-fixture";
#ifndef CORDIAL_ORBIS
        if(::mkdir(fixture.c_str(),0700)||::mkdir((fixture+"/dir").c_str(),0700))return 1;
        FILE* payload=std::fopen((fixture+"/file").c_str(),"wb");if(!payload)return 1;
        if(std::fwrite("payload-bytes",1,13,payload)!=13)return 1;std::fclose(payload);
        if(::symlink("file",(fixture+"/link").c_str())||::symlink("missing",(fixture+"/broken").c_str())||
           ::symlink("dir",(fixture+"/dirlink").c_str())||::symlink("link",(fixture+"/chain").c_str()))return 1;
#endif
        struct {uint64_t before;struct stat value;uint64_t after;} native_metadata{};
        native_metadata.before=0x123456789abcdef0ULL;native_metadata.after=0xfedcba9876543210ULL;
        if(::lstat((fixture+"/file").c_str(),&native_metadata.value)||!S_ISREG(native_metadata.value.st_mode)||native_metadata.value.st_size!=13||
           ::lstat((fixture+"/link").c_str(),&native_metadata.value)||!S_ISLNK(native_metadata.value.st_mode)||native_metadata.value.st_size!=4||
           native_metadata.before!=0x123456789abcdef0ULL||native_metadata.after!=0xfedcba9876543210ULL){
            std::fprintf(out,"FAIL native SDK lstat layout/binding\n");return 1;
        }
        std::fprintf(out,"PASS native SDK lstat conversion and no-follow binding\n");
        std::error_code filesystem_error;
        const auto link_status=std::filesystem::symlink_status(fixture+"/link",filesystem_error);
        if(filesystem_error||!std::filesystem::is_symlink(link_status)){
            std::fprintf(out,"FAIL native C++ symlink_status binding\n");return 1;
        }
        std::fprintf(out,"PASS native C++ symlink_status preserves link type\n");

        auto metadata=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_lstat_test"));
        errno=1234;result=metadata?metadata(fixture.c_str()):-14;
        if(errno!=1234)result=-2;
        if(!result){
            auto removal=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_remove_test"));
            errno=1234;result=removal?removal(fixture.c_str()):-15;
            if(errno!=1234)result=-2;
            struct stat after{};
            if(!result&&(::lstat(fixture.c_str(),&after)!=-1||errno!=ENOENT))result=-16;
            if(!result)std::fprintf(out,"PASS Android remove file/open descriptor/directory/symlink/dangling/nonempty/path errors; native absence verified\n");
        }
#ifndef CORDIAL_ORBIS
        for(const char* entry:{"file","link","broken","dirlink","chain"})::unlink((fixture+"/"+entry).c_str());
        ::rmdir((fixture+"/dir").c_str());::rmdir(fixture.c_str());
#endif
        if(!result)std::fprintf(out,"PASS Android lstat regular/directory/symlink/chain/dangling/trailing-slash/errno/canaries\n");
    }
#ifndef CORDIAL_ORBIS
    if(!result&&getuid()!=0){
        const auto protected_dir=root+"/remove-denied",protected_file=protected_dir+"/keep";
        if(::mkdir(protected_dir.c_str(),0700))return 1;
        FILE* keep=std::fopen(protected_file.c_str(),"wb");if(!keep)return 1;
        std::fclose(keep);if(::chmod(protected_dir.c_str(),0500))return 1;
        auto denied=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_remove_denied_test"));
        errno=1234;result=denied?denied(protected_file.c_str()):-17;
        if(errno!=1234)result=-2;
        // Restore permissions even on test failure before removing owned data.
        const int restored=::chmod(protected_dir.c_str(),0700);
        struct stat retained{};
        if(restored||::lstat(protected_file.c_str(),&retained)||!S_ISREG(retained.st_mode))result=-18;
        ::unlink(protected_file.c_str());::rmdir(protected_dir.c_str());
        if(!result)std::fprintf(out,"PASS host Android remove EACCES preserves protected file and native errno\n");
    }
#endif
    errno=0;if(cordial::set_initial_guest_directory(root.c_str())||errno!=EBUSY)result=-3;
#ifndef CORDIAL_ORBIS
    unlink(path.c_str());unlink(moved.c_str());rmdir(dir.c_str());rmdir(root.c_str());
#endif
    if(result){std::fprintf(out,"FAIL Android descriptors %d\n",result);return 1;}
    if(linker::dlclose(guest))return 1;
    std::fprintf(out,readonly?"PASS Android read-only descriptor write rejected with EBADF\n":"PASS Android descriptor core flags/bytes/8GiB offsets/errno/stdio ownership/path operations/getcwd/stat/fcntl/permissions/ownership-error/identity\n");
    if(out!=stdout)std::fclose(out);return 0;
}
