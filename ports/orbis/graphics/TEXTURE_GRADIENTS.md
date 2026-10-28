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
