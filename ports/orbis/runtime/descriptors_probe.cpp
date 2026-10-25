#include "providers.h"
#include "paths.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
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
    errno=1234;int result=readonly?(ro?ro((root+"/readonly").c_str()):-1):(run?run(dir.c_str(),path.c_str(),moved.c_str()):-1);
    if(errno!=1234)result=-2;
    errno=0;if(cordial::set_initial_guest_directory(root.c_str())||errno!=EBUSY)result=-3;
#ifndef CORDIAL_ORBIS
    unlink(path.c_str());unlink(moved.c_str());rmdir(dir.c_str());rmdir(root.c_str());
#endif
    if(result){std::fprintf(out,"FAIL Android descriptors %d\n",result);return 1;}
    if(linker::dlclose(guest))return 1;
    std::fprintf(out,readonly?"PASS Android read-only descriptor write rejected with EBADF\n":"PASS Android descriptor core flags/bytes/8GiB offsets/errno/stdio ownership/path operations/getcwd\n");
    if(out!=stdout)std::fclose(out);return 0;
}
