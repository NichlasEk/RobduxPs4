# Native menu timing

`client-menu-profile` opts the native probe into bounded runtime and graphics
measurements. `package-client.py --menu-profile` includes the marker. Heap
guards and rendering policies remain independent. The 0.65 candidate keeps the
same heap guards and graphics markers as 0.64. This is instrumentation, not a
performance fix. Cordial's Linux MCP cannot observe the native Orbis process.

`/data/cordial-menu-profile.log` records cumulative native socket receive/send
calls, bytes, errors and elapsed call time, plus guest futex waits. The main
loop reports at most once per second, for at most 1800 reports. Up to 64 native
threads receive slots; overflow waits are counted explicitly. Each wait slot
reports completed wait time, longest completed wait, current outstanding age,
notification count and latest notifying thread/time. Thread values are native
opaque `pthread_self` identifiers, not debugger TIDs. Match them with the
`thread` field in graphics reports. No URL, payload, cookie, image bytes or
engine memory is logged. Hot paths use fixed storage and atomics rather than
writing a log line per call. Network timing preserves errno.

`/data/cordial-frame-times.log` uses the existing graphics phase timers, with
reports after 30 presentations or one elapsed second when at least one new
presentation exists. `monotonic_end_us` uses the same epoch as runtime
`at_us`. During a stalled presentation, runtime reports still show outstanding
waits. Per-API clocks are suppressed in this mode; phase clocks remain enabled.
The older live rendering-policy polling is bypassed in this measurement mode,
so enabling profiling does not also change cache, pipeline or upload settings.
Graphics logging stops after 4096 reports.

`texture_decode_us` measures ETC2/S3TC conversion in this port. PNG/JPEG or
other image decoding inside the closed client is **unobserved**. Socket totals
include all native traffic and do not measure individual HTTP requests, TLS
processing, DNS lookup time or a particular thumbnail. A receive burst followed
by a texture upload is temporal evidence, not proof that they are the same
image. Completed network-call time also excludes pending calls. Futex waits
cover the guest futex adapter, not every native lock. Latest-waker fields are
not a complete notification history. Concurrent runtime counters form an
approximate snapshot; graphics phases are measured on the owning thread.

Copy only the two measurement logs into a local directory, then run:

```sh
python3 ports/orbis/remote/summarize-menu-profile.py /path/to/measurement
```

The summary deliberately separates socket, wait and graphics windows. Nested
graphics times overlap; do not sum them into CPU usage. Waits from different
threads overlap too. Measure with continuous input and retain input counts.
Compare the exact 0.64 rollback and this diagnostic candidate in equivalent
states before making a performance claim. Profiling itself adds overhead.

Validation: native link succeeds; 26 targeted host tests passed, including
concurrent wait reporting, error/byte counters, disabled instrumentation and
existing futex behaviour. The profiling fixture also passed ASan/UBSan. Exact
PKG extraction and emulator log verification are recorded in `HANDOFF.md`.
Physical operation and causality require a subsequent console run.

Physical activation correction: 0.65's `access` checks did not detect the
packaged marker although it was present. 0.66 uses `fopen`, matching the existing
startup markers, and reports log-open failures. Both log files and the enabled
heap guard were verified on physical PS4. Completed menu timing still needs
the running client to finish startup.

## Wait-chain capture (profile version 2, candidate 0.69)

Each completed wait of at least 100 ms, or signal-to-return of at least 5 ms,
emits `MENU_WAIT_CHAIN` with a unique wait ID, opaque futex key, native TID,
wait operation/timeout, start/signal/return times and notifying native TID.
The key is an address observed at our futex boundary, never its contents.
Signal-to-return includes scheduling **and mutex reacquisition**; it must not
be labelled scheduler latency alone. Unnotified completion is not proof of a
timeout. Current wake fields are reset for each wait, so a previous wake is
never attributed to a later wait. `MENU_THREAD` exposes outstanding waits too.

Events use fixed storage (256 entries) and a try-lock; producers never allocate,
block on the event recorder or write log lines. Contention/full-buffer drops
are explicit in `MENU_CHAIN_STATUS`. The main loop copies events and releases
the lock before formatting. Capture remains limited to 1800 reports.
Native TIDs join to `sample-registers.py` thread names; pthread handles remain
for joining existing frame timers.

Timestamped `MENU_THREAD` counters cover wrapped non-socket reads (including
pipes), native socket call duration, and one sampled outer allocator-lock
entry in 256 per thread. Allocator samples separate acquisition wait from
time holding the lock, including nested operations. They are measured samples,
not total CPU time and not an estimate multiplied by 256. File coverage does
not include all disk activity; closed-engine image decoding remains unobserved.
All original heap guards, quarantine and recursive locking remain enabled.

Use `python3 ports/orbis/remote/summarize-wait-chain.py <cordial-menu-profile.log>`
to rank waits and inspect per-thread counters. Align counter windows with each
wait before making causal claims. Then collect bounded stack samples of the
identified producer TIDs. For an emulator control, use the exact same package
and menu/cache state; the user reports the slowdown in **both signed-in and
signed-out menus**, so an isolated signed-out test is valid. Earlier emulator
startup success alone does not disprove the hardware symptom.

Validation: synthetic concurrent waits distinguish delayed producer signals
from delayed returns, clear stale wake metadata, preserve errno and expose
capacity drops. Native heap-guard tests also run with the profiler enabled.

## Asset phases (0.70 / runtime profile version 3)

`MENU_ASSET` reports completed operations lasting at least 10 ms, including
native TID, anonymous resource key, byte sizes, status and phase times. Kind 0
is open/extract; kind 1 is descriptor verification. Phase indices are 0 other,
1 global asset lock, 2 lookup, 3 allocation, 4 extraction, 5 CRC, and 6 descriptor
verification. `MENU_ASSET_ACTIVE` exposes an operation still in progress;
`MENU_ASSET_TOTAL` accumulates repeated opens and descriptor requests per key.
No paths or asset contents are recorded. Hash collisions are possible, so keys
are diagnostic groupings, not authoritative resource identities.

The active slots, 256-event queue and 512-resource table are bounded. Check
`MENU_ASSET_STATUS` drop counters before interpreting coverage. Aggregate and
active atomic fields are approximate concurrent snapshots. Logging remains on
the main loop, so a blocked main loop delays these reports. The resource lock,
CRC verification and descriptor byte comparison are unchanged.

The independent `client-memory-read-probe` marker runs a synthetic CPU memory
comparison before the launcher becomes ready. `/data/cordial-memory-read.log`
compares identical CRC reads in WB_ONION and WC_GARLIC in ABBA order, checks
checksums and records unmap/release results. It does not change heap policy.
Emulator timings do not establish the hardware cost of either memory type.
