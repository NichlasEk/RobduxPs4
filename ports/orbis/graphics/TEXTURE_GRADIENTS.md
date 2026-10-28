# Explicit fragment texture gradients

Native startup run-s_q6dy4m rejected program1 during graphics-pipeline creation:
VS compiled, PS returned PSBC_RESULT_UNSUPPORTED_RESOURCE (7). Numeric tracing
in run-00k22m6x isolated fragment stage4, tex op3 (nir_texop_txd), dimension1
(2D), non-array/non-shadow, uniform descriptors, float32 destination. No shader
source or client internals were needed to reproduce the boundary.

An independent GLES300 textureGrad fixture fails at the same native import gate
with the old operation guard (run-qdxe4tlb). RADV/ACO already supports the actual
explicit-gradient lowering. The adapter now admits txd only for non-array float
2D fragment sampling, retaining all descriptor, stage, shadow, uniform-indexing
and other operation guards. It does not enable textureGrad for3D, descriptor
arrays, gather, image load/store or vertex sampling.

The fixture uploads four differently coloured mip levels of an8x4 texture.
Coordinates stay constant, so substituting implicit derivatives would incorrectly
select the base level. Explicit gradients select each of four expected levels;
swapped axes and a negative derivative repeat the selection. Native GPU readback
run-l1vwwki8 passes all eight cases and the full existing graphics suite. An
initial fixture attempt sampled the default target incorrectly; the final test
uses an explicit complete framebuffer, matching the established readback probes.

The pinned donor is unchanged; prepare-volume-compiler.py builds the adaptation
into the private archive. The standalone Orbis process has no Cordial MCP
endpoint, so these checks use the existing native runner. Physical PS4 and the
authenticated worker crash remain separate acceptance gates.

Actual-client check run-8efyf1r8: previously rejected program1 (same attached
vertex65745/fragment65905) now reports linked=1. No PSBC compilation failure
in the Vulkan log; bounded startup observation completes. Authentication and
the details-page interaction were not part of this check.

## Explicit mip bias after the details-page crash

run-5aezvh5z still faults on worker B at PC0x20371e503 reading0x11600.
The separate link log survives the general trace limit and records programs74
and75 rejected by PSBC with UNSUPPORTED_RESOURCE. Local read-only extraction
of our own PS4GLShader source/compiled_source records from the saved core finds
two fragment sources using the three-argument texture overload (mip bias).
No engine disassembly, code modification or instruction execution was used.
The dump and shader sources remain private ignored build artifacts.

The independent texture-bias fixture fails at native import with the old guard
(run-zq92lrb2). Enable nir_texop_txb alongside txd for the same bounded float,
non-array, non-shadow2D fragment case. Other descriptor/operation checks remain.
run-8_4lq8q6 passes all five mip-bias pixel checks (negative bias clamps at base,
zero selects base, positive1/2/3 selects independently coloured mips), existing
gradient checks, and the complete native graphics fixture.

shader_pair_probe loads two bounded runtime GLES source files into the existing
native compile/link pipeline. It does not draw or claim pixel correctness.
Use --probe shader_pair_probe --shader-pair VERTEX FRAGMENT with the existing
emulator runner. Inputs must be1..262144 bytes; the guest rejects embedded NULs.
This makes saved boundary failures replayable without login or client startup.
There is no Cordial MCP endpoint in these native standalone executables.

Both actual saved pairs now link: run-cavj8vic (vertex65625/fragment65626) and
run-qnt852lx (vertex65625/fragment65627). This establishes removal of those two
observed compiler failures. It does NOT establish that they caused the worker
crash, or that the authenticated details page is now stable. No new interactive
login trial was launched during this investigation. Physical PS4 is untested.
