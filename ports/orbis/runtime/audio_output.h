#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace cordial {
// Injectable boundary permits exact PCM/error tests without claiming host audio.
struct AudioOutputApi {
    int (*init)();
    int (*open)(unsigned channels);
    int (*output)(int handle, const int16_t* samples);
    int (*close)(int handle);
};
// Single-owner, synchronous stream. Caller serializes all operations. Output
// blocks until the backend accepts a 256-frame block; there is no worker thread.
class AudioOutput {
public:
    static constexpr size_t block_frames=256;
    static constexpr int invalid=-1, wrong_state=-2;
    explicit AudioOutput(AudioOutputApi api):api_(api){}
    ~AudioOutput(){close();}
    AudioOutput(const AudioOutput&)=delete;
    AudioOutput& operator=(const AudioOutput&)=delete;
    int open(unsigned rate,unsigned channels);
    int write(const int16_t* samples,size_t frames);
    int drain(); // Pad a final partial block with silence, explicitly.
    int close(); // Discard unsent tail; failed close retains ownership for retry.
    bool is_open()const{return handle_>=0;}
private:
    AudioOutputApi api_;
    int handle_=-1, failure_=0;
    unsigned channels_=0;
    size_t used_=0;
    std::array<int16_t,block_frames*2> buffer_{};
    int submit();
};
#ifdef CORDIAL_ORBIS
AudioOutputApi orbis_audio_output_api();
#endif
int test_audio_output();
}
