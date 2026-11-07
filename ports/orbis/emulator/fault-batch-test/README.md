# Clean-buffer fault batching component test

Run `python3 run.py /path/to/patched/shadPS4 /path/to/output` on Linux x86-64.
This compiles the supplied MemoryTracker, RegionManager and PageManager code,
including actual bitsets, region/page locks and host mprotect operations.

The shared page-watch dependency adapters replace the rasterizer mapping registry,
logging and signal registration. The extra settings adapter selects precise or
disabled readback policy. No Vulkan submission or GPU contents are simulated as
physical GPU proof; the flush callback checks routing and state transitions.

Checks cover disabled/exact and enabled/16 and 64 KiB invalidation, GPU-dirty neighbour (including the far block edge)
refusal with both readback settings, exact dirty-source flush fallback, requests
crossing a batch boundary, larger non-fault requests, a second independent
write watcher, and a readonly file hole inside the widened state range. A child
process must fault when writing the readonly hole; cores are disabled. Addresses
use MAP_32BIT because the actual page table covers only 40 address bits.

The original fixture used a normal high Linux mapping and faulted in the page
lock array before exercising batching. That fixture setup was corrected; it was
not evidence of a batching failure. The corrected fixture passes. End-to-end
native Vulkan validation is required separately.

The width-selectable revision also checks unsupported widths fall back to exact
behaviour. Both supported sizes run the complete guard suite independently.
