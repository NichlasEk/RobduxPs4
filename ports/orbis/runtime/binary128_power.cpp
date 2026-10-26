#include "softfloat_session.h"
#include <cstring>
#include <cstdint>
extern "C" {
#include "softfloat.h"
}
namespace {
float128_t bits(__float128 value){float128_t result;std::memcpy(&result,&value,16);return result;}
__float128 value(float128_t bits){__float128 result;std::memcpy(&result,&bits,16);return result;}
bool nan(float128_t x){return (x.v[1]&0x7fff000000000000ULL)==0x7fff000000000000ULL&&((x.v[1]&0xffffffffffffULL)||x.v[0]);}
int compare(__float128 a,__float128 b,int unordered){
    auto x=bits(a),y=bits(b);if(f128_eq(x,y))return 0;
    if(nan(x)||nan(y))return unordered;
    return f128_lt_quiet(x,y)?-1:1;
}
}
extern "C" {
__float128 cordial_quad_add(__float128 a,__float128 b){return value(f128_add(bits(a),bits(b)));}
__float128 cordial_quad_sub(__float128 a,__float128 b){return value(f128_sub(bits(a),bits(b)));}
__float128 cordial_quad_mul(__float128 a,__float128 b){return value(f128_mul(bits(a),bits(b)));}
__float128 cordial_quad_div(__float128 a,__float128 b){return value(f128_div(bits(a),bits(b)));}
int cordial_quad_cmp_le(__float128 a,__float128 b){return compare(a,b,1);}
int cordial_quad_cmp_gt(__float128 a,__float128 b){return compare(a,b,-1);}
int cordial_quad_to_int(__float128 a){return f128_to_i32_r_minMag(bits(a),false);}
__float128 cordial_quad_from_int(int a){return value(i32_to_f128(a));}
__float128 cordial_quad_abs(__float128 a){auto x=bits(a);x.v[1]&=0x7fffffffffffffffULL;return value(x);}
__float128 cordial_quad_floor(__float128 a){return value(f128_roundToInt(bits(a),softfloat_round_min,false));}
__float128 cordial_quad_sqrt(__float128 a){return value(f128_sqrt(bits(a)));}
__float128 cordial_quad_scale(__float128 a,int n){
    auto x=bits(a);if(n>65536)n=65536;if(n< -65536)n=-65536;
    while(n){int step=n>8192?8192:n< -8192?-8192:n;float128_t scale={{0,(uint64_t)(step+16383)<<48}};
        x=f128_mul(x,scale);n-=step;}
    return value(x);
}
__float128 cordial_binary128_power(__float128,__float128);
__float128 cordial_guest_powl(__float128 a,__float128 b){SoftFloatSession session;return cordial_binary128_power(a,b);}
}
