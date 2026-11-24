#include "app_start_trace.h"
#include "cordial_identity_diagnostic.h"
#include "monotonic_clock.h"
#include "providers.h"
#include <chrono>
#include <cstring>
#include <cerrno>
#include <mutex>
#include <unordered_set>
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
constexpr Property identity_properties[]={
    {"ro.build.version.sdk","33"},
    {"ro.build.version.release","13"},
    {"ro.build.type","user"},
    {"ro.build.tags","release-keys"},
    {"ro.product.model","Cordial"},
    {"ro.product.manufacturer","Cordial"},
    {"ro.product.brand","cordial"},
    {"ro.product.name","cordial"},
    {"ro.product.device","cordial"},
    {"ro.hardware","cordial"},
    {"ro.board.platform","cordial"},
    {"ro.debuggable","0"},
    {"ro.secure","1"},
    {"ro.product.cpu.abi","x86_64"},
    {"ro.product.cpu.abilist","x86_64"},
    {"ro.product.cpu.abilist64","x86_64"},
};
constexpr bool bounded(){
    for(auto& p:properties){unsigned size=0;while(p.value[size])++size;if(size>=92)return false;}
    for(auto& p:identity_properties){unsigned size=0;while(p.value[size])++size;if(size>=92)return false;}
    return true;
}
static_assert(bounded(),"Android PROP_VALUE_MAX includes the terminating NUL");
void trace_property(const char* name,const char* found){
    FILE* report=cordial::app_start_log.load(std::memory_order_acquire);
    if(!report)return;
    static std::mutex* mu=new std::mutex();
    static std::unordered_set<std::string>* seen=new std::unordered_set<std::string>();
    bool should_log=false;
    {
        std::lock_guard<std::mutex> lock(*mu);
        if(seen->size()<256)should_log=seen->insert(name).second;
    }
    if(!should_log)return;
    static const auto start=cordial::MonotonicClock::now();
    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(cordial::MonotonicClock::now()-start).count();
    cordial::diagnostic_report(report,"PROP_TRACE ms=%lld key=%.120s val=%.92s\n",(long long)ms,name,*found?found:"<empty>");
}
int get(const char* name,char* value){
    const int saved=errno;
    if(!name||!value){*cordial_guest_errno()=14;errno=saved;return -1;}
    const char* found="";
    if(cordial::cordial_identity_diagnostic.enabled){
        for(auto& p:identity_properties)if(std::strcmp(name,p.name)==0){found=p.value;break;}
        trace_property(name,found);
    }else{
        for(auto& p:properties)if(std::strcmp(name,p.name)==0){found=p.value;break;}
    }
    const auto length=std::strlen(found);
    // AOSP SystemProperties::Get writes just NUL and returns zero on absence.
    std::memcpy(value,found,length+1);errno=saved;return static_cast<int>(length);
}
}
namespace cordial {Symbols property_symbols(){return {{"__system_property_get",reinterpret_cast<void*>(&get)}};}}
