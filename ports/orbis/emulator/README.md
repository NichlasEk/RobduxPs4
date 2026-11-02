# Native runtime verification emulator

The mapping intersection candidate and its preserved rollback are documented
in [INTERVAL_VISIT.md](INTERVAL_VISIT.md). Its game-performance evidence must
be kept separate from the interval microbenchmark.

The latest verifier also includes the split-image DMA source-space fix documented
in [PARTIAL_IMAGE_DMA.md](PARTIAL_IMAGE_DMA.md), with identical-guest before/after
pixel evidence. Use its current hash and explicit local executable path.

The original e3ce810 AppImage remains untouched. Its file backend was observed
to lose read-only write errno, recursively remove nonempty directories via
rmdir, and report successful unlink for missing files. These are not valid
Android/Orbis POSIX results. The port tests retain EBADF, ENOTEMPTY and ENOENT;
no compatibility success stubs are added to bypass them.

fd-errors-e3ce810.patch is a separate GPL-2.0-or-later test-tool patch against
shadPS4 e3ce810f3a653f43ac64ebab63023de281a4103a. It checks write access and
propagates host write errors, uses atomic POSIX rmdir/unlink on POSIX hosts,
maps host ENOTEMPTY to the Orbis error value,
registers libkernel access and checks its requested mode using POSIX access,
and removes recursive directory removal from the Windows branch. Linux is
the validation target; Windows behavior is not verified. This patch does not
fix unrelated emulator stubs or prove physical PS4 behavior.

Apply it in a separate, complete checkout of that exact revision, initialize
its submodules, and configure/build:

    git apply /path/to/cordial/ports/orbis/emulator/fd-errors-e3ce810.patch
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_DISCORD_RPC=OFF -DENABLE_UPDATER=OFF -DENABLE_TESTS=OFF
    cmake --build build -j4

The current local checkout is ignored build/emulator-fd-source; its build is
build/emulator-fd-build. Sources/submodule commits were copied through separate
Git clones from the existing local source, with missing upstream blobs recovered
and checked against their exact Git SHA-1. Existing emulator repos are unchanged.
Use the explicit --emulator path for every probe; never replace an accepted
binary or relabel old reports as having used this test tool. Record binary and
patch hashes together with test outcomes in verification.json once measured.

The patch also supplies F_GETFD/F_SETFD/F_GETFL/F_SETFL for regular host-backed
files using actual host fcntl. It records the guest access mode because the host
stdio backend sometimes opens writable files with r+b. O_CLOEXEC and O_NONBLOCK
are applied at open. Append is controlled by the descriptor instead of fopen(a),
so clearing it changes subsequent writes. Three NIDs (fcntl, _fcntl and
sceKernelFcntl) register the POSIX and kernel-error entry points. Other commands,
non-host backends and non-regular descriptors fail with ENOTSUP; Windows control
is unsupported. This is not a socket/nonblocking or exec-inheritance proof.
The prior binary is retained as build/emulator-fd-build/shadps4-before-fcntl.

Permission entry points now use actual host chmod/fchmod, including open files
whose names have been removed. Host-backed stat and regular-file fstat copy mode,
size, allocation and timestamps from host stat/fstat instead of synthetic modes
and pathname-only descriptor metadata. IDs/link counts remain separate. Path
mutation is limited to host-backed mounts; other backends and Windows mutation
are unsupported. The pre-permission binary is retained as
build/emulator-fd-build/shadps4-before-chmod. See ../runtime/PERMISSIONS.md.

The identity extension uses host real/effective UID and parent PID on POSIX,
and changes the shared GLOBAL_PID source to host getpid so existing process-ID
validation remains coherent. It reuses the original getpid registration and
copies host UID/GID into host-backed stat/fstat. The Linux runner independently
matches identities against /proc for its own emulator child process. This model
does not assert hardware PS4 IDs or validate Windows identity behavior. The old
binary is retained as build/emulator-fd-build/shadps4-before-identity. No ownership
mutation API is added: the SDK fchown ENOSYS boundary remains explicit.

