# CPU texture mirrors after ETC2 expansion

run-o7wr6nyf finally records the intermittent glTexStorage2D failure:
reason=budget, texture551, ETC2/EAC0x9278,1024x1024,11 levels,
requested5592404 bytes, resident264492008 bytes, replaced0,
budget268435456 bytes, direct343457792 bytes. The engine then reports
OutOfMemoryGraphics and exits133. This request was rejected by our own budget
before trying to allocate backing; it does not establish physical memory exhaustion.

ETC2 uploads decode into four-byte RGBA texels and retain the mip chain. The CPU
texture accounting limit is now separately named PS4GL_CPU_TEXTURE_BUDGET and
bounded at512MiB. Immutable2D/cube, volume, mutable2D and generated mip chains
use the same CPU cap. Render-target, renderbuffer, texture-cache and frame-upload
budgets are unchanged. All real allocator failures still return GL_OUT_OF_MEMORY;
this is not a promise that every workload will fit on a PS4.

The native GPU fixture allocates actual2048x2048 CPU mirrors past256MiB up to
the available512MiB cap, checks the next storage request fails atomically, and
deletes every object. Resident accounting and direct backing return exactly to
their initial values. Before run-6psiccfo fails on the seventeenth allocation;
after run-17xvqqy6 passes this control and the complete integer/ETC2/culling/cube/
UBO GPU suite with Vulkan validation and cleanup. Host suite86/86 passes.

The candidate lives in build/orbis-loader-opt and requires --build-dir there.
The original build/orbis-loader artifacts remain the unoptimised comparison.
Real replay results are recorded below; physical PS4 remains untested.

Final replay run-2qcw8evs completes600s with normal exit0 and complete cleanup:
675 presentations/18 input events, no VUID, RBXCRASH or texture budget/storage
rejection. It shows textured world/avatar and the Settings sequence responds.
W2000ms with keepalive still has no clear visual displacement in
build/cpu-budget-world.png versus build/cpu-budget-after-w.png. Gameplay is not
verified. This is one clean repeat after the bounded allocation correction,
not a claim that all later workloads or the hardware will be stable.
