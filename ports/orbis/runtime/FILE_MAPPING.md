# Read-only shared file mappings

The details-page trial run-fc8ktw32 repeated the worker access violation at
PC0x20371e503 reading0x11600, without observed heap exhaustion. New boundary
logs exposed cache and HTTP requests for read-only MAP_SHARED|MAP_NORESERVE
file mappings (49152 bytes through multi-megabyte requests), rejected ENOTSUP.
Their causal relationship to the worker fault remains unproven.

The provider now forwards nonfixed read-only shared regular-file mappings to
the native kernel. These are real mappings, not eager copies. Host tests reserve
an aligned range to preserve the16KiB guest-page contract. Successful mapping
logs are numeric and sampled, with no paths or content. File identity survives
region splits; anonymous discard/remap and write/execute upgrades are rejected
before mutation. Writable, private and fixed file mmap remain unsupported, as
do file msync/madvise/mremap. posix_fallocate is still genuinely unsupported.

The standalone file_mapping_probe checks offset contents, preserved descriptor
position/errno,16KiB alignment, two aliases seeing pwrite, lifetime after close,
NONE/READ protection, partial unmap, retained file guards after splitting,
anonymous MAP_FIXED replacement without corrupting another alias, and invalid
operations. It does not assert out-of-file accesses or physical PS4 behavior.
The standalone Orbis executable has no Cordial MCP endpoint, so the existing
native probe runner is used.

Control run-k6900mx2 passed content/coherence but trapped on restoring READ:
shad's ProtectBytes treated a nonzero intersection with CpuReadWrite as write
permission. This requests host WRITE for a file opened O_RDONLY and causes
EACCES/assertion. readonly-protection-e3ce810.patch tests individual CPU/GPU
bits instead, including the backend protection callback. Patched verifier run
run-l7jbfp6r passes the complete fixture. This emulator correction is separate
from the port. Interactive details-page recovery still needs verification.

Regression validation: host82/82; native direct mapping run-5dsk2rqb,
descriptors run-k0yewey0, and full GPU readback run-mcr1nfca all PASS.
