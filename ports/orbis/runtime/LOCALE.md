# Android locale conversion ABI

Bionic localeconv returns fixed C formatting regardless of its supported
C/UTF-8 locale selection. The adapter mirrors those values in an explicitly laid
out Android x86-64 object rather than forwarding native libc's struct lconv.
It has ten pointer fields and fourteen signed byte fields, size 96/alignment 8;
the byte sentinels begin at offset 80 and end at 93.

Decimal point is '.', all other strings are empty and all byte fields are 127.
The structure and string arrays are statically initialised, so calls return
stable storage without allocation, locks, host-locale access or errno changes.
As with Bionic, callers must not modify the returned object or strings.
This change adds localeconv only, not a general locale API or localisation layer.

The [Bionic locale.cpp source](https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/bionic/locale.cpp)
was inspected directly. The local audit download build/bionic-locale.cpp has
SHA256 3f6bf87563459cb7ce4bd7c10d8ffb813352b2489d59c4f68b9276251b2cd2e6.
No Bionic source was copied into the implementation; constants/layout follow the
NDK header and the observed implementation contract.

The NDK fixture accesses actual struct lconv fields from locale.h, checks layout
at compile time, then verifies all ten strings, all fourteen sentinels, repeated
pointer identity and unchanged guest errno. Four concurrent Android errno workers
also execute it; their outer harness checks native errno isolation. Both host
bionic_mutex and native-emulator mutex_probe pass. Replacing the final sentinel
with zero fails result 43, exercising the end of the structure. That control is
removed. Reports/hashes are recorded under verification.json localeconv.

The real client now refuses relocation at gethostname, before constructors or
JNI_OnLoad. No physical PS4 result, Roblox frame or gameplay is demonstrated.
