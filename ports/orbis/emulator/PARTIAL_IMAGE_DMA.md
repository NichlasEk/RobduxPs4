# Whole-image source space for split DMA copies

The local e3ce810 verifier's BufferCache::CopyBuffer now reserves and synchronizes
source space for a complete recognized image even when the DMA packet describes
only its first chunk. The actual copy still uses the requested byte count. This
allows SynchronizeBufferFromImage to fit its complete mip layout and populates
the source buffer for subsequent chunks instead of copying stale guest data.

The motivating case is an unchanged native fixture reading a 1280x720 RGBA8
swapchain image (3,686,400 bytes). OpenGNM splits the snapshot into DMA packets
no larger than 0x1ffffc bytes. The old cache's first packet-sized allocation was
too small for the whole-image download. This was previously hidden by the native
driver skipping swapchain reads entirely; both fixes are required for this test.

## Evidence

Guest SHA256 `15a3803d980f4a4d9df23058faab20de28bb38a53071ee82c9743b8baf4f17f7`
reads `(0,0,0,0)` in run-nkyyx26_ on the old verifier and `(255,0,0,255)` in
run-7cm5hypo on the new verifier. The latter also passes all four default/FBO,
Finish/Flush colour/depth/stencil continuation cases. This diagnostic guest has
one native allocation-size log; the final guest removes that log and is tested
again with all native regression probes.

Old emulator SHA256:
`916b1853123efb18c5df841f637a5ac1fc508f76071e9ce820c9803ac9a18bd4`.
Preserved at `build/emulator-fd-build/shadps4-before-partial-image-dma`.
New emulator SHA256:
`f89beb3ee701a73ed0f99e0fad6bafdbd52f53ff260b1b93b8c8627923ce60b3`.
Active at `build/emulator-fd-build/shadps4`.

`partial-image-dma-e3ce810.patch` is GPL-2.0-or-later test-tool source against
shadPS4 e3ce810f3a653f43ac64ebab63023de281a4103a. It is independent of the existing
runtime, unsigned-SOPK and integer-abs patches used by this local verifier. Those
patches remain present in the tested build. The original user shadPS4 checkout
is unchanged.

The isolated fork branch `fix/partial-image-dma-e3ce810` (commit `3a1854aecd06441ba6ec61674cc849641013f73f`) is based on that pinned
revision. The newer fork branch uses an arena-based buffer cache, so this patch
is not applied blindly to that different implementation. The standalone branch
is not separately built; the identical changed source is built and tested in
the local verifier with its other required runtime patches. No broad emulator
conformance, arbitrary partial-image offset handling, physical-console or Roblox
rendering claim follows from these fixtures.
