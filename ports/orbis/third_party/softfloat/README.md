# Berkeley SoftFloat 3e: binary128 fused multiply-add

Source: https://www.jhauser.us/arithmetic/SoftFloat-3e.zip
Archive SHA-256: 21130ce885d35c1fe73fc1e1bf2244178167e05c6747cad5f450cc991714c746
Retrieved 2026-10-26. COPYING.txt contains the upstream BSD licence. Original source algorithms are retained; line endings/trailing whitespace are
normalised. source-hashes.json identifies upstream bytes. The required binary128
arithmetic dependency closure is compiled, with the
upstream 8086-SSE NaN specialisation and Linux-x86_64-GCC platform header.
No Linux binary, system call or host floating-point runtime is linked into Orbis.

The wrapper passes three 128-bit representations directly into f128_mulAdd and
returns the full result through the Android binary128 register ABI. Integer
arithmetic computes the fused result with one final rounding. A native mutex
serialises the upstream global rounding/exception variables; compiler TLS is not
used. Each call takes rounding from the caller's SSE MXCSR and detects tininess
after rounding. SoftFloat exception bits are translated into SSE sticky flags.
Original MXCSR control bits and errno are preserved. x87 remains untouched;
hardware exception traps are not established. No fenv SDK functions are called.

Independent NDK tests include exact fused cancellation (which a multiply followed
by an add loses), signed zero in all four rounding modes, invalid zero times
infinity, 512 GNU libquadmath reference results and exception masks, preservation
of DAZ/FTZ and prior flags, and four workers with different rounding modes.
The host-only generator is tools/generate-quad-fma.c, using GNU libquadmath from
GCC 16.2.1; this is an oracle, not a runtime dependency. A negative control returns
the addend instead of the fused result. Exact reports are in verification.json.

This implements fmal only. It does not implement powl, establish exhaustive
IEEE conformance, or prove client startup/gameplay/physical PS4 execution.
