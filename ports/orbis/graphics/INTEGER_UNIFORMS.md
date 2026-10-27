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

## Open defect: vector conditional transferred through a varying

The first version of the fixture used a vertex expression
`color = condition ? vec4(0,1,0,1) : vec4(1,0,0,1)` and returned that color from
the fragment stage when its own uniform check passed. With the unsigned scalar
case, valid uploads produced **yellow (255,255,0,255)** instead of green. This
is a real unresolved rendering defect, not an accepted pixel tolerance.

The exact failing case is retained in the same guest binary:

```
python3 ports/orbis/run-emulator.py \
  --emulator build/emulator-fd-build/shadps4 \
  --probe integer_vertex_probe --integer-uniform-varying-control \
  --timeout-seconds 60
```

The control intentionally keeps the correct expected green assertion: the runner
returns FAIL and records `integer_uniform_varying_control: true`. A normal PASS
covers the independent-channel uniform test only; it does not resolve this defect.
Diagnostic channel separation observed correct fragment conditions and vertex
green values, but erroneous vertex red values for widths 1..3; width 4 behaved
correctly. The faulty layer is not yet isolated between native shader generation,
stage transport and emulator execution. A trial signed SPIR-V SAbs cast did not
change the failure and was reverted, including restoring the emulator binary.

Next step: reduce this conditional-varying case further and compare the emitted
vertex values against fragment-stage inputs. Local own-shader dumps are retained
under `build/int-uniform-shader-diagnostic/`; no proprietary client disassembly
was used. Exact accepted and failing runs are in `verification.json`.

The Cordial MCP cannot attach to this standalone Orbis fixture; the bounded
emulator runner and synchronized guest readback are the appropriate test route.
No physical PS4 result or real-client GLES3-gate resolution is claimed.
