#include <sys/utsname.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
_Static_assert(sizeof(struct utsname)==390 && _Alignof(struct utsname)==1,"NDK utsname size/alignment");
_Static_assert(offsetof(struct utsname,nodename)==65 && offsetof(struct utsname,release)==130 &&
 offsetof(struct utsname,version)==195 && offsetof(struct utsname,machine)==260 && offsetof(struct utsname,domainname)==325,"NDK field offsets");
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_uname_test(int mode){
 struct {uint64_t before;struct utsname value;uint64_t after;} out;
 out.before=123;out.after=456;memset(&out.value,0x55,sizeof(out.value));errno=77;
 int result=uname(&out.value);
 CHECK(out.before==123 && out.after==456);
 if((mode>=1 && mode<=3) || mode==6){CHECK(result==-1 && errno==(mode==1?13:5));for(unsigned i=0;i<sizeof(out.value);++i)CHECK(((unsigned char*)&out.value)[i]==0x55);return 0;}
 CHECK(result==0 && errno==77);
 const char* fields[]={out.value.sysname,out.value.nodename,out.value.release,out.value.version,out.value.machine,out.value.domainname};
 for(unsigned i=0;i<6;++i){
  unsigned length=mode==4?64:mode==5?0:3;
  for(unsigned j=0;j<length;++j)CHECK(fields[i][j]=='A'+i);
  for(unsigned j=length;j<65;++j)CHECK(fields[i][j]==0);
 }
 return 0;
}
