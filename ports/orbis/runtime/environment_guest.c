#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <getopt.h>
#define CHECK(x) do{if(!(x)){result=__LINE__;goto restore;}}while(0)
int cordial_environment_test(void) {
    char** saved=environ;
    int result=0;
    char value[]="CORDIAL_ENV_TEST=alpha=beta";
    char empty[]="EMPTY=";
    char zone[]="TZ=UTC0";
    char strict[]="POSIXLY_CORRECT=1";
    char* local[]={value,empty,zone,strict,0};
    const struct option options[]={{"alpha",no_argument,0,'a'},{0,0,0,0}};
    char* args[]={"probe","operand","--alpha",0};
    errno=77;environ=local;
    CHECK(getenv("CORDIAL_ENV_TEST")==value+17);
    CHECK(!strcmp(getenv("CORDIAL_ENV_TEST"),"alpha=beta"));
    CHECK(getenv("EMPTY")==empty+6&&*getenv("EMPTY")==0);
    CHECK(getenv("MISSING")==0&&getenv("CORDIAL_ENV")==0&&getenv("")==0&&getenv("EMPTY=")==0);
    value[17]='A';CHECK(!strcmp(getenv("CORDIAL_ENV_TEST"),"Alpha=beta"));
    tzset();CHECK(timezone==0&&tzname[0]&&!strcmp(tzname[0],"UTC"));
    optind=0;opterr=0;
    CHECK(getopt_long(3,args,"a",options,0)==-1&&optind==1);
    local[3]=0;optind=0;
    CHECK(getopt_long(3,args,"a",options,0)=='a');
    CHECK(getopt_long(3,args,"a",options,0)==-1&&optind==2);
    CHECK(!strcmp(args[2],"operand"));
    CHECK(errno==77);
restore:
    environ=saved;tzset();optind=1;optreset=0;opterr=1;optopt='?';optarg=0;
    return result;
}
