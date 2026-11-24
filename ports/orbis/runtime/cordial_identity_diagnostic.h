#pragma once
#include <string>
#include <stdexcept>
#include <vector>
namespace cordial {
// Opt-in replay of the Linux pc-windows-11 parameter profile, not PS4 specs.
// Configure before creating the VM or starting guest threads; immutable thereafter.
struct CordialIdentityDiagnostic {
    bool enabled=false;
    bool android_profile=false;
    std::string engine_version;
    std::string app_version;
    unsigned host_memory_mb=0;
    void configure(const std::string& engine_ver, unsigned memory_mb, bool android_mode=false) {
        std::vector<std::string> parts;std::string part;
        for(char c:engine_ver){
            if(c=='.'){if(part.empty())throw std::invalid_argument("engine version");parts.push_back(part);part.clear();}
            else if(c>='0'&&c<='9')part+=c;
            else throw std::invalid_argument("engine version");
        }
        parts.push_back(part);
        if(parts.size()!=4||part.empty()||engine_ver.size()>48||!memory_mb||memory_mb>1048576)throw std::invalid_argument("identity diagnostic values");
        engine_version=engine_ver;app_version=parts[0]+"."+parts[1]+"."+parts[3];host_memory_mb=memory_mb;android_profile=android_mode;enabled=true;
    }
    std::string user_agent(int width,int height) const {
        const auto resolution=std::to_string(width)+"x"+std::to_string(height);
        if(android_profile){
            return "Mozilla/5.0 ("+std::to_string(host_memory_mb)+"MB; "+resolution+"; 160x160; "+resolution+"; Cordial; 33) AppleWebKit/537.36 (KHTML, like Gecko)  ROBLOX Android App "+app_version+" Tablet Hybrid()  Cordial RobloxApp/"+app_version+" (GlobalDist; Cordial)";
        }
        return "Mozilla/5.0 ("+std::to_string(host_memory_mb)+"MB; "+resolution+"; 160x160; "+resolution+"; Cordial) AppleWebKit/537.36 (KHTML, like Gecko)  ROBLOX Windows App "+app_version+" Desktop Hybrid()  Cordial RobloxApp/"+app_version+" (GlobalDist; Cordial)";
    }
};
inline CordialIdentityDiagnostic cordial_identity_diagnostic;
}
