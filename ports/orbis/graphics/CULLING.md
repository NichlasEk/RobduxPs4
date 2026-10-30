# Triangle culling through the native pipeline

The client enables GL_CULL_FACE every frame. Previously the bridge explicitly
rejected it; it now stores enable/mode state and keys native pipeline variants
by it. GL_FRONT_FACE and GL_CULL_FACE_MODE queries reflect the selected state.
The hash-checked private driver copy emits the Vulkan front/back mask into GNM
primitive setup at both pipeline bind and transfer-state restore. Donor files
and archives remain unchanged.

The first GPU control run-fvzaecox fails before support. The first implementation
(run-rdooca36) passes all offscreen cases but rejects the visible display-facing
triangle. Offscreen rendering uses a negative-height viewport to cancel the
imported vertex Y flip; VideoOut uses positive height. Pipeline selection now
matches that difference, which also corrects front/back stencil orientation.
Disabled culling canonicalises its mode in the variant key.

Final run-joytlv1o passes the complete GPU fixture with Vulkan validation:
front/back/both culling, clockwise/counterclockwise front orientation, offscreen
and display pixel controls, followed by the existing ETC2, cube, shader, depth,
stencil and other regressions. The standalone Orbis fixture has no Cordial MCP
endpoint; it uses the existing native runner and synthetic shaders.

The real-client retest is separate from these GPU controls. No complete rendering
or physical PS4 claim follows from passing them.

Real run-2dud4c09 completes the600s observation with normal exit0 and cleanup
complete, reaching471 presentations and13 input events. It joins at102.2s and
shows textured sky/ground/grass and zoo buildings in fresh
build/etc2-cull-joined.png and build/etc2-cull-late.png. The menu opens in
build/etc2-cull-menu.png and Resume is consumed. The trace records90 successful
cube copies, no culling or draw errors in the rearmed window; remaining GL errors
are texture LOD bounds. No VUID, RBXCRASH or allocation rejection was found.
The run is slow and models/lighting still show defects. It is not complete or
hardware-tested gameplay. Movement is tested separately via bounded key input.
