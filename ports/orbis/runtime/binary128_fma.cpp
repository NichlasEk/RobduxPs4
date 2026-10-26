#include "softfloat_session.h"
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <pthread.h>
#include <xmmintrin.h>
extern "C" {
#include "softfloat.h"
}
namespace {pthread_mutex_t arithmetic_lock=PTHREAD_MUTEX_INITIALIZER;}
SoftFloatSession::SoftFloatSession():saved_errno(errno),saved(_mm_getcsr()){
    if(pthread_mutex_lock(&arithmetic_lock))std::abort();
    const unsigned modes[]={softfloat_round_near_even,softfloat_round_min,softfloat_round_max,softfloat_round_minMag};
    softfloat_roundingMode=modes[(saved>>13)&3];softfloat_detectTininess=softfloat_tininess_afterRounding;softfloat_exceptionFlags=0;
}
SoftFloatSession::~SoftFloatSession(){
    const unsigned flags=softfloat_exceptionFlags;
    if(pthread_mutex_unlock(&arithmetic_lock))std::abort();
    _mm_setcsr(saved|((flags&16)?1:0)|((flags&8)?4:0)|((flags&4)?8:0)|((flags&2)?16:0)|((flags&1)?32:0));
    errno=saved_errno;
}
extern "C" __float128 cordial_guest_fmal(__float128 a,__float128 b,__float128 c){
    static_assert(sizeof(a)==sizeof(float128_t),"Android binary128 ABI");
    SoftFloatSession session;
    float128_t x,y,z;std::memcpy(&x,&a,16);std::memcpy(&y,&b,16);std::memcpy(&z,&c,16);
    const float128_t value=f128_mulAdd(x,y,z);
    __float128 result;std::memcpy(&result,&value,16);return result;
}
