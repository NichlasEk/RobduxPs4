# Four-target MRT rendering

The 2026-11-21 implementation carries fragment output locations through the
compiler, GL framebuffer state and native rendering. It exposes four draw
buffers and four colour attachments. This supersedes the earlier single-target
restriction described in SHADER_JOIN.md and the worker baseline in
GL_DIAGNOSTICS.md.

Three independent defects were measured and corrected:

- The legacy declaration translator rejected a second fragment output, including
  the client's locally captured 5735-byte fragment shader with a vec2 at location
  1. Output locations and component widths are now preserved. Duplicate,
  out-of-range and ambiguous multi-output locations remain errors.
- The native PSBC/ACO configuration assigned an export format to MRT0 only.
  A successful compilation therefore silently lost stores to other targets.
  Export formats now follow the shader's actual written locations.
- GNM addressed blend registers with `base + index` although register addresses
  are bytes. Slots 1 through 3 rewrote slot 0 after address packing. The stride
  is now four bytes. Before this correction a destination-preserving blend
  changed the fourth attachment from cyan to white; afterwards it stays cyan.

Donor sources and libraries are unchanged. Source and archive hashes gate the
private PSBC, Vulkan and GNM build copies. No client shader source is committed.

## Rendering behaviour

Framebuffers retain four independent texture/renderbuffer attachments, their
slice lifetimes, a draw mask and a separate read-buffer selection. Render passes
preserve logical output locations, including disabled slots; their identities
remain alive while pipeline variants reference them. Recording pins retain all
attachment images. Depth/stencil is shared. Clear operations honour the draw
mask, selected attachment, colour mask and scissor. Sampling feedback checks
all attachments. Blend pipeline state is supplied per attachment.

Readback and copies select the read framebuffer's colour buffer. Colour blits
fan out to enabled destination buffers, validating format and feedback before
writing. Existing blit restrictions remain: equal-size forward colour copies,
compatible formats, no depth/stencil or scaled blits. Existing colour formats
remain the bridge's normalized formats; this is not a claim of complete GLES
format, multisample or integer-render-target support.

## Validation

The authored native GPU fixture in `mrt_gpu_fixture.inc` draws four outputs
(vec4, vec2, vec4, vec4) to RGBA8 and RGB10_A2 targets. Actual readback is red,
green, blue and white. Unspecified vec2 channels are deliberately not asserted.
It checks independent read selection, selective and scissored clear, sparse
buffer masks, blit, destination-preserving blend and shared depth/stencil.
The full existing native fixture also runs after it.

Host coverage includes shader SPIR-V locations/component widths and invalid
output layouts, plus framebuffer limits, attachment lifetime, read/draw binding
independence and invalid draw-buffer state preservation. All 110 host tests
pass (`build/mrt-host-tests-final.log`). The locally captured fragment compiles
successfully to 11404 bytes of SPIR-V; that alone is not rendering proof.

The native test's initial control lost MRT1 output entirely. After the export
fix `run-x5bd8bvt` passed all four RGBA8 outputs and the existing GPU suite.
The extended test exposed the separate blend-register defect in
`run-mdguag1j`. Its corrected run `run-3zyeg386` passes the full native suite, with no
VUID/Validation Error records in the emulator log.

The isolated Orbis harness is used because Cordial's Linux MCP cannot drive
these native PS4 executables. The runs use a private Xvfb display and a 6 GiB
memory limit. All profiles, packages and captures remain under ignored build/.
These are emulator results; physical PS4 validation remains pending. Missing
login UI in earlier worker and synchronous controls is a separate open issue.

The real client in `build/mrt-client-sync-final` performs 682 shader compiles
with zero failures; shader 65609 now reports compiled=1. The isolated menu
A/B/A/missing/fallback startup harness passes. `game.png` shows the complete
login screen, but `game-2.png` shows only its background three seconds later.
Thus MRT compilation is fixed and the separate UI disappearance still exists.
The tested package is `build/mrt-client-package-v3/Robdux-Helgtest-0.25.pkg`,
SHA256 `cecf21df0563818ddaeaaf70286e1fe480a83e291acaa3636ea6afd003532817`;
package extraction is verified. It has not replaced the hardware-tested 0.25.

The same package with the native worker enabled also passes the startup harness
(`build/mrt-client-worker-final`), with 682 successful compiles and zero failures.
The emulator log attributes compiler/cache work to `shader-compile`. Its first
held capture is background-only and `game-2.png` has the full UI, reproducing
that separate visual instability in the opposite direction. Both sessions were
stopped by the harness after collecting captures; no interactive test was left
running. The runs establish integration, not a performance improvement.

## Physical PS4 follow-up

The exact package above was installed and fully hash-verified, then reinstalled
unchanged after accidental user removal. On the user-started run the progress
bar and Roblox Sign In screen were both visually confirmed by the user.
All 682 client shaders compiled successfully, including the previously rejected
5735-byte shader. The latest capture contains 42 successful program links,
no link failures or heap-guard entries, and presentation counts rising to 21.
Cache files exist on the console. This validates startup, not gameplay or
long-term visual stability. See `build/remote-control/mrt-reinstall-live/`.

Cold startup has a long black interval before shader compilation, followed by
slow first-time compilation/linking. Hardware worker activation remains open:
the marker exists but `SHADER_WORKER started` is missing from the startup log.
Do not infer that the progress view proves background-thread execution.
