# Guest auxiliary values

`getauxval` answers from Cordial-owned x86-64 process metadata. It does not
forward the native libc auxiliary-vector pointer: the SDK implementation scans
that pointer, whose initialisation and suitability for an Android guest have
not been established. Cordial's ARM translation adapter is a different ABI.

Implemented entries:

| Android key | Value |
| --- | --- |
| AT_PAGESZ (6) | 16384, the existing guest mapping/getpagesize contract |
| AT_UID/AT_EUID (11/12) | Native getuid/geteuid, already exercised by the identity probes |
| AT_PLATFORM (15) | Stable owned `x86_64` string |
| AT_HWCAP (16) | CPUID leaf 1 EDX intersected with the supported instruction mask below |
| AT_RANDOM (25) | Stable pointer to 16 bytes from the real native random API |
| AT_HWCAP2 (26) | Zero: no Linux kernel-enabled extension is advertised |

HWCAP exposes FPU, TSC, CX8, CMOV, CLFLUSH, MMX, FXSR, SSE and SSE2 when CPUID
reports them. It is a supported guest execution mask, not a complete copy of
Linux's kernel capability word. Kernel-specific facilities such as SYSENTER
must not be inferred from a CPU bit alone. FSGSBASE and ring-3 MWAIT are not
advertised. The probe executes the advertised baseline instruction families;
TSC and CLFLUSH checks are conditional on the corresponding bit.

Other entries return zero and set Android ENOENT, including main-executable
program headers, interpreter/entry addresses, GID/EGID, secure mode, clock ticks,
execution filename and vDSO. These values have not been established for this
guest and are not represented by native executable pointers. A present zero
value preserves errno. All operations preserve native errno independently.

Random bytes are initialised once per process from sceRandomGetRandomNumber on
Orbis or getentropy on the host. Failure aborts rather than publishing a
predictable fallback. The storage lives for the process lifetime; repeated
provider registration and calls use the same once state. Random material is
never written to logs: the fixture exposes only a CRC32 fingerprint, used to
check that independent process runs differ. This detects a constant source;
it does not establish entropy quality or cryptographic strength.

## Tests and remaining limits

The NDK fixture verifies keys, pointers, full random-byte stability, page-size
agreement, identity, absence and errno, including two independent worker threads.
The native harness runs x87, SSE2, MMX, FXSR, CMOV and CMPXCHG8B instructions and
conditional RDTSC/CLFLUSH. Host controls reject zero-only answers and a 4096-byte
page size; a constant-random control is detected across independent processes.
The fixture is needed because client relocation still prevents MCP attachment.

The first complete emulator regression exposed identical random fingerprints
across separate starts. Its sceRandomGetRandomNumber backend used unseeded
std::rand(). The independent Linux patch now calls host getrandom, handles
short reads/EINTR and reports a fatal error on failure. Other host platforms
have no verified backend in this patch and return failure. The SDK is unchanged.
The native fixture also checks 64-byte output canaries, rejection of a 65-byte
request without writes, and zero-length success. A saved pre-fix emulator is
run twice with identical final artifacts: each per-process test passes, but
the repeated fingerprint fails the cross-process criterion. This distinction
is necessary; a per-process stability test alone accepted the broken source.

Physical PS4 execution, native random-API failure and consumers of absent
auxiliary entries remain unverified. This is not a full Android process image
or proof of Roblox startup. Exact final artifacts and reports are recorded in
`../verification.json`.

Semantics: [Bionic getauxval](https://android.googlesource.com/platform/bionic/+/main/libc/bionic/getauxval.cpp)
and [Android CPU feature guidance](https://developer.android.com/ndk/guides/cpu-features).
Linux's CPUID_1_EDX and kernel-enabled HWCAP2 split is defined in
[arch/x86/include/asm/elf.h](https://kernel.googlesource.com/pub/scm/linux/kernel/git/fwestphal/nf/+/827060261cf3c7b79ee7185d5aa61c851beb9403/arch/x86/include/asm/elf.h).

Final verification: all 44 native probes and two repeats pass; saved-emulator
controls use the same final artifacts and repeat a constant fingerprint. The
new backend produces distinct fingerprints. All 53 host tests, 20 auxiliary
and 20 socket repetitions, Cargo release and 1885 Rust tests pass (38 ignored).
The actual client now stops at recvmmsg before constructors/JNI_OnLoad.
