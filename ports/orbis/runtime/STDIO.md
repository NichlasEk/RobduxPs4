# Bionic stdio boundary

The provider exports 22 non-formatting and 14 formatted-output functions, three
pointer-valued stdin/stdout/stderr symbols and the legacy __sF array. Real-client,
stdio, descriptor and format diagnostics merge it into libc; the base-provider
inventory is unchanged. The compiled `stdio_probe --symbols` inventory has 40
exports. Names do not establish full compatibility.

The current NDK keeps FILE opaque, including a 152-byte, 8-byte-aligned object
for old x86-64 APIs. API21 headers calculate stdin/stdout/stderr as &__sF[0..2];
API26 headers import pointer slots instead. The provider supplies three opaque
152-byte identities and points the modern slots at those same identities. Every
FILE-taking wrapper translates these identities to the corresponding native
standard stream before calling libc. Ordinary fopen/fdopen handles stay native,
and NULL remains NULL for fflush(NULL).

This supports public stream operations, not direct accesses to historical private
FILE fields or old inlined buffer manipulation. No synthetic buffer counters,
lock layout or private flags are claimed. Seek offsets, long and size_t are
asserted 64-bit. fdopen transfers descriptor ownership to the resulting stream.
Formatted output now validates formats before passing ordinary SysV arguments
to native libc; see [FORMATTED.md](FORMATTED.md). Scanning, wide stdio and fpos_t
remain unavailable. Android binary128 long double is explicitly rejected.

Each wrapper preserves native errno and translates reported errors to the guest
thread's Bionic errno cell. The pinned SDK's __towrite sets the stream error flag
but omits errno when fwrite is attempted on a read-only stream. That failure was
measured as count 0, error flag 1, errno 0. The adapter supplies EBADF from the
SDK's audited F_NOWR flag, or EIO for an otherwise unexplained write failure. This
private native flag read is restricted to the existing audited libc.a hash gate;
it is not an Android FILE-layout dependency. General stdio conformance, all error
conditions remain unverified. The formatted-output fixture now tests two threads
sharing a stream with independent exact record readback.

## Initialised data correction

With the original SDK link script, stdout/stderr initialisers were present in
orphan .data.__stdout_FILE/.data.__stderr_FILE sections in the ELF but their fd
fields were observed as zero at runtime. Both native and Android fileno calls
returned 0/0/0. The local generated linker script folds .data.* into .data, after
the separately handled PS4 process/module sections. The same probe then observes
0/1/2 and proceeds through file IO. The SDK installation is not modified. This
locates the workaround at the link/package boundary; the exact stage losing the
orphan initialisers has not been isolated. Physical PS4 remains untested.

The generated script is a target link dependency, tracks SDK link.x changes and
requires the expected original .data rule. The existing native-thread allocator
bootstrap is retained: correct data initialisation does not replace its locking
requirement for native scePthread workers.

## Tests

`--probe stdio_probe` runs an NDK ELF against the real provider. It tests stream
pointers/descriptors; binary writes/readback with canaries; 8 GiB seeking without
allocating that file size; EOF and clearerr; pushback/line IO; read-only failure;
missing-file errno; fdopen ownership with independent native file readback; and
native errno preservation. Host and Orbis pass. Standard output/error writes
return successfully; file contents are independently verified. Interactive stdin
and physical-console output are not tested.

Pre-fix emulator controls fail with incorrect stream descriptors (case 2) and
missing EBADF (case 19). The linker change affects all native eboots, so baseline
VM/JNI/loader/thread/Android/log/libdl/media tests and optional shader/GPU/EGL/asset
probes are revalidated with current hashes in verification.json. Host CTest has
17 passing tests. The runner checkpoints measured results atomically after each
probe; a partial report lists requested probes and is not marked completed.

The legacy-stdio milestone got past __sF and refused longjmp during
relocation. The later jump provider now reaches atan; see JUMPS.md. Constructors,
JNI_OnLoad, login and gameplay have not run.

## Legacy and modern stream validation

The same fixture is compiled separately against NDK API21 and API26 library
imports. readelf confirms that the former imports __sF and the latter imports
stdin/stdout/stderr. The old fixture asserts FILE size/alignment independently
from provider storage. Both guests verify common identities, descriptors 0/1/2,
input pushback, binary output, read-only stdin errors/clearerr, and the existing
file tests. Both retain native errno. Swapping the native stdout target to stderr
fails case 2 with descriptors 0/2/2, before any success marker.

Host tests redirect native stdout to a file and check both guests' exact output,
including embedded NUL bytes. Native Orbis freopen(stdout) failed in the initial
probe (run-tqhkunu9); that capture mechanism is not used for Orbis. Native tests
verify stream identities, descriptors and operation results, plus independently
read back regular-file contents. They do not prove exact standard-output bytes
or interactive console IO. This distinction is deliberate and recorded in
verification.json. No freopen implementation was added to the guest provider.

Cordial MCP cannot exercise these APIs before client startup; the existing
standalone NDK/native harness is extended instead. Current host CTest passes
19 tests. Exact binary/header hashes and repeated native reports are recorded
in verification.json; earlier sections describe historical milestones.
