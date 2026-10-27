#pragma once
#include <jnivm.h>
#include <mutex>
#include "providers.h"
namespace cordial {
// Shared type preserves the exact android/view/Surface JNI descriptor.
class Surface : public jnivm::Object {
    std::mutex mutex;
    void* window=nullptr;
public:
    Surface()=default;
    explicit Surface(void* peer);
    ~Surface();
    void release();
    jboolean isValid();
    void* acquire();
};
// Create a libjnivm android/view/Surface which owns a window reference.
// The returned local JNI reference belongs to env's current local frame.
jobject create_surface(JNIEnv* env,void* window);
Symbols window_symbols();
}
