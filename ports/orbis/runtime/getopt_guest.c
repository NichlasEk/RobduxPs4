#include <getopt.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(struct option)==32,"NDK option ABI");
static void reset(void){optind=0;opterr=0;optarg=(char*)1;optopt=123;}
int cordial_getopt_test(void){
    CHECK(optind==1&&opterr==1&&optarg==0&&optreset==0);
    struct {int before, flag, after;} f={11,0,22};
    const struct option options[]={
        {"alpha",no_argument,0,'a'}, {"beta",required_argument,0,'b'},
        {"color",optional_argument,0,'c'}, {"verbose",no_argument,&f.flag,7},
        {"alpine",no_argument,0,'p'}, {0,0,0,0}};
    struct {int before,index,after;} idx={33,-1,44};
    char *args[]={"prog","file","--beta=value","-acblue","--verbose","tail",0};
    reset();errno=77;
    CHECK(getopt_long(6,args,"ab:c::",options,&idx.index)=='b');
    CHECK(!strcmp(optarg,"value")&&idx.index==1&&optind==3);
    CHECK(getopt_long(6,args,"ab:c::",options,0)=='a');
    CHECK(optarg==0);
    CHECK(getopt_long(6,args,"ab:c::",options,0)=='c'&&!strcmp(optarg,"blue"));
    CHECK(getopt_long(6,args,"ab:c::",options,&idx.index)==0&&f.flag==7&&idx.index==3);
    CHECK(getopt_long(6,args,"ab:c::",options,0)==-1&&optind==4);
    CHECK(!strcmp(args[4],"file")&&!strcmp(args[5],"tail"));
    CHECK(f.before==11&&f.after==22&&idx.before==33&&idx.after==44&&errno==77);
    char *optional[]={"prog","--color","operand",0};reset();
    CHECK(getopt_long(3,optional,"",options,0)=='c'&&optarg==0);
    CHECK(getopt_long(3,optional,"",options,0)==-1&&optind==2);
    char *separate[]={"prog","--beta","data","--","-a",0};reset();
    CHECK(getopt_long(5,separate,"",options,0)=='b'&&!strcmp(optarg,"data"));
    CHECK(getopt_long(5,separate,"",options,0)==-1&&optind==4);
    char *missing[]={"prog","--beta",0};reset();
    CHECK(getopt_long(2,missing,":",options,0)==':'&&optopt=='b');
    char *unknown[]={"prog","--unknown",0};reset();
    CHECK(getopt_long(2,unknown,"",options,0)=='?'&&optopt==0);
    char *ambiguous[]={"prog","--al",0};reset();
    CHECK(getopt_long(2,ambiguous,"",options,0)=='?');
    char *abbrev[]={"prog","--alph",0};reset();
    CHECK(getopt_long(2,abbrev,"",options,&idx.index)=='a'&&idx.index==0);
    char *forbidden[]={"prog","--alpha=x",0};reset();
    CHECK(getopt_long(2,forbidden,"",options,0)=='?'&&optopt=='a');
    char *strict[]={"prog","file","-a",0};reset();
    CHECK(getopt_long(3,strict,"+a",options,0)==-1&&optind==1);
    reset();CHECK(getopt_long(3,strict,"-a",options,0)==1&&!strcmp(optarg,"file"));
    CHECK(getopt_long(3,strict,"-a",options,0)=='a');
    char *cluster[]={"prog","-aa",0};reset();
    CHECK(getopt_long(2,cluster,"a",options,0)=='a'&&optind==1);
    optreset=1;optind=1;
    CHECK(getopt_long(2,abbrev,"",options,0)=='a'&&optind==2);
    char *longonly[]={"prog","-beta=one",0};reset();
    CHECK(getopt_long_only(2,longonly,"",options,0)=='b'&&!strcmp(optarg,"one"));
    CHECK(errno==77);reset();optind=1;optreset=1;opterr=1;optarg=0;
    return 0;
}
