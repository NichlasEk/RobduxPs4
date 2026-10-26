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
#include <sys/uio.h>
#include <sys/statvfs.h>
#include <vector>
#include <cstdint>
#include <time.h>
#include <filesystem>
static int cpu_mode,cpu_calls;
extern "C" long __real_sysconf(int);
extern "C" long __wrap_sysconf(int name){
    if(!cpu_mode)return __real_sysconf(name);
    ++cpu_calls;
    if(cpu_mode==1){errno=0;return 0;}
    if(cpu_mode==2){errno=ENOSYS;return -1;}
    errno=EACCES;return name==_SC_NPROCESSORS_CONF?7:name==_SC_NPROCESSORS_ONLN?5:-1;
}
static int cpu_control(int mode){int calls=cpu_calls;cpu_calls=0;cpu_mode=mode;return mode?0:calls;}
static long cpu_count(int online){int saved=errno;long value=::sysconf(online?_SC_NPROCESSORS_ONLN:_SC_NPROCESSORS_CONF);errno=saved;return value;}
static int vector_fd=-1,vector_mode=0,vector_calls=0;
#ifdef CORDIAL_ORBIS
extern "C" int* vector_probe_errno() __asm__("__error");
#endif
extern "C" ssize_t __real_writev(int,const struct iovec*,int);
extern "C" ssize_t __wrap_writev(int fd,const struct iovec* vectors,int count){
    if(fd==vector_fd && vector_mode){
        ++vector_calls;
        if(vector_mode==2){
#ifdef CORDIAL_ORBIS
            *vector_probe_errno()=EAGAIN;
#else
            errno=EAGAIN;
#endif
            return -1;
        }
        std::vector<iovec> prefix;size_t remaining=3;
        for(int i=0;i<count && remaining;++i){iovec entry=vectors[i];if(entry.iov_len>remaining)entry.iov_len=remaining;prefix.push_back(entry);remaining-=entry.iov_len;}
        return __real_writev(fd,prefix.data(),static_cast<int>(prefix.size()));
    }
    return __real_writev(fd,vectors,count);
}
static bool pipe_error=false;
static int pipe_error_calls=0;
extern "C" int __real_pipe(int*);
extern "C" int __wrap_pipe(int* output){
    if(!pipe_error)return __real_pipe(output);
    ++pipe_error_calls;
#ifdef CORDIAL_ORBIS
    *vector_probe_errno()=EMFILE;
#else
    errno=EMFILE;
#endif
    return -1;
}
static int pipe_control(int active){int calls=pipe_error_calls;pipe_error=active;pipe_error_calls=0;return active?0:calls;}
static int vector_control(int fd,int mode){int observed=vector_calls;vector_fd=mode?fd:-1;vector_mode=mode;vector_calls=0;return mode?0:observed;}
#ifndef CORDIAL_ORBIS
#include <sys/wait.h>
#include <sys/resource.h>
#include <signal.h>
#endif
static FILE* lock_output;
static int lock_check(int delta){
    int saved=errno;static unsigned sequence=0;int result=-1;
#ifdef CORDIAL_ORBIS
    unsigned current=++sequence;
    std::fprintf(lock_output,"LOCK_CHECK seq=%u delta_kib=%d\n",current,delta);
    for(int i=0;i<500;++i){
        FILE* ack=std::fopen("/data/cordial-lock-ack","r");
        if(ack){unsigned n=0;int status=-1;int fields=std::fscanf(ack,"%u %d",&n,&status);std::fclose(ack);
            if(fields==2&&n==current){result=status;break;}}
        struct timespec pause{0,10000000};::nanosleep(&pause,nullptr);
    }
#else
    FILE* status=std::fopen("/proc/self/status","r");size_t locked=0;bool found=false;
    if(status){char line[256];while(std::fgets(line,sizeof(line),status))if(std::sscanf(line,"VmLck: %zu kB",&locked)==1){found=true;break;}std::fclose(status);}
    static size_t baseline=0;if(!sequence++)baseline=locked;
    result=found&&locked==baseline+delta?0:-1;
    std::fprintf(lock_output,"LOCK_READBACK delta_kib=%d actual_kib=%zu baseline_kib=%zu result=%d\n",delta,locked,baseline,result);
#endif
    errno=saved;return result;
}
static int ignored_lock(const void*,size_t){return 0;}
static int ignored_advice(void*,size_t,int){return 0;}
#ifndef CORDIAL_ORBIS
static int (*real_advice)(void*,size_t,int);
static int writable_advice(void* address,size_t length,int advice){
    int rc=real_advice(address,length,advice);
    if(!rc&&length)::mprotect(address,(length+16383)&~size_t(16383),PROT_READ|PROT_WRITE);
    return rc;
}
#endif
#ifndef CORDIAL_ORBIS
static int (*checked_open)(const char*,int);
static int writable_checked_open(const char* path,int flags){return checked_open(path,(flags&~3)|2);}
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
    std::setvbuf(out,nullptr,_IONBF,0);lock_output=out;
    if(!cordial::set_initial_guest_directory(root.c_str())){std::fprintf(out,"FAIL initialise guest directory errno=%d\n",errno);return 1;}
    const auto dir=root+"/work",path=dir+"/payload",moved=dir+"/renamed";
    linker::init();auto symbols=cordial::libc_symbols();auto stdio=cordial::stdio_symbols();symbols.insert(stdio.begin(),stdio.end());
