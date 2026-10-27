# Integer absolute-value lowering in the shadPS4 verifier

The conditional-varying defect from `graphics/INTEGER_UNIFORMS.md` is resolved
in the local verifier by lowering `IAbs32` to arithmetic shift, XOR and subtraction:
`sign = value >> 31` (arithmetic), then `(value ^ sign) - sign`, all 32-bit.
This preserves the two's-complement bit result, including 0x80000000 for INT_MIN.
It changes the emulator backend, not the guest's shader source or expected pixels.

## Evidence and limits

The unchanged guest SHA256
`b4a8c263f3d50db9939982ee3e9e2e4f04530e65b6efae73ef70e658551eba6f`
fails in `run-7ouz0q2r` with yellow instead of green, then passes all 40
conditional-varying checks in `run-nd3pl72b` with the new backend. The extended
fixture also checks explicit integer `abs` in both stages for 0, +/-1, +/-65535,
+/-16777217 and +/-INT_MAX, each with a one-bit wrong-expectation control (18
readbacks). INT_MIN is not asserted through GLSL `abs`, whose positive result is
not representable as a signed GLSL int. See verification.json `integer_abs_lowering`
for final normal/control/regression runs, emulator hashes and test results.

Isolation used only our synthetic shader dumps and emulator shader replacement:

- Direct selection on the existing condition repaired the unsigned scalar case.
- Selection on the existing subtraction result also repaired it, preserving the
  calculation leading into absolute value.
- Converting the SAbs result to float instead of multiplying/bitcasting did not
  repair it, nor did changing SAbs input/result to signed SPIR-V types.
- Replacing SAbs with the shift/XOR/subtract sequence repairs the original guest
  without per-shader replacements. New runner profiles contain no shader patches.

These experiments localize the failure to execution/compilation of this SAbs
pattern on this host. They do not establish a general vendor defect or prove how
other GPU drivers behave. The observed host reports NVIDIA 615.78.8.0. The original
SPIR-V passes `spirv-val --target-env vulkan1.3`; using an unsigned result type for
SAbs is not itself invalid under the Khronos definition:
https://registry.khronos.org/SPIR-V/specs/unified1/GLSL.std.450.html

Local diagnostic inputs/logs remain under `build/int-uniform-patch-*` and
`build/int-uniform-shader-diagnostic/`. These are our own shaders, not client code.
The standalone Orbis fixture cannot attach to Cordial MCP; synchronized guest
readbacks and the bounded emulator runner are used instead.

## Applying and verifying

Apply `integer-abs-lowering-e3ce810.patch` after the runtime and unsigned-SOPK
patches, then rebuild the verifier. It is a separate GPL-2.0-or-later emulator
patch, not part of the guest renderer's license. The old executable is retained
at `build/emulator-fd-build/shadps4-before-abs-lowering`.

```
python3 ports/orbis/run-emulator.py \
  --emulator build/emulator-fd-build/shadps4 \
  --probe integer_vertex_probe --integer-uniform-varying-control \
  --timeout-seconds 60
```

Both this control and the normal probe must now PASS. On the old verifier the
control must still FAIL. No GLES version string was raised. The real Roblox GLES3
capability gate, physical PS4 behavior and gameplay remain unverified.

The same change is pushed to `NichlasEk/shadPS4` on
`fix/integer-abs-lowering` (commit `6b2f4ddd`), based on the earlier unsigned-SOPK
fix branch. That newer fork branch was not separately rebuilt; GPU evidence here
is from the patched e3ce810 verifier named above.
