#include "app_start_trace.h"
#include "providers.h"
#include "paths.h"
#include "error.h"
#include "../linker/io.h"
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>
#include <new>
#include <unistd.h>
namespace {
extern "C" int* cordial_guest_errno();
struct Error {int saved=errno;~Error(){errno=saved;}};
char* fail(int native){*cordial_guest_errno()=cordial::guest_error(native,false);return nullptr;}
char* canonical(const char* path,char* output){
    Error guard;
    if(!path)return fail(EINVAL);
    if(!*path)return fail(ENOENT);
    constexpr size_t capacity=4096;
    if(strnlen(path,capacity)>=capacity)return fail(ENAMETOOLONG);
    try {
        std::string pending;if(!cordial::guest_path(path,pending))return fail(errno);
        std::string resolved="/";unsigned links=0;
        while(!pending.empty()){
            if(pending.size()>=capacity)return fail(ENAMETOOLONG);
            auto start=pending.find_first_not_of('/');if(start==std::string::npos)break;
            pending.erase(0,start);auto end=pending.find('/');bool more=end!=std::string::npos;
            std::string component=pending.substr(0,end);
            pending=more?pending.substr(end+1):"";
            std::string candidate=resolved+(resolved=="/"?"":"/")+component;
            if(candidate.size()>=capacity)return fail(ENAMETOOLONG);
            struct stat info{};
            const int status=cordial_loader_lstat(candidate.c_str(),&info);
            FILE* trace=cordial::app_start_log.load(std::memory_order_acquire);
            if(trace && cordial::app_start_step.load()==4 && (candidate=="/" || candidate=="/app0" || candidate.compare(0,6,"/app0/")==0))
                cordial::diagnostic_report(trace,"ASSET_REALPATH path=%s rc=%d error=%d mode=%o\n",
                    candidate.c_str(),status,status<0?errno:0,unsigned(info.st_mode));
            if(status<0)return fail(errno);
            if(S_ISLNK(info.st_mode)){
                if(++links>40)return fail(ELOOP);
                char target[capacity];ssize_t size=::readlink(candidate.c_str(),target,sizeof(target));
                if(size<0)return fail(errno);
                if(!size)return fail(ENOENT);
                if(size>=static_cast<ssize_t>(capacity))return fail(ENAMETOOLONG);
                std::string expanded(target,size);
                if(target[0]=='/')resolved="/";
                pending=expanded+(more?"/"+pending:"");continue;
            }
            // Check before folding dot components: file/.. and missing/.. fail.
            if(more&&!S_ISDIR(info.st_mode))return fail(ENOTDIR);
            if(component==".."){
                auto slash=resolved.find_last_of('/');resolved=slash?resolved.substr(0,slash):"/";
            }else if(component!=".")resolved=std::move(candidate);
        }
        struct stat info{};if(cordial_loader_stat(resolved.c_str(),&info)<0)return fail(errno);
        if(!output){output=static_cast<char*>(std::malloc(resolved.size()+1));if(!output)return fail(ENOMEM);}
        std::memcpy(output,resolved.c_str(),resolved.size()+1);return output;
    }catch(const std::bad_alloc&){return fail(ENOMEM);}
}
}
namespace cordial {Symbols realpath_symbols(){return {{"realpath",reinterpret_cast<void*>(&canonical)}};}}
