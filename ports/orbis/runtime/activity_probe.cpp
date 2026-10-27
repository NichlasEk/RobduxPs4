#include "activity.h"
#include "activity_input.h"
#include <cstdio>
int main(){
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-activity-probe.log","w");if(!out)return 1;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);int r=cordial::test_activity_boundary();if(!r)r=cordial::test_activity_input();
    if(r)std::fprintf(out,"FAIL Activity fixture=%d\n",r);
    else std::fprintf(out,"PASS Activity arguments/bootstrap/lifecycle order/Surface ownership/errors\n");
    if(out!=stdout)std::fclose(out);return r?1:0;
}
