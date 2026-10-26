#include "providers.h"
#include <cstdint>
namespace {
struct UnicodeRange {uint32_t first,last;uint16_t flags;int32_t lower,upper;};
#include "../third_party/icu/unicode_ranges.inc"
const UnicodeRange* range(uint32_t c){
    size_t low=0,high=sizeof(unicode_ranges)/sizeof(*unicode_ranges);
    while(low<high){size_t mid=low+(high-low)/2;const auto& r=unicode_ranges[mid];
        if(c<r.first)high=mid;else if(c>r.last)low=mid+1;else return &r;}
    return nullptr;
}
template<unsigned bit> int classify(uint32_t c,void*){const auto* r=range(c);return r?bool(r->flags&(1u<<bit)):0;}
uint32_t lower(uint32_t c,void*){const auto* r=range(c);return r?c+r->lower:c;}
uint32_t upper(uint32_t c,void*){const auto* r=range(c);return r?c+r->upper:c;}
}
namespace cordial {
Symbols unicode_symbols(){return {
{"iswalpha_l",reinterpret_cast<void*>(&classify<0>)},{"iswblank_l",reinterpret_cast<void*>(&classify<1>)},
{"iswcntrl_l",reinterpret_cast<void*>(&classify<2>)},{"iswdigit_l",reinterpret_cast<void*>(&classify<3>)},
{"iswlower_l",reinterpret_cast<void*>(&classify<4>)},{"iswprint_l",reinterpret_cast<void*>(&classify<5>)},
{"iswpunct_l",reinterpret_cast<void*>(&classify<6>)},{"iswspace_l",reinterpret_cast<void*>(&classify<7>)},
{"iswupper_l",reinterpret_cast<void*>(&classify<8>)},{"iswxdigit_l",reinterpret_cast<void*>(&classify<9>)},
{"towlower_l",reinterpret_cast<void*>(&lower)},{"towupper_l",reinterpret_cast<void*>(&upper)}
};}
}
