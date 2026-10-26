#include "providers.h"
#include <cstring>
#include <cerrno>
extern "C" int* cordial_guest_errno();
namespace {
// Identity of this compatibility environment, not an Android phone/firmware.
// No release/API/security/SoC claims without an implemented platform contract.
struct Property {const char* name;const char* value;};
constexpr Property properties[]={
    {"ro.product.model","Cordial PS4"},
    {"ro.product.manufacturer","Cordial"},
    {"ro.product.brand","cordial"},
    {"ro.product.name","cordial"},
    {"ro.product.device","orbis"},
    {"ro.product.cpu.abi","x86_64"},
    {"ro.product.cpu.abilist","x86_64"},
    {"ro.product.cpu.abilist64","x86_64"},
};
constexpr bool bounded(){for(auto& p:properties){unsigned size=0;while(p.value[size])++size;if(size>=92)return false;}return true;}
static_assert(bounded(),"Android PROP_VALUE_MAX includes the terminating NUL");
int get(const char* name,char* value){
    const int saved=errno;
    if(!name||!value){*cordial_guest_errno()=14;errno=saved;return -1;}
    const char* found="";
    for(auto& p:properties)if(std::strcmp(name,p.name)==0){found=p.value;break;}
    const auto length=std::strlen(found);
    // AOSP SystemProperties::Get writes just NUL and returns zero on absence.
    std::memcpy(value,found,length+1);errno=saved;return static_cast<int>(length);
}
}
namespace cordial {Symbols property_symbols(){return {{"__system_property_get",reinterpret_cast<void*>(&get)}};}}
