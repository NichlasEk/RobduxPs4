# Bionic stdio boundary

The new provider exports 22 non-formatting stdio functions and the three
pointer-valued stdin/stdout/stderr data symbols. It is merged into libc only by
the real-client and stdio diagnostics; the existing base-provider inventory is
unchanged. The compiled `stdio_probe --symbols` inventory has 25 exports, 24 of
which match this client's imports. Names do not establish full compatibility.

Android API 23+ x86-64 declares FILE as opaque. The adapter keeps streams as
native SDK FILE handles and forwards operations through the owning libc; it
does not copy an Android FILE structure. Pointer slots, rather than FILE objects,
are exported for the three data symbols. Seek offsets, long and size_t are
asserted 64-bit. `fdopen` transfers descriptor ownership to the resulting stream.
Formatted printing/scanning, wide stdio and fpos_t are not exported. In particular,
Android binary128 long double must not be forwarded to Orbis extended80 varargs.

Each wrapper preserves native errno and translates reported errors to the guest
thread's Bionic errno cell. The pinned SDK's __towrite sets the stream error flag
but omits errno when fwrite is attempted on a read-only stream. That failure was
measured as count 0, error flag 1, errno 0. The adapter supplies EBADF from the
SDK's audited F_NOWR flag, or EIO for an otherwise unexplained write failure. This
private native flag read is restricted to the existing audited libc.a hash gate;
it is not an Android FILE-layout dependency. General stdio conformance, all error
conditions and simultaneous operations on shared streams remain unverified.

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

The current native client diagnostic gets past stderr and refuses
AMEDIAFORMAT_KEY_I_FRAME_INTERVAL during relocation. Constructors, JNI_OnLoad,
login and gameplay have not run.
