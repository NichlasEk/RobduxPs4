#include "futex.h"
#include <cstdio>
int main(){FILE* out=stdout;
#ifdef CORDIAL_ORBIS
out=std::fopen("/data/cordial-futex-probe.log","w");if(!out)return 1;
#endif
int result=cordial::test_futex();if(result)std::fprintf(out,"FAIL futex line=%d\n",result);else std::fprintf(out,"PASS futex compare/wait/wake counts/bitsets/deadlines/address isolation/errors\n");
if(out!=stdout)std::fclose(out);return result?1:0;}
