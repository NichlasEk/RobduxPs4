#include "providers.h"
#include "paths.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <string>
#include <filesystem>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#ifndef CORDIAL_ORBIS
#include <cstdarg>
#include <cstring>
#include <sys/syscall.h>
static int fault=0;
extern "C" long __real_syscall(long,...);
extern "C" long __wrap_syscall(long number,...){
    if(number!=SYS_getdents64)std::abort();
    va_list args;va_start(args,number);int fd=va_arg(args,int);auto* buffer=va_arg(args,unsigned char*);size_t size=va_arg(args,size_t);va_end(args);
    if(fault==7){fault=0;errno=EINTR;return -1;}
    if(fault==5){errno=EACCES;return -1;}
    if(fault==6)return size+1;
    if(fault){
        std::memset(buffer,1,32);uint16_t length=fault==2?0:(fault==4?64:32);std::memcpy(buffer+16,&length,2);
        return fault==3?7:32;
    }
    return __real_syscall(number,fd,buffer,size);
}
#endif
extern "C" int* cordial_guest_errno();
static void* false_eof(void*){return nullptr;}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-directories-probe.log","w");
    std::string root="/data";
#else
    FILE* out=stdout;char temp[]="/tmp/cordial-dir-XXXXXX";
    char* base=::mkdtemp(temp);if(!base)return 1;std::string root=base;
    const auto entries=root+"/entries";::mkdir(entries.c_str(),0700);
    for(int i=0;i<400;++i){char name[8];std::snprintf(name,sizeof(name),"f%03d",i);int fd=::open((entries+"/"+name).c_str(),O_CREAT|O_WRONLY,0600);if(fd<0)return 1;::close(fd);}
    int fd=::open((entries+"/"+std::string(255,'x')).c_str(),O_CREAT|O_WRONLY,0600);if(fd<0)return 1;::close(fd);
    ::mkdir((entries+"/sub").c_str(),0700);
    ::symlink("f000",(entries+"/link").c_str());::symlink("absent",(entries+"/broken").c_str());
#endif
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    if(!cordial::set_initial_guest_directory(root.c_str()))return 1;
    linker::init();auto symbols=cordial::libc_symbols();auto stdio=cordial::stdio_symbols();symbols.insert(stdio.begin(),stdio.end());
    if(std::getenv("CORDIAL_DIRECTORY_FALSE_EOF"))symbols["readdir"]=reinterpret_cast<void*>(&false_eof);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_directories_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL directory load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_directories_test"));
    errno=1234;int result=run?run((root+"/entries").c_str()):-1;
    if(errno!=1234)result=-2;
#ifndef CORDIAL_ORBIS
    if(!result){
        auto open_directory=reinterpret_cast<void*(*)(const char*)>(symbols.at("opendir"));
        auto read_directory=reinterpret_cast<void*(*)(void*)>(symbols.at("readdir"));
        auto close_directory=reinterpret_cast<int(*)(void*)>(symbols.at("closedir"));
        bool before[1024];for(int i=0;i<1024;++i)before[i]=::fcntl(i,F_GETFD)>=0;
        void* stream=open_directory("entries");int owned=-1;
        for(int i=0;i<1024;++i)if(!before[i]&&::fcntl(i,F_GETFD)>=0){if(owned!=-1)result=-3;owned=i;}
        if(!stream||owned<0||!(::fcntl(owned,F_GETFD)&FD_CLOEXEC))result=-4;
        if(stream&&owned>=0){
            ::close(owned);errno=1234;*cordial_guest_errno()=77;
            if(read_directory(stream)||*cordial_guest_errno()!=9||errno!=1234)result=-5;
            if(close_directory(stream)!=-1||*cordial_guest_errno()!=9||errno!=1234)result=-6;
        }
        for(int mode=1;mode<=7;++mode){
            stream=open_directory("entries");if(!stream){result=-9;break;}
            fault=mode;errno=1234;*cordial_guest_errno()=77;
            void* entry=read_directory(stream);
            if(mode==7){if(!entry||*cordial_guest_errno()!=77)result=-10;}
            else if(entry||*cordial_guest_errno()!=(mode==5?13:5))result=-11;
            if(errno!=1234)result=-12;
            fault=0;if(close_directory(stream))result=-13;
        }
        for(int n=0;n<64;++n){stream=open_directory("entries");if(!stream||close_directory(stream))result=-7;}
        for(int i=0;i<1024;++i)if(before[i]!=(::fcntl(i,F_GETFD)>=0))result=-8;
    }
#endif
    if(result)std::fprintf(out,"FAIL directories line=%d\n",result);
    else std::fprintf(out,"PASS Android directory records/refills/inodes/types/streams/paths/EOF/errors\n");
#ifndef CORDIAL_ORBIS
    std::filesystem::remove_all(root);
#endif
    return result?1:0;
}
