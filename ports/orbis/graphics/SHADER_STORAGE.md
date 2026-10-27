# Growing shader-object storage

The previous fixed table stopped the real client after 32 successful live shader
objects. The next glCreateShader returned zero with GL_OUT_OF_MEMORY; the later
source call merely exposed that earlier error. No host allocation failure was
established by that run.

Shader metadata now allocates lazily in 32-slot chunks, doubles on demand, and
retains a deliberate ceiling of 4,096 objects. Deleted unreferenced slots are
reused before growth. Names remain monotonic and programs retain attachments by
name, so moving the metadata table does not invalidate those attachments.
Source strings, compiled-source snapshots, compile status and deferred deletion
survive growth. Allocation failure leaves the old table and next name intact and
returns GL_OUT_OF_MEMORY. The source-size and program-count bounds are unchanged.

DestroyShaderObjects frees all source snapshots and the metadata allocation,
resets capacity, and remains safe to repeat. Normal bridge reset already destroys
programs/shaders before reinitializing the context. The diagnostic capture loop
now visits allocated capacity, not the maximum. A context with no shader objects
no longer embeds the entire metadata array.

## Verification

The native integer/graphics probe uses an independent requirement of 4,096 live
objects. It compiles a vertex shader, attaches and deletes it, grows the table to
the limit, and checks its retained compilation/source/deletion state. Detaching
releases the old name; creating another object reuses storage with a fresh name.
The test also covers exhaustion, lookup of the last slot, bulk teardown,
reallocation after teardown and repeated destruction. Existing rendering tests
then exercise the owner context and normal cleanup.

A negative build which stops growth at 32 fails on the 33rd creation
(`run-bxf18xuu`). The positive native run passes. Allocation failure handling is
reviewed, but no allocator-failure injection is claimed.

The real client uses the previously authorized isolated GLES3 diagnostic override.
`run-wzc32y59` crosses 135 successful compilations before the original 10,000-record
trace cap. `run-syw9sr44` uses a 65,536-record cap and records the complete observed
GL sequence up to the crash: 244 successful and 1,254 rejected shader compilations,
with no trace-limit marker. The engine also reports 244 compiled shaders. No
shader-object exhaustion occurs in that trace. This does not mean the failed
shader variants or shader language are supported.

The client proceeds to texture initialization. Cube subimage updates and binding
GL_TEXTURE_3D return GL_INVALID_ENUM. The last recorded GL call sequence ends at
that 3D binding/error query; shadPS4 then reports an access violation at code
address zero. INFERRED: a missing 3D-texture function pointer is a candidate for
the crash. The exact indirect call has not been established. Do not implement a
successful no-op or describe this as a solved renderer.

The earlier cube textureLod translation failure remains. There is no verified
Roblox image, no GLES3 conformance claim, and no physical PS4 result. Normal
production versions remain unchanged. The diagnostic client run fails explicitly.

The Linux Cordial MCP cannot attach to standalone Orbis probes, so these checks
extend the existing isolated runner and native graphics fixture. Private shader
captures and client logs remain under ignored build directories. See
verification.json `shader_storage_growth` for hashes and final regression runs.

Final regressions: 76 host tests, 1,885 release Rust tests (38 ignored), release
build, and integer/GL/EGL native probes pass. The production client control
retains its GLES3 gate and completes teardown/finalizers. Both diagnostic runs
fail with emulator exit 133; isolated runner cleanup completes. Existing Rust
release warnings are retained in untouched code.
