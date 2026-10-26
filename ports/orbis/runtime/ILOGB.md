# Android binary64 exponent extraction

The official client imports ilogb. The implementation extracts the binary64
exponent with integer operations, normalises nonzero subnormal significands,
and ignores sign. Android NDK math.h defines FP_ILOGB0 as -INT_MAX and
FP_ILOGBNAN as INT_MAX. Infinity also returns INT_MAX. These constants must not
be taken from the host math.h, whose zero and NaN sentinels can differ.

The vendored Bionic s_ilogb.c explicitly documents no signal for NaN/infinity;
its code uses integer operations for every input. The adapter accordingly does
not raise floating-point exceptions or change guest/native errno. It does not
forward to host ilogb or compute log2. Source/header hashes are in
verification.json ilogb; no long-double or ilogbf export is added.

Four NDK workers call the real import through a volatile function pointer.
Each checks all 2046 normal exponent fields with zero/minimum/maximum fraction,
every subnormal leading-bit boundary both as a single bit and with lower bits
set, both signs, zeros, infinities, signalling NaN, quiet NaN and maximum NaN
payload. All four rounding modes and DAZ/FTZ on/off are covered: 399,808 calls.
This is boundary/class coverage, not all binary64 representations.

MXCSR begins with precision sticky set and invalid clear. Every call must retain
its exact value, including rounding/masks/DAZ/FTZ, and preserve both errno cells.
The finitef fixture now also starts invalid clear: its previous seed included
invalid already, which could hide an unwanted invalid exception from NaN
classification. Prior finitef classification results remain valid, but that
specific exception claim required this stronger test. The revised fixture passes
on host and native emulator.

Changing ilogb's zero result to host-style INT_MIN fails all four workers at
550. The normal source is restored before final native runs. Host and native
emulator probes pass; actual client relocation reaches posix_fallocate. A
successful diagnostic only confirms that next missing prerequisite. There is
still no client constructor/JNI_OnLoad execution, game frame or physical PS4
result. MCP cannot inspect a client which has not passed relocation; standalone
NDK/native probes therefore cover the current boundary.
