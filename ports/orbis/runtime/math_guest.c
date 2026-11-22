#include <math.h>
#include <stdint.h>
#include <errno.h>
_Static_assert(math_errhandling == MATH_ERREXCEPT, "NDK math error reporting");
_Static_assert(sizeof(float) == 4 && sizeof(double) == 8, "Android floating ABI");
_Static_assert(sizeof(long double) == 16 && __LDBL_MANT_DIG__ == 113,
               "Android long double cannot use the native Orbis ABI");

static int nan_tests(void) {
    static const struct { const char* tag; uint64_t bits; } cases[] = {
        {"",0x7ff8000000000000ULL}, {"1",0x7ff8000000000001ULL},
        {"123",0x7ff8000000000123ULL}, {"0XAbCd",0x7ff800000000abcdULL},
        {"bad!123",0x7ff8000000000badULL}, {" 1",0x7ff8000000000000ULL},
        {"-1",0x7ff8000000000000ULL}, {"0x",0x7ff8000000000000ULL},
        {"8000000000000001",0xfff8000000000001ULL},
        {"123456789abcdef012",0x7ffe789abcdef012ULL},
        {"ffffffffffffffff",0xffffffffffffffffULL}
    };
    // Volatile pointer prevents compiler builtin parsing from hiding the import.
    double (*volatile construct)(const char*) = nan;
    unsigned saved, before, after;
    __asm__ volatile("stmxcsr %0" : "=m"(saved));
    for (unsigned mode=0; mode<4; ++mode) {
        before=(saved & ~0x6000u) | (mode<<13) | 0x21u;
        __asm__ volatile("ldmxcsr %0" : : "m"(before));
        for (unsigned i=0; i<sizeof(cases)/sizeof(cases[0]); ++i) {
            union { double d; uint64_t u; } value={construct(cases[i].tag)};
            __asm__ volatile("stmxcsr %0" : "=m"(after));
            if (value.u != cases[i].bits || after != before) {
                __asm__ volatile("ldmxcsr %0" : : "m"(saved));
                return 280+i;
            }
        }
    }
    __asm__ volatile("ldmxcsr %0" : : "m"(saved));
    return 0;
}

static int integer_rounding(void){
    _Static_assert(sizeof(long)==8&&sizeof(long long)==8,"Android integer ABI");
    long (*volatile long_d)(double)=lround;long (*volatile long_f)(float)=lroundf;
    long long (*volatile wide_d)(double)=llround;long long (*volatile wide_f)(float)=llroundf;
    long double (*volatile quad_round)(long double)=roundl;
    long long (*volatile quad_integer)(long double)=llroundl;
    if (quad_integer(0.5L)!=1 || quad_integer(-0.5L)!=-1 ||
        quad_integer(9223372036854775806.5L)!=INT64_MAX ||
        quad_integer(-9223372036854775807.5L)!=INT64_MIN ||
        quad_integer(quad_round(-2.5L))!=-3 || quad_integer(quad_round(2.49999999999999999999L))!=2)
        return 699;
    struct {double value;int64_t expected;} cases[]={
        {0.0,0},{-0.0,0},{0.49,0},{-0.49,0},{0.5,1},{-0.5,-1},
        {1.5,2},{-1.5,-2},{2.5,3},{-2.5,-3},{2.49,2},{-2.49,-2},
        {0x1p40,0x10000000000LL},{-0x1p40,-0x10000000000LL},
        {-0x1p63,INT64_MIN}
    };
    unsigned saved;__asm__ volatile("stmxcsr %0":"=m"(saved));
    int error=0;
    for(unsigned mode=0;mode<4&&!error;++mode){
        unsigned before=(saved&~0x603fu)|(mode<<13)|0x8040u;
        __asm__ volatile("ldmxcsr %0"::"m"(before));
        for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i){
            errno=77;double x=cases[i].value;int64_t expected=cases[i].expected;
            if(long_d(x)!=expected||wide_d(x)!=expected||long_f((float)x)!=expected||wide_f((float)x)!=expected||errno!=77){error=700+i;break;}
        }
        if(long_d(0x1.fffffffffffffp62)!=INT64_MAX-1023||wide_d(0x1.fffffffffffffp62)!=INT64_MAX-1023)error=730;
        if(long_f(0x1.fffffep62f)!=INT64_MAX-549755813887LL||wide_f(0x1.fffffep62f)!=INT64_MAX-549755813887LL)error=731;
        unsigned after;__asm__ volatile("stmxcsr %0":"=m"(after));
        if((after&~0x3fu)!=(before&~0x3fu))error=732;
        double invalid[]={INFINITY,-INFINITY,NAN,0x1p63};
        for(unsigned i=0;i<4&&!error;++i){
            for(unsigned fn=0;fn<4;++fn){
                __asm__ volatile("ldmxcsr %0"::"m"(before));errno=77;
                if(fn==0)(void)long_d(invalid[i]);else if(fn==1)(void)wide_d(invalid[i]);
                else if(fn==2)(void)long_f((float)invalid[i]);else (void)wide_f((float)invalid[i]);
                __asm__ volatile("stmxcsr %0":"=m"(after));
                // Out-of-range return values are unspecified; invalid is required.
                if(!(after&1)||errno!=77||(after&~0x3fu)!=(before&~0x3fu)){error=740+i*4+fn;break;}
            }
        }
    }
    __asm__ volatile("ldmxcsr %0"::"m"(saved));return error;
}

