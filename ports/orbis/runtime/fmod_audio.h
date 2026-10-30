#pragma once
#include <jnivm.h>
#include "audio_output.h"
namespace cordial {
void register_fmod_audio(jnivm::ENV*, AudioOutputApi);
}
