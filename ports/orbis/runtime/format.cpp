#include "format.h"
#include "error.h"
#include <climits>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
extern "C" int* cordial_guest_errno();
namespace {
static_assert(sizeof(va_list)==24&&sizeof(long)==8&&sizeof(void*)==8&&sizeof(double)==8,
              "SysV x86-64 ordinary variadic argument ABI");
struct NativeError {int saved=errno;NativeError(){errno=0;}~NativeError(){errno=saved;}};
int failed(int error){*cordial_guest_errno()=error;return -1;}
bool digit(char c){return c>='0'&&c<='9';}
bool number(const char*& p,int& value){
    value=0;
    while(digit(*p)){if(value>(INT_MAX-(*p-'0'))/10)return false;value=value*10+(*p++-'0');}
    return true;
}
// Validate the complete format before any caller argument or destination is
// touched. Android binary128 is not a native extended80 variadic argument.
int prepare(const char* format,std::string& output){
    if(!format)return 22;
    const char* p=format;
    while(*p){
        if(*p!='%'){output+=*p++;continue;}
        const char* start=p++;
        if(*p=='%'){output+="%%";++p;continue;}
        const char* position=p;int value;
        if(digit(*p)){
            if(!number(p,value))return 75;
            if(*p=='$'){if(value<1)return 22;if(value>9)return 95;++p;}else p=position;
        }
        while(*p&&std::strchr("#0- +'",*p))++p;
        if(*p=='*'){
            ++p;
            if(digit(*p)){if(!number(p,value))return 75;if(*p!='$'||value<1)return 22;if(value>9)return 95;++p;}
        }else if(digit(*p)){if(!number(p,value))return 75;}
        if(*p=='.'){
            ++p;
            if(*p=='*'){
                ++p;
                if(digit(*p)){if(!number(p,value))return 75;if(*p!='$'||value<1)return 22;if(value>9)return 95;++p;}
            }else if(digit(*p)){if(!number(p,value))return 75;}
        }
        const char* length_start=p;std::string length;
        if(*p&&std::strchr("hljztLq",*p)){
            length+=*p++;
            if((length=="h"&&*p=='h')||(length=="l"&&*p=='l'))length+=*p++;
        }
        char conversion=*p;if(!conversion)return 22;++p;
        if(conversion=='n')std::abort(); // Bionic deliberately forbids %n.
        if(length=="L"||conversion=='m'||conversion=='C'||conversion=='S'||
           ((conversion=='c'||conversion=='s')&&length=="l"))return 95;
        if(std::strchr("diouxX",conversion)){
            // All integer lengths have the same sizes/register classification.
        }else if(std::strchr("aAeEfFgG",conversion)){
            if(!length.empty()&&length!="l")return 22;
        }else if(std::strchr("csp",conversion)){
            if(!length.empty())return 22;
        }else if(std::strchr("DOU",conversion)){
            if(!length.empty())return 22;
        }else return 22;
        output.append(start,length_start-start);
        if(conversion=='D'||conversion=='O'||conversion=='U'){
            output+='l';output+=conversion=='D'?'d':conversion=='O'?'o':'u';
        }else{
            output+=length=="q"?"ll":length;output+=conversion;
        }
    }
    return 0;
}
template<class F> int invoke(const char* format,va_list arguments,F&& function){
    NativeError saved;
    try{
        std::string validated;int error=prepare(format,validated);if(error)return failed(error);
        va_list copy;va_copy(copy,arguments);int result=function(validated.c_str(),copy);va_end(copy);
        if(result<0)return failed(errno?cordial::guest_error(errno,false):5);
        return result;
    }catch(const std::bad_alloc&){return failed(12);}
}
}
namespace cordial {
void complete_stream_error(FILE* stream,bool failed){
#ifdef CORDIAL_ORBIS
    if(failed&&!errno&&::ferror(stream)){
        unsigned flags;std::memcpy(&flags,stream,sizeof(flags));errno=(flags&8)?EBADF:EIO;
    }
#else
    (void)stream;(void)failed;
#endif
}
int format_vsnprintf(char* output,size_t capacity,const char* format,va_list arguments){
    if(!output&&capacity)return failed(14);
    return invoke(format,arguments,[&](const char* f,va_list a){return ::vsnprintf(output,capacity,f,a);});
}
int format_vsprintf(char* output,const char* format,va_list arguments){
    if(!output)return failed(14);
    return invoke(format,arguments,[&](const char* f,va_list a){return ::vsprintf(output,f,a);});
}
int format_vasprintf(char** output,const char* format,va_list arguments){
    if(!output)return failed(14);*output=nullptr;
    return invoke(format,arguments,[&](const char* f,va_list a){return ::vasprintf(output,f,a);});
}
int format_vfprintf(FILE* stream,const char* format,va_list arguments){
    if(!stream)return failed(9);
    return invoke(format,arguments,[&](const char* f,va_list a){
        int result=::vfprintf(stream,f,a);complete_stream_error(stream,result<0);return result;
    });
}
}
