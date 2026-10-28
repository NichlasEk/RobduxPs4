# Post-login graphics corrections

The standalone Orbis process does not expose Cordial MCP; verification uses the
existing native probe runner and independent GLES fixtures with GPU readback.

## Memory

Bulk CPU buffer mirrors and mapping staging use paired ps4glBufferAlloc/Free.
Allocations >=64KiB have real direct backing, 16KiB pages and CPU RW access;
small records retain libc allocation. Allocation overflow fails before mutation;
map failure releases backing; unmap precedes physical release. No foreign libc
pointer may be passed to this allocator. Texture/compiler allocations remain
outside this change. The opt-in guest mmap direct path now covers >=64KiB.

## Shader path

Attributes 0..15 are available throughout bindings, packing and native input.
Flat signed/unsigned 32-bit varyings retain signedness, vector width and flat
qualification at stage linkage. PSBC preserves flat input metadata. Native
pipeline bind/restore uses the requested provoking vertex; GLES selects last.
Existing no-cull/solid raster scope is preserved.

Front-facing shaders now reach the compiler; glFrontFace participates in the
pipeline key and compensates the GL-to-Vulkan Y flip. Mesa's public
ac_nir_lower_intrinsics_to_args.c lowers face to floating-point >0 and fsign.
The native binary header therefore selects floating-point face encoding.
AMD CIK register documentation specifies bit24=0 for +/-1.0, bit24=1 for
integer 0/1:
https://www.amd.com/content/dam/amd/en/documents/radeon-tech-docs/programmer-references/CIK_3D_registers_v2.pdf
The old verifier required a separate encoding fix. Newer fork code already
implements that encoding; only the flat-provoking change is new there.

## Evidence and limits

- Host: 81/81, build/post-login-reviewed-host-tests.log.
- run-k5c25rp2: full integer_vertex_probe PASS. Flat last vertex reads red203;
  front CCW green / CW red; fragment depth .25 rejects following .5 with LESS,
  and ALWAYS admits it. High attributes10/15 and all prior GPU checks pass.
- run-uqq8zcqk: native shader compiler probe PASS.
- run-h5py91n0: 512MiB buffer backing/readback/overflow/two release cycles PASS.
- run-e9d9yugs: medium and large guest direct mapping/protection/unmap PASS.
- All listed native probes have cleanup_complete true.

135 of 187 locally captured failed stage/hash sources now compile on host.
52 remain (15 declaration,17 interface capacity,3 PointSize,17 mixed uint/int).
These are compilation counts, not 135 proven native render paths. Proprietary
sources and auth state are not distributed. Actual authenticated homepage and
physical PS4 execution remain unverified after these changes.

## Follow-up: actual homepage draw staging failure

run-46o43pjo reaches the authenticated homepage (user screenshot) and400
presentations before crash at ~120s. Flexible pool has16KiB available;
1MiB and32KiB allocation attempts fail. draw_common malloc at line841 produces
GL_OUT_OF_MEMORY and the real client aborts glDrawElements. This differs from
the earlier map staging failure.

Packed draw data now uses paired direct backing. Small allocations first use
libc but fall back to direct allocation on exhaustion. Native run-yd_mw_ef
passes both512MiB cycles and a65535-byte fallback under actual flexible-heap
exhaustion, readback and release. Sparse indices8192..8194 force >64KiB packed
draw data in the GPU fixture; pixel readback and direct-byte accounting verify
upload lifetime. Texture/compiler heaps remain outside this change.

Full native GPU suite run-6wzdn5to passes, including bulk draw readback/release.
Host suite remains81/81 (build/draw-staging-host-tests.log).

## Second crash: snapshot records and image memory

run-s_zdw6x_ advances to 577 presentations then aborts at ~120s. Exact diagnostic:
`snapshot host allocation`, snapshots 128, payload 1145392, reserved 2097152,
textures 61567588, targets 8811840. Flexible pool is 0 and HTTP/worker allocations
also fail. The previous draw scratch correction did not remove total pressure.

Snapshot array growth now allocates new owned storage, copies live records,
then frees old storage only on success. Texture base/mip stores, renderbuffer
pixels, cube slices, compressed decode/atlas staging, copy rows and texture
capture all use paired graphics backing. Large allocations use direct memory;
small ones retain libc with direct fallback. Shader compiler and small object
records remain libc. No global allocator interception or memory-cap increase.

New native fixtures exercise a 1024x1024 immutable texture with 3 mip levels,
GPU corner readback, GPU-authored mip regeneration, and backing returning to
baseline after deletion/presentation; another fixture queues enough indexed
draws to grow snapshot records past 128 and checks resulting pixels. Prior
texture/deletion/deferred-lifetime/cube/volume tests remain in the GPU suite.

Final checks: native GPU suite run-kl3x7qem (snapshot growth past 128), native
zero-fill/exhaustion/512MiB pressure run-qjattx7r, host 81/81 in
build/texture-memory-host-tests.log. Authenticated client still needs retest.

## Details-page shader gap

ES300 single location0 float/vec2/vec3 outputs now pass the translator alongside
vec4. Unsupported integer, array, matrix and multiple render-target outputs
remain rejected. Independent native pixel test run-zzsmv_ru reads the written
components for widths1..4 (approximately64/128/191/255) and passes the entire
existing GPU suite. Unwritten channels are unspecified, so not asserted.
Eight of52 distinct failed captured stage/hash sources from run-bhb4_00f now
compile (all fragment);44 still fail. Captured proprietary GLSL stays local.
This corrects a demonstrated rendering limitation; the pre-Play game-details
worker access violation still requires a new interactive verification.
