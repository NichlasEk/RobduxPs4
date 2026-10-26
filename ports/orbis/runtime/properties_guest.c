#include <sys/system_properties.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(PROP_VALUE_MAX==92,"NDK property output buffer");
int cordial_properties_test(void){
 const char* names[]={"ro.product.model","ro.product.manufacturer","ro.product.brand","ro.product.name","ro.product.device","ro.product.cpu.abi","ro.product.cpu.abilist","ro.product.cpu.abilist64","missing.cordial.property","ro.build.version.sdk","ro.build.version.release","ro.secure","ro.debuggable","ro.soc.manufacturer","ro.product.cpu.abilist32","RO.PRODUCT.MODEL",""};
 const char* values[]={"Cordial PS4","Cordial","cordial","cordial","orbis","x86_64","x86_64","x86_64","","","","","","","","",""};
 struct {uint64_t before;char value[PROP_VALUE_MAX];uint64_t after;} out;
 for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);++i){
  memset(&out,0xa5,sizeof(out));out.before=0x123456789abcdef0ULL;out.after=0xfedcba9876543210ULL;errno=77;
  int length=__system_property_get(names[i],out.value);
  CHECK(length==(int)strlen(values[i]) && !strcmp(out.value,values[i]) && errno==77);
  CHECK(out.before==0x123456789abcdef0ULL && out.after==0xfedcba9876543210ULL);
  for(unsigned j=length+1;j<PROP_VALUE_MAX;++j)CHECK((unsigned char)out.value[j]==0xa5);
 }
 // Long names are valid query strings; do not silently truncate to a known key.
 char long_name[1024];memset(long_name,'x',sizeof(long_name));long_name[1023]=0;
 memset(out.value,0xa5,sizeof(out.value));errno=77;
 CHECK(__system_property_get(long_name,out.value)==0 && out.value[0]==0 && (unsigned char)out.value[1]==0xa5 && errno==77);
 return 0;
}
