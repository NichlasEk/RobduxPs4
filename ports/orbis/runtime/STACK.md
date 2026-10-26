# Imported global stack protector

The libc provider now exports an aligned eight-byte __stack_chk_guard and a
nonreturning __stack_chk_fail. The guard belongs to this adapter. It is
initialized once, before publication, using sceRandomGetRandomNumber on Orbis
and getentropy on the host. API failure aborts initialization; four all-zero
samples also abort. There is no address-derived or fixed-value fallback, and
the guard is never printed. The callback reports a fixed diagnostic then calls
native abort. Repeated provider registration does not reseed the guard. The exported data
slot remains writable, as exercised by the deliberate corruption fixture.

Bionic revision 731631f300090436d7f5df80d50b6275c8c60a93
libc/bionic/__libc_init_main_thread.cpp fills the entire uintptr_t with random
bytes, then initializes the Bionic TLS guard. This adapter supplies only the
global interface. It does not overwrite the native TLS slot or claim that
Android TLS-based stack protection is implemented. The SDK archive's
__init_ssp can derive a fallback value from the guard address and writes the
native FS:0x28 slot; it is deliberately not used by this adapter. SDK inspection
was confined to our toolchain objects after checking docs/traces, not the
proprietary client.

The typed random-service signature is audited against the pinned emulator:
https://github.com/shadps4-emu/shadPS4/blob/e3ce810f3a653f43ac64ebab63023de281a4103a/src/core/libraries/random/random.cpp
The pinned base uses std::rand(); its original results were ABI evidence only.
The later [auxiliary-value regression](AUXILIARY.md) measured identical bytes
across independent starts and replaces that backend with host getrandom in the
independent Linux emulator patch. No guard bytes are logged. Distinct auxiliary
fingerprints detect the former constant source but do not prove entropy quality.
Physical-console entropy quality/availability
and module delivery remain unverified. No emulator fallback is added to the
production adapter.

The independent Android NDK fixture is compiled at O2 with
-fstack-protector-all -mstack-protector-guard=global. Its actual undefined
imports and generated prologue/epilogue were inspected. The positive probe
checks nonzero/aligned/stable identity, repeat registration, native errno and
eight protected function calls. The corruption case changes the global guard
while a protected frame is live, causing the compiler-generated epilogue to
call the exported failure handler. Host tests require actual SIGABRT and the
handler diagnostic; disabling compiler protection makes that test fail because
the function returns. This tests the guard comparison, not a literal out-of-
bounds write. Concurrent initialization and TLS-mode protection are not
established by this fixture.

Native corruption reaches the same diagnostic and SDK abort path, but shadPS4
stubs raise(). One run crashed the emulator; the explicit corruption run
required supervised cleanup and is intentionally NOT a normal passing probe.
Native SIGABRT delivery/process termination and physical PS4 behavior remain
unverified. The runner never accepts the corruption marker as successful normal
execution. The initial nominal probe accidentally entered corruption mode
because emulator access() always returned zero; the harness now checks the
flag with actual fopen, preserving that failed run as historical evidence.

Cordial MCP cannot exercise this pre-client Orbis ABI. The existing standalone
runner and NDK/native harness provide measured evidence. At this milestone
client relocation reached close. Current relocation reaches recvmmsg after the
auxiliary and ancillary adapters; Roblox has not started.
