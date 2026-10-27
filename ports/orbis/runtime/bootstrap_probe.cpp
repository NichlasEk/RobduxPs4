#include "client_bootstrap.h"
#include <cstdio>
int main(){
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-bootstrap-probe.log","w");if(!out)return 1;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);int r=cordial::test_client_bootstrap();
    if(r)std::fprintf(out,"FAIL bootstrap fixture=%d\n",r);
    else std::fprintf(out,"PASS bootstrap settings/flags/concurrent once/errors; fixture callbacks only\n");
    if(out!=stdout)std::fclose(out);return r?1:0;
}
