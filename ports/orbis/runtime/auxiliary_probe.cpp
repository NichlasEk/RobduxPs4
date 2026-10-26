#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <unistd.h>
#include <cpuid.h>
#include <zlib.h>
#ifdef CORDIAL_ORBIS
extern "C" int native_random_probe(void*,size_t) __asm__("sceRandomGetRandomNumber");
#endif
static int empty_property(const char*,char* output){*output=0;return 0;}
static unsigned long (*real_auxiliary)(unsigned long);
static unsigned long wrong_pages(unsigned long key){return key==6?4096:real_auxiliary(key);}
static unsigned long zero_answer(unsigned long){return 0;}
static unsigned char constant_random[16]={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
static unsigned long fixed_random(unsigned long key){return key==25?reinterpret_cast<unsigned long>(constant_random):real_auxiliary(key);}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-auxiliary-probe.log","w");
#else
    FILE* out=stdout;
#endif
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    linker::init();errno=1234;auto symbols=cordial::libc_symbols();
    if(errno!=1234)return 1;
    bool empty_properties=std::getenv("CORDIAL_PROPERTIES_EMPTY")!=nullptr;
#ifdef CORDIAL_ORBIS
    if(FILE* control=std::fopen("/app0/properties-empty","r")){empty_properties=true;std::fclose(control);}
#endif
    if(empty_properties)symbols["__system_property_get"]=reinterpret_cast<void*>(&empty_property);
    real_auxiliary=reinterpret_cast<unsigned long(*)(unsigned long)>(symbols.at("getauxval"));
    if(std::getenv("CORDIAL_AUX_WRONG_PAGES"))symbols["getauxval"]=reinterpret_cast<void*>(&wrong_pages);
    if(std::getenv("CORDIAL_AUX_ZERO"))symbols["getauxval"]=reinterpret_cast<void*>(&zero_answer);
    if(std::getenv("CORDIAL_AUX_FIXED_RANDOM"))symbols["getauxval"]=reinterpret_cast<void*>(&fixed_random);
    unsigned a,b,c,d;if(!__get_cpuid(1,&a,&b,&c,&d))return 1;
    unsigned mask=0;for(unsigned bit:{0u,4u,8u,15u,19u,23u,24u,25u,26u})mask|=d&(1u<<bit);
    // Exercise advertised user instructions, not just CPUID bits.
    if((mask&0x7008101u)!=0x7008101u)return 1;
    unsigned long long source=0x123456789abcdef0ULL,dest=0;
    asm volatile("movq %1, %%xmm0; movq %%xmm0, %0":"=m"(dest):"m"(source):"xmm0");
    if(dest!=source)return 1;
    alignas(16) unsigned char fpstate[512];
    asm volatile("fxsave %0; fxrstor %0":"+m"(fpstate)::"memory");
    unsigned char extended[10];asm volatile("fld1; fstpt %0":"=m"(extended));
    unsigned char one[10]={0,0,0,0,0,0,0,128,255,63};if(std::memcmp(extended,one,10))return 1;
    asm volatile("pxor %%mm0, %%mm0; movq %%mm0, %0; emms":"=m"(dest)::"mm0");
    if(dest)return 1;
    unsigned long selected=1,replacement=2;
    asm volatile("cmp %0,%0; cmove %1,%0":"+r"(selected):"r"(replacement):"cc");
    if(selected!=2)return 1;
    alignas(8) unsigned long long atom=0;unsigned lo=0,hi=0;
    asm volatile("lock cmpxchg8b %0":"+m"(atom),"+a"(lo),"+d"(hi):"b"(7u),"c"(0u):"cc");
    if(atom!=7)return 1;
    if(mask&(1u<<4)){unsigned low,high;asm volatile("rdtsc":"=a"(low),"=d"(high));if(!low&&!high)return 1;}
    if(mask&(1u<<19))asm volatile("clflush %0"::"m"(atom):"memory");
#ifdef CORDIAL_ORBIS
    unsigned char native_bytes[66];std::memset(native_bytes,0xa5,sizeof(native_bytes));
    if(native_random_probe(native_bytes+1,64)||native_bytes[0]!=0xa5||native_bytes[65]!=0xa5)return 1;
    unsigned char snapshot[66];std::memcpy(snapshot,native_bytes,sizeof(snapshot));
    if(native_random_probe(native_bytes+1,65)!=static_cast<int>(0x817C0016u)||std::memcmp(snapshot,native_bytes,66))return 1;
    if(native_random_probe(nullptr,0))return 1;
#endif
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_auxiliary_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL auxiliary load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)(unsigned,unsigned,unsigned long)>(linker::dlsym(guest,"cordial_auxiliary_test"));
    unsigned uid=::getuid(),euid=::geteuid();errno=1234;
    int result=run?run(uid,euid,mask):-1;if(errno!=1234)result=-2;
    auto observed_auxiliary=reinterpret_cast<unsigned long(*)(unsigned long)>(symbols.at("getauxval"));
    if(!result){
        auto random=reinterpret_cast<const unsigned char*>(observed_auxiliary(25));
        std::fprintf(out,"AUX_RANDOM_CRC32 %08lx\n",static_cast<unsigned long>(crc32(0,random,16)));
    }
    if(result)std::fprintf(out,"FAIL auxiliary line=%d\n",result);
    else std::fprintf(out,"PASS Android auxiliary pages/identity/platform/capabilities/random lifetime/absence/thread errno\n");
    return result?1:0;
}
