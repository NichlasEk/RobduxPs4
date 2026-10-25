#include <setjmp.h>
#include <stdint.h>
#include <errno.h>
_Static_assert(sizeof(jmp_buf)==88 && sizeof(sigjmp_buf)==96,"NDK jump buffer ABI");
static int (*cordial_jump_mask)(int);
#define CHECK(x) do {if(!(x))return __LINE__;}while(0)
static __attribute__((noinline,noreturn)) void descend(jmp_buf env,int value,int depth) {
    volatile uint64_t stack[16];for(int i=0;i<16;++i)stack[i]=(uint64_t)i+depth;
    if(depth)descend(env,value,depth-1);
    longjmp(env,value);
}
int cordial_jump_test(int (*mask)(int)) {
    cordial_jump_mask=mask;
    struct {uint64_t before;jmp_buf env;uint64_t after;} b={0x123456789abcdef0ULL,{0},0xfedcba9876543210ULL};
    for(volatile int pass=0;pass<3;++pass) {
        errno=73;
        int result=setjmp(b.env);
        if(!result) {errno=91;descend(b.env,pass==0?0:pass==1?42:-7,5);}
        CHECK(result==(pass==0?1:pass==1?42:-7));CHECK(errno==91);
        CHECK(b.before==0x123456789abcdef0ULL&&b.after==0xfedcba9876543210ULL);
    }
    jmp_buf outer,inner;volatile int stage=0;
    int outer_value=setjmp(outer);
    if(!outer_value) {
        int inner_value=setjmp(inner);
        if(!inner_value){stage=1;longjmp(inner,17);}
        CHECK(inner_value==17&&stage==1);stage=2;longjmp(outer,23);
    }
    CHECK(outer_value==23&&stage==2);
    CHECK(cordial_jump_mask(0)==0);
    if(!setjmp(b.env)){CHECK(cordial_jump_mask(1)==1);longjmp(b.env,1);}
    CHECK(cordial_jump_mask(-1)==0);
    if(!_setjmp(b.env)){CHECK(cordial_jump_mask(1)==1);_longjmp(b.env,1);}
    CHECK(cordial_jump_mask(-1)==1);CHECK(cordial_jump_mask(0)==0);
    for(volatile int save=0;save<2;++save) {
        struct {uint64_t before;sigjmp_buf env;uint64_t after;} s={123,{0},456};
        if(!sigsetjmp(s.env,save)){CHECK(cordial_jump_mask(1)==1);siglongjmp(s.env,5);}
        CHECK(cordial_jump_mask(-1)==!save);CHECK(s.before==123&&s.after==456);
        CHECK(cordial_jump_mask(0)==0);
    }
    return 0;
}
