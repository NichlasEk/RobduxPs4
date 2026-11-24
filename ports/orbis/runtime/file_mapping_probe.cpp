#include "providers.h"
#include <cstdio>
#include <cstdint>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
extern "C" int* cordial_guest_errno();
#define CHECK(x) do{if(!(x)){std::fprintf(out,"FAIL shared file map line=%d guest_errno=%d\n",__LINE__,*cordial_guest_errno());return 1;}}while(0)
int main(){
#ifdef CORDIAL_ORBIS
 FILE* out=std::fopen("/data/cordial-file-mapping.log","w");const char* path="/data/cordial-file-mapping.bin";
#else
 FILE* out=stdout;const char* path="cordial-file-mapping.bin";
#endif
 if(!out)return 2;std::setvbuf(out,nullptr,_IONBF,0);
 auto symbols=cordial::mapping_symbols();
 auto map=reinterpret_cast<void*(*)(void*,size_t,int,int,int,int64_t)>(symbols.at("mmap"));
 auto unmap=reinterpret_cast<int(*)(void*,size_t)>(symbols.at("munmap"));
 auto protect=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("mprotect"));
 auto advise=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("madvise"));
 auto sync=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("msync"));
 auto remap=reinterpret_cast<void*(*)(void*,size_t,size_t,int,void*)>(symbols.at("mremap"));
 constexpr size_t page=16384;std::vector<unsigned char> data(4*page+173);
 for(size_t i=0;i<data.size();++i)data[i]=(unsigned char)(i*29+i/257);
 int writer=::open(path,O_CREAT|O_TRUNC|O_RDWR,0600);CHECK(writer>=0);
 CHECK(::write(writer,data.data(),data.size())==(ssize_t)data.size());
 int reader=::open(path,O_RDONLY);CHECK(reader>=0);CHECK(::lseek(reader,7,SEEK_SET)==7);
 *cordial_guest_errno()=77;
 auto* a=static_cast<unsigned char*>(map(nullptr,2*page+173,PROT_READ,1|0x4000,reader,page));
 CHECK(a!=MAP_FAILED&&!((uintptr_t)a&(page-1))&&*cordial_guest_errno()==77);
 CHECK(::lseek(reader,0,SEEK_CUR)==7);
 for(size_t i=0;i<2*page+173;++i)CHECK(a[i]==data[page+i]);
 auto* b=static_cast<unsigned char*>(map(nullptr,page,PROT_READ,1,reader,page));CHECK(b!=MAP_FAILED);
 unsigned char changed=91;CHECK(::pwrite(writer,&changed,1,page+17)==1);CHECK(a[17]==91&&b[17]==91);
 CHECK(::close(reader)==0&&::close(writer)==0);CHECK(a[17]==91&&b[17]==91);
 CHECK(protect(a,page,PROT_NONE)==0&&protect(a,page,PROT_READ)==0&&a[17]==91);
 CHECK(protect(a,page,PROT_READ|PROT_WRITE)==-1&&*cordial_guest_errno()==95);
 CHECK(advise(a,page,4)==-1&&*cordial_guest_errno()==95&&a[17]==91);
 CHECK(sync(a,page,4)==0);
 CHECK(remap(a,3*page,4*page,1,nullptr)==MAP_FAILED&&*cordial_guest_errno()==95);
 CHECK(unmap(a+page,page)==0);CHECK(a[17]==91&&a[2*page+172]==data[3*page+172]);
 CHECK(advise(a+2*page,page,4)==-1&&*cordial_guest_errno()==95);
 CHECK(protect(a+2*page,page,PROT_WRITE)==-1&&*cordial_guest_errno()==95);
 CHECK(map(a,page,PROT_READ|PROT_WRITE,2|0x20|0x10,-1,0)==a);
 CHECK(a[17]==0&&b[17]==91);a[17]=42;CHECK(b[17]==91);
 CHECK(advise(a,page,4)==0&&a[17]==0);
 CHECK(unmap(a,page)==0&&unmap(a+2*page,page)==0&&unmap(b,page)==0);
 CHECK(map(nullptr,page,PROT_READ,1,-1,0)==MAP_FAILED&&*cordial_guest_errno()==9);
 reader=::open(path,O_RDONLY);CHECK(reader>=0);
 CHECK(map(nullptr,page,PROT_READ|PROT_WRITE,1,reader,0)==MAP_FAILED&&*cordial_guest_errno()==13);
 CHECK(map(nullptr,page,PROT_READ,2,reader,0)==MAP_FAILED&&*cordial_guest_errno()==95);
 CHECK(map(nullptr,page,PROT_READ,1|0x10,reader,0)==MAP_FAILED&&*cordial_guest_errno()==95);
 CHECK(::close(reader)==0);
 writer=::open(path,O_RDWR);CHECK(writer>=0);
 a=static_cast<unsigned char*>(map(nullptr,page,PROT_READ|PROT_WRITE,1,writer,0));CHECK(a!=MAP_FAILED);
 b=static_cast<unsigned char*>(map(nullptr,page,PROT_READ,1,writer,0));CHECK(b!=MAP_FAILED);
 a[19]=123;CHECK(b[19]==123);CHECK(sync(a,page,4)==0);
 unsigned char readback=0;CHECK(::pread(writer,&readback,1,19)==1&&readback==123);
 CHECK(protect(a,page,PROT_READ)==0&&protect(a,page,PROT_READ|PROT_WRITE)==0);
 CHECK(::close(writer)==0);a[20]=91;CHECK(sync(a,page,4)==0&&b[20]==91);
 CHECK(unmap(a,page)==0&&unmap(b,page)==0);
 reader=::open(path,O_RDONLY);CHECK(reader>=0);
 CHECK(::pread(reader,&readback,1,20)==1&&readback==91);
 CHECK(::close(reader)==0&&::unlink(path)==0);
 std::fprintf(out,"PASS shared readonly file mmap offsets/aliases/writes/close/protection/partial-unmap/guards\n");if(out!=stdout)std::fclose(out);return 0;
}
