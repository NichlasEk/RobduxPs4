# Process environment ABI

The client imports getenv and environ. getenv uses the native lookup with
native errno preserved. environ exports the address of the native char** slot,
not its current value or a copied pointer. Replacing the guest environ pointer
therefore changes subsequent native lookup, tzset and getopt behavior together.
The environment is process-wide, shared with the Orbis runtime.

The NDK fixture temporarily installs its own five-pointer environment vector.
It checks exact value-pointer identity, embedded equals signs, empty values,
missing and prefix names, invalid lookup names and in-place value mutation.
It verifies TZ=UTC0 through the actual tzset/timezone/tzname imports, then
checks POSIXLY_CORRECT enabling strict option ordering and its removal enabling
permutation. The original environment pointer and parser defaults are restored
on success and failure. Native checks verify pointer restoration and errno;
the fixture never logs or serializes the inherited environment.

A negative control exports a detached copy of environ instead of the real slot;
lookup then fails the pointer-identity check. This specifically detects the
common data-symbol mistake that can satisfy relocation while breaking getenv.

This adds the two imported interfaces. It does not add guest setenv, unsetenv,
putenv, clearenv or secure_getenv exports. Separate per-guest environments and
concurrent environment mutation are not supported. Storage passed through
environ must remain live, as with the native process interface. Physical PS4
behavior remains unverified. Cordial MCP cannot exercise this pre-client Orbis
boundary; existing NDK/native probes provide the measurements.

The same change adds in6addr_loopback as sixteen read-only bytes aligned to
four bytes, all zero except the final byte 1. The independent NDK fixture
checks every byte, alignment, IN6_IS_ADDR_LOOPBACK and adjacent canaries; a
nonzero first byte fails. This does not implement networking. Client relocation
advances to __stack_chk_guard, before constructors and JNI_OnLoad.
