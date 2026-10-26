#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_scan_state[4];
static int input_file(FILE* file,const char* format,...){va_list a;va_start(a,format);int result=vfscanf(file,format,a);va_end(a);return result;}
static int standard(const char* format,...){va_list a;va_start(a,format);int result=vscanf(format,a);va_end(a);return result;}
static int replay(const char* text,const char* format,...){
    va_list a;va_start(a,format);int one=vsscanf(text,format,a),two=vsscanf(text,format,a);va_end(a);return one==two?one:-99;
}
static int scalar(void){
    struct {unsigned char before;signed char value;unsigned char after;} small={0xa5,0,0xa5};
    short h=0;int d=0;long l=0;long long ll=0;intmax_t j=0;size_t z=0;ptrdiff_t t=0;
    errno=77;CHECK(sscanf("-12 -1234 345 -12345678 -1234567890123 9876543210123 99 -101","%hhd %hd %d %ld %lld %jd %zu %td",&small.value,&h,&d,&l,&ll,&j,&z,&t)==8&&errno==77);
    CHECK(small.before==0xa5&&small.after==0xa5&&small.value==-12&&h==-1234&&d==345&&l==-12345678L&&ll==-1234567890123LL&&j==9876543210123LL&&z==99&&t==-101);
    unsigned char uc=0;unsigned short us=0;unsigned u=0,x=0,o=0;
    CHECK(sscanf("250 65000 4000000000 ff 17","%hhu %hu %u %x %o",&uc,&us,&u,&x,&o)==5&&uc==250&&us==65000&&u==4000000000u&&x==255&&o==15);
    int a=0,b=0,c=0;CHECK(sscanf("0x23 017 -9","%i %i %i",&a,&b,&c)==3&&a==35&&b==15&&c==-9);
    void* pointer=0;CHECK(sscanf("0x1234","%p",&pointer)==1&&(uintptr_t)pointer==0x1234);
    float f=0;double g=0;CHECK(sscanf("1.25 -0x1.8p+2","%f %la",&f,&g)==2&&f==1.25f&&g==-6.0);
    long legacy_d=0;unsigned long legacy_o=0;long long legacy_q=0;
    const char* legacy="%D %O %qd";
    CHECK(sscanf("-123 17 -9876543210",legacy,&legacy_d,&legacy_o,&legacy_q)==3&&legacy_d==-123&&legacy_o==15&&legacy_q==-9876543210LL);
    a=b=c=0;CHECK(replay("1 2 3","%d %d %d",&a,&b,&c)==3&&a==1&&b==2&&c==3);
    return 0;
}
static int grammar(void){
    char text[16];memset(text,0xa5,sizeof(text));int n=-1,m=-1,value=0;
    CHECK(sscanf(" 12 xyz!"," %d%n %3s%n",&value,&n,text,&m)==2&&value==12&&n==3&&m==7&&!memcmp(text,"xyz\0",4)&&(unsigned char)text[4]==0xa5);
    n=m=-1;CHECK(sscanf("17","%*d%n%n",&n,&m)==0&&n==2&&m==2);
    signed char nh=-1;short ns=-1;long nl=-1;long long nq=-1;intmax_t nj=-1;ptrdiff_t nt=-1;ssize_t nz=-1;
    CHECK(sscanf("abc","%*3c%hhn%hn%ln%lln%jn%tn%zn",&nh,&ns,&nl,&nq,&nj,&nt,&nz)==0);
    CHECK(nh==3&&ns==3&&nl==3&&nq==3&&nj==3&&nt==3&&nz==3);
    CHECK(sscanf("% 123abc","%% %3d%3[a-z]",&value,text)==2&&value==123&&!strcmp(text,"abc"));
    CHECK(sscanf("abc]tail","%3[^]]",text)==1&&!strcmp(text,"abc"));
    CHECK(sscanf("]a]!","%3[]a]",text)==1&&!strcmp(text,"]a]"));
    CHECK(sscanf("---x","%3[-]",text)==1&&!strcmp(text,"---"));
    memset(text,0xa5,sizeof(text));CHECK(sscanf("a b","%3c",text)==1&&!memcmp(text,"a b",3)&&(unsigned char)text[3]==0xa5);
    errno=77;value=99;CHECK(sscanf("","%d",&value)==EOF&&errno==77&&value==99);
    CHECK(sscanf("x","%d",&value)==0&&errno==77&&value==99);
    n=88;CHECK(sscanf("12 x","%d %d",&value,&n)==1&&value==12&&n==88&&errno==77);
    const char* invalid[]={"%d %Lf","%d %ls","%d %lc","%d %m[abc]","%d %2$d","%d %b","%d %w32d","%d %'d"};
    union {long double aligned;unsigned char bytes[32];} destination;_Static_assert(sizeof(long double)==16&&__LDBL_MANT_DIG__==113,"Android binary128 destination");
    for(unsigned k=0;k<sizeof(invalid)/sizeof(invalid[0]);++k){memset(&destination,0xa5,sizeof(destination));value=99;errno=0;
        CHECK(sscanf("12 3.5",invalid[k],&value,&destination)==EOF&&errno==ENOTSUP&&value==99);
        for(unsigned i=0;i<sizeof(destination);++i)CHECK(destination.bytes[i]==0xa5);
    }
    const char* malformed[]={"%d %","%d %0d","%d %[abc","%d %hhf","%d %lls"};
    for(unsigned k=0;k<sizeof(malformed)/sizeof(malformed[0]);++k){value=99;errno=0;CHECK(sscanf("12 3",malformed[k],&value,&destination)==EOF&&errno==EINVAL&&value==99);}
    value=99;errno=0;const char* huge="%d %2147483648d";CHECK(sscanf("12 3",huge,&value,&destination)==EOF&&errno==EOVERFLOW&&value==99);
    return 0;
}
static void* worker(void* argument){
    intptr_t id=(intptr_t)argument;
    for(int i=0;i<100;++i){int x=0,n=0;double y=0;errno=70+id;if(sscanf("17 2.5","%d %lf%n",&x,&y,&n)!=2||x!=17||y!=2.5||n!=6||errno!=70+id)return (void*)1;}
    return 0;
}
int cordial_scan_test(const char* path){
    int result=scalar();if(result)return result;result=grammar();if(result)return result;
    FILE* file=fopen(path,"w+");CHECK(file&&fputs("17 2.5 abc\n",file)>=0&&!fseek(file,0,SEEK_SET));
    int value=0;double floating=0;char text[8]={0};errno=77;
    CHECK(fscanf(file,"%d",&value)==1&&value==17&&errno==77);
    CHECK(input_file(file,"%lf %3s",&floating,text)==2&&floating==2.5&&!strcmp(text,"abc"));
    CHECK(fscanf(file,"%d",&value)==EOF&&feof(file)&&!ferror(file)&&errno==77);
    clearerr(file);CHECK(!feof(file)&&!fseek(file,0,SEEK_SET));
    const char* rejected="%d %Lf";long double unsupported=0;value=99;errno=0;
    CHECK(fscanf(file,rejected,&value,&unsupported)==EOF&&errno==ENOTSUP&&value==99&&ftell(file)==0&&!ferror(file));
    CHECK(!fclose(file));
    file=fopen(path,"w");CHECK(file);errno=0;cordial_scan_state[0]=fscanf(file,"%d",&value);cordial_scan_state[1]=errno;cordial_scan_state[2]=ferror(file);cordial_scan_state[3]=errno;CHECK(cordial_scan_state[0]==EOF&&cordial_scan_state[2]&&errno==EBADF);CHECK(!fclose(file));
    file=fopen(path,"r");CHECK(file);int fd=fileno(file);CHECK(fd>=0&&!close(fd));errno=0;CHECK(fscanf(file,"%d",&value)==EOF&&ferror(file)&&errno==EBADF);fclose(file);
    CHECK(scanf("%d",&value)==1&&value==1);CHECK(standard("%d",&value)==1&&value==2);
    CHECK(fscanf(stdin,"%d",&value)==1&&value==3);CHECK(input_file(stdin,"%d",&value)==1&&value==4);
#if __ANDROID_API__ >= 23
    file=fopen(path,"w+");CHECK(file&&fputs("55 66",file)>=0&&!fseek(file,0,SEEK_SET));FILE* saved=stdin;stdin=file;
    CHECK(scanf("%d",&value)==1&&value==55);CHECK(standard("%d",&value)==1&&value==66);stdin=saved;CHECK(!fclose(file));
#endif
    pthread_t threads[2];for(int i=0;i<2;++i)CHECK(!pthread_create(&threads[i],0,worker,(void*)(intptr_t)i));
    for(int i=0;i<2;++i){void* returned=0;CHECK(!pthread_join(threads[i],&returned)&&!returned);}
    return 0;
}
