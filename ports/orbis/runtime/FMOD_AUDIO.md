# FMOD Java PCM boundary

The saved worker core from run-5lhvupx2 identifies the caller object through
static C++ RTTI as RBX::Soundscape::FmodManagerImpl. This replaces the earlier
unknown-task hypothesis; nearest exported audio symbols alone were not proof.
The worker still dereferences a null handle at PC 0x20371e503 (read 0x11600).
No proprietary instructions or core contents are included here.

Reuse the observed upstream native/audio_classes.cpp Java contract, with the
existing SceAudioOut backend: org/fmod/AudioDevice init(channels, rate, frames,
buffers), write(byte[], length), close(). Only signed interleaved 16-bit PCM,
48000 Hz, mono/stereo is supported. Init returns true only after native open.
Writes copy to aligned owned storage and synchronously submit 256-frame blocks.
At most 1 MiB is copied per call; no queue or retained JNI array pointer exists.
Close discards the partial tail; close failures preserve the handle for retry.
Native output failures propagate as pending Java exceptions, never success.

FMOD.checkInit means the Java bindings are registered, not that a device has
opened. AAudio and Android low-latency output are explicitly unavailable.
The optional org/fmod/MediaCodec compressed-audio decoder is unavailable:
init returns false, release has no resource to free, and reads/format/seek
raise an exception. It does not fabricate silence, a format, or decoder success.
Its method descriptors were checked with tools/dex_method.py against local
APK declaration metadata. No decoder implementation was transcribed.

Run-gt2c8w_y with only the PCM classes stopped FMOD JNI startup at the missing
MediaCodec class and reproduced the same Play fault without calling output
init. That observation prompted the explicit unsupported decoder boundary.
The full implementation passes 86 host tests and native run-nkx45prs, including
actual emulated SceAudioOut open/write/close with silence. Host fixtures check
mono/stereo PCM values, invalid lengths/rates, open/write/close failures,
latched output failure and reopen. Native silence is not proof of audible
hardware output. Gameplay and physical PS4 remain unverified.

The standalone Orbis client has no Cordial MCP endpoint, so run-emulator.py
and control-client.py exercise its explicit platform control boundary.

Run-hhxzonk6 with the optional decoder refusal passes all three FMOD class
lookups. Play now calls checkInit/supportsLowLatency/supportsAAudio, then stops
at missing android/os/Build$VERSION. The immediate worker crash did not recur,
but a later capture timed out; the diagnostic run was terminated deliberately.
Build.VERSION.SDK_INT now reports the selected diagnostic profile (26 or 33),
matching device parameters and system properties. Production without a chosen
profile does not claim an Android API level. Host tests check both values.

Run-u5yu583i includes the diagnostic SDK field. Actual Roblox Play opens
AudioDevice(2,48000,512,4) successfully (native result 0); the emulator logs
SceAudioOutInit and SceAudioOutOpen S16Stereo. The previous null-handle access
violation does not recur during this observation. However a later frame capture
times out while presentation counters continue advancing. This is not gameplay
proof or a complete fix for all freezes. No VUID messages were observed.
Next discriminate the blocked client/control thread from the still-running
presentation/audio threads. Live gdb attach was refused by ptrace_scope=1 and
sudo requires a password; do not change global ptrace policy. Launch a bounded
next diagnostic as a child of the debugger instead. Preserve private session
state and avoid account/token data in debugger output.
