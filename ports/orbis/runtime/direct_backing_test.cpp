#include "direct_backing.h"
#include <cassert>
#include <map>
#include <random>
int main(){
    cordial::DirectBacking backing;std::map<uintptr_t,uint64_t> expected;
    for(unsigned k=0;k<3;k++){
        uintptr_t base=0x10000+k*0x10000;uint64_t physical=0x90000+k*0x20000;
        backing.reserve_add();backing.add(base,0x8000,physical);
        for(unsigned i=0;i<8;i++)expected[base+i*0x1000]=physical+i*0x1000;
    }
    std::mt19937 random(17);
    for(unsigned i=0;i<128;i++){
        uintptr_t first=0x10000+(random()%40)*0x1000,last=first+(1+random()%8)*0x1000;
        bool covered=true;for(auto p=first;p<last;p+=0x1000)if(!expected.count(p))covered=false;
        assert(backing.covers(first,last)==covered&&!backing.covers(first,first));
        auto plan=backing.prepare(first,last);assert(backing.bytes()==expected.size()*0x1000);
        auto after=expected;std::map<uint64_t,bool> released;
        for(auto it=after.begin();it!=after.end();){if(it->first>=first&&it->first<last){released[it->second]=false;it=after.erase(it);}else ++it;}
        assert(backing.commit(plan,[&](uint64_t physical,size_t bytes){
            for(size_t p=0;p<bytes;p+=0x1000){auto it=released.find(physical+p);assert(it!=released.end()&&!it->second);it->second=true;}return true;
        }));
        for(auto item:released)assert(item.second);expected=after;assert(backing.bytes()==expected.size()*0x1000);
    }
    auto remaining=backing.prepare(0,UINTPTR_MAX);assert(backing.commit(remaining,[](uint64_t,size_t){return true;}));assert(backing.bytes()==0);
    backing.reserve_add();backing.add(0x1000,0x5000,0x8000);
    auto failed=backing.prepare(0x2000,0x4000);int calls=0;
    assert(!backing.commit(failed,[&](uint64_t p,size_t n){++calls;assert(p==0x9000&&n==0x2000);return false;}));assert(calls==1&&backing.bytes()==0x5000);
}