The lstat extension registers DRGXpDDh8Ng for libkernel/libScePosix and calls
host lstat on host-backed mounts. It does not use Exists/IsDirectory checks,
which would follow the final component and reject dangling symlinks. Metadata
conversion retains the existing device/inode/link-count limitations. A
case-insensitive path lookup exception for a file with a trailing slash now
becomes ENOTDIR instead of aborting the emulator. Other backends and Windows
lstat remain unsupported. The previous binary is retained as
build/emulator-fd-build/shadps4-before-lstat. Test fixtures are host symlinks;
physical PS4 filesystem behaviour and link creation are not verified.


## Native looper pipe/poll support

The cumulative patch additionally implements Linux host-backed pipe endpoints
and poll, including actual readiness, timeouts, nonblocking fcntl, HUP/EOF and
NVAL. The pipe endpoints are owned devices and close on destruction. Unsupported
backends/poll flags and Windows return ENOTSUP. This does not complete kqueue
read/write filters or prove socket polling, concurrent descriptor close/reuse,
guest SIGPIPE behavior, or physical PS4 behavior. See
[LOOPER.md](../runtime/LOOPER.md) for the native and Android fixtures, independent
controls and the prepatch executable retained locally for comparison.

## SDK formatted-output import

The cumulative patch registers POSIX writev's Z2aKdxzS4KE NID for libkernel and
libScePosix, routing it to the existing vector-write implementation. The native
SDK correction and its independent error checks are described in
[FORMATTED.md](../runtime/FORMATTED.md). The pre-alias executable remains locally
at build/emulator-fd-build/shadps4-before-writev-alias for a same-artifact control.
This registration does not assert complete writev semantics for every device.

## Removal path errors

Host path lookup exceptions in unlink/rmdir now return a mapped error; they no
longer terminate the emulator for a file used as an intermediate directory.
ENOTDIR is mapped explicitly. Null/empty path checks precede strlen. The previous
executable is retained as build/emulator-fd-build/shadps4-before-remove-path-errors.
See [REMOVE.md](../runtime/REMOVE.md) for the NDK tests and same-artifact control.

## Linux CPU clocks

PROF now uses CLOCK_PROCESS_CPUTIME_ID (user plus system CPU). getres handles
process/thread CPU clocks and returns EINVAL for unknown IDs instead of aborting.
The pre-change binary is retained as shadps4-before-clocks. The same final clock
probe fails there and passes with this patch. Windows is unchanged and unverified;
physical Orbis CPU semantics remain inferred. See ../runtime/CLOCKS.md.

## Kernel semaphore overflow and concurrent registry access

OrbisSem signal overflow now compares the increment against remaining capacity,
so INT_MAX + 1 cannot overflow before validation. Registry operations are locked;
lookups retain shared ownership across waits and deletion wakes in-flight waiters
before their retained object can be released. Create/delete no longer race the
slot vector while another thread signals or waits. The saved pre-change binary
is build/emulator-fd-build/shadps4-before-semaphore-overflow. The identical final
native overflow probe fails there. See ../runtime/SEMAPHORES.md for scope and
lifetime limits. No full native semaphore cancellation/timing claim is made.

DNS validation adds a Linux sceNetGetDnsInfo implementation returning configured
IPv4 server addresses and their count, plus real socket fcntl operations.
F_SETFL ignores the SDK creation-only O_CLOEXEC bit; it does
not change FD_CLOEXEC. See ../runtime/RESOLVER.md for independent controls, BSD
inference and remaining init/IPv6/SDK limitations. Prior binaries are retained
as shadps4-before-dns-info, -before-socket-fcntl and -before-resolver-flags.

Socket validation adds the libkernel getsockname/getpeername aliases, bounded
IPv4/IPv6 address conversion, zero-datagram sender output, signed ssize_t raw
send/sendto returns, BSD MSG_NOSIGNAL mapping and errno translation in SO_ERROR.
See ../runtime/SOCKETS.md. These are real Linux socket operations. Existing TCP
accept/message-vector paths and physical Orbis behavior are not certified here.
Saved controls: shadps4-before-sockets and shadps4-before-so-error.

## Descriptor ioctl

The cumulative patch translates four native ioctl words to actual Linux
FIONREAD/FIONBIO/FIOCLEX/FIONCLEX on host-backed descriptors. Datagram FIONREAD
is explicitly unsupported because Linux and BSD count differently. Non-socket
getsockopt returns ENOTSOCK rather than EBADF. Other device requests retain the
existing dispatch; Windows remains unsupported. See [IOCTL.md](../runtime/IOCTL.md).
The pre-change executable is retained as shadps4-before-ioctl.

