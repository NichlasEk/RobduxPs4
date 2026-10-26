# Polygon offset

The shared GLES export retains factor and units independently of
GL_POLYGON_OFFSET_FILL. Defaults are zero/disabled. Float, integer and boolean
queries expose the corresponding state. The native adapter applies the values
for offset-enabled triangle draws and clears hardware enable immediately after
the draw, preventing leakage into draw-based clears/copies.

The donor stores Vulkan rasterisation state but does not emit offset enable;
its depth-bias command writes GCN registers directly. The local helper enables
both front and back offset, selects floating-point depth with 23 mantissa bits,
and supplies the slope in GCN's 16x units. This matches the adapter's current D32
attachments. Format fields follow [AMD CIK register documentation](https://www.amd.com/content/dam/amd/en/documents/radeon-tech-docs/programmer-references/CIK_3D_registers_v2.pdf);
the emulator's independent interpretation divides front/back scale by 16.
The helper preserves the current pipeline's filled, unculled triangle convention;
it is not a general Vulkan rasterisation implementation. No donor/SDK/emulator
source was changed. Hardware execution remains unverified.

The NDK depth fixture checks coplanar rejection without offset, both signs of
constant units and slope, both triangle windings and disabling offset after a
successful draw. For slope it offsets the new triangle in the opposing depth
direction, so merely getting the sign right is insufficient. Removing the 16x
conversion fails fixture line 53 with a red pixel instead of green and no GL
error. The normal implementation and the renderbuffer/mipmap/compressed texture,
GL and EGL regressions pass. Reports/hashes are in verification.json polygon_offset.

This does not establish all-format bias precision, extreme/nonfinite-factor
behaviour, performance, arbitrary Vulkan culling/provoking-vertex state or
physical PS4 correctness. The official client now resolves all its GL imports
and stops at the missing libm function erfcf, before constructors/JNI_OnLoad.
There is still no Roblox frame or gameplay proof.
