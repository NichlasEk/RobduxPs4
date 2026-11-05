#include "client_bundle.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <cstdlib>

int main() {
    char temporary[] = "/tmp/cordial-bundle-XXXXXX";
    const char* made = mkdtemp(temporary);
    assert(made);
    const std::string data = made;
    const auto selector = data + "/robdux-active-client";
    auto select = [&](const std::string& token) { std::ofstream(selector, std::ios::binary) << token; };
    auto rejected = [&] {
        try { cordial::client_bundle_root(data); } catch (const std::runtime_error&) { return true; }
        return false;
    };
    assert(cordial::client_bundle_root(data, "/packaged") == "/packaged");
    for (const std::string token : {"", "../escape", "/absolute", ".", "a/b", "a\nb", "a\r\n", "a b"}) {
        select(token); assert(rejected());
    }
    select(std::string(65, 'a')); assert(rejected());
    select(std::string("a\0b", 3)); assert(rejected());
    select("version-1\n"); assert(rejected());
    const auto root = data + "/robdux/clients/version-1";
    std::filesystem::create_directories(root + "/assets/ssl");
    std::filesystem::create_directories(root + "/assets/content");
    const char* files[] = {"libroblox.so", "assets.apk", "client-settings.json",
                          "native-flag-names.txt", "client-cordial-identity-diagnostic", "assets/ssl/cacert.pem"};
    for (auto name : files) std::ofstream(root + "/" + name) << "fixture";
    assert(cordial::client_bundle_root(data) == root);
    for (auto name : files) {
        std::ofstream(root + "/" + name).close(); assert(rejected());
        std::filesystem::remove(root + "/" + name); assert(rejected());
        std::ofstream(root + "/" + name) << "fixture";
    }
    const auto pinned = cordial::client_bundle_root(data);
    select("version-2"); assert(rejected()); assert(pinned == root);
    select("version-1"); assert(cordial::client_bundle_root(data) == root);
    std::filesystem::remove_all(root + "/assets/content"); assert(rejected());
    std::filesystem::remove(selector);
    assert(cordial::client_bundle_root(data, "/packaged") == "/packaged");
    std::filesystem::remove_all(data);
    std::puts("PASS client bundle selection, partial installs, invalid selectors and explicit rollback");
}
