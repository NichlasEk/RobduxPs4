#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
namespace cordial {
// Serialized by the mapping provider. Prepare before mutating kernel mappings.
struct DirectRange {uintptr_t begin,end;uint64_t physical;};
struct DirectRemoval {std::vector<DirectRange> kept,released;};
class DirectBacking {
    std::vector<DirectRange> ranges_;
public:
    void reserve_add(){ranges_.reserve(ranges_.size()+1);}
    void add(uintptr_t begin,size_t size,uint64_t physical){ranges_.push_back({begin,begin+size,physical});}
    bool covers(uintptr_t begin,uintptr_t end)const{
        if(end<=begin)return false;
        uintptr_t covered=0;
        for(auto r:ranges_){
            auto first=std::max(begin,r.begin),last=std::min(end,r.end);
            if(first<last)covered+=last-first;
        }
        return covered==end-begin; // Owned ranges are disjoint.
    }
    uint64_t bytes()const{uint64_t n=0;for(auto r:ranges_)n+=r.end-r.begin;return n;}
    DirectRemoval prepare(uintptr_t begin,uintptr_t end)const{
        DirectRemoval p;p.kept.reserve(ranges_.size()+1);p.released.reserve(ranges_.size());
        for(auto r:ranges_){
            auto first=std::max(begin,r.begin),last=std::min(end,r.end);
            if(first>=last){p.kept.push_back(r);continue;}
            if(r.begin<first)p.kept.push_back({r.begin,first,r.physical});
            p.released.push_back({first,last,r.physical+first-r.begin});
            if(last<r.end)p.kept.push_back({last,r.end,r.physical+last-r.begin});
        }
        return p;
    }
    template<class Release> bool commit(DirectRemoval& p,Release release){
        // A release failure after virtual mutation is fatal to the provider;
        // caller must not retry a partly released plan or report success.
        for(auto r:p.released)if(!release(r.physical,r.end-r.begin))return false;
        ranges_.swap(p.kept);return true;
    }
};
}
