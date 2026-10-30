#include "providers.h"
#include <cstdio>
#include <sys/mman.h>
#include <cstring>
#include <initializer_list>
#define CHECK(x) do{if(!(x)){std::fprintf(out,"FAIL direct mapper line=%d\n",__LINE__);return 1;}}while(0)
int main(){
    FILE* out=std::fopen("/data/cordial-direct-mapping-probe.log","w");if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    auto symbols=cordial::mapping_symbols();
    auto map=reinterpret_cast<void*(*)(void*,size_t,int,int,int,int64_t)>(symbols.at("mmap"));
    auto unmap=reinterpret_cast<int(*)(void*,size_t)>(symbols.at("munmap"));
    auto protect=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("mprotect"));
    auto advise=reinterpret_cast<int(*)(void*,size_t,int)>(symbols.at("madvise"));
    auto remap=reinterpret_cast<void*(*)(void*,size_t,size_t,int)>(symbols.at("mremap"));
    constexpr size_t page=16384,bytes=256u*1024u*1024u;
    cordial::enable_direct_mappings(true);cordial::trace_large_mappings(out);
    for(size_t medium : {size_t(65536),size_t(1507328),size_t(12681216)}){
        auto* q=static_cast<unsigned char*>(map(nullptr,medium,3,0x22,-1,0));
        size_t rounded=(medium+page-1)&~(page-1);
        CHECK(q!=MAP_FAILED&&cordial::direct_mapping_bytes()==rounded);
        for(size_t j=0;j<medium;++j)CHECK(q[j]==0);
        q[0]=7;q[medium-1]=9;CHECK(q[0]==7&&q[medium-1]==9);
        CHECK(unmap(q,medium)==0&&cordial::direct_mapping_bytes()==0);
    }
    auto* p=static_cast<unsigned char*>(map(nullptr,bytes,3,0x4022,-1,0));CHECK(p!=MAP_FAILED&&cordial::direct_mapping_bytes()==bytes);
    for(size_t i=0;i<bytes;i++)CHECK(p[i]==0);
    p[page]=17;p[bytes-page-1]=23;
    CHECK(unmap(p,page)==0&&unmap(p+bytes-page,page)==0);p+=page;size_t live=bytes-2*page;
    CHECK(cordial::direct_mapping_bytes()==live&&p[0]==17&&p[live-1]==23);
    CHECK(protect(p,page,1)==0&&p[0]==17&&protect(p,page,3)==0);
    // Replace a middle page with flexible-backed MAP_FIXED; release only its backing.
    auto* middle=p+4*page;*middle=91;
    CHECK(map(middle,page,3,0x32,-1,0)==middle&&*middle==0);
    CHECK(cordial::direct_mapping_bytes()==live-page);*middle=77;
    CHECK(unmap(p,live)==0&&cordial::direct_mapping_bytes()==0);
    // Discarding anonymous pages must not migrate direct backing into the
    // smaller flexible pool. Preserve neighbouring data and original rights.
    p=static_cast<unsigned char*>(map(nullptr,bytes,3,0x22,-1,0));CHECK(p!=MAP_FAILED);
    p[0]=41;p[page]=42;p[2*page]=43;
    CHECK(protect(p+page,page,1)==0);
    CHECK(advise(p+page,page,4)==0&&p[page]==0&&p[0]==41&&p[2*page]==43);
    CHECK(cordial::direct_mapping_bytes()==bytes);
    CHECK(protect(p+page,page,3)==0);p[page]=44;
    CHECK(advise(p,bytes,4)==0&&cordial::direct_mapping_bytes()==bytes);
    for(size_t j=0;j<bytes;++j)CHECK(p[j]==0);
    p[page]=9;CHECK(advise(p,bytes,8)==0&&cordial::direct_mapping_bytes()==bytes);
    CHECK(unmap(p,bytes)==0&&cordial::direct_mapping_bytes()==0);
    // Shrink a large direct mapping then force movement into a larger direct one.
    p=static_cast<unsigned char*>(map(nullptr,bytes,3,0x22,-1,0));CHECK(p!=MAP_FAILED);p[0]=39;p[page-1]=51;
    CHECK(remap(p,bytes,page,0)==p&&cordial::direct_mapping_bytes()==page);
    // A fixed neighbour guarantees in-place growth cannot replace unrelated memory.
    auto* neighbour=static_cast<unsigned char*>(map(p+page,page,3,0x32,-1,0));CHECK(neighbour==p+page);*neighbour=63;
    auto* moved=static_cast<unsigned char*>(remap(p,page,bytes,1));CHECK(moved!=MAP_FAILED&&moved!=p);
    CHECK(moved[0]==39&&moved[page-1]==51&&*neighbour==63&&cordial::direct_mapping_bytes()==bytes);
    for(size_t i=page;i<bytes;i++)CHECK(moved[i]==0);
    CHECK(unmap(moved,bytes)==0&&unmap(neighbour,page)==0&&cordial::direct_mapping_bytes()==0);
    std::fprintf(out,"PASS direct guest mmap zero/trim/fixed replacement/protection/mremap/neighbour/backing release\n");std::fclose(out);return 0;
}
