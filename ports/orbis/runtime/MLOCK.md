# Memory locking and mapping state

The provider exports mlock and munlock through the native SDK POSIX APIs. Ranges
are rounded outwards to the 16 KiB guest page boundary with overflow checks.
An unaligned zero-length range covers its containing page, matching the observed
Linux behaviour; an aligned zero-length range is passed to the native API.
Guest errno receives translated failures and native errno is restored.

Tracked anonymous regions now retain unlocked, locked, or uncertain lock state.
Repeated locks do not stack. Successful unlock clears the affected state.
Native allocations outside the guest mapping registry are also passed to the
real API; a native mmap buffer is tested. They remain ineligible for guest
madvise/remap, as before.

A real Linux test of mlock across an unmapped hole returned ENOMEM after pinning
a prefix. Therefore failed lock/unlock calls conservatively mark affected
tracked state uncertain (while known pre-existing locks survive a failed lock).
This avoids silently discarding possibly locked pages. Successful explicit
lock/unlock re-establishes known state. Invalid overflowing inputs do not call
the native backend. Resource failures can conservatively mark pages uncertain
even when that particular native failure changed no locks.

mprotect preserves lock metadata; munmap and fixed replacement remove it for
the replaced range. DONTNEED/FREE reject locked or uncertain pages with EINVAL.
Shrinking a mapping preserves retained locks. Growing/moving a mapping locks
the destination and extension before dropping the old mapping. Failed new
locks release the temporary mapping and leave the original contents/locks.
Lock-capacity failures in mremap report EAGAIN; uncertain source state also
prevents growth with EAGAIN until resolved.

A moving resize temporarily holds both old and new locks. It may therefore
fail at a limit where Linux's atomic in-kernel move would succeed. This port
still has the earlier bounded anonymous mremap scope; no atomic alias-based
move or MREMAP_FIXED support is claimed. mlockall/mlock2 are not provided.

## Independent emulator backend and proof

The Linux emulator now registers the SDK's raw mlock/munlock NIDs and makes
sceKernelMlock use the same real backend instead of returning unconditional
success. MemoryManager validates committed guest VMAs while holding its shared
memory mutex, then calls host mlock/munlock. This matters because guest holes
are host PROT_NONE reservations: an initial implementation accidentally pinned
one of those reservations on a failed range. Full guest-range validation fixes
that observed case. The backend is validated on Linux only.

The NDK descriptor fixture performs 20 staged readbacks. In the host probe it
reads /proc/self/status; in the emulator, the runner identifies its actual
emulator PID, reads /proc/PID/status VmLck, and acknowledges each bounded guest
request only after comparing the expected change. This is separate from the
adapter's metadata. Expected changes are 0,16,16,0,32,16,0,32,16,0,48,16,0,48,0,0,32,0,16,0 KiB. The final value returns to baseline. The tests cover overlapping locks,
partial unlock, mprotect, discard refusal, fixed replacement, partial unmap,
locked move/in-place growth/shrink, untracked native buffers, overflow and failed ranges.

Three host controls detect a no-op provider, a 16 KiB lock limit, and a 48 KiB
limit during a moving resize. The last verifies the original bytes and 16 KiB
lock remain after EAGAIN. Saved pre-mlock and pre-range-validation emulators
fail at readback 2 and 16, respectively, using the same final eboot and NDK ELF.
Reports include the real PID and each observed counter. The fixture's native
readback handshake is emulator-specific; physical PS4 requires a separate
hardware observation mechanism. It is not part of the runtime provider.

At this milestone client relocation stopped at closedir, before constructors/JNI_OnLoad.
The later [directory increment](DIRECTORIES.md) advances it to getauxval. Actual
PS4 locking, memory-pressure behaviour on hardware, startup and gameplay remain
unverified. The original SDK archive is unchanged.

References: [Linux mlock](https://man7.org/linux/man-pages/man2/mlock.2.html),
[Linux mremap](https://man7.org/linux/man-pages/man2/mremap.2.html).
The partial-failure result above is direct host evidence, rather than an
assumption that the manual's generic no-change-on-error description is atomic.

Final validation: 33 native probes and one descriptor repeat pass, with nine
earlier reports retained only for identical binaries. The final in-place growth
fixture was rechecked in both positive runs and both old-emulator controls.
All 50 host tests, 20 descriptor repetitions, Cargo release and 1885 Rust tests
pass (38 ignored). verification.json records exact artifacts and readbacks.