int cordial_math_test(void) {
    int result = integer_rounding();
    if(result)return result;
    result = nan_tests();
    if (result) return result;
    if (ceilf(1.25f) != 2 || ceilf(-1.25f) != -1 ||
        floorf(1.25f) != 1 || floorf(-1.25f) != -2) return 1;
    if (round(2.5) != 3 || round(-2.5) != -3 || round(2.49) != 2) return 2;
    struct { uint32_t left; int exponent; uint32_t right; } e = {123, 0, 456};
    if (frexp(12.0, &e.exponent) != .75 || e.exponent != 4 ||
        frexpf(-.125f, &e.exponent) != -.5f || e.exponent != -2 ||
        e.left != 123 || e.right != 456) return 3;
    struct { uint64_t left; double integral; uint64_t right; } d = {123, 0, 456};
    struct { uint32_t left; float integral; uint32_t right; } f = {123, 0, 456};
    if (modf(-12.75, &d.integral) != -.75 || d.integral != -12 ||
        modff(12.75f, &f.integral) != .75f || f.integral != 12 ||
        d.left != 123 || d.right != 456 || f.left != 123 || f.right != 456) return 4;
    if (!__builtin_signbit(ceilf(-0.0f)) || !__builtin_signbit(floorf(-0.0f)) ||
        !__builtin_signbit(round(-0.0)) || !__builtin_signbit(frexp(-0.0, &e.exponent)) ||
        !__builtin_signbit(frexpf(-0.0f, &e.exponent)) ||
        !__builtin_signbit(modf(-0.0, &d.integral)) || !__builtin_signbit(d.integral) ||
        !__builtin_signbit(modff(-0.0f, &f.integral)) || !__builtin_signbit(f.integral)) return 5;
    if (!__builtin_isinf(ceilf(INFINITY)) || !__builtin_isinf(floorf(INFINITY)) ||
        !__builtin_isinf(round(INFINITY)) || !__builtin_isinf(frexp(INFINITY, &e.exponent)) ||
        !__builtin_isinf(frexpf(INFINITY, &e.exponent)) ||
        modf(INFINITY, &d.integral) != 0 || !__builtin_isinf(d.integral) ||
        modff(INFINITY, &f.integral) != 0 || !__builtin_isinf(f.integral)) return 6;
    if (!__builtin_isnan(ceilf(NAN)) || !__builtin_isnan(floorf(NAN)) ||
        !__builtin_isnan(round(NAN)) || !__builtin_isnan(frexp(NAN, &e.exponent)) ||
        !__builtin_isnan(frexpf(NAN, &e.exponent)) ||
        !__builtin_isnan(modf(NAN, &d.integral)) || !__builtin_isnan(d.integral) ||
        !__builtin_isnan(modff(NAN, &f.integral)) || !__builtin_isnan(f.integral)) return 7;
    return 0;
}

