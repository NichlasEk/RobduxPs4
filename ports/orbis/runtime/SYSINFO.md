# Android sysinfo ABI and availability

sysinfo has a dedicated 112-byte Android x86-64 record with 64-bit uptime,
loads and memory counts, a 16-bit task count, and a 32-bit memory unit. The
layout is checked against the installed Android NDK linux/sysinfo.h. Padding
is zeroed, and output is copied only after a successful backend call. Native
errno is isolated; null output is Android EFAULT.

The Linux host uses real sysinfo and copies every named field. Tests exercise
actual output, a controlled snapshot with values above 32 bits, a nontrivial
memory unit, 60000 tasks, canaries, padding and injected EIO without mutation.

The native Orbis backend explicitly returns ENOSYS and leaves output unchanged.
There is no complete native collector for Linux system-wide RAM, swap, load,
uptime and task semantics. Direct-memory capacity or this process's usage are
not substitutes. This is a supported failure boundary, not working native
system statistics. A temporary false-success control fails fixture 133.
Whether Roblox tolerates this failure is unknown until runtime is reached.

Native NDK fixtures run through the Bionic loader because MCP is unavailable
before relocation. Reports are in verification.json. The actual client advances
to android_set_abort_message, before constructors/JNI_OnLoad. No physical PS4,
client startup or gameplay result is established.
