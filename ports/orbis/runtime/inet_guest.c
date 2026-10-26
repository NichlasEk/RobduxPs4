#include <arpa/inet.h>
#include <errno.h>
#include <string.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_inet_cases;
int cordial_inet_test(void){
    const char* texts[]={"0.0.0.0","127.0.0.1","255.255.255.255","::","::1","2001:db8::1234","::ffff:192.0.2.1","1:2:3:4:5:6:7:8"};
    const unsigned char expected[][16]={{0},{127,0,0,1},{255,255,255,255},{0},{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},{0x20,1,0xd,0xb8,0,0,0,0,0,0,0,0,0,0,0x12,0x34},{0,0,0,0,0,0,0,0,0,0,255,255,192,0,2,1},{0,1,0,2,0,3,0,4,0,5,0,6,0,7,0,8}};
    for(unsigned i=0;i<8;i++){
        int af=i<3?AF_INET:AF_INET6;unsigned n=i<3?4:16;
        unsigned char bytes[18];memset(bytes,0xa5,sizeof(bytes));errno=77;
        CHECK(inet_pton(af,texts[i],bytes+1)==1&&errno==77);
        CHECK(bytes[0]==0xa5&&bytes[n+1]==0xa5&&!memcmp(bytes+1,expected[i],n));
        char out[64];size_t len=strlen(texts[i]);
        for(unsigned cap=0;cap<=len+2;cap++){
            memset(out,0xa5,sizeof(out));errno=77;
            const char* result=inet_ntop(af,bytes+1,out+1,cap);
            if(cap<=len){CHECK(!result&&errno==ENOSPC);for(unsigned j=0;j<sizeof(out);j++)CHECK((unsigned char)out[j]==0xa5);}
            else CHECK(result==out+1&&errno==77&&!strcmp(out+1,texts[i])&&(unsigned char)out[0]==0xa5&&(unsigned char)out[len+2]==0xa5);
        }
        cordial_inet_cases++;
    }
    const char* bad[]={"","127.1","01.2.3.4","256.0.0.1","1.2.3.4 ",":::","1::2::3","::ffff:256.1.1.1","1:2:3:4:5:6:7:8:9","fe80::1%lo"};
    for(unsigned i=0;i<10;i++){
        unsigned char out[16];memset(out,0xa5,sizeof(out));errno=77;
        CHECK(inet_pton(i<5?AF_INET:AF_INET6,bad[i],out)==0&&errno==77);
        for(unsigned j=0;j<16;j++)CHECK(out[j]==0xa5);
    }
    char out[64];memset(out,0xa5,sizeof(out));errno=77;
    CHECK(inet_pton(123,"::1",out)==-1&&errno==EAFNOSUPPORT);errno=77;
    CHECK(!inet_ntop(123,out,out,sizeof(out))&&errno==EAFNOSUPPORT);
    for(unsigned j=0;j<sizeof(out);j++)CHECK((unsigned char)out[j]==0xa5);
    return 0;
}

#include <net/if.h>
int cordial_interface_test(const char* name,unsigned expected){
    struct {unsigned char before;char name[IF_NAMESIZE];unsigned char after;} out;
    memset(&out,0xa5,sizeof(out));errno=77;
    CHECK(if_indextoname(expected,out.name)==out.name && errno==77 && !strcmp(out.name,name));
    CHECK(out.before==0xa5 && out.after==0xa5);
    for(unsigned i=strlen(name)+1;i<IF_NAMESIZE;++i)CHECK((unsigned char)out.name[i]==0xa5);
    const unsigned missing[]={0,0xffffffffu};
    for(unsigned i=0;i<2;++i){memset(&out,0xa5,sizeof(out));errno=77;
        CHECK(if_indextoname(missing[i],out.name)==0 && errno==ENXIO);
        for(unsigned j=0;j<sizeof(out);++j)CHECK(((unsigned char*)&out)[j]==0xa5);
    }
    errno=77;CHECK(if_indextoname(expected,0)==0 && errno==EFAULT);
    errno=77;CHECK(if_nametoindex(name)==expected&&errno==77);
    errno=77;CHECK(if_nametoindex("cordial-missing")==0&&errno==ENODEV);
    errno=77;CHECK(if_nametoindex("")==0&&errno==ENODEV);
    errno=77;CHECK(if_nametoindex("1234567890123456")==0&&errno==ENODEV);
    errno=77;CHECK(if_nametoindex(0)==0&&errno==EFAULT);
    return 0;
}