// Native errno is deliberately disturbed through a test-only host callback.
// The Android cell must remain independent, stable and private to each thread.
#include <errno.h>
extern int cordial_probe_native_errno(int);
extern int cordial_probe_errno_sync(int, void*);
static int ilogb_case(uint64_t bits, int expected, unsigned before) {
    union {uint64_t bits; double value;} input = {bits};
    int (*volatile function)(double) = ilogb;
    int actual = function(input.value);
    unsigned after;
    __asm__ volatile("stmxcsr %0":"=m"(after));
    if (actual != expected) return 550;
    if (after != before) return 551;
    return 0;
}
static int ilogb_tests(void) {
    _Static_assert(FP_ILOGB0 == -2147483647 && FP_ILOGBNAN == 2147483647, "Android exponent sentinels");
    unsigned saved, before;
    __asm__ volatile("stmxcsr %0":"=m"(saved));
    int guest_errno = errno, native_errno = cordial_probe_native_errno(-1), result = 0;
    const uint64_t fractions[] = {0, 1, 0xfffffffffffffULL};
    const uint64_t special[] = {0, 0x7ff0000000000000ULL, 0x7ff0000000000001ULL,
        0x7ff8000000000000ULL, 0x7fffffffffffffffULL};
    for (unsigned mode = 0; mode < 8 && !result; ++mode) {
        before = (saved & ~0xe07fu) | ((mode & 3) << 13) | ((mode & 4) ? 0x8040u : 0) | 0x20u;
        __asm__ volatile("ldmxcsr %0"::"m"(before));
        for (unsigned sign = 0; sign < 2 && !result; ++sign) {
            uint64_t signbit = (uint64_t)sign << 63;
            for (unsigned exponent = 1; exponent < 2047 && !result; ++exponent)
                for (unsigned fraction = 0; fraction < 3 && !result; ++fraction)
                    result = ilogb_case(signbit | ((uint64_t)exponent << 52) | fractions[fraction], (int)exponent-1023, before);
            for (unsigned bit = 0; bit < 52 && !result; ++bit) {
                result = ilogb_case(signbit | (1ULL << bit), (int)bit-1074, before);
                if (!result) result = ilogb_case(signbit | ((1ULL << (bit+1))-1), (int)bit-1074, before);
            }
            for (unsigned i = 0; i < 5 && !result; ++i)
                result = ilogb_case(signbit | special[i], i ? FP_ILOGBNAN : FP_ILOGB0, before);
        }
        if (errno != guest_errno || cordial_probe_native_errno(-1) != native_errno) result = 552;
    }
    __asm__ volatile("ldmxcsr %0"::"m"(saved));return result;
}
static int erf_tests(void) {
    static const struct {float input; uint32_t expected;} cases[] = {
        {0,0}, {.125f,0x3e0faf0d}, {.5f,0x3f053f7b}, {1,0x3f57bb3d},
        {2,0x3f7ecd71}, {3,0x3f7ffe8d}, {4,0x3f800000},
        {-.5f,0xbf053f7b}, {-1,0xbf57bb3d}};
    float (*volatile function)(float) = erff;
    unsigned saved, before, after;
    __asm__ volatile("stmxcsr %0":"=m"(saved));
    before = (saved & ~0x603fu) | 0x8040u | 0x21u;
    int guest_errno = errno, native_errno = cordial_probe_native_errno(-1), result = 0;
    __asm__ volatile("ldmxcsr %0"::"m"(before));
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        union {float value; uint32_t bits;} output = {function(cases[i].input)};
        uint32_t expected = cases[i].expected;
        uint32_t delta = output.bits > expected ? output.bits-expected : expected-output.bits;
        if (delta > 2) { result = 510+i; break; }
    }
    union {uint32_t bits; float value;} tiny = {1}, negative = {0x80000001};
    union {float value; uint32_t bits;} positive_result = {function(tiny.value)}, negative_result = {function(negative.value)}, zero = {function(-0.0f)};
    if (positive_result.bits != 1 || negative_result.bits != 0x80000001) result = 530;
    if (zero.bits != 0x80000000 || function(INFINITY) != 1 || function(-INFINITY) != -1 || !__builtin_isnan(function(NAN))) result = 531;
    __asm__ volatile("stmxcsr %0":"=m"(after));
    if ((after & ~0x3fu) != (before & ~0x3fu) || (after & 0x21u) != 0x21u) result = 532;
    if (errno != guest_errno || cordial_probe_native_errno(-1) != native_errno) result = 533;
    __asm__ volatile("ldmxcsr %0"::"m"(saved));return result;
}
static int finite_tests(void) {
    int (*volatile classify)(float) = finitef;
    const uint32_t fractions[] = {0, 1, 0x3fffff, 0x400000, 0x7fffff};
    unsigned saved, before, after;
    __asm__ volatile("stmxcsr %0":"=m"(saved));
    int guest_errno = errno, native_errno = cordial_probe_native_errno(-1), result = 0;
    for (unsigned mode = 0; mode < 8 && !result; ++mode) {
        // All rounding modes, both DAZ/FTZ settings, seeded exception status.
        before = (saved & ~0xe07fu) | ((mode & 3) << 13) | ((mode & 4) ? 0x8040u : 0) | 0x20u;
        __asm__ volatile("ldmxcsr %0"::"m"(before));
        for (unsigned sign = 0; sign < 2 && !result; ++sign)
            for (unsigned exponent = 0; exponent < 256 && !result; ++exponent)
                for (unsigned fraction = 0; fraction < 5; ++fraction) {
                    union { uint32_t bits; float value; } input = {
                        (sign << 31) | (exponent << 23) | fractions[fraction]};
                    int actual = classify(input.value);
                    __asm__ volatile("stmxcsr %0":"=m"(after));
                    if (actual != (exponent != 255)) { result = 500; break; }
                    if (after != before) { result = 501; break; }
                }
        if (errno != guest_errno || cordial_probe_native_errno(-1) != native_errno) result = 502;
    }
    __asm__ volatile("ldmxcsr %0"::"m"(saved));
    return result;
}
uint32_t cordial_erfc_observed[4];
static int erfc_tests(unsigned id){
    static const struct {float input;uint32_t expected;} cases[]={
        {0,0x3f800000},{.5f,0x3ef5810a},{1,0x3e21130b},{-1,0x3febdd9f},
        {2,0x3b9947af},{4,0x32846ee9},{8,0x0f63a7e2},{9,0x030cc6a1},
        {9.5f,0x6912},{10,1},{11,0}};
    float (*volatile function)(float)=erfcf;
    unsigned saved,before,after;__asm__ volatile("stmxcsr %0":"=m"(saved));
    before=(saved&~0x603fu)|0x8040u|0x21u;
    int guest_errno=errno,native_errno=cordial_probe_native_errno(-1),result=0;
    __asm__ volatile("ldmxcsr %0"::"m"(before));
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i){
        union {float f;uint32_t u;} value={function(cases[i].input)};
        __asm__ volatile("stmxcsr %0":"=m"(after));
        uint32_t expected=cases[i].expected,delta=value.u>expected?value.u-expected:expected-value.u;
        // Correct rounding gives one minimum subnormal at 10; Bionic's
        // staged float exponentials give two. Both must remain nonzero.
        if((expected==0 && value.u!=0) || (expected==1 && (value.u<1 || value.u>2)) || (expected>1 && delta>4)){cordial_erfc_observed[id]=value.u;result=380+i;break;}
        if((after&~0x3fu)!=(before&~0x3fu) || (after&0x21u)!=0x21u){result=392;break;}
    }
    if(!result && (after&0x30u)!=0x30u)result=393;
    if(function(INFINITY)!=0 || function(-INFINITY)!=2 || function(-0.0f)!=1 || !__builtin_isnan(function(NAN)))result=394;
    if(errno!=guest_errno || cordial_probe_native_errno(-1)!=native_errno)result=395;
    __asm__ volatile("ldmxcsr %0"::"m"(saved));return result;
}
static int domains_double(void) {
    double (*logs[3])(double) = {log, log2, log10};
    double (*inverse[2])(double) = {asin, acos};
    for (int i = 0; i < 3; ++i) {
        errno = 77;
        if (logs[i](1) != 0 || errno != 77) return 30 + i;
        if (!__builtin_isnan(logs[i](-1)) || errno != 77) return 33 + i;
        errno = 77;
        double zero = logs[i](-0.0);
        if (!__builtin_isinf(zero) || !__builtin_signbit(zero) || errno != 77) return 36 + i;
        errno = 77;
        if (!__builtin_isnan(logs[i](NAN)) || errno != 77 ||
            !__builtin_isinf(logs[i](INFINITY)) || errno != 77) return 39 + i;
        if (!__builtin_isnan(logs[i](-INFINITY)) || errno != 77) return 42 + i;
    }
    errno = 77;
    if (log2(8) != 3 || log10(100) != 2 || errno != 77) return 45;
    for (int i = 0; i < 2; ++i) {
        errno = 77;
        const double reference = i == 0 ? 0.523598775598298873 : 1.047197551196597746;
        if (__builtin_fabs(inverse[i](0.5) - reference) > 1e-12 || errno != 77) return 46 + i;
        const double positive_end = i == 0 ? 1.570796326794896619 : 0;
        const double negative_end = i == 0 ? -1.570796326794896619 : 3.141592653589793238;
        if (__builtin_fabs(inverse[i](1) - positive_end) > 1e-12 || errno != 77 ||
            __builtin_fabs(inverse[i](-1) - negative_end) > 1e-12 || errno != 77) return 48 + i;
        if (__builtin_isnan(inverse[i](0x1.fffffffffffffp-1)) || errno != 77) return 50 + i;
        if (!__builtin_isnan(inverse[i](0x1.0000000000001p0)) || errno != 77) return 52 + i;
        errno = 77;
        if (!__builtin_isnan(inverse[i](-0x1.0000000000001p0)) || errno != 77) return 54 + i;
        errno = 77;
        if (!__builtin_isnan(inverse[i](INFINITY)) || errno != 77) return 56 + i;
        errno = 77;
        if (!__builtin_isnan(inverse[i](NAN)) || errno != 77) return 58 + i;
    }
    errno = 77;
    if (!__builtin_signbit(asin(-0.0)) || errno != 77) return 60;
    return 0;
}
static int domains_float(void) {
    float (*logs[3])(float) = {logf, log2f, log10f};
    float (*inverse[2])(float) = {asinf, acosf};
    for (int i = 0; i < 3; ++i) {
        errno = 77;
        if (logs[i](1) != 0 || errno != 77) return 30 + i;
        if (!__builtin_isnan(logs[i](-1)) || errno != 77) return 33 + i;
        errno = 77;
        float zero = logs[i](-0.0);
        if (!__builtin_isinf(zero) || !__builtin_signbit(zero) || errno != 77) return 36 + i;
        errno = 77;
        if (!__builtin_isnan(logs[i](NAN)) || errno != 77 ||
            !__builtin_isinf(logs[i](INFINITY)) || errno != 77) return 39 + i;
        if (!__builtin_isnan(logs[i](-INFINITY)) || errno != 77) return 42 + i;
    }
    errno = 77;
    if (log2f(8) != 3 || log10f(100) != 2 || errno != 77) return 45;
    for (int i = 0; i < 2; ++i) {
        errno = 77;
        const float reference = i == 0 ? 0.523598775598298873 : 1.047197551196597746;
        if (__builtin_fabs(inverse[i](0.5) - reference) > 2e-6f || errno != 77) return 46 + i;
        const float positive_end = i == 0 ? 1.570796326794896619 : 0;
        const float negative_end = i == 0 ? -1.570796326794896619 : 3.141592653589793238;
        if (__builtin_fabs(inverse[i](1) - positive_end) > 2e-6f || errno != 77 ||
            __builtin_fabs(inverse[i](-1) - negative_end) > 2e-6f || errno != 77) return 48 + i;
        if (__builtin_isnan(inverse[i](0x1.fffffep-1f)) || errno != 77) return 50 + i;
        if (!__builtin_isnan(inverse[i](0x1.000002p0f)) || errno != 77) return 52 + i;
        errno = 77;
        if (!__builtin_isnan(inverse[i](-0x1.000002p0f)) || errno != 77) return 54 + i;
        errno = 77;
        if (!__builtin_isnan(inverse[i](INFINITY)) || errno != 77) return 56 + i;
        errno = 77;
        if (!__builtin_isnan(inverse[i](NAN)) || errno != 77) return 58 + i;
    }
    errno = 77;
    if (!__builtin_signbit(asinf(-0.0)) || errno != 77) return 60;
    return 0;
}

