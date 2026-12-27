# Orbis bring-up

For the PS4 runtime, see [installation and DualShock 4 controls](installer/README.md)
and the [physical controller trials](../../EXPERIMENT.md). The sections below
also cover earlier standalone probes.

This directory starts a native PS4 port of Cordial. It builds standalone memory,
JNI, Android ELF-loader, TLS and guest mutex probes with OpenOrbis. The standalone
client also reaches sign-in and renders some experiences in the patched shadPS4
verifier; performance and correctness are not yet playable acceptance.
No Roblox binary, APK or account data is included.

The fork starts at Cordial `cf8aa92fe0055e652ff0aa8dc01d146979d20d6b`
(`0.34.0`). The Linux Cargo workspace remains unchanged. Read [the handoff](../../HANDOFF.md)
for the latest observed results and exact remaining blockers.

## Build

Run commands from the Cordial checkout. Clang, LLD, CMake, Ninja and Rust are
needed. Rust compiles a small host-side helper which reuses `patches/apply.rs`;
the Orbis executables themselves currently contain C/C++ only.

Host controls (the optional ELF inspector test needs Python `pyelftools`):

```sh
cmake -S ports/orbis -B build/orbis-loader-host -G Ninja \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCORDIAL_LINKER_AUDIT=ON -DPython3_EXECUTABLE=/usr/bin/python3
cmake --build build/orbis-loader-host -j 4
ctest --test-dir build/orbis-loader-host --output-on-failure
```

Orbis, with the installed OpenOrbis SDK and a PS4 build of zlib:

```sh
cmake -S ports/orbis -B build/orbis-loader -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=openorbis.cmake \
  -DOO_PS4_TOOLCHAIN=/opt/openorbis/OpenOrbis/PS4Toolchain \
  -DCORDIAL_LINKER_AUDIT=ON \
  -DZLIB_INCLUDE_DIR=/opt/pacbrew/ps4/openorbis/usr/include \
  -DZLIB_LIBRARY=/opt/pacbrew/ps4/openorbis/usr/lib/libz.a
cmake --build build/orbis-loader -j 4
```

For an opt-in optimised candidate, configure a **separate** build directory with
`-DCMAKE_BUILD_TYPE=RelWithDebInfo`, then pass that directory to the runner's
`--build-dir`. Keep the original build for comparison. See
[runtime/OPTIMIZED_NATIVE.md](runtime/OPTIMIZED_NATIVE.md) for native ABI checks
and the remaining gameplay/performance limits.

The guest mutex fixture also requires an Android NDK sysroot (headers only).
Set `-DCORDIAL_ANDROID_SYSROOT=/path/to/ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot`
if it is not under `/opt/android-ndk`. The fixture uses the real Android pthread
layout and errno definitions. It disables stack protection only for this own
minimal guest, which has no libc stack-canary runtime; no Roblox binary is changed.

The zlib paths are local dependency locations, not downloaded or vendored inputs.
Do not substitute a Linux `libz.a`. Without `CORDIAL_LINKER_AUDIT`, only the VM
and JNI probes build and zlib is not needed. Upstream submodules stay pristine;
patched overlays are created inside the build directory.

| Output under `build/orbis-loader` | What it exercises |
|---|---|
| `vm_probe/eboot.bin` | 16 KiB allocation, bounds checking, RX protection, own x86-64 function |
| `jni_probe/eboot.bin` | Cordial's pinned libjnivm: strings, arrays, local references |
| `linker/loader_probe/eboot.bin` | Bionic loader initialisation, symbols, missing-symbol errors, synthetic ELF |
| `linker/libcordial_guest.so` | Own Android x86-64 ELF with RELR and an ELF constructor |
| `linker/mutex_probe/eboot.bin` | Android NDK synchronisation, keys, guest-created threads and ABI checks |
| `linker/tls_probe/eboot.bin` | Missing runtime/native TLS rejection, emulated TLS values/alignment, thread isolation and reload |
| `linker/libcordial_tls_{emulated,native}.so` | Same C fixture compiled with explicit emulated/native TLS |

These are diagnostic eboots, not installable PKGs. The ELF test needs
`libcordial_guest.so` next to its eboot. Logs are written to
`/data/cordial-{vm,jni,loader,tls,mutex}-probe.log` in the guest. The TLS probe needs both
TLS fixture libraries beside its eboot; never stage the link-stubs directory.

## Emulator check

```sh
python3 ports/orbis/run-emulator.py \
  --emulator /path/to/shadps4 \
  --build-dir build/orbis-loader
```

The runner uses `xvfb-run` by default, creates fresh profiles under the build directory,
copies the SDK's sample support modules, and reads guest-written test results.
Use `--probe loader_probe` to repeat only the loader test. Its JSON records binary
hashes, the emulator hash, guest result, and whether cleanup was requested.

For performance measurements, the optional [isolated GPU display](graphics/GPU_DISPLAY.md)
provides a hardware-accelerated Xwayland route with its own lifecycle and evidence.
The ordinary runner still defaults to Xvfb.

