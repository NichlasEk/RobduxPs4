# erfcf adapter

The existing unary wrapper exports SDK erfcf while preserving native errno,
guest errno separation and MXCSR controls. DAZ/FTZ are temporarily cleared to
retain gradual underflow; sticky exception bits are merged when restoring the
native controls. The SDK symbol is in libc.a (libm.a does not define it).

The NDK guest checks eleven reference inputs spanning normal values and the
subnormal/underflow tail, plus infinities, NaN and negative zero. Four independent
guest workers exercise errno isolation. Tests deliberately enable DAZ/FTZ before
calling the import and check controls and sticky flags afterwards. Host and
native-emulator mutex_probe pass. Temporarily bypassing the wrapper returns zero
at 9.5 and fails all four workers with result 388. The control is removed.

The first test incorrectly required the correctly rounded value at 10 (bits 1).
The SDK returns bits 2. A local compile of the [Bionic source algorithm](https://android.googlesource.com/platform/bionic/+/refs/heads/main/libm/upstream-freebsd/lib/msun/src/s_erff.c)
also returns 2. That audit uses host expf and minimal word-access macros, so it is
source-algorithm evidence, not an Android device test. The SDK was not changed.
The revised test accepts either positive result there; zero still fails. Normal
references allow four ULPs, not universal correctly-rounded behaviour. Reference
binary32 values were derived from host double erfc followed by float rounding.

Audit inputs stay under ignored build/ with their original licence notice:

- bionic-s_erff.c SHA256 4000640c5d40567bdceab03b3351a22cdf61e8934b1328fbb21466a5af57cdfd
- bionic-erfc-audit.c SHA256 eac8291e8018ff7023369e4859a8677a6a2c0f340548f5c45ec316797e3e7355
- Command: `cc -O2 -ffp-contract=off -fno-builtin build/bionic-erfc-audit.c -lm -o build/bionic-erfc-audit`
- Output: `Bionic-derived erfcf(10): 00000002`

Exact probe reports and artifact hashes are in verification.json erfcf. The real
client now refuses relocation at localeconv, before constructors/JNI_OnLoad.
No physical PS4 execution, client frame or gameplay is demonstrated. Exhaustive
accuracy, all rounding modes and signalling-NaN behaviour remain unverified.
