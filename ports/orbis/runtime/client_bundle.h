#pragma once
#include <cerrno>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <sys/stat.h>

namespace cordial {
// Select once before dlopen: changing the selector must never switch assets
// underneath an already loaded engine. This is local staging, not verification.
inline std::string client_bundle_root(const std::string& data = "/data",
                                      const std::string& packaged = "/app0") {
    const auto selector = data + "/robdux-active-client";
    FILE* file = std::fopen(selector.c_str(), "rb");
    if (!file) {
        if (errno == ENOENT) return packaged;
        throw std::runtime_error("cannot read client selector");
    }
    char bytes[66];
    const auto size = std::fread(bytes, 1, sizeof(bytes), file);
    const bool failed = std::ferror(file);
    std::fclose(file);
    if (failed || size == sizeof(bytes)) throw std::runtime_error("invalid client selector size");
    std::string token(bytes, size);
    if (!token.empty() && token.back() == '\n') token.pop_back();
    if (token.empty() || token.size() > 64) throw std::runtime_error("invalid client selector");
    for (char c : token)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_'))
            throw std::runtime_error("invalid client selector character");
    const auto root = data + "/robdux/clients/" + token;
    for (const char* name : {"libroblox.so", "assets.apk", "client-settings.json",
                            "native-flag-names.txt", "client-cordial-identity-diagnostic",
                            "assets/ssl/cacert.pem"}) {
        struct stat info{};
        if (stat((root + "/" + name).c_str(), &info) || !S_ISREG(info.st_mode) || info.st_size <= 0)
            throw std::runtime_error(std::string("incomplete client bundle: ") + name);
    }
    struct stat info{};
    if (stat((root + "/assets/content").c_str(), &info) || !S_ISDIR(info.st_mode))
        throw std::runtime_error("incomplete client bundle: assets/content");
    return root;
}

// Keep the menu open when a runtime-only installation has no usable client.
inline std::string launch_client_root(bool prefer_packaged,const std::string& data="/data",
                                      const std::string& packaged="/app0") {
    struct stat info{};
    const bool bundled=stat((packaged+"/libroblox.so").c_str(),&info)==0 &&
                       S_ISREG(info.st_mode) && info.st_size>0;
    if(prefer_packaged&&bundled)return packaged;
    const auto root=client_bundle_root(data,packaged);
    if(root==packaged&&!bundled)throw std::runtime_error("no client selected; provision the APK first");
    return root;
}
}
