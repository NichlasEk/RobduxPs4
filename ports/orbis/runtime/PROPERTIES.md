# Android system property lookup

Shared libc exports `__system_property_get` from an immutable table describing
this compatibility environment: model `Cordial PS4`, manufacturer `Cordial`,
brand/name `cordial`, device `orbis`, and ABI/64-bit ABI list `x86_64`. These are
Cordial platform identities, not a claim to run Sony or Android firmware.

Queries are case-sensitive. Present values return their byte length and write
the terminating NUL; absent keys return zero and write only NUL. Bytes after the
terminator remain untouched. Every value fits the NDK's 92-byte PROP_VALUE_MAX.
Guest and native errno survive valid queries, including absence. Null arguments
are rejected with guest EFAULT; arbitrary invalid non-null pointers are not
validated. There is no mutable property service or property-file access.

The absence contract follows the checked-in AOSP implementation:
`third_party/mcpelauncher-linker/bionic/libc/system_properties/system_properties.cpp`,
`SystemProperties::Get`, at linker revision
`1ac3ea6c1cf4f73a84d73f0bff510fba94a7d0f2`. Upstream Cordial uses the same basic
lookup in `crates/cordial-runtime/src/bionic/mod.rs`; its Android API/version and
security values are not copied into this incomplete port. Those keys, SoC vendor
and unsupported 32-bit ABI list remain absent. A later required compatibility
level must be established with the corresponding implementation and client evidence.

Only get is exported: the inspected official client imports this function, not
find/read/set/wait. Adding those later requires real consistent property objects
and update semantics, rather than success stubs.

`properties_guest.c` compiles against NDK headers and runs through the real Bionic
loader inside auxiliary_probe. It checks present/absent/case/long-key queries,
return lengths, NUL, untouched bytes, canaries and errno, including the existing
two-thread repeated auxiliary test. `--properties-empty` replaces the registered
function with an all-empty control; the known-property assertion must fail.
The host equivalent is CORDIAL_PROPERTIES_EMPTY=1.

Evidence: verification.json android_property_lookup. The official client moves
from __system_property_get to glBindRenderbuffer during relocation. This does not
prove constructor execution, JNI startup, real property queries by the running
client, physical PS4 behavior or gameplay.
