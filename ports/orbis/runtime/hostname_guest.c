#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_hostname_test(const char* expected,int failure){
 struct {uint64_t left;char bytes[258];uint64_t right;} out;
 out.left=0x12345678;out.right=0xabcdef01;memset(out.bytes,0x55,sizeof(out.bytes));errno=77;
 int status=gethostname(out.bytes,256);
 CHECK(out.left==0x12345678 && out.right==0xabcdef01);
 if(failure){CHECK(status==-1 && errno==failure);for(unsigned i=0;i<sizeof(out.bytes);++i)CHECK(out.bytes[i]==0x55);return 0;}
 CHECK(status==0 && errno==77 && !strcmp(out.bytes,expected));
 size_t bytes=strlen(expected)+1;
 for(size_t i=bytes;i<sizeof(out.bytes);++i)CHECK(out.bytes[i]==0x55);
 for(size_t capacity=0;capacity<bytes;++capacity){
  memset(out.bytes,0x55,sizeof(out.bytes));errno=77;
  CHECK(gethostname(out.bytes,capacity)==-1 && errno==ENAMETOOLONG);
  for(unsigned i=0;i<sizeof(out.bytes);++i)CHECK(out.bytes[i]==0x55);
 }
 errno=77;CHECK(gethostname(out.bytes,bytes)==0 && errno==77 && !strcmp(out.bytes,expected));
 CHECK(out.bytes[bytes]==0x55 && out.left==0x12345678 && out.right==0xabcdef01);return 0;
}
