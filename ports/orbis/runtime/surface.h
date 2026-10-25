#pragma once
#include <jni.h>
#include "providers.h"
namespace cordial {
// Create a libjnivm android/view/Surface which owns a window reference.
// The returned local JNI reference belongs to env's current local frame.
jobject create_surface(JNIEnv* env,void* window);
Symbols window_symbols();
}