static float remquo_value(float x, float y) {
    int quotient;
    return remquof(x, y, &quotient);
}
static int remainder_tests(void) {
    errno = 77;
    if (fmod(7, 2) != 1 || fmod(-7, 2) != -1 || fmod(7, -2) != 1 || errno != 77) return 200;
    if (!__builtin_signbit(fmod(-0.0, 2)) || errno != 77 ||
        fmod(3, INFINITY) != 3 || errno != 77) return 201;
    if (!__builtin_isnan(fmod(INFINITY, 2)) || errno != 77) return 202;
    errno = 77;
    if (!__builtin_isnan(fmod(2, -0.0)) || errno != 77) return 203;
    errno = 77;
    if (!__builtin_isnan(fmod(NAN, 0)) || errno != 77 ||
        !__builtin_isnan(fmod(INFINITY, NAN)) || errno != 77) return 204;
    float (*functions[3])(float, float) = {fmodf, remainderf, remquo_value};
    for (int i = 0; i < 3; ++i) {
        errno = 77;
        float expected = i == 0 ? 1 : -1;
        if (functions[i](7, 2) != expected || functions[i](-7, 2) != -expected ||
            functions[i](7, -2) != expected || errno != 77) return 205 + i;
        if (functions[i](5, 2) != 1 || errno != 77) return 208 + i;
        if (!__builtin_signbit(functions[i](-0.0f, 2)) || errno != 77 ||
            functions[i](3, INFINITY) != 3 || errno != 77) return 211 + i;
        if (!__builtin_isnan(functions[i](INFINITY, 2)) || errno != 77) return 214 + i;
        errno = 77;
        if (!__builtin_isnan(functions[i](2, -0.0f)) || errno != 77) return 217 + i;
        errno = 77;
        if (!__builtin_isnan(functions[i](NAN, 0)) || errno != 77 ||
            !__builtin_isnan(functions[i](INFINITY, NAN)) || errno != 77) return 220 + i;
    }
    // C guarantees at least three quotient magnitude bits, not the full value.
    struct { uint32_t before; int quotient; uint32_t after; } q = {123, 0, 456};
    errno = 77;
    if (remquof(29, 2, &q.quotient) != 1 || q.quotient <= 0 || (q.quotient & 7) != 6) return 223;
    if (remquof(-29, 2, &q.quotient) != -1 || q.quotient >= 0 || ((-q.quotient) & 7) != 6) return 224;
    if (remquof(29, -2, &q.quotient) != 1 || q.quotient >= 0 || ((-q.quotient) & 7) != 6) return 225;
    if (remquof(7, 2, &q.quotient) != -1 || q.quotient <= 0 || (q.quotient & 7) != 4) return 226;
    if (remquof(5, 2, &q.quotient) != 1 || q.quotient <= 0 || (q.quotient & 7) != 2) return 227;
    if (q.before != 123 || q.after != 456 || errno != 77) return 228;
    return 0;
}

