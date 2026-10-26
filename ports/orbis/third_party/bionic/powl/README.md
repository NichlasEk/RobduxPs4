# Bionic/FreeBSD binary128 power

Source: https://android.googlesource.com/platform/bionic/+/8880cab65/libm/upstream-freebsd/lib/msun/ld128/e_powl.c
Retrieved 2026-10-26. Original SHA-256: 27349efadbe4dadbc834a1782cbee37405a04583509937e27f88615220c568a0
The original Stephen L. Moshier permissive licence remains in e_powl.c.
The nan_mix expression is retained from msun/src/math_private.h at the same ref
(SHA-256 1a37a27e34e94aac4f4bb7e57fee8063ca5cb94271de816881d5f5b7b95f4c5b).

Port changes remove FreeBSD's source-id annotation, supply a little-endian
binary128 word union, and avoid a signed negative left shift when adjusting the
exponent. The source is compiled with -mlong-double-128 and static layout checks.
Objcopy renames every compiler helper and wide-math reference to private
cordial_quad_* functions. check-pow-object.py rejects any unisolated dependency;
no native extended80 function or host compiler-rt float helper is permitted.

The private helpers use Berkeley SoftFloat for arithmetic, comparisons, integer
conversion, floor and square root. Scaling uses exact normal powers of two in
bounded exponent steps, preserving final gradual underflow. The power wrapper
shares the fmal session mutex, rounding and exception flag machinery. x87 is
untouched. No caller value is narrowed to native long double or double.

This is a polynomial libm implementation, not a correctly-rounded transcendental
proof. Independent GNU libquadmath vectors cover 512 input/rounding combinations;
the fixture permits at most four ULP for finite outputs and exact infinity
classification. The observed maximum is recorded in the execution reports.
Special checks cover negative bases, zero/pole/domain results, square roots and
exact minimum subnormal output. Four workers mix power and fused arithmetic to
check shared-state isolation. Returning the base is a negative control.

These sampled bounds do not establish accuracy for every input, all NaN payload
choices or hardware exception traps. They do not establish client startup,
gameplay, networking/audio compatibility or physical PS4 execution.