The tested shadPS4 revision can show a fatal-error dialogue even for guest
`exit(0)`. A passing test therefore requires both its PASS marker and the
emulator's explicit guest exit-zero record; the runner then terminates its own
process group. Emulator process termination is reported separately. No emulator
result establishes physical-console support.

## Port boundary and limitations

The source of the loader's host `mmap`, `fstat` and `fcntl` calls is redirected
only in the Orbis build. Private file maps are copied into complete 16 KiB
anonymous pages, with errors propagated for short reads or unsupported modes.
This is a loader-specific contract, not a general implementation of Android's
memory API. `MAP_SHARED` and unaligned file offsets are refused.

The installed SDK declares a 32-bit `mode_t` in `struct stat`; Orbis's kernel
layout uses 16 bits. `io.c` converts the kernel layout explicitly so the loader
gets the actual file size and inode, rather than reading the next field. The
layout is cross-checked against [shadPS4's pinned declaration](https://github.com/shadps4-emu/shadPS4/blob/e3ce810f3a653f43ac64ebab63023de281a4103a/src/core/libraries/kernel/file_system.h).

The fixture has 16 KiB-compatible segments, a DT_NEEDED imported callback and
constructor-driven dlsym reentry. Separate fixtures exercise emulated guest TLS
and rejection of native ELF TLS. These are not
evidence that the current Roblox ELF has a compatible layout. Sharing a host page
between differently protected Android segments, executable-memory policy on real
hardware, native ELF TLS, nested constructor loads and broader Android/Bionic ABI conversions
remain separate gates. The simple VM API in `vm.c` is not yet the loader's full
address-space manager.

The probes deliberately avoid GTK, D-Bus and the Rust runtime, but those
dependencies have not been removed from Cordial's application. JNI framework
classes, graphics/WSI, input, audio, networking and authentication still need an
Orbis implementation. The Android binary stays unmodified.

These probes use their own runner because Cordial's development MCP requires a
running Linux client; it cannot exercise pre-client Orbis code. The desktop
architecture decisions remain in force for the desktop. The rationale for this
additional build is recorded in [the port decision](DESIGN.md).

## Imported callback and recursive lock verification

The virtual dependency is deliberately absent for the first dlopen, which must
report libcordial_probe.so missing. After registration, the guest constructor
calls its imported callback; that callback re-enters dlsym while dlopen holds the
loader lock. Both the constructor result and exactly one callback are checked.
The link-time stub is never staged beside the guest.

Orbis uses an explicitly initialized recursive kernel mutex. Scoped lock and
unlock failures abort instead of allowing a false positive. With those checks
alone the old default mutex aborted in run-fdksu1_t. The corrected build passes in
`build/orbis-loader/emulator-runs/run-darqhn_y/results.json`; all four host CTests
also pass. That original check tested same-thread reentry; the newer concurrent
open/close check below extends it. Nested constructor-driven dlopen is untested.

Native guest ELF TLS handling remains disabled upstream. The standalone build
now rejects any PT_TLS program header before loading executable segments.

The TLS probe links LLVM compiler-rt's emulated TLS runtime and publishes its
entry point through a virtual DT_NEEDED library. It checks initialised and zero
values, 64-byte alignment, four simultaneous first-access workers with distinct live addresses and 1,000
update rounds per thread, plus two successive workers while main retains its
own values, and a clean value after unloading/reloading the guest. Concurrent
dlsym and per-thread dlerror isolation are also checked. C++ thread-local
destructors and allocation reclamation have not been validated. This is a probe
runtime, not integration into the Rust client. Source and licence are under
`third_party/compiler-rt/` in this directory.

## Inspecting an Android library

`python3 ports/orbis/inspect-android.py /path/to/libroblox.so` reads ELF metadata
without executing it. Requires pyelftools (tested 0.33). Exit 0 means only the
layout checks passed, 1 means a layout blocker, and 2 means inspection failed.
It reports imports and dynamic tags; numeric relocation counts cover standard
relocation sections only, not Android packed relocations or RELR decoding.

To obtain a signed client locally, use Cordial's existing downloader:

```sh
cargo run --release --locked -p cordial-update --example fetch_probe -- build/roblox-input
```

The first downloaded build was 2.742.1059 (3222), signature-verified by that tool.
Its x86-64 library passes these layout checks and has no PT_TLS, but needs 576
imports across ten libraries. This does not establish runtime compatibility.
See [the measured client requirements](CLIENT-PREFLIGHT.md). Keep downloaded
archives and extracted libraries under ignored build/; none are shipped here.

The client uses DT_ANDROID_RELA. The own `libcordial_guest_android.so` fixture
covers that encoding independently of the RELR fixture. Run it with:

```sh
python3 ports/orbis/run-emulator.py --probe loader_probe --loader-fixture android \
  --emulator /path/to/shadps4
```

## Bionic pthread adapter

`runtime/mutex.cpp` implements the private x86-64 Bionic mutex/attribute calls
used by `mutex_probe`. Guest objects key a host-side table; no native pointer is
stored inside their 4-byte-aligned storage. Static normal/recursive/errorcheck
initialisers are resolved lazily with synchronised table creation. Type numbers
and returned errors are translated explicitly. Process-shared initialisers and
unsupported attributes are refused. Matching object sizes is not ABI compatibility.

The NDK-compiled guest tests trylock busy, recursive acquisition, EDEADLK/EPERM,
wrong-owner unlock, explicit attributes, adjacent canaries and four simultaneous
workers incrementing a counter 4,000 times. This covers concurrent first use of
a separate static mutex. The fixture explicitly destroys all guest mutexes before
unload. General DSO-unload cleanup, robust/process-shared/timed mutexes,
thread creation/attributes and the rest of Bionic pthread remain work.
The adapter is only registered in this probe; it is not a complete libc provider.

The same guest tests 48-byte, 4-byte-aligned Bionic conditions: wait/signal,
broadcast to four waiters, mutex ownership after wakeup, busy destruction and
adjacent canaries. Condition attributes accept CLOCK_REALTIME and CLOCK_MONOTONIC;
process-shared conditions are refused. Absolute timed waits use the native POSIX
entry point, retaining the mutex on timeout and translating Orbis ETIMEDOUT to
Android's 110. Invalid nanoseconds are rejected before waiting.

Orbis's monotonic clock ID is 4, against Android's 1. The condition-attribute
bridge maps this explicitly. The SDK's incomplete void() declaration for
scePthreadCondattrSetclock is corrected locally via a typed symbol alias. The
ABI is cross-checked against the [pinned shadPS4 condition implementation](https://github.com/shadps4-emu/shadPS4/blob/e3ce810f3a653f43ac64ebab63023de281a4103a/src/core/libraries/kernel/threads/condvar.cpp)
and [clock identifiers](https://github.com/shadps4-emu/shadPS4/blob/e3ce810f3a653f43ac64ebab63023de281a4103a/src/core/libraries/kernel/time.h),
and exercised in the emulator. Physical-console validation is still absent.

The test's clock reader is a probe-only callback, not a guest clock_gettime
implementation. Both clock domains must reach a 20 ms deadline without returning
early, and timed workers must wake successfully on broadcast before a three-second
deadline. A host-only negative control deliberately used realtime for the
monotonic condition and failed with `FAIL condition deadlines 6`; source and log
are under ignored build/condition-wrong-clock*. No control code is shipped.
Thread cancellation and arbitrary DSO-unload cleanup are not implemented.

The probe also exports pthread_once and the four pthread key functions. Guest
key IDs are separate from native key IDs, monotonically allocated and checked
on use/deletion. Native thread exit invokes the guest destructor; deletion does
not invoke it. The once bridge uses Bionic's four-byte 0/1/2 control with acquire/
release publication and bounded sleeps while another caller initialises it.
It does not support an initialiser that throws, exits or is cancelled.

Four synchronised workers each call once 100 times, check published data, set
independent key values, then exit. The guest destructor verifies its key was
cleared, re-arms it once and runs again: eight destructor calls in total. Main's
key value remains separate. Double deletion and use of a deleted key are refused.
The host negative control removes the destructor from native key creation and
fails `FAIL key cleanup 1`; its files remain under build/keys-no-destructor*.

The earlier synchronisation/key phases use host-created workers. A later phase
now creates workers entirely through guest pthread calls, as described below.
Every guest key is deleted and every worker joined before library unload; no
complete Android pthread implementation or Roblox integration is claimed.

## Guest-created threads

`runtime/thread.cpp` bridges joinable pthread_create/join/self/equal/exit and
thread attribute init/destroy/setstacksize/getstacksize/getstack/setdetachstate,
plus pthread_getattr_np. Native attribute objects live in a separate table;
Bionic's 56-byte object is never passed to a host API. Opaque thread IDs retain
their 64-bit native value so self/equal/join agree. Native error conversion is
shared with synchronisation in `runtime/error.h`.

The NDK guest creates four threads with increasing stack requests (512 KiB,
768 KiB, 1 MiB, 1.25 MiB), and a fifth with default attributes. It destroys the
creation attributes before releasing the workers, reads back each live stack,
checks a local address lies inside it, verifies self/equal and attribute
canaries, joins return values, and counts five key destructors. One worker uses
pthread_exit rather than returning. Destroyed attributes and invalid stack sizes
are refused. Detached state returns Android ENOTSUP; detached lifetime and DSO
unload are not handled yet.

Readback must expose the actual allocation, which can exceed the request. The
pinned [shadPS4 thread implementation](https://github.com/shadps4-emu/shadPS4/blob/e3ce810f3a653f43ac64ebab63023de281a4103a/src/core/libraries/kernel/threads/pthread.cpp)
adds 128 KiB for HLE; the guest measured 131,072 extra bytes. The original exact-
size assertion failed with code 112; it was a test assumption, not a reason to
alter returned sizes. The revised test requires sufficient stack space and
increasing allocations. A host control ignoring creation attributes fails code
11, showing that accepting extra space does not mask ignored attributes.

Of the downloaded client's 44 pthread import names, 39 are now registered in
this probe. Name coverage is not complete semantic support: detach state, for
example, is explicitly refused. Still missing are attr_setschedparam, detach,
getschedparam, setschedparam and sigmask.
All numbers refer to the inspected build and synthetic provider, not client
execution on Orbis.

## Read/write locks and thread names

`runtime/rwlock.cpp` bridges private, default-attribute Bionic read/write locks
through a native-object table. The NDK fixture asserts a 56-byte object with
4-byte alignment. It exercises explicit/default-attribute initialisation and
lazy static initialisation, recursive read acquisition before writer contention,
two additional simultaneous readers, exclusive writer access, busy trylocks,
busy destruction, canaries and cleanup. In-flight operations and held locks
prevent native storage from being destroyed. Non-default/shared attributes are
refused; timed locks, cancellation and reader/writer fairness are not validated.

The thread bridge also supports setname_np/getname_np. Android's 15-byte name
limit is enforced without truncation, using Rename (which returns errors) rather
than Orbis's void SetName entry point. A zeroed 33-byte native readback buffer
isolates the kernel's up-to-32-byte write from Android's 16-byte buffer. Native
names too long for Android are refused with ERANGE without changing guest bytes.

The combined fixture now targets Android API 26 with GNU declarations so it uses
the NDK declaration of pthread_getname_np. Parent-to-child renaming, self-renaming,
long-name refusal, short output buffers and surrounding canaries are checked.
An Orbis-only probe callback creates a real 32-byte native name, and the guest
verifies refusal without output mutation before restoring its valid name. Linux
cannot create that native name, so the explicit long-native-name case runs only
in Orbis; the remaining name tests run on both platforms.

Negative host controls replace write acquisition with read acquisition and
replace name setting with a no-op. They fail `FAIL guest rwlock 8` and
`FAIL guest thread creation 121`, respectively; build/rwlock-writer-is-reader.log
and build/thread-name-noop.log retain the results. Control binaries and altered
source stay under ignored build/. Tests reject lost exclusivity and false success.

## Concurrent library lifetime

The loader probe now runs 16 rounds of four threads, each holding two references
from dlopen. The constructor must run exactly once per round. Closing one
reference must leave callable code and initialised state behind; the destructor
must run exactly once after all remaining references close. Both RELR and Android
packed relocation fixtures run this check. The fixture is our own code.

This failed on the pinned shadPS4 before patch 0005: eight copies of one DSO were
loaded in round zero (run-4vafiis4). Its regular-file fstat leaves device/inode
zero, so upstream Bionic cannot identify an existing load. The Orbis overlay
now falls back to exact absolute-path identity only when these IDs are missing,
with matching stored IDs and zero file offset. It excludes force-load and
caller-supplied descriptors. It does not canonicalise aliases; symlink/hardlink
identity and replacement of files lacking IDs are unverified. See
[the pinned fstat implementation](https://github.com/shadps4-emu/shadPS4/blob/e3ce810f3a653f43ac64ebab63023de281a4103a/src/core/libraries/kernel/file_system.cpp#L789).
Physical-console behaviour remains untested.

The negative host control omits the final close and fails with
`FAIL concurrent lifecycle round=0 constructors=1 destructors=0` in
build/lifecycle-leaked-reference.log. This verifies that an unload leak is caught,
not just that guest functions return 42. The development MCP cannot exercise
this pre-client Orbis loader; the standalone probe remains the appropriate gate.

## Shared runtime providers and coverage

`runtime/providers.cpp` is the reusable binding table for the implemented pthread
adapters and the first seven libm operations: ceilf, floorf, frexp, frexpf, modf,
modff and round. The mutex probe now consumes these tables. Its own NDK guest
imports libm.so and calls all seven operations with builtin substitution disabled.
It checks rounding, pointer-output canaries, signed zero, NaN and infinity.
The NDK link-time libm is never staged or executed. A wrong-floor control fails
`FAIL math provider 1`; unsupported powl stays unresolved.

These functions avoid the missing guest errno conversion path. Other operations,
floating-environment flags/modes and subnormal behaviour remain separate work.
Android x86-64 long double uses binary128; Orbis uses extended80. In particular,
client imports fmal and powl cannot safely use the native functions directly.

Generate a fresh name-coverage report from the actual compiled tables:

```sh
python3 ports/orbis/provider-coverage.py build/roblox-input/preflight.json \
  --provider build/orbis-loader-host/linker/mutex_probe \
  > build/roblox-input/provider-coverage.json
```

For the inspected client this now matches 126 of 576 unique imports, with 450 missing. This is not a percentage of game compatibility.
Some exported pthread operations intentionally refuse unsupported states. The
shared pthread table is intended for libc.so; the probe still exposes it under
its synthetic libcordial_mutex.so dependency with two private test callbacks.
No Roblox constructors or JNI_OnLoad have run. Metadata and local executable
hashes identify the coverage inputs; the input ELF is not opened by this script.

## Guest errno and log errors

`runtime/errno.cpp` provides a stable zero-initialised cell for each thread using
our existing once/key bridge, with a native thread-exit destructor. It preserves
native errno on access, keeping guest writes separate from the SDK and loader.
`libc_symbols()` combines this entry with the pthread table. Allocation/setup
failure aborts because __errno cannot return a failure code or a shared cell.

The original log/logf adapters injected EDOM/ERANGE. That policy was incorrect
for the inspected Bionic implementations and has been removed. All fourteen
logarithm/inverse-domain/remainder wrappers now preserve guest/native errno,
report native floating-point exceptions and use scoped gradual underflow.
See [runtime/MATH-POLICY.md](runtime/MATH-POLICY.md) for the source audit and tests.

The NDK fixture tests four concurrent first accesses with distinct live cells,
stable pointers and separate sentinels. The original native-cell alias control
remains valid. The historical omitted-errno control (build/log-no-errno.log)
is superseded: preserving errno is now explicitly required, and injecting the
old EDOM policy fails the current test. Those older results do not establish
Android errno behavior.

A wider emulator run also exposed an intermittent crash in the unchanged TLS
probe (run-pdlmrkjw), resolving to an allocator integrity check in __bin_chunk.
A retry passed (run-e0zye5dd). The subsequent investigation below reproduced
and corrected missing allocator locking; the original failure remains recorded.

## Native threads and the SDK allocator

The native PS4 thread API does not initialise musl's private thread registry.
The TLS probe measured four simultaneously live native threads while the fourth
word of __libc (`threads_minus_1`) remained zero. In this installed SDK, allocator
locks and __lock skip locking when that field is zero. This explains why a
passing one-off TLS test was insufficient: concurrent allocation could corrupt
the heap. The new stress phase reproduces a crash without the correction.

`runtime/libc_threads.c` enables internal locking before main and leaves it
active for the process lifetime. It is linked into every Orbis probe. The value
one is a permanent locking sentinel, not a count of live native threads. The
other private fields are unchanged. This does not establish complete stdio,
musl pthread or C++ thread-local destructor support.

Because the bootstrap touches a private ABI, CMake refuses any libc.a whose
SHA-256 differs from the audited archive recorded in verification.json. Replacing
or updating the SDK therefore requires auditing this layout and behaviour again.
The SDK linker script does not collect priority-suffixed constructor sections;
the bootstrap deliberately uses the ordinary .init_array section.

The TLS probe checks the live locking flag and stresses four workers across 64
rounds, with eight live blocks each: calloc zero checks, variable sizes, realloc
preservation and free (2,048 allocation/reallocation/free cycles per run). The
unfixed control crashed in run-1k3f4krj; the corrected run-mzmqig5m passed. Final
reports record repeated tests of the exact final binary. A separate changed-SDK
control fails configuration before applying the bootstrap. These are emulator
and host results, not physical-console or Roblox gameplay evidence.

## Logarithm bases and inverse trigonometry

The shared math provider now also exports log2/log2f/log10/log10f and
asin/asinf/acos/acosf. `math_wrappers.inc` drives declarations, definitions and
bindings, preventing separate symbol lists from drifting. Wrappers preserve
both errno values even for domain errors and poles. The original errno-setting
policy was corrected after the source audit in runtime/MATH-POLICY.md.

The NDK guest checks distinct log bases, normal inverse-trig values, exact
endpoints and immediately adjacent representable values, infinities, NaN and
negative zero through actual ELF imports. Each of four errno workers runs both
float and double checks. Numeric tolerances are 2e-6 and 1e-12 respectively;
this does not claim bit-identical Android libm results. New native checks cover
domain/pole flags and selected subnormal values; exhaustive rounding, signaling
NaNs and general subnormal accuracy remain unverified.

The endpoint-rejection control fails worker code 48; substituting natural log
for log2 fails code 45 (build/math-reject-endpoints.log and
build/math-wrong-log-base.log). The pre-client Orbis probe is necessary because
Cordial's desktop MCP cannot exercise this platform boundary.

## Remainders and quotient output

The provider adds fmod/fmodf/remainderf/remquof. fmod uses a truncated quotient;
remainder/remquo choose the nearest integer quotient, with ties to even. Wrappers
preserve native and guest errno, including infinite numerators and zero
denominators. Invalid inputs still produce NaN and the native exception flag.
Finite values modulo infinity remain valid; quiet NaN propagates.

The NDK fixture checks signs, ties, negative zero, NaN/infinity and invalid cases.
remquof writes a native four-byte int: tests check canaries, sign, and at least
three low quotient magnitude bits, rather than requiring a full quotient. The
same tests execute in four independent guest errno workers. Wrong rounding fails
worker 206; reversed quotient sign fails worker 223. Current probes additionally
check invalid-operation flags and minimum subnormal bit patterns. Exhaustive
rounding and subnormal behaviour remain unverified.

Evidence for unchanged binaries may be retained in verification.json under
unchanged_probe_reports. Each entry selects only that probe from its earlier
multi-probe report; its eboot and fixture hashes must still match. This avoids
rerunning unrelated binaries when only a runtime provider probe changes.

## libc memory and checked buffers

The shared libc table now provides 22 memory/string/search/sort operations and
nine checked-buffer entry points. The NDK fixture links against libc.so and
libm.so and resolves both through the real reusable provider tables. Only four
private test callbacks remain under libcordial_mutex.so. NDK link-time libraries
are never staged into the runtime.

Memory tests include overlapping moves, unsigned comparisons, padding/truncation,
search misses and return pointers, callbacks through qsort/bsearch, and canaries.
Checked operations enforce destination bounds and, for strncpy_chk2, source
bounds. A bounded strchr match is allowed before the source terminator. Valid
cases run on host and Orbis; nine invalid host subprocess cases must abort.
A no-bounds control is rejected; a false-equal memcmp fails the semantic test.

The optional real-client diagnostic can be run explicitly:

```sh
python3 ports/orbis/run-emulator.py --probe client_probe \
  --client-library build/roblox-input/libroblox.so --emulator /path/to/shadps4
```

With optional native graphics configured, it now reaches an unresolved AMediaCodec_delete function
after registering the bounded native EGL and GLES tables alongside the other providers. Without
that option, and on host, it still refuses libGLESv2.so. Its PASS reports correct refusal,
not a loaded client. The loader has not run Roblox constructors or JNI_OnLoad.
No client file is staged unless this explicit option is supplied. The input's hash is
recorded; its bytes remain local under ignored build directories.

## Android assets and configuration

`android_probe` loads an NDK-built guest against 15 Android exports. The generated
`cordial-assets.apk` contains only our own test data, including deliberately bad
CRC metadata. Tests cover stored/deflated/empty assets, path rejection, CRC,
stored descriptors surviving asset closure, independent configuration snapshots,
locale canaries and four workers doing 32 reads each. All ten host CTests pass;
Orbis reports are recorded in verification.json. Removing the explicit CRC check
fails the guest test: upstream ziparchive itself disables CRC checking.

Install an immutable APK by absolute path with `android_open_apk` before guest
startup and set dimensions in dp plus the two-byte language/country. Its archive
is process-owned; assets own their extracted buffers. Stored descriptors reopen
the APK and verify their requested bytes before transferring descriptor ownership
to the caller. Compressed assets refuse descriptor access. Reads are serialized
at the archive boundary. Java object validation and client JNI startup remain
unimplemented. The synthetic fixtures are supplemented by the explicit real-APK readback audit below.

Overlay patch 0006 maps readonly ZIP metadata as a private 16 KiB snapshot;
shared writable mappings are still rejected. The emulator's `dup` is a stub;
its success-looking zero was detected by descriptor readback, not accepted.

For combined name inventory use both host provider probes:

```sh
python3 ports/orbis/provider-coverage.py build/roblox-input/preflight.json \
  --provider build/orbis-loader-host/linker/mutex_probe \
  --provider build/orbis-loader-host/linker/android_probe
```

## Android logging

`log_probe` loads a real NDK guest against five liblog exports. Integer, double,
string and va_list formats are checked by exact output readback. Four native
threads each write 32 records; every record must occur exactly once. Invalid fd
writes fail. Two host fatal tests verify exact assertion output followed by
SIGABRT. Negative controls remove output and remove abort; both are detected.
Orbis nonfatal output passes; Orbis fatal behavior still needs validation.

The logger writes bounded records to a caller-owned descriptor, serializes
records, and retains buffer/priority ids. No Android logd filtering is claimed.
Android binary128 long-double formatting cannot use native Orbis vsnprintf;
only the tested common scalar formats are currently supported. Include
`--provider build/orbis-loader-host/linker/log_probe` in combined inventories.
The desktop MCP cannot exercise these pre-client Orbis runtime boundaries.

## Existing Bionic libdl

`linker::init()` already installs libdl. `dl_probe` checks that inventory addresses
match those actually registered, then calls six client-used entries through an
NDK guest: open/close/error, symbol lookup, address information and program-header
iteration. The test includes RTLD_NEXT caller identity, an earlier decoy symbol,
canaries, callback layout, recursive lookup and early-stop return values.
Replacing the registered dlsym with a caller-less wrapper fails case 4. Thirteen
host tests and the Orbis dl probe pass. Add `--provider
build/orbis-loader-host/linker/dl_probe` to inventories. These six functions were
already present in the loader; the count increase corrects an inventory omission.

## Optional real APK asset audit

```sh
python3 ports/orbis/run-emulator.py --emulator /path/to/shadPS4 \
  --probe asset_audit --client-apk build/roblox-input/candidate-0.apk
```

This stages only the explicitly supplied APK in the ignored build directory.
Python independently reads its assets and creates a length/CRC manifest. An NDK
ELF then opens every entry through the Android provider and computes a separate
bitwise CRC over the guest-visible buffer. Staged APK/manifest hashes are recorded.
All 596 real assets (87,090,374 uncompressed bytes) pass on host and Orbis; see
verification.json for the exact input and report. No Roblox code is executed.

The own-data CTest also checks binary/UTF-8/empty resources and requires failures
for incorrect manifest CRC, length and missing resource names. Fourteen host
tests pass. Actual files and names stay local; only aggregate evidence is committed.

## Media format metadata

Nine AMediaFormat functions support int32, float, string and copied binary buffers.
The NDK guest tests missing/wrong-type reads, preserved outputs, int32 boundaries,
input ownership, type replacement, empty buffers, independent formats and output
canaries. Description text is human-readable, not an Android byte-for-byte format.
Host and Orbis tests pass. Negative type/copy controls fail the expected cases.
No AMediaCodec entry points are exported; decoding and encoding remain unported.
Add `--provider build/orbis-loader-host/linker/media_probe` to the inventory command.

The client diagnostic follows upstream's EMPTY_LIBRARIES policy for OpenMAXAL:
an empty dependency with failed xaCreateEngine lookup. It does not simulate a
working media engine. That milestone stopped at libGLESv2.so; the optional
native graphics integration below advances the Orbis refusal to libEGL.so.
Fifteen host CTests pass; no client startup or physical-console result exists.

## Existing PS4 graphics reuse

The user's 97 GitHub repositories were inventoried. The primary graphics
candidate is their existing PS4GL/custom Vulkan/OpenGNM/PSBC stack, not a new
software renderer. See [graphics/REUSE.md](graphics/REUSE.md) for candidate repos,
exact source provenance, the 13 GL/17 EGL interface gaps and validation scope.

The first optional integration reuses ScummVM's MIT shader wrapper and pinned
native glslang build. Our GLES100 pair compiles/links on host and Orbis, preserves
attribute bindings, rejects invalid inputs and survives compiler reinitialization.
Sixteen host tests pass with this option enabled. The subsequent GPU fixture and
shared native client provider are described below. The bounded EGL lifecycle is described below.

## Android GLES GPU fixture

With the optional reused graphics dependencies available, `--probe gl_probe`
loads an NDK guest and exercises real runtime shader compilation, VBO drawing,
texture framebuffer creation and synchronous pixel readback through PS4GL and
the native Vulkan/OpenGNM/PSBC stack. Two frames verify changing triangle colors,
background pixels and canaries; no-draw and stale-color controls both fail.
The runner explicitly enables precise GPU readback in the pinned emulator.
See [graphics/REUSE.md](graphics/REUSE.md) and verification.json for exact scope
and dependency hashes. This is emulator GPU evidence, not a physical-console,
EGL or Roblox rendering result. Sixteen host tests remain passing.

The optional Orbis build shares the 135-entry native GL table between the GPU
fixture and the real-client diagnostic. Both initialise the same graphics owner.
The current client diagnostic registers EGL and an OpenSLES dependency, then refuses AMediaCodec_delete; explicitly missing renderbuffer
entry points remain unresolved. Disabling native GLES registration restores the
libGLESv2.so refusal. Export names do not imply complete GLES semantics, and this
dependency progress is not client startup. Host diagnostics have no native GPU
provider and continue to stop at libGLESv2.so.

## Native EGL lifecycle

`--probe egl_probe` exercises the real display/context owner from an NDK guest,
including config selection, dynamic GL lookup/call, FBO pixels, two native window
presentations, deferred destruction and fresh-context state. Two final emulator
runs pass; omitted-presentation and omitted-reset controls fail. Wrong-thread
calls are refused and error slots are isolated. See [graphics/EGL.md](graphics/EGL.md)
for exact scope and remaining gaps: one owner/context/window, no pbuffer/shared
contexts/ES3. The subsequent [JNI Surface/window bridge](runtime/WINDOW.md)
connects native-window ownership and geometry to this EGL owner; its standalone
fixture renders through two complete EGL cycles. The native client diagnostic
now stops at glBindRenderbuffer before constructors, after real immediate/normal process exit and ASCII case-insensitive comparisons
and prctl task names,
thread signal-mask support and
[guest realpath](runtime/REALPATH.md), interface name lookup and the
[event counter adapter](runtime/EVENT_COUNTER.md), select, checked descriptor sets, accept4, checked network sends, fortified file operations, file timestamp support, IP address conversion and the
[local socket-pair adapter](runtime/SOCKETPAIRS.md), the
[terminal function/ioctl adapter](runtime/TERMINALS.md), the
[Android signal-action adapter](runtime/ANDROID_SIGNALS.md), the
[formatted-input adapter](runtime/SCANNING.md),
[message and batch socket adapters](runtime/MESSAGES.md),
[address-list/name/service adapters](runtime/ADDRINFO.md),
[poll adapter](runtime/POLL.md),
[bounded descriptor ioctl adapter](runtime/IOCTL.md),
[socket/address/option adapters](runtime/SOCKETS.md) and the
[IPv4 resolver](runtime/RESOLVER.md),
[formatted-output](runtime/FORMATTED.md), [removal](runtime/REMOVE.md) and
[numeric](runtime/NUMBERS.md) adapters; this is not a client start.

The inspected APK has no static OpenSLES imports. Its dependency is discoverable
but exports no audio functions: slCreateEngine lookup must fail. This advances
the Orbis diagnostic past all library dependencies to the missing stderr data
symbol. This does not provide audio and does not apply to arbitrary client builds
that may import OpenSL functions or interface IDs directly.

## Native stdio and data initialisation

`--probe stdio_probe` tests the NDK stdio boundary: standard stream data symbols,
binary/line IO, 64-bit seeking, EOF/errors, descriptor ownership and separate guest
errno. The client diagnostic merges this table into libc. Formatted/wide stdio
remains unavailable. See [runtime/STDIO.md](runtime/STDIO.md) for the measured SDK
errno correction and local linker-script fix preserving .data.* initialisers.
All changed native artifacts are revalidated; the host suite contains 17 tests.
The emulator runner now checkpoints completed probes so interrupted batches keep
their measured evidence. A partial report is explicitly not completed.

The MediaFormat provider now also exports the ten key data symbols imported by
this APK. NDK tests check their exact Android strings and metadata roundtrips;
a wrong-key control fails. See [runtime/MEDIA-KEYS.md](runtime/MEDIA-KEYS.md).
Codec functions remain absent; the current client refusal is AMediaCodec_delete.


## Binary scaling and current relocation stop

The providers now export Android's libc ldexp and libm ldexpf separately. Native
scaling checks cover gradual underflow, four rounding modes, sticky flags and
restored controls; NDK worker tests cover values and errno isolation. See
[runtime/SCALING.md](runtime/SCALING.md). This does not establish a general
Android guest-thread floating-point policy.

The native [MediaCodec adapter](codec/README.md) supports H.264 byte buffers.
The legacy stdio __sF adapter is now validated with API21/API26 guests; see
[runtime/STDIO.md](runtime/STDIO.md). The [nonlocal-jump provider](runtime/JUMPS.md) now passes register/stack/mask
tests. The [trigonometric adapters](runtime/TRIG.md) cover eighteen more imports;
the IPv6 unspecified address constant is now implemented and NDK-tested; the
current client loader refuses close. No client constructors or JNI_OnLoad ran, and there is no gameplay or
physical-PS4 result. Exact reports are in verification.json and HANDOFF.md.

Twelve additional power/root/nextafter adapters and their bounded numerical
checks are documented in [POWER.md](runtime/POWER.md). Long-double powl/fmal
remain unresolved because Android uses binary128.

The isolated Android getopt_long parser and writable state are documented in
[GETOPT.md](runtime/GETOPT.md); native parser state remains separate.

Calendar/time-zone ABI checks, errno handling and remaining locale/environment
limits are documented in [CALENDAR.md](runtime/CALENDAR.md).

The shared environ/getenv ABI and integration checks are described in
[ENVIRONMENT.md](runtime/ENVIRONMENT.md). The in6addr_loopback data export
is checked as sixteen aligned network-order bytes; it adds no socket support.

The global stack-protector guard, compiler-generated corruption test and native
termination/entropy limitations are documented in [STACK.md](runtime/STACK.md).

Android clocks and error strings are described in [CLOCKS.md](runtime/CLOCKS.md)
and [ERROR_STRINGS.md](runtime/ERROR_STRINGS.md). These providers cover six clock
IDs, five time/sleep exports and four error-text exports. Unsupported suspend/raw
clocks remain explicit errors. Emulator validation is separate from physical PS4
proof, which is still unavailable. Current reports are in verification.json.

Detached pthread creation and parent/self detach now use the native thread
implementation. [DETACH.md](runtime/DETACH.md) describes the real-state checks,
TLS destructor fixture and the requirement to retain code while it is executing.

Native scheduler yield and the Android-compatible default BSD PRNG are covered
by [SCHEDULER.md](runtime/SCHEDULER.md) and [RANDOM.md](runtime/RANDOM.md).
Fortified stdio is covered in [BLOCK_IO.md](runtime/BLOCK_IO.md); the client
now reaches DNS imports and still has not started.

[PROCESS_CONTROL.md](runtime/PROCESS_CONTROL.md) covers native TIDs, five
identity syscall routes and the explicit unsupported Orbis nice/futex boundary.
The presence of setpriority/getpriority exports does not mean priority changes
are implemented on PS4.

[SEMAPHORES.md](runtime/SEMAPHORES.md) describes the real native semaphore
backend. [WIDE_MEMORY.md](runtime/WIDE_MEMORY.md) records the discovered SDK
16-bit wide-library mismatch and the independent 32-bit Android implementation.

[Android byte character operations](runtime/CTYPE.md) now cover the client's
isspace/tolower imports without depending on the native process locale.

[Anonymous memory advice](runtime/MADVISE.md) provides bounded DONTNEED/FREE
replacement for tracked guest mappings; physical memory savings are unmeasured.

[Memory locking](runtime/MLOCK.md) now uses native APIs and tracks lock state
across advice/protection/remapping; staged emulator readbacks verify actual locks.

Directory streams now translate native records into the Android layout, including
long names and independent stream storage. See [directory support and verification](runtime/DIRECTORIES.md).

[Guest auxiliary values](runtime/AUXILIARY.md) provide x86-64 metadata and owned
random bytes; [ancillary traversal](runtime/SOCKETS.md#android-ancillary-header-traversal) follows Android control-message layout.
