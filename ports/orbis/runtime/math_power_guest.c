#include <math.h>
#include <stdint.h>
#include <errno.h>
#define CHECK(x) do {if(!(x))return 600+__LINE__;}while(0)
static int near(double a,double b,double t){double d=a-b;return d>=-t&&d<=t;}
static uint64_t bits(double x){union {double x;uint64_t u;} v={x};return v.u;}
static uint32_t bitsf(float x){union {float x;uint32_t u;} v={x};return v.u;}
int cordial_power_test(void) {
    errno=77;
    CHECK(exp(0)==1&&expf(-0.0f)==1&&exp2(10)==1024&&exp2f(-3)==.125f);
    CHECK(near(exp(1),2.7182818284590452353602874713527,2e-15));
    CHECK(near(expf(1),2.7182818284590452353602874713527,2e-6));
    CHECK(near(exp2(.5),1.4142135623730950488016887242097,2e-15));
    CHECK(near(exp2f(.5f),1.4142135623730950488016887242097,2e-6));
    CHECK(near(expm1(1),1.7182818284590452353602874713527,2e-15));
    CHECK(expm1(-INFINITY)==-1&&__builtin_isinf(expm1(INFINITY))&&__builtin_isnan(expm1(NAN)));
    CHECK(bits(expm1(-0.0))==0x8000000000000000ULL&&bits(expm1(0x1p-1074))==1);
    CHECK(bits(exp2(-1074))==1&&bitsf(exp2f(-149))==1);
    CHECK(exp(-INFINITY)==0&&expf(-INFINITY)==0&&exp2(-INFINITY)==0&&exp2f(-INFINITY)==0);
    CHECK(__builtin_isinf(exp(1000))&&__builtin_isinf(expf(1000))&&__builtin_isinf(exp2(2048))&&__builtin_isinf(exp2f(512)));
    CHECK(exp(-1000)==0&&expf(-1000)==0&&exp2(-2048)==0&&exp2f(-512)==0);
    CHECK(__builtin_isnan(exp(NAN))&&__builtin_isnan(expf(NAN))&&__builtin_isnan(exp2(NAN))&&__builtin_isnan(exp2f(NAN)));
    CHECK(pow(2,3)==8&&powf(2,3)==8&&pow(-2,3)==-8&&powf(-2,4)==16);
    CHECK(near(pow(2,.5),1.4142135623730950488016887242097,2e-15)&&near(powf(2,.5f),1.4142135623730950488016887242097,2e-6));
    CHECK(pow(NAN,0)==1&&powf(NAN,0)==1&&pow(1,NAN)==1&&powf(1,NAN)==1);
    CHECK(__builtin_isnan(pow(-2,.5))&&__builtin_isnan(powf(-2,.5f)));
    CHECK(bits(pow(-0.0,3))==0x8000000000000000ULL&&bitsf(powf(-0.0f,3))==0x80000000u);
    CHECK(bits(pow(-0.0,-3))==0xfff0000000000000ULL&&bitsf(powf(-0.0f,-3))==0xff800000u);
    CHECK(__builtin_isinf(pow(2,2048))&&__builtin_isinf(powf(2,512))&&pow(2,-2048)==0&&powf(2,-512)==0);
    CHECK(bits(pow(2,-1074))==1&&bitsf(powf(2,-149))==1);
    CHECK(near(cbrt(27),3,2e-15)&&near(cbrtf(-27),-3,2e-6));
    CHECK(near(cbrt(2),1.2599210498948731647672106072782,2e-15)&&near(cbrtf(2),1.2599210498948731647672106072782,2e-6));
    CHECK(bits(cbrt(-0.0))==0x8000000000000000ULL&&bitsf(cbrtf(-0.0f))==0x80000000u);
    // Cube roots are accuracy checks, not a correctly-rounded contract.
    CHECK(near(cbrt(0x1p-1074)/0x1p-358,1,2e-15)&&near(cbrtf(0x1p-147f)/0x1p-49f,1,2e-6));
    CHECK(__builtin_isinf(cbrt(-INFINITY))&&__builtin_signbit(cbrt(-INFINITY))&&__builtin_isnan(cbrt(NAN)));
    CHECK(__builtin_isinf(cbrtf(INFINITY))&&__builtin_isnan(cbrtf(NAN)));
    CHECK(hypot(3,4)==5&&hypot(-3,-4)==5&&hypotf(3,4)==5&&hypotf(-3,-4)==5);
    CHECK(hypot(0x1.8p501,0x1p502)==0x1.4p502&&hypotf(0x1.8p51f,0x1p52f)==0x1.4p52f);
    CHECK(bits(hypot(0x1p-1074,0))==1&&bitsf(hypotf(0x1p-149f,0))==1);
    CHECK(bits(hypot(-0.0,-0.0))==0&&bitsf(hypotf(-0.0f,-0.0f))==0);
    CHECK(__builtin_isinf(hypot(INFINITY,NAN))&&__builtin_isinf(hypotf(INFINITY,NAN)));
    CHECK(__builtin_isnan(hypot(NAN,1))&&__builtin_isnan(hypotf(1,NAN)));
    CHECK(bitsf(nextafterf(1,2))==0x3f800001u&&bitsf(nextafterf(1,0))==0x3f7fffffu);
    CHECK(bitsf(nextafterf(-1,-2))==0xbf800001u&&bitsf(nextafterf(-1,0))==0xbf7fffffu);
    CHECK(bitsf(nextafterf(0.0f,-0.0f))==0x80000000u&&bitsf(nextafterf(-0.0f,0.0f))==0);
    CHECK(bitsf(nextafterf(0,1))==1&&bitsf(nextafterf(0,-1))==0x80000001u);
    CHECK(bitsf(nextafterf(0x1p-149f,1))==2&&bitsf(nextafterf(0x1p-149f,0))==0);
    CHECK(bitsf(nextafterf(INFINITY,0))==0x7f7fffffu&&__builtin_isinf(nextafterf(0x1.fffffep127f,INFINITY)));
    CHECK(__builtin_isnan(nextafterf(NAN,0))&&__builtin_isnan(nextafterf(0,NAN)));
    CHECK(errno==77);
    return 0;
}
