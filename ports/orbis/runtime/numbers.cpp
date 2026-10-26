#include "providers.h"
#include "error.h"
#include <cerrno>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <cstddef>
extern "C" int* cordial_guest_errno();
namespace {
static_assert(sizeof(int)==4&&sizeof(long)==8&&sizeof(long long)==8&&sizeof(double)==8&&sizeof(float)==4,"Android numeric scalar ABI");
struct NativeError {int saved=errno;NativeError(){errno=0;}~NativeError(){errno=saved;}};
template<class F> auto convert(const char* input,char** end,F call)->decltype(call(input,end)) {
    NativeError saved;char* stopped=nullptr;
    auto result=call(input,&stopped);
    if(end)*end=stopped;
    // musl reports EINVAL for an empty conversion; Bionic preserves errno.
    // Keep endptr pointing at the original input, including leading whitespace.
    if(errno&&!(errno==EINVAL&&stopped==input))*cordial_guest_errno()=cordial::guest_error(errno,false);
    return result;
}
ldiv_t bridge_ldiv(long numerator,long denominator){
    static_assert(sizeof(ldiv_t)==16 && alignof(ldiv_t)==8 && offsetof(ldiv_t,quot)==0 && offsetof(ldiv_t,rem)==8,"Android x86-64 ldiv return ABI");
    // C division truncates toward zero and gives the remainder the numerator's
    // sign. Zero divisors and LONG_MIN/-1 are outside the C function's domain.
    return {numerator/denominator,numerator%denominator};
}
int digit(unsigned char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='z')return c-'a'+10;
    if(c>='A'&&c<='Z')return c-'A'+10;
    return -1;
}
bool space(unsigned char c){return c==' '||(c>='\t'&&c<='\r');}
template<class T>T integer(const char* input,char** end,int base){
    if(end)*end=const_cast<char*>(input);
    if(base<0||base==1||base>36){*cordial_guest_errno()=22;return 0;}
    const char* p=input;while(space(*p))++p;
    const bool negative=*p=='-';if(*p=='+'||*p=='-')++p;
    if(*p=='0'){
        if((base==0||base==16)&&(p[1]=='x'||p[1]=='X')&&digit(p[2])>=0&&digit(p[2])<16){p+=2;base=16;}
        else if((base==0||base==2)&&(p[1]=='b'||p[1]=='B')&&p[2]>='0'&&p[2]<='9'){p+=2;base=2;}
    }
    if(base==0)base=*p=='0'?8:10;
    constexpr bool signed_type=std::numeric_limits<T>::is_signed;
    const uint64_t limit=static_cast<uint64_t>(std::numeric_limits<T>::max())+(signed_type&&negative?1u:0u);
    uint64_t magnitude=0;bool overflow=false;const char* digits=p;
    for(int value;(value=digit(*p))>=0&&value<base;++p){
        if(overflow)continue;
        if(magnitude>limit/static_cast<unsigned>(base)||
           (magnitude==limit/static_cast<unsigned>(base)&&static_cast<unsigned>(value)>limit%static_cast<unsigned>(base)))overflow=true;
        else magnitude=magnitude*static_cast<unsigned>(base)+static_cast<unsigned>(value);
    }
    if(p==digits)return 0;
    if(end)*end=const_cast<char*>(p);
    if(overflow){*cordial_guest_errno()=34;return signed_type&&negative?std::numeric_limits<T>::min():std::numeric_limits<T>::max();}
    if constexpr(signed_type){
        if(negative&&magnitude==limit)return std::numeric_limits<T>::min();
        return negative?-static_cast<T>(magnitude):static_cast<T>(magnitude);
    }else return static_cast<T>(negative?uint64_t(0)-magnitude:magnitude);
}
#define INTEGER(type,name) type bridge_##name(const char* s,char** e,int base){return integer<type>(s,e,base);} \
type bridge_##name##_l(const char* s,char** e,int base,void*){return bridge_##name(s,e,base);}
INTEGER(long,strtol)
INTEGER(long long,strtoll)
INTEGER(unsigned long,strtoul)
INTEGER(unsigned long long,strtoull)
#undef INTEGER
float bridge_strtof(const char* s,char** end){return convert(s,end,::strtof);}
double bridge_strtod(const char* s,char** end){return convert(s,end,::strtod);}
int bridge_atoi(const char* s){return static_cast<int>(bridge_strtol(s,nullptr,10));}
long bridge_atol(const char* s){return bridge_strtol(s,nullptr,10);}
long long bridge_atoll(const char* s){return bridge_strtoll(s,nullptr,10);}
double bridge_atof(const char* s){return bridge_strtod(s,nullptr);}
}
namespace cordial {
Symbols number_symbols(){return {
#define NUMBER(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
    NUMBER(ldiv)
    NUMBER(atoi) NUMBER(atol) NUMBER(atoll) NUMBER(atof)
    NUMBER(strtol) NUMBER(strtoll) NUMBER(strtoul) NUMBER(strtoull)
    NUMBER(strtol_l) NUMBER(strtoll_l) NUMBER(strtoul_l) NUMBER(strtoull_l)
    NUMBER(strtof) NUMBER(strtod)
#undef NUMBER
};}
}
