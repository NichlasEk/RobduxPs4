# Android x86-64 nonlocal jumps

The provider implements setjmp, _setjmp, sigsetjmp, longjmp, _longjmp and
siglongjmp. An original assembly boundary saves/restores RBX, RBP, R12-R15,
caller stack and return PC. A C++ helper handles signal-mask capture and
restoration plus managed signal-callback depth; no returning C++ setjmp frame is used. A zero longjmp value becomes
one; other int values are preserved. errno is not restored from the jump point,
and helpers preserve the native errno present at the time of each operation.

NDK r30 defines jmp_buf as eleven 64-bit words (88 bytes), and sigjmp_buf as
96 bytes. The private bridge layout uses eight register words, one mask/depth metadata word
and sixteen native mask bytes, totaling 88. This fits both public buffer types.
It is not compatible with a buffer initialized by another libc implementation.
No native jmp_buf is placed inside Android storage. Buffer tampering, jumps to
returned stack frames, cross-thread jumps and unwinding C++ destructors are not
supported; ordinary C longjmp has corresponding caller restrictions.

The pinned Cordial linker submodule at
1ac3ea6c1cf4f73a84d73f0bff510fba94a7d0f2 contains Bionic's
libc/arch-x86_64/bionic/setjmp.S, reviewed for register and mask semantics. No
implementation code was copied from it. Unlike that private layout, this bridge
does not store a Bionic cookie/checksum. NDK declarations are the public ABI.

The installed Orbis sigset_t is 16 bytes. Host libc has a larger public type;
query storage is initialized and all bytes beyond the bridge's 16-byte capacity
must be zero. An unrepresentable mask or a failed native mask operation aborts,
rather than silently claiming a successful save/restore. Masks are captured and
restored in native representation. This does not export pthread_sigmask or
translate Android signal numbers, and does not establish signal delivery or
handler compatibility. General floating-point state is not restored by jumps.

## Evidence and scope

The standalone signal_probe queries, blocks, reads back and restores a native
mask without delivering a signal. The independent NDK jump guest tests deep
stack escape, nested checkpoints, zero/positive/negative return values, errno,
buffer canaries, and mask-saving versus non-saving variants. Its native callback
changes a mask bit for observation; no Android signal API is simulated.

An independent assembly guest seeds all six callee-saved registers, deliberately
clobbers them, then checks all six after longjmp. Disabling R14 restoration fails
this test. Disabling mask restoration independently fails the NDK mask check.
Exact runs and hashes are in verification.json. The jump probe is opt-in in the
emulator runner and part of host CTest. Cordial MCP cannot exercise this ABI
before client startup, so these standalone probes are necessary.

These fixtures do not prove Roblox startup or physical PS4 behavior. Concurrent
jumping guest threads remain unverified. The subsequent
[Android signal fixture](ANDROID_SIGNALS.md) now verifies siglongjmp both out of
a callback and to a checkpoint inside one. The metadata word stores the mask
flag in bit zero and callback depth above it; restoration uses the saved depth
and only restores mask bytes when bit zero is set.


The subsequent [native signal audit](SIGNALS.md) found that the SDK and emulator
both used Linux mask-operation values. The adapter and probe now use explicit
raw BSD operations 1/2/3 on Orbis; the emulator translates them independently.
The cross-built cordial_jump target now defines CORDIAL_ORBIS so SETMASK=3 is
actually selected. Earlier emulator-only mask results did not establish that
physical ABI. Console testing is still pending.