#ifndef CORDIAL_ORBIS
    checked_open=reinterpret_cast<int(*)(const char*,int)>(symbols.at("__open_2"));
    if(std::getenv("CORDIAL_OPEN2_WRITABLE"))symbols["__open_2"]=reinterpret_cast<void*>(&writable_checked_open);
#endif
    if(std::getenv("CORDIAL_ADVICE_NEGATIVE_NOOP"))symbols["madvise"]=reinterpret_cast<void*>(&ignored_advice);
#ifndef CORDIAL_ORBIS
    if(std::getenv("CORDIAL_ADVICE_NEGATIVE_WRITABLE")){
        real_advice=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("madvise"));
        symbols["madvise"]=reinterpret_cast<void*>(&writable_advice);
    }
#endif
    symbols["cordial_probe_cpu_mode"]=reinterpret_cast<void*>(&cpu_control);
    symbols["cordial_probe_cpu_count"]=reinterpret_cast<void*>(&cpu_count);
    symbols["cordial_probe_pipe_error"]=reinterpret_cast<void*>(&pipe_control);
    symbols["cordial_probe_vector_mode"]=reinterpret_cast<void*>(&vector_control);
    symbols["cordial_probe_lock_check"]=reinterpret_cast<void*>(&lock_check);
    if(std::getenv("CORDIAL_LOCK_NEGATIVE_NOOP"))symbols["mlock"]=reinterpret_cast<void*>(&ignored_lock);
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
    if(!result){
        auto allocation=reinterpret_cast<int(*)(const char*,int)>(linker::dlsym(guest,"cordial_fallocate_test"));
#ifdef CORDIAL_ORBIS
        constexpr int allocation_error=38;
#else
        constexpr int allocation_error=0;
#endif
        errno=1234;result=allocation?allocation((root+"/allocation").c_str(),allocation_error):-40;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS posix_fallocate Android result/errno/range/content/offset; backend result=%d\n",allocation_error);
    }
    if(!result){
        auto vectors=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_writev_test"));
        errno=1234;result=vectors?vectors((root+"/vectors").c_str()):-41;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS writev file bytes/one-call short write/errors/errno/event-counter vectors\n");
    }
    if(!result){
        auto pipes=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_pipe_test"));
        errno=1234;result=pipes?pipes():-42;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS pipe stream bytes/access modes/nonblock/EOF/close/error atomicity/errno\n");
    }
    if(!result){
        uint64_t reference[7]{};
#ifdef CORDIAL_ORBIS
        FILE* data=std::fopen("/app0/statvfs-reference.txt","r");
        if(!data)return 1;
        for(auto& value:reference){unsigned long long parsed;if(std::fscanf(data,"%llu",&parsed)!=1){std::fclose(data);return 1;}value=parsed;}
        std::fclose(data);
#else
        struct statvfs actual{};if(::statvfs(root.c_str(),&actual))return 1;
        uint64_t values[]={actual.f_bsize,actual.f_frsize,actual.f_blocks,actual.f_files,actual.f_fsid,actual.f_flag,actual.f_namemax};
        std::memcpy(reference,values,sizeof(values));
#endif
        auto statistics=reinterpret_cast<int(*)(const char*,const uint64_t*)>(linker::dlsym(guest,"cordial_statvfs_test"));
        errno=1234;result=statistics?statistics(root.c_str(),reference):-43;
        if(errno!=1234)result=-2;
        cordial::BsdFsPrefix seed{};seed.version=0x20030518;seed.bsize=4096;seed.iosize=65536;
        seed.blocks=0x200000003ULL;seed.bfree=0x100000001ULL;seed.bavail=-5;
        seed.files=0x300000007ULL;seed.ffree=-9;seed.fsid[0]=0x87654321;seed.fsid[1]=0xfedcba98;
        seed.flags=1|2|4|8|0x10000000u|0x400000u;seed.namemax=255;
        cordial::AndroidStatvfs mapped{};
        auto layout=reinterpret_cast<int(*)(const void*)>(linker::dlsym(guest,"cordial_statvfs_layout_test"));
        if(!result)result=cordial::android_statvfs(seed,mapped);
        if(!result)result=layout?layout(&mapped):-44;
        auto unchanged=mapped;seed.version=0;
        if(cordial::android_statvfs(seed,mapped)!=5 || std::memcmp(&mapped,&unchanged,sizeof(mapped)))result=-45;
        seed.version=0x20030518;seed.bsize=0;
        if(cordial::android_statvfs(seed,mapped)!=5 || std::memcmp(&mapped,&unchanged,sizeof(mapped)))result=-46;
        if(!result)std::fprintf(out,"PASS statvfs reference/layout/64-bit counters/flags/atomic errors/errno\n");
    }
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
        std::fprintf(out,"INFO native sysconf CPU counts configured=%ld online=%ld\n",cpu_count(0),cpu_count(1));
        errno=1234;result=pages?pages():-6;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android page-size aliases and native CPU selector mapping/errors/errno isolation\n");
    }
    if(!result){
        auto mapping=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_mapping_test"));
        errno=1234;result=mapping?mapping():-7;
        if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android anonymous mmap alignment/zero-fill/fixed replacement/protection/munmap/errors\n");
    }
    if(!result){
        auto locks=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_lock_test"));
        errno=1234;result=locks?locks():-23;if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android memory locks/readback/rounding/discard refusal/remap/unmap/errors\n");
    }
    if(!result){
        auto sync=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_msync_test"));
        errno=1234;result=sync?sync():-70;if(errno!=1234)result=-2;
        if(!result)std::fprintf(out,"PASS Android msync anonymous contents/flags/rounding/protection/locked invalidation/holes/errors\n");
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
        auto lock=reinterpret_cast<int(*)(const void*,size_t)>(symbols.at("mlock"));
        auto unlock=reinterpret_cast<int(*)(const void*,size_t)>(symbols.at("munlock"));
        if(!result&&(lock(aligned,16384)||lock_check(16)||*guest_errno()!=12||errno!=1234||aligned[0]!=0x73))result=-24;
        if(!result&&(unlock(aligned,16384)||lock_check(0)||aligned[0]!=0x73))result=-25;
        ::munmap(native,32768);
        if(!result)std::fprintf(out,"PASS madvise refuses native-owned mapping without mutation\n");
    }
