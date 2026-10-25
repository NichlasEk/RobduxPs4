# Float/double powers, roots and nextafter

Twelve client imports now use typed native adapters: exp/expf, exp2/exp2f,
expm1, pow/powf, cbrt/cbrtf, hypot/hypotf and nextafterf. They preserve guest
and native errno, temporarily disable DAZ/FTZ, restore native controls and
retain sticky exception flags. Android long double is binary128; powl and
fmal remain unsupported rather than forwarding to native extended precision.

Source audit uses the Bionic and arm-optimized-routines revisions recorded in
MATH-POLICY.md. The six FreeBSD root/hypot/expm1/nextafter sources do not set
errno; the six optimized exp/pow sources use Android's WANT_ERRNO=0 build.
Downloaded primary sources and hashes are recorded in verification.json.
No client code or third-party math implementation is copied into this change.

The real NDK fixture exercises all twelve imports through the loader on four
workers. Checks include independent mathematical constants, powers of two,
3-4-5 triangles, signed zeros, NaNs, infinities, overflow/underflow, exact
subnormal bit patterns and nextafter steps. Ordinary accuracy tolerances are
2e-15 for double and 2e-6 for float. Subnormal cube roots use relative error:
host libm returns one step below the exact double root of 2^-1074. The earlier
exact-equality test was too strict; no correctly-rounded cube-root contract is
claimed. Native checks exercise overflow, underflow, invalid and pole flags,
and restoration of DAZ/FTZ controls. Reversing binary-wrapper arguments is a
negative control that fails the nextafter overflow/flags check.

This is bounded ABI/numerical evidence, not complete libm conformance. Signaling
NaNs, all rounding modes for these new functions, physical Android parity,
physical PS4 execution and guest-wide FP state remain unverified. Cordial MCP
cannot exercise this boundary before client startup, so the existing native
and NDK harnesses are used. Client relocation now stops at optarg before any
constructors or JNI_OnLoad; this is not Roblox startup.
