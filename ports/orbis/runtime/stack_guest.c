#include <stdint.h>
extern uintptr_t __stack_chk_guard;
__attribute__((noinline)) int cordial_protected_test(void (*during)(void)) {
    volatile unsigned char buffer[64];
    unsigned sum=0;
    for(int i=0;i<64;++i)buffer[i]=(unsigned char)(i^0x5a);
    during();
    for(int i=0;i<64;++i)sum+=buffer[i];
    return sum;
}
uintptr_t cordial_read_guard(void){return __stack_chk_guard;}