#ifndef CORDIAL_ORBIS
    if(!result){
        auto fatal=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_open2_fatal"));
        for(int mode=0;mode<10&&!result;++mode){
            pid_t child=fork();
            if(child==0){struct rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);if(fatal)fatal(mode);_exit(101);}
            int status=0;
            if(child<0||waitpid(child,&status,0)!=child||!WIFSIGNALED(status)||WTERMSIG(status)!=SIGABRT)result=-30;
        }
        const std::string unexpected=root+"/fortify-unexpected";
        if(::access(unexpected.c_str(),F_OK)==0)result=-31;
        if(!result)std::fprintf(out,"PASS Android fortified descriptors terminate ten invalid cases with SIGABRT\n");
    }
#endif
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
    if(result){auto guest_errno=reinterpret_cast<int*(*)()>(symbols.at("__errno"));std::fprintf(out,"FAIL Android descriptors %d guest_errno=%d\n",result,*guest_errno());return 1;}
    if(linker::dlclose(guest))return 1;
    std::fprintf(out,readonly?"PASS Android read-only descriptor write rejected with EBADF\n":"PASS Android descriptor core flags/bytes/8GiB offsets/errno/stdio ownership/path operations/getcwd/stat/fcntl/permissions/ownership-error/identity\n");
    if(out!=stdout)std::fclose(out);return 0;
}
