# Default-block integer uniform uploads

The ES300 translator and SPIR-V reflection now accept default-block `uint`,
`ivec2/3/4` and `uvec2/3/4`, including fixed arrays. Fourteen new exports supply
signed vector and unsigned scalar/vector setters, both individual-value and array
forms. Existing signed scalar uploads remain available. The upload path copies
32-bit words directly, applies reflected per-stage array strides, and updates
both stages of shared uniforms. It does not round-trip integers through floats.

Validation and clipping reuse the existing uniform implementation: signedness,
component width and non-array counts must match; negative counts and invalid
locations fail; location -1 is ignored. Array writes starting at an interior
location stop at the active array end. Already recorded draws retain their
uniform snapshots when later calls change the current program's values.

API reference: https://github.com/KhronosGroup/OpenGL-Refpages/blob/main/es3.0/glUniform.xml

## Verified scope

`integer_vertex_probe` checks all eight scalar/vector signedness-width combinations
with 40 synchronized GPU readbacks. Values include 16777217, -16777217, signed
32-bit extrema, 0xffffffff, 0x80000000 and 65535. Each shader uses shared `data[2]`
and `single` uniforms in both vertex and fragment stages. Independent output
channels verify each stage's condition. Initial zeros fail the expected-value
condition (red), valid uploads pass (green), a one-bit mutation fails (red),
interior-array restoration passes (green), and a repeat draw stays green. The
mutation occurs **after drawing but before readback**, testing snapshot isolation.
Wrong signedness, float type, width and negative counts must preserve valid data.

The scalar and vector API variants are both exercised. This does not add boolean
vectors, integer varyings, integer samplers, additional matrix shapes, or uniform
value getters. GLES3 conformance and a real Roblox frame remain unverified.

## Resolved in the local verifier: vector conditional through a varying

The first version of the fixture used a vertex expression
`color = condition ? vec4(0,1,0,1) : vec4(1,0,0,1)` and returned that color from
the fragment stage when its own uniform check passed. With the unsigned scalar
case, valid uploads produced **yellow (255,255,0,255)** instead of green. This
was a real rendering defect, not an accepted pixel tolerance. It now passes with
the integer-absolute-value lowering patch; see `../emulator/INTEGER_ABS.md`.

The exact failing case is retained in the same guest binary:

```
python3 ports/orbis/run-emulator.py \
  --emulator build/emulator-fd-build/shadps4 \
  --probe integer_vertex_probe --integer-uniform-varying-control \
  --timeout-seconds 60
```

The control keeps the correct expected green assertion. It FAILs on the old
verifier and now PASSes all 40 cases with the patched verifier. The same guest
binary was used on each. Independent-channel checks remain a separate test.
The updated fixture additionally tests explicit integer `abs` in both stages,
including zero, signs, large exact values and wrong-expectation controls.

The original signed-type SAbs experiment was ineffective. Subsequent controlled
shader replacements localized the issue to the SAbs pattern on this host; lowering
to arithmetic shift/XOR/subtraction resolved it. Host/compiler/vendor root cause
is not independently established. Historical failure evidence remains in
verification.json `integer_uniforms`; current results are in `integer_abs_lowering`.

The Cordial MCP cannot attach to this standalone Orbis fixture; the bounded
emulator runner and synchronized guest readback are the appropriate test route.
No physical PS4 result or real-client GLES3-gate resolution is claimed.