static uint64_t double_bits(double d) { union { double d; uint64_t u; } v={d};return v.u; }
static uint32_t float_bits(float f) { union { float f; uint32_t u; } v={f};return v.u; }
static int scaling_tests(void) {
    errno=77;
    if(ldexp(.75,4)!=12 || ldexpf(-.5f,-2)!=-.125f) return 240;
    if(double_bits(ldexp(1.0,-1074))!=1 || float_bits(ldexpf(1.0f,-149))!=1) return 241;
    if(ldexp(0x1p-1074,1074)!=1) return 242;
    if(ldexpf(0x1p-149f,149)!=1) return 250;
    if(ldexp(0x1.fffffffffffffp1023,0)!=0x1.fffffffffffffp1023 ||
       ldexpf(0x1.fffffep127f,0)!=0x1.fffffep127f) return 243;
    double d=ldexp(-1.0,2147483647);float f=ldexpf(-1.0f,2147483647);
    if(!__builtin_isinf(d)||!__builtin_signbit(d)||!__builtin_isinf(f)||!__builtin_signbit(f))return 244;
    d=ldexp(-1.0,(-2147483647-1));f=ldexpf(-1.0f,(-2147483647-1));
    if(double_bits(d)!=0x8000000000000000ULL || float_bits(f)!=0x80000000u)return 245;
    if(!__builtin_signbit(ldexp(-0.0,2147483647))||!__builtin_signbit(ldexpf(-0.0f,2147483647)))return 246;
    if(!__builtin_isinf(ldexp(INFINITY,-2147483647))||!__builtin_isinf(ldexpf(INFINITY,-2147483647)))return 247;
    if(!__builtin_isnan(ldexp(NAN,42))||!__builtin_isnan(ldexpf(NAN,42)))return 248;
    if(errno!=77)return 249;
    return 0;
}

