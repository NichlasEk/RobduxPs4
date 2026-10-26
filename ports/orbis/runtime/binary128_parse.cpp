#include "providers.h"
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <pthread.h>
#include <xmmintrin.h>
extern "C" int cordial_q_strtorQ(const char*,char**,int,void*);
extern "C" int* cordial_guest_errno();
namespace {
static_assert(sizeof(__float128)==16,"Android binary128 register result");
pthread_mutex_t parser_lock=PTHREAD_MUTEX_INITIALIZER;
// The vendored bigint freelists and cached powers are private to this parser.
// Serialise the entire conversion, including lazily initialised hex tables.
__float128 parse(const char* input,char** end,void*) {
    const int saved_errno=errno;
    if(pthread_mutex_lock(&parser_lock))std::abort();
    unsigned words[4]={};
    // The installed SDK fegetround/__fesetround are no-ops. This parser's
    // intermediate double operations use SSE, so manage MXCSR directly.
    const unsigned original_mxcsr=_mm_getcsr();
    const unsigned mode=(original_mxcsr>>13)&3;
    const int rounding=mode==3?0:mode==2?2:mode==1?3:1;
    _mm_setcsr((original_mxcsr&~0xe07fu)|0x1f80u);
    errno=0;
    const int status=cordial_q_strtorQ(input,end,rounding,words);
    const int parser_errno=errno;
    _mm_setcsr(original_mxcsr|((status&0x30)?32u:0u)|((status&0x40)?16u:0u)|((status&0x80)?8u:0u));
    if((status&15)==7){*cordial_guest_errno()=12;if(end)*end=const_cast<char*>(input);}
    else if(parser_errno==ERANGE)*cordial_guest_errno()=34;
    if(pthread_mutex_unlock(&parser_lock))std::abort();
    errno=saved_errno;
    __float128 result;std::memcpy(&result,words,16);return result;
}
}
namespace cordial {Symbols binary128_parse_symbols(){return {{"strtold_l",reinterpret_cast<void*>(&parse)}};}}
