# Mapping intersection traversal

`interval-visit-e3ce810.patch` is a separate GPL-2.0-or-later verifier patch
against shadPS4 e3ce810, alongside this directory's existing native-runtime
patches. It changes no guest ABI, memory permissions, GPU writeback policy,
or mapping lock lifetime. The port's upload retention remains opt-in.

`ForEachMappedRangeInRange` used `(mapped_ranges & range)`, constructing a
temporary interval set under the existing shared lock. The helper now uses
`equal_range` to find overlapping intervals and clips each to the query without
allocating. Callbacks must not mutate the interval set; the current caller only
applies page protection. The lock remains held throughout traversal/callbacks.

## Local artifacts and rollback

- Baseline: `build/emulator-fd-build/shadps4-before-interval-visit`, SHA256
  `63cd409b93772b2305781bdaab43b3643a5a79021b5da2c45355eefd053e4911`.
- Candidate: `build/emulator-fd-build/shadps4-interval-visit`, SHA256
  `37cd3551e5d0b0d4ea44d943d70b0104ac9efd64d35de58b6c1ce11482eb2c6b`.
- `build/emulator-fd-build/shadps4` currently contains the candidate build.
  Pass the explicit baseline path to `run-emulator.py --emulator` to roll back;
  do not overwrite either preserved executable or relabel historical results.
- The ignored verifier checkout retains its pre-existing patches. This change
  touches only `src/common/interval_visit.h` and `vk_rasterizer.h` there.
  The public fork carries the same helper/change on separate branch
  `perf/mapped-interval-visit`, commit `3e83fb44`. Its existing checkout branch
  was left unchanged. The standalone test passes on the fork branch; a full
  build of that newer branch was not performed.

## Component and GPU checks

From the Cordial root:

```sh
g++ -std=c++20 -O2 -Wall -Wextra -I build/emulator-fd-source/src \
  ports/orbis/emulator/interval-visit-test.cpp -o build/interval-visit-test
build/interval-visit-test
python3 ports/orbis/emulator/page-watch-test/run.py \
  build/emulator-fd-source build/interval-visit-page-watch
```

The test compiles the actual patched helper, checks 25,604 queries against the
old intersection expression, and verifies no allocations in the visitor.
Cases include holes, touching endpoints, empty queries, and high addresses.
A 4,096-interval / 2,000-query microbenchmark recorded 8,194,000 old allocations
and zero new allocations; 533.791 ms versus 0.233 ms. These are microbenchmark
results, not game FPS. The PageManager test uses the actual protection code and
patched helper; its rasterizer registry remains an explicit test double. It
verifies two GPU mappings remain writable after watcher removal while an
O_RDONLY shared-file hole stays protected. Older source trees without the
helper retain the test's reference traversal for previous controls.

Native integer_vertex_probe run-c4f_8paq passes the full GPU suite with Vulkan
validation enabled and cleanup complete. No VUID/threading diagnostics found.
This includes immutable upload snapshots, retention pressure and retired GPU
address reuse for a read-only file. It does not resolve the previously observed
intermittent command-pool race in run-5atds8gi.

The standalone Orbis executable has no Cordial MCP endpoint, so existing
run-emulator.py/control-client.py are used. Guest assets, sessions, captures and
performance data stay ignored/local. No physical PS4 result is claimed.


## Live-client observation

Run-rlddhz01 used candidate 37cd3551, the existing guest, and four 60-second
phases with 600 pointer events each. First partial/readback windows are excluded.
No screenshot was requested within a timing phase. Fresh captures before and
immediately after show avatar/world/signs correctly. The 540-second observation
and guest finalizers completed; exit 0, cleanup complete.

| Policy | Frames | Presents/s | Pack ms/frame | Upload MB/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Transient 1 | 240 | 5.022 | 24.83 | 40.37 | 310.88 |
| Reuse 1 | 210 | 4.179 | 84.80 | 34.86 | 298.53 |
| Transient 2 | 270 | 5.138 | 23.69 | 35.93 | 304.02 |
| Reuse 2 | 120 | 3.872 | 86.79 | 35.11 | 323.25 |

The earlier verifier's reuse phases were 2.569/2.498 presentations/s and
205.70/210.09 ms packing, with 40.28/39.93 MB uploaded per frame. These are
separate sessions with different geometry, not an identical replay; do not
turn the ratios into a general FPS claim. The component test establishes the
allocation removal; live evidence is consistent with reduced reuse overhead,
but reuse remains worse than transient uploads within the candidate run.
It therefore remains opt-in. No claim that the standard mode gained a fixed
percentage over the previous emulator, or that Roblox is now playable.

Cordial release build and all 1,885 Rust tests also pass (38 ignored). Generated
logs/captures/profiles remain local under `build/interval-visit-*`.
