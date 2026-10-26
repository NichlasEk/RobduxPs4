# Anonymous memory advice

The provider exports madvise with Android's pointer/size_t/int ABI and 16 KiB
page alignment. DONTNEED (4) and FREE (8) operate only on anonymous private
mappings created by this provider. The full rounded interval must be present in
the tracked region map before any mutation. Holes and untracked native/loader
memory return ENOMEM; alignment, overflow and unknown advice return EINVAL.
Other recognized Linux policies return ENOTSUP. Supported zero-length advice
succeeds without changing memory.

Linux DONTNEED requires subsequent anonymous private reads to see zero; FREE
permits reclaiming immediately. The backend replaces each intersecting tracked
segment through actual native MAP_FIXED anonymous mappings, preserving its
protection and logical owner. It does not forward Linux advice integers to raw
BSD madvise. A native replacement failure propagates its translated errno;
earlier segments may already have been replaced. The SDK archive is unchanged.

This is an eager replacement implementation, not a claim of Linux paging or
resident-set behaviour. Replacements can require native memory allocation.
Physical memory savings, pressure behaviour and physical PS4 are unmeasured.
File/shared/loader-owned mappings, read-ahead/merge/hugepage/dump policies and
locked-page advice are not supported. Before adding guest mlock, track locks
and prevent discarding locked pages; replacing mappings would otherwise undo
the lock. No such guest lock export exists in this increment.

The NDK descriptor fixture checks complete page contents, partial length
rounding, both neighbours, mixed read-only/no-access permissions, multiple
logical owners, zero lengths, alignment, overflow, unknown/unsupported advice,
holes and later writes after FREE. Two workers each perform 16 mapping/remap/
advice cycles. A separate native allocation is refused without mutation on
both backends. Host child-process writes verify SIGSEGV after advice preserves
read-only protection. Native read-only fault behaviour is not separately proved.

Negative controls replace the provider with a success-only no-op, or make the
resulting pages writable. The former fails the zero-content check (line 407);
the latter fails the host SIGSEGV check (-21). These are probe-only injections.
Report/artifact hashes and final regression scope are under memory_advice in
verification.json. Client relocation now stops at missing mlock, before
constructors/JNI_OnLoad. No Roblox startup or gameplay follows from these tests.

Semantic reference: [Linux madvise manual](https://man7.org/linux/man-pages/man2/madvise.2.html).
The public SDK madvise.lo object contains a direct jump from __madvise to the
libkernel madvise import; it provides no Android/BSD advice translation.

Final regression: 33 native probes plus one descriptor repeat pass; nine
byte-identical earlier reports are retained. All 50 host tests, 20 descriptor
repetitions, Cargo release and 1885 Rust tests pass (38 ignored). No emulator
changes were required for this adapter's native mapping operations.
