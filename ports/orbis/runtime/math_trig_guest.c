#include <math.h>
#include <stdint.h>
#include <errno.h>
#define CHECK(x) do {if(!(x))return 300+__LINE__;}while(0)
static int near(double a,double b,double tolerance) {double d=a-b;return d>=-tolerance&&d<=tolerance;}
static uint64_t bits(double x) {union {double x;uint64_t u;} v={x};return v.u;}
static uint32_t bitsf(float x) {union {float x;uint32_t u;} v={x};return v.u;}
int cordial_trig_test(void) {
    double (*df[])(double)={atan,sin,cos,tan,sinh,cosh,tanh};
    float (*ff[])(float)={atanf,sinf,cosf,tanf,sinhf,coshf,tanhf};
    // mpmath 1.3.0, 100 decimal digits; independent of native libm.
    const double expected[]={.463647609000806116214256231461214402,
        .479425538604203000273287935215571388,.877582561890372716116281582603829652,
        .546302489843790513255179465780285383,.521095305493747361622425626411491559,
        1.127625965206380785226225161402672013,.462117157260009758502318483643672549};
    errno=77;
    for(int i=0;i<7;++i) {
        int even=i==2||i==5;
        CHECK(near(df[i](.5),expected[i],2e-15));CHECK(near(ff[i](.5f),expected[i],2e-6));
        CHECK(near(df[i](-.5),even?expected[i]:-expected[i],2e-15));
        CHECK(near(ff[i](-.5f),even?expected[i]:-expected[i],2e-6));
        CHECK(bits(df[i](-0.0))==(even?0x3ff0000000000000ULL:0x8000000000000000ULL));
        CHECK(bitsf(ff[i](-0.0f))==(even?0x3f800000u:0x80000000u));
        CHECK(bits(df[i](0x1p-1074))==(even?0x3ff0000000000000ULL:1));
        CHECK(bitsf(ff[i](0x1p-149f))==(even?0x3f800000u:1));
        CHECK(__builtin_isnan(df[i](NAN))&&__builtin_isnan(ff[i](NAN)));
    }
    CHECK(near(sin(1e20),-.645251285265780844205811711312523,2e-15));
    CHECK(near(cos(1e20),.763970404441728300400146802737881,2e-15));
    CHECK(near(tan(1e20),-.844602463019884254184093234000553,2e-15));
    // binary32(1e20) = 100000002004087734272, a different argument.
    CHECK(near(sinf(1e20f),.656576677854590289966024878320103,2e-6));
    CHECK(near(cosf(1e20f),.754259283070105518144509556939713,2e-6));
    CHECK(near(tanf(1e20f),.870492007976471927235371881603435,2e-6));
    for(int i=1;i<=3;++i)CHECK(__builtin_isnan(df[i](INFINITY))&&__builtin_isnan(ff[i](-INFINITY)));
    const double pi=3.141592653589793238462643383279502884;
    CHECK(near(atan(INFINITY),pi/2,2e-15)&&near(atanf(-INFINITY),-pi/2,2e-6));
    CHECK(tanh(INFINITY)==1&&tanh(-INFINITY)==-1&&tanhf(INFINITY)==1&&tanhf(-INFINITY)==-1);
    CHECK(__builtin_isinf(sinh(-INFINITY))&&__builtin_signbit(sinh(-INFINITY)));
    CHECK(__builtin_isinf(sinhf(-INFINITY))&&__builtin_signbit(sinhf(-INFINITY)));
    CHECK(__builtin_isinf(cosh(-INFINITY))&&!__builtin_signbit(cosh(-INFINITY)));
    CHECK(__builtin_isinf(coshf(-INFINITY))&&!__builtin_signbit(coshf(-INFINITY)));
    CHECK(__builtin_isinf(sinh(1000))&&__builtin_isinf(sinhf(1000)));
    CHECK(__builtin_isinf(cosh(1000))&&__builtin_isinf(coshf(1000)));
    const double ys[]={1,1,-1,-1,0.0,-0.0,0.0,-0.0,INFINITY,-INFINITY};
    const double xs[]={1,-1,-1,1,1,1,-1,-1,INFINITY,INFINITY};
    const double angles[]={pi/4,3*pi/4,-3*pi/4,-pi/4,0.0,-0.0,pi,-pi,pi/4,-pi/4};
    for(int i=0;i<10;++i) {
        double d=atan2(ys[i],xs[i]);float f=atan2f(ys[i],xs[i]);
        CHECK(near(d,angles[i],2e-15)&&near(f,angles[i],2e-6));
        if(angles[i]==0)CHECK((bits(d)>>63)==(bits(angles[i])>>63)&&(bitsf(f)>>31)==(bits(angles[i])>>63));
    }
    CHECK(__builtin_isnan(atan2(NAN,1))&&__builtin_isnan(atan2f(1,NAN)));
    CHECK(near(atan2(0x1p-1074,0x1p-1074),pi/4,2e-15));
    CHECK(near(atan2f(0x1p-149f,0x1p-149f),pi/4,2e-6));
    struct {uint64_t a;double s;uint64_t b;double c;uint64_t d;} pair={123,0,456,0,789};
    struct {uint32_t a;float s;uint32_t b;float c;uint32_t d;} pairf={123,0,456,0,789};
    sincos(.5,&pair.s,&pair.c);sincosf(.5f,&pairf.s,&pairf.c);
    CHECK(near(pair.s,expected[1],2e-15)&&near(pair.c,expected[2],2e-15));
    CHECK(near(pairf.s,expected[1],2e-6)&&near(pairf.c,expected[2],2e-6));
    sincos(-0.0,&pair.s,&pair.c);sincosf(-0.0f,&pairf.s,&pairf.c);
    CHECK(bits(pair.s)==0x8000000000000000ULL&&bitsf(pairf.s)==0x80000000u&&pair.c==1&&pairf.c==1);
    sincos(0x1p-1074,&pair.s,&pair.c);sincosf(0x1p-149f,&pairf.s,&pairf.c);
    CHECK(bits(pair.s)==1&&bitsf(pairf.s)==1&&pair.c==1&&pairf.c==1);
    sincos(INFINITY,&pair.s,&pair.c);sincosf(INFINITY,&pairf.s,&pairf.c);
    CHECK(__builtin_isnan(pair.s)&&__builtin_isnan(pair.c)&&__builtin_isnan(pairf.s)&&__builtin_isnan(pairf.c));
    CHECK(pair.a==123&&pair.b==456&&pair.d==789&&pairf.a==123&&pairf.b==456&&pairf.d==789);
    CHECK(errno==77);
    return 0;
}
