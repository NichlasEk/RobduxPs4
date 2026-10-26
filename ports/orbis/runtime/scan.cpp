#include "format.h"
#include "error.h"
#include <climits>
#include <cstring>
#include <string>
#include <new>
extern "C" int* cordial_guest_errno();
namespace {
static_assert(sizeof(va_list)==24&&sizeof(long)==8&&sizeof(long long)==8&&sizeof(size_t)==8&&sizeof(ptrdiff_t)==8&&sizeof(float)==4&&sizeof(double)==8,"Android/native scalar scan destination ABI");
struct NativeError {int saved=errno;NativeError(){errno=0;}~NativeError(){errno=saved;}};
bool digit(char c){return c>='0'&&c<='9';}
// Validate before consuming input or writing any assignment. In particular,
// native extended80 stores cannot represent Android's binary128 destinations.
int prepare(const char* format,std::string& output){
    if(!format)return 22;
    const char* p=format;
    while(*p){
        if(*p!='%'){output+=*p++;continue;}
        ++p;output+='%';if(*p=='%'){output+=*p++;continue;}
        if(*p=='*')output+=*p++;
        const char* width=p;int value=0;
        while(digit(*p)){if(value>(INT_MAX-(*p-'0'))/10)return 75;value=value*10+(*p++-'0');}
        if(*p=='$'||*p=='\''||*p=='m')return 95;
        if(p!=width&&!value)return 22;
        output.append(width,p-width);
        std::string length;
        if(*p&&std::strchr("hljztLq",*p)){
            length+=*p++;
            if((length=="h"&&*p=='h')||(length=="l"&&*p=='l'))length+=*p++;
        }
        const char conversion=*p;if(!conversion)return 22;++p;
        if(length=="L"||conversion=='m'||conversion=='C'||conversion=='S'||conversion=='b'||conversion=='w')return 95;
        if(std::strchr("diouxXn",conversion)){
            // Integer destination sizes agree across these x86-64 ABIs.
        }else if(std::strchr("aAeEfFgG",conversion)){
            if(!length.empty()&&length!="l")return 22;
        }else if(std::strchr("cs[",conversion)){
            if(length=="l")return 95;
            if(!length.empty())return 22;
        }else if(conversion=='p'){
            if(!length.empty())return 22;
        }else if(std::strchr("DO",conversion)){
            if(!length.empty())return 22;
            length="l";
        }else return 22;
        output+=length=="q"?"ll":length;
        output+=conversion=='D'?'d':conversion=='O'?'o':conversion;
        if(conversion=='['){
            if(*p=='^')output+=*p++;
            if(*p==']')output+=*p++;
            while(*p&&*p!=']')output+=*p++;
            if(*p!=']')return 22;
            output+=*p++;
        }
    }
    return 0;
}
struct Result {int count;bool matching_failure;};
template<class F> int invoke(const char* format,va_list arguments,F&& function){
    NativeError saved;
    try {
        std::string validated;int error=prepare(format,validated);
        if(error){*cordial_guest_errno()=error;return EOF;}
        va_list copy;va_copy(copy,arguments);Result result=function(validated.c_str(),copy);va_end(copy);
        // EOF without a native error is normal input exhaustion, not EIO.
        // musl numeric scanners use EINVAL for an ordinary matching failure.
        // The complete format is already validated; Bionic leaves errno alone.
        if(errno&&!(result.count>=0&&result.matching_failure&&errno==EINVAL))*cordial_guest_errno()=cordial::guest_error(errno,false);
        return result.count;
    }catch(const std::bad_alloc&){*cordial_guest_errno()=12;return EOF;}
}
}
namespace cordial {
int scan_vsscanf(const char* input,const char* format,va_list arguments){
    return invoke(format,arguments,[&](const char* f,va_list a){return Result{::vsscanf(input,f,a),true};});
}
int scan_vfscanf(FILE* input,const char* format,va_list arguments){
    return invoke(format,arguments,[&](const char* f,va_list a){
        ::flockfile(input);
        int result=::vfscanf(input,f,a);
#ifdef CORDIAL_ORBIS
        // The pinned SDK __toread sets F_ERR for F_NORD but omits EBADF.
        if(result==EOF&&::ferror(input)&&!errno){unsigned flags;std::memcpy(&flags,input,sizeof(flags));errno=(flags&4)?EBADF:EIO;}
#elif defined(__GLIBC__)
        // glibc's early write-only rejection sets EBADF without the stream
        // error flag. Bionic __srefill sets both; keep that observable contract.
        if(result==EOF&&errno==EBADF)input->_flags|=_IO_ERR_SEEN;
#endif
        bool matching_failure=!::ferror(input);::funlockfile(input);return Result{result,matching_failure};
    });
}
}