## Poll flags and TCP half-close

BSD normal/band poll flags now map to actual host events, including BSD's
write-normal alias and its distinct write-band word. Raw shutdown now uses
the real underlying socket and network errno conversion instead of always
returning -1. The NDK fixture verifies readiness, TCP half-close with a reply
in the remaining direction, and native shutdown errors. See
[POLL.md](../runtime/POLL.md). The saved controls are shadps4-before-poll-flags
and shadps4-before-poll-shutdown. Windows and physical PS4 remain unverified.

## Unsupported socket types

The default sys_socketex branch returns EPROTONOSUPPORT instead of aborting.
The pinned SDK socket wrapper already retries unsupported creation flags using
a plain socket and actual fcntl operations; the resolver now reaches that
fallback. Readback, nonblocking EAGAIN and invalid-type failure are tested.
See [ADDRINFO.md](../runtime/ADDRINFO.md). The saved binary is
shadps4-before-socket-types; native creation bits are not silently accepted.

The TCP accept increment replaces IPv4-only temporary storage with
sockaddr_storage and the existing bounded IPv4/IPv6 conversion. Accepted
PosixSocket objects now initialize their type from the listener, including the
base and derived members; stream-specific MSG_WAITALL translation can therefore
use a defined type. The saved shadps4-before-accept is the failing control for
the final NDK TCP fixture. Guest flag clearing belongs to the Cordial adapter;
this emulator change does not certify BSD accept flag-inheritance semantics.

The memory-lock increment registers raw mlock/munlock and replaces the
sceKernelMlock success stub with real Linux locking. MemoryManager validates
committed guest ranges under its shared VM mutex before calling the host.
This avoids pinning PROT_NONE placeholders for guest holes. The descriptor
runner verifies 20 staged VmLck readbacks from the actual emulator PID.
shadps4-before-mlock fails readback 2; shadps4-before-lock-range fails readback 16.
These controls use identical final guest artifacts. See runtime/MLOCK.md for
scope, partial-failure handling and the emulator-specific observation mechanism.


The interface-lookup increment handles BSD SIOCGIFINDEX (0xc0206920) through
kernel_ioctl and posix_descriptor_ioctl on socket descriptors. Linux host
if_nametoindex supplies the index; a value wider than 16 bits fails explicitly.
Only the two-byte ifreq index field is changed. It neither configures interfaces
nor maps PS4 names to fabricated host identities. The native probe compares the
result against an independent host list staged by the runner. Physical PS4
acceptance of this request is not established by the emulator implementation.

The realpath increment makes lstat on /, /. and /.. reuse the existing virtual
root stat metadata. This is the emulator's mount-namespace root, not a host
mount. Host-backed lstat behavior is otherwise unchanged. The NDK realpath
fixture exposed this mismatch between the emulator's stat and lstat paths.


SIOCGIFCONF now routes to host getifaddrs with explicit BSD record encoding for
IPv4, IPv6 and Linux link addresses. It emits only complete records within the
caller's buffer and fails unsupported families. This supports independent
index-to-name adapter verification; no interface configuration is changed.
See ../runtime/INET.md for assumptions, the old-emulator failure and final
reference-list comparison. Physical Orbis support is still unverified.


The filesystem-statistics extension registers fstatfs/_fstatfs and translates
real host statvfs counters into the BSD statistics prefix. Regular files use
the open host descriptor; directories use their host pathname. Mount names,
filesystem type and activity counters remain unmodelled/zero. See
../runtime/STATVFS.md for the independent reference, ABI assumptions and limits.

## Unsigned SOPK immediate comparisons

`unsigned-sopk-e3ce810.patch` is an additional GPL-2.0-or-later shader-recompiler
patch for this verifier. Apply it after the runtime patch. It keeps unsigned
16-bit constants unsigned in S_CMPK_*_U32; the signed comparison path still sign
extends. GPU uniform tests exposed 65535 comparing as if the constant were
0xffffffff. Identical guest bytes fail before and pass after this correction.
The original binary is retained at
`build/emulator-fd-build/shadps4-before-unsigned-sopk`. Exact old/new hashes and
GPU run IDs are in verification.json `uniform_scalar_vector_types`.
The fix is also pushed to `NichlasEk/shadPS4` on `fix/unsigned-sopk-immediate`
(commit `f46f75a6`); that branch is based on newer fork main, not this verifier.
Neither the newer fork build nor physical PS4 execution is claimed here.

