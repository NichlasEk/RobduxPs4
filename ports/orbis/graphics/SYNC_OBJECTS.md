# Synchronous GLES fence objects

The six entry points glFenceSync, glIsSync, glDeleteSync, glClientWaitSync,
glWaitSync and glGetSynciv now use the existing single-owner GPU completion
path. This is a bounded synchronous implementation, not asynchronous scheduling
or full GLES3 support.

A fence is published only after the owner has submitted preceding commands,
waited for the GPU, and cleared its recording command. The Finish path now also
rejects an owner that reports success while leaving recording active. Failed
submission, an unmanaged recording or exhausted object storage returns no fence.
A previously set GL error does not prevent valid subsequent work.

Since every published fence is already complete, client waits return
GL_ALREADY_SIGNALED, including timeout zero and 64-bit maximum timeouts. Server
waits on these completed fences do not need another submission. Waiting on an
old fence does not finish work recorded after that fence. No operation implicitly
presents. This deliberately trades CPU/GPU overlap for the existing verified
completion mechanism; there is no fabricated completion for outstanding work.

Each context has 128 live slots. Process-wide increasing opaque tokens are never
dereferenced or reused, including after a context reset; exhaustion fails with
GL_OUT_OF_MEMORY. Deletion invalidates the token and frees its slot. Foreign,
deleted and null handles are validated; deleting null is harmless. The four
sync-property queries honor output counts, optional length and untouched outputs
on errors. The current EGL path has one owner and no shared-context support;
these fences do not establish cross-context or cross-thread synchronization.
The broader GLES limit-query surface, including MAX_SERVER_WAIT_TIMEOUT, remains
unimplemented. Version and extension strings are unchanged.

The API constraints follow the Khronos reference pages for
[FenceSync](https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glFenceSync.xhtml),
[ClientWaitSync](https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glClientWaitSync.xhtml),
[WaitSync](https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glWaitSync.xhtml),
[GetSynciv](https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glGetSynciv.xhtml)
and [DeleteSync](https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glDeleteSync.xhtml).

## Verification

The native GPU fixture performs raw framebuffer readback, without the bridge's
implicit completion wrapper. It observes red after the first fence and green
after a subsequent fence on the same acquired image, then presents exactly once.
An old fence stays complete while the later recording remains outstanding.
Missing, failing and dishonest completion callbacks cannot create fences.

Further checks cover all property queries, small output buffers and canaries,
invalid conditions/flags/timeouts/handles, sticky errors, deletion, context
switch/reset, all 128 slots, exhaustion and slot reuse. Existing Finish/Flush
and color/depth/stencil continuation tests run in the same native fixture.
A negative implementation that publishes without completing the GPU is rejected.
Exact run IDs, source and binary hashes and regression results are recorded in
verification.json sync_objects.

Cordial's Linux MCP cannot attach to these standalone Orbis executables, so the
existing isolated runner and native GPU readbacks provide evidence. No client
disassembly or external game data is needed for this fixture. The separate real
client smoke run still rejects the GLES3 capability and presents zero frames;
its lifecycle/exit result is not rendering proof. Physical PS4 remains untested.
The previously observed diagnostic-log corruption is not fixed by this change;
malformed logs continue to invalidate a run.

The reproducible name inventory is now 186 matching exports and 60 missing names
out of 246 core names. These counts do not measure semantic conformance or the
remaining functions Roblox actually needs.
