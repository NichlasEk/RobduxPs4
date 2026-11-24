#pragma once
#include <cstdio>
#include <string>
namespace cordial::save_cache {
// Mount setup precedes guest threads. Only the two observed scratch-file
// families and the engine cache directory use this private cache volume.
inline std::string root, mount;
inline FILE* report=nullptr;
inline bool contains(const std::string& path){
    return !mount.empty() && path.compare(0,mount.size(),mount)==0 &&
           (path.size()==mount.size() || path[mount.size()]=='/');
}
inline bool scratch_name(const std::string& name){
    constexpr char profile[]="_memProfStorage";
    constexpr char suffix[]=".json";
    if(name.rfind(profile,0)==0){
        size_t end=name.find_first_not_of("0123456789",sizeof(profile)-1);
        return end!=std::string::npos && end>sizeof(profile)-1 && name.compare(end,std::string::npos,suffix)==0;
    }
    constexpr char temp[]="UniversalApp_cache.tmp.";
    return name.rfind(temp,0)==0 && name.size()>sizeof(temp)-1 &&
           name.find_first_not_of("0123456789",sizeof(temp)-1)==std::string::npos;
}
inline void translate(std::string& path){
    if(mount.empty() || path.compare(0,root.size()+1,root+"/")!=0)return;
    if(path.compare(root.size(),6,"/cache")==0 && (path.size()==root.size()+6 || path[root.size()+6]=='/')){
        path.replace(0,root.size(),mount);
        return;
    }
    const auto begin=path.find_last_of('/')+1;
    if(!scratch_name(path.substr(begin)))return;
    auto directory=path.substr(0,begin-1);
    if(directory==root || directory==root+"/appData/LocalStorage")
        path=mount+"/"+path.substr(begin);
}
}