## Integer absolute-value lowering

Apply `integer-abs-lowering-e3ce810.patch` after the patches above. It avoids a
misrendering SAbs pattern on this verifier host using 32-bit shift/XOR/subtraction.
The unchanged guest's conditional-varying test fails before and passes after; see
`INTEGER_ABS.md` for isolation, explicit abs tests and limits. This is a separate
GPL-2.0-or-later emulator patch. Physical PS4 behavior is not established by it.

## IME password dialog correction

`ime-dialog-password-e3ce810.patch` adds PASSWORD masking to the existing
ImGui dialog, preserves the flag on moves, forces password dialogs to the
single-line masked editor, and removes plaintext/character-code logging.
The local emulator was rebuilt with it. Real Roblox opens the dialog twice
through NativeHelper; host typing and password masking still require the
interactive user check. This patch is separate from the port's JNI/IME adapter.

## Flat provoking vertex and front-face encoding

Apply `flat-provoking-vertex-e3ce810.patch` and
`front-face-encoding-e3ce810.patch` after the existing verifier patches.
Both are separate GPL-2.0-or-later emulator changes. Flat P0 must select the
provoking vertex rather than literal per-vertex array index0. Face encoding
must honor SPI_BARYC_CNTL bit24, including the shader cache equality key.
See ../graphics/POST_LOGIN.md for native pixel evidence and AMD documentation.
The newer public fork already implements the face encoding. Only the flat
change is ported to its `fix/flat-provoking-vertex` branch; that newer branch
has not been built/run here. Runtime evidence is from the patched old verifier.

## Read-only memory protection

`readonly-protection-e3ce810.patch` corrects overlapping read/write bit tests
in ProtectBytes and the file-backend protection callback. A read flag must not
request host write access, particularly for shared files opened O_RDONLY.
The full file_mapping_probe fails on the old verifier and passes after this
patch; see ../runtime/FILE_MAPPING.md. Apply after the existing runtime patches.

## GPU watcher range correction

`gpu-watch-mapped-ranges-e3ce810.patch` limits protection changes to live GPU
mappings after a readonly-file unmap assertion. A component test compiling the
real PageManager fails with EACCES before the patch and passes after it, preserving
the readonly file between GPU intervals. The corrected verifier passes the full
GPU suite with host core validation enabled. See [GPU_WATCH_RANGES.md](GPU_WATCH_RANGES.md)
for the prior shutdown failure, rollback, verification scope and public fork commit.

## Opt-in native interpolation diagnostic

`native-interpolation-diagnostic.patch` adds the exact opt-in environment value
`ROBDUX_NATIVE_INTERPOLATION=1`. It selects the existing ordinary interpolation
path by disabling the manual and explicit-per-vertex profile capabilities.
It logs `DIAGNOSTIC: native interpolation override active`. This is a diagnostic
switch, not a general NVIDIA compatibility fix. Use a new isolated profile and
empty shader cache for each comparison; do not share caches across settings.

The local diagnostic executable is
`build/emulator-fd-build/shadps4-interpolation-diagnostic`; the accepted
`build/emulator-fd-build/shadps4` was not overwritten. The candidate was linked
from the existing objects with only the pipeline-cache translation unit replaced
by a private diagnostic copy. The original source checkout was left unchanged.

SHA256 baseline: `63cd409b93772b2305781bdaab43b3643a5a79021b5da2c45355eefd053e4911`.
SHA256 candidate: `32dce0b45d90225cc3031ad8a08225a128c65621d471efdbdb1cbfd0913224d8`.
Native integer_vertex_probe passes with baseline (run-zpuncfjq) and override
(run-e088lifb), including18816 analytic derivative/coverage pixels. Both clean
up after PASS. The real-client override run still visibly exhibits world-text
stripes; do not promote this diagnostic to a rendering fix.
