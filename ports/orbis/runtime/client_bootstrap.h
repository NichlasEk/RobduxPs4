#pragma once
#include <jnivm.h>
#include <condition_variable>
#include <thread>
#include <cstdio>
namespace cordial {
struct BootstrapStatus {bool complete=false;jint settings_code=-1,provider_id=-1;size_t cached_flags=0;};
class ClientBootstrap {
public:
    // Register classes on the controlling thread, before Activity starts.
    ClientBootstrap(jnivm::VM*,void* settings_fn,void* flags_fn,std::string settings,std::string names,FILE* report=nullptr);
    bool run();
    BootstrapStatus status();
private:
    jnivm::VM* vm_;void* settings_fn_;void* flags_fn_;
    std::string settings_;std::vector<std::string> names_;FILE* report_;
    std::mutex mutex_;std::condition_variable ready_;int state_=0;std::thread::id owner_;
    BootstrapStatus status_;
};
int test_client_bootstrap();
}
