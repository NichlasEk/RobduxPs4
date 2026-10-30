# GPU page-watch range correction

## Current verification, 2026-10-30

The real PageManager component now has a failing-before/passing-after Linux test.
`page-watch-test/run.py` compiles the supplied emulator translation unit, with
minimal dependency adapters. Real mmap/mprotect and child-process write faults
verify nested watcher accounting across two live GPU intervals separated by an
O_RDONLY shared file. Original code returns EACCES; patched code restores both
GPU intervals and leaves the file readonly with unchanged data. This reproduces
the protection failure at component level, not the full client's scheduling.
See page-watch-test/README.md for precisely which dependencies are replaced.

Logs: build/page-watch-before.log, build/page-watch-after.log and
build/page-watch-fork.log. All three checks completed as expected. The last test
uses the clean public-fork branch's source, not the dirty integrated verifier.

The runner's new `--vulkan-validation` explicitly enables host core validation
in an isolated profile. Baseline `run-oobeix9b` and corrected `run-8rxh7va6` both
pass the full integer_vertex_probe. Both logs confirm Khronos validation enabled;
zero VUIDs and zero validation errors were recorded. The earlier environment-only
attempt run-gy8imn74 passed, but is not counted as verified validation evidence.

The correction is now enabled in the local default verifier; the original binary
remains available for rollback. It is pushed separately to NichlasEk/shadPS4,
branch `fix/gpu-watch-mapped-ranges`, commit `809379e8`, based on e3ce810f.
Only the page manager fix and its standalone component test are in that branch;
it is not merged into main. Whole-emulator runtime results refer to the local
integrated verifier with its pre-existing patches, not a fresh public-fork build.

The prior Nvidia shutdown failure below remains unexplained. A later successful
run does not erase it or prove it cannot recur. This change fixes the bounded
protection policy, not all emulator failures or the Android worker crash.

Real client verification with host validation: `run-8my_95ce` reached saved-login
Home, populated Steal An Egg details and a Play start notification. The original
worker PC0x20371e503/read0x11600 still follows. Layer activation is confirmed, with
zero VUIDs and validation errors in that log. No game-world success is claimed.

## Original observation and earlier experiment

A real-client run (`run-tnpqvf6j`) hit an emulator-side mprotect EACCES assertion
while unmapping a readonly file. The symbolic stack reaches PageManager watcher
removal through BufferCache invalidation and Rasterizer::UnmapMemory. Its logged
watch range was not fully GPU mapped. This is distinct from the persistent
Android worker null-pointer fault.

`gpu-watch-mapped-ranges-e3ce810.patch` is a GPL-2.0-or-later
verifier patch. It intersects page-protection operations with live GPU mappings
under the existing mapping read lock. Watcher accounting is unchanged. CPU-only
file ranges must not acquire write permission when cache regions overlap them.
The userfaultfd backend is unchanged. Its promotion and verification are recorded above.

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

The component fixture now establishes the page-watch correction; investigation
of the separate shutdown failure remains open. Do not suppress assertions,
make readonly files writable, or label gameplay/physical PS4 support verified.

## Exact local artifacts

Rollback verifier, including all pre-existing verifier patches:
`build/emulator-fd-build/shadps4-before-watch-range`
SHA256 `ddfc15da07ff0ec03fafda1dc4142994273e0ee70a40613efe3b7a5cc8de0aa3`.

Corrected default `build/emulator-fd-build/shadps4`, also retained separately:
`build/emulator-fd-build/shadps4-watch-range-candidate`
SHA256 `63cd409b93772b2305781bdaab43b3643a5a79021b5da2c45355eefd053e4911`.

The page_manager.cpp correction is applied in the verifier source; all its
pre-existing dirty files are preserved. Private cores/logs remain local and ignored.
