# GPU page-watch range experiment — not enabled by default

A real-client run (`run-tnpqvf6j`) hit an emulator-side mprotect EACCES assertion
while unmapping a readonly file. The symbolic stack reaches PageManager watcher
removal through BufferCache invalidation and Rasterizer::UnmapMemory. Its logged
watch range was not fully GPU mapped. This is distinct from the persistent
Android worker null-pointer fault.

`gpu-watch-mapped-ranges-e3ce810.patch` is an experimental GPL-2.0-or-later
verifier patch. It intersects page-protection operations with live GPU mappings
under the existing mapping read lock. Watcher accounting is unchanged. CPU-only
file ranges must not acquire write permission when cache regions overlap them.
The userfaultfd backend is unchanged. This patch has not been promoted to the
public shadPS4 fork or installed as the default verifier.

## Evidence and limits

- Added native integer_vertex_probe coverage: capture a real GPU upload address,
  retire it, reuse one16KiB page for an O_RDONLY shared file, verify the marker,
  close the descriptor and unmap. Existing GPU pixel assertions still run.
- Original verifier: `run-uzs6ru6j` and `run-6f2uzzr2` PASS. Consequently this
  fixture is a regression check, **not a reproducer** of the EACCES assertion.
- Candidate: `run-25yahtsz` fails during shutdown before the new file-unmap marker.
  Coredump stack has a null read in libnvidia-glcore, BufferCache::JoinOverlap,
  CreateBuffer and ReadMemory. Causality with this patch is unestablished.
- Same candidate and guest: `run-7hurmyw2` passes the full GPU suite and file-unmap
  check. This second pass does not erase the preceding failure.
- Candidate file_mapping_probe `run-baoln2tl` PASS, including real readonly shared
  mapping/readback/guard behavior.
- Candidate egl_probe `run-8vphhdg9` PASS with lifecycle tracing enabled.
- Real candidate client `run-qcfqh2h3` reaches populated details and Play, completes
  EGL replacement, then faults at the original PC0x20371e503/read0x11600.
  No repeat EACCES assertion occurred, but the failing watcher path was not
  deterministically reproduced. This is not proof that the assertion is fixed.

Before enabling the candidate: isolate a failing-before/passing-after page-watch
fixture and explain or bound the shutdown failure. Do not suppress assertions,
make readonly files writable, or label gameplay/physical PS4 support verified.

## Exact local artifacts

Default verifier was restored, including all pre-existing verifier patches:
`build/emulator-fd-build/shadps4`
SHA256 `ddfc15da07ff0ec03fafda1dc4142994273e0ee70a40613efe3b7a5cc8de0aa3`.
Backup: `build/emulator-fd-build/shadps4-before-watch-range`.

Candidate retained separately:
`build/emulator-fd-build/shadps4-watch-range-candidate`
SHA256 `63cd409b93772b2305781bdaab43b3643a5a79021b5da2c45355eefd053e4911`.

Only the experimental page_manager.cpp edit was removed from the verifier source;
its many pre-existing dirty files are preserved. Use the explicit candidate path
for further controlled runs. Private cores/logs remain local and ignored.
