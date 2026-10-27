#pragma once
#include <jnivm.h>
#include "audio_output.h"
namespace cordial {
// Register before client threads start. The VM must outlive its audio objects.
void register_webrtc_audio(jnivm::ENV*,AudioOutputApi);
int test_webrtc_audio();
}
