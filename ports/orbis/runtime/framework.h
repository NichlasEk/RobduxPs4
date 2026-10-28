#pragma once
#include <jnivm.h>
namespace cordial {
// Register once before client threads enter JNI. The VM owns the registered surface.
struct FrameworkIdentity {std::string model,manufacturer,device; std::string android_api_diagnostic;};
void register_bootstrap_framework(jnivm::ENV* env,const FrameworkIdentity& identity);
int test_bootstrap_framework();
}
