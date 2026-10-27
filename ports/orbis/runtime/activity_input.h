#pragma once
#include <jnivm.h>
namespace cordial {
void register_activity_input(jnivm::ENV*);
// Synthetic host events: no claim that a PS4 controller/keyboard is connected.
jobject make_pointer_event(jnivm::ENV*,jfloat x,jfloat y,jint action,jint buttons,jlong time);
jobject make_key_event(jnivm::ENV*,bool down,jint key,jint scan,jint meta,jint repeat,jint unicode,jlong time,jlong down_time);
int test_activity_input();
}
