# Linux Cordial identity comparison (2026-10-30)

The Linux X11/Vulkan control used the same candidate-0.apk/libroblox.so,
engine 2.742.0.1059, and reached a joined horse experience. The control used
--host-libc (a diagnostic ABI compromise) and a separate private profile.
Evidence: build/cordial-join-control-x11.log and build/linux-control.png.
Its MCP timing sample is not a controlled gameplay FPS benchmark.

Orbis run-jrd2y_p1 with a fresh Quick Sign-in stopped before NetworkClient:Create
and rendered 524. In run-yx_k58rj, replaying the Linux identity fields reached
NetworkClient:Create, Entered play session, a Replicator and Assigned peer id
in Zoo Tycoon. This is server-join evidence, not rendered playable gameplay.
At 69.811 seconds it aborted with OutOfMemoryGraphics (glAttachShader).
PS4GL errors 505 at shaders.inc:118 then 501 at :123 identify glCreateProgram
exhausting the old 128-slot table and a subsequent attach to program zero.

## Reproduce / rollback

Add --client-cordial-identity-diagnostic 2.742.0.1059 to the existing client
runner, with --client-android-api-diagnostic 33 and a private session directory.
The engine version must match the input library. The runner records the option
and hashes the staged marker. Omitting the option retains the original Orbis
parameter values. This does not replace cookies or modify the engine.

The opt-in replay matches native/init_params.cpp's pc-windows-11 User-Agent
(using the host's measured MemTotal), Windows platform name, release variants,
DeviceParams (including API 33, Cordial/cordial names, WIFI and the upstream
8192/512/256 memory fields), DeviceStaticParams and keyboard/mouse viewport
parameters. Upstream appVersion is itself empty; that was not a demonstrated
bug. The User-Agent carries the derived three-part app version. These are
Linux comparison values, not measured PS4 capabilities. Paths, real surfaces,
account state and operational graphics/network/audio adapters stay Orbis-owned.
This is not a claim that the entire Java/Android environment matches Linux.

The group of changes passes the old join stopping point; the individual causal
field has not been isolated. API 33 is also part of the comparison. Do not claim
one specific field fixes 524 universally or that all experiences will join.

Validation: 86 host tests pass, including JNI parameter and platform-name
readback. Engine log paths stay local; do not publish cookies, auth headers,
join tickets or unfiltered logs.