static int gradual_policy_tests(void) {
    errno=77;
    if(log2(0x1p-1074)!=-1074||log2f(0x1p-149f)!=-149)return 260;
    if(!__builtin_isfinite(log(0x1p-1074))||!__builtin_isfinite(logf(0x1p-149f)))return 261;
    if(!__builtin_isfinite(log10(0x1p-1074))||!__builtin_isfinite(log10f(0x1p-149f)))return 262;
    if(double_bits(asin(0x1p-1074))!=1||float_bits(asinf(0x1p-149f))!=1)return 263;
    if(!__builtin_isfinite(acos(0x1p-1074))||!__builtin_isfinite(acosf(0x1p-149f)))return 264;
    if(double_bits(fmod(0x1p-1074,0x1p-1073))!=1||float_bits(fmodf(0x1p-149f,0x1p-148f))!=1)return 265;
    if(float_bits(remainderf(0x1p-149f,0x1p-148f))!=1)return 266;
    int q=99;if(float_bits(remquof(0x1p-149f,0x1p-148f,&q))!=1||q!=0)return 267;
    if(errno!=77)return 268;
    return 0;
}

extern int cordial_trig_test(void);
extern int cordial_locale_test(void);
extern int cordial_priority_range_test(void);
extern int cordial_power_test(void);
int cordial_errno_worker(int id) {
    int saved = cordial_probe_native_errno(1000 + id);
    int* cell = __errno();
    if (!cell || *cell != 0 || cordial_probe_native_errno(-1) != 1000 + id) return 10;
    errno = 2000 + id;
    if (cordial_probe_errno_sync(id, cell)) return 11;
    // The barrier's sleep is a host operation; establish its errno baseline anew.
    cordial_probe_native_errno(1000 + id);
    if (__errno() != cell || errno != 2000 + id) return 12;
    if (!__builtin_isnan(log(-1.0)) || errno != 2000 + id) return 13;
    if (log(1.0) != 0 || errno != 2000 + id) return 14;
    double pole = log(-0.0);
    if (!__builtin_isinf(pole) || !__builtin_signbit(pole) || errno != 2000 + id) return 15;
    errno = 2000 + id;
    if (!__builtin_isnan(log(NAN)) || errno != 2000 + id ||
        !__builtin_isinf(log(INFINITY)) || errno != 2000 + id) return 16;
    if (!__builtin_isnan(logf(-1.0f)) || errno != 2000 + id) return 17;
    if (logf(1.0f) != 0 || errno != 2000 + id) return 18;
    float fpole = logf(0.0f);
    if (!__builtin_isinf(fpole) || !__builtin_signbit(fpole) || errno != 2000 + id) return 19;
    errno = 2000 + id;
    if (!__builtin_isnan(logf(NAN)) || errno != 2000 + id ||
        !__builtin_isinf(logf(INFINITY)) || errno != 2000 + id) return 20;
    int domain_result = domains_double();
    if (domain_result) return domain_result;
    domain_result = domains_float();
    if (domain_result) return 100 + domain_result;
    domain_result = nan_tests();
    if (domain_result) return domain_result;
    domain_result = scaling_tests();
    if (domain_result) return domain_result;
    domain_result = gradual_policy_tests();
    if (domain_result) return domain_result;
    domain_result = cordial_power_test();
    if (domain_result) return domain_result;
    domain_result = cordial_trig_test();
    if (domain_result) return domain_result;
    domain_result = cordial_priority_range_test();
    if (domain_result) return domain_result;
    domain_result = cordial_locale_test();
    if (domain_result) return 450+domain_result;
    domain_result = ilogb_tests();
    if (domain_result) return domain_result;
    domain_result = finite_tests();
    if (domain_result) return domain_result;
    domain_result = erf_tests();
    if (domain_result) return domain_result;
    domain_result = erfc_tests(id);
    if (domain_result) return domain_result;
    domain_result = remainder_tests();
    if (domain_result) return domain_result;
    if (cordial_probe_native_errno(-1) != 1000 + id || __errno() != cell) return 21;
    cordial_probe_native_errno(saved);
    return 0;
}
