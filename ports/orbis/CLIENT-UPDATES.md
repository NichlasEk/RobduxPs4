# Updating Roblox and Cordial on PS4

Use the last hardware-tested package stage as the baseline. Preserve its package
and manifest for rollback. From the repository root, fetch upstream and review
the changes, then run the signed client preparation tool.

```sh
git fetch upstream main
git log --oneline HEAD..upstream/main
python3 ports/orbis/prepare-client-update.py --baseline build/texture-cache-073/stage
```

The tool prints a new private candidate directory. Its release.json records the
APK version, engine version, signing certificate, SHA-256 digests and import
delta. Its inputs directory contains the engine and assets from the same APK
and the baseline settings. Pass it as --inputs to package-client.py. Preserve
the baseline package options when comparing builds. Verify all extracted files
with verify-package.py and check the runtime log for the embedded engine version.

## 2026-11-22 integration

Merged upstream 521f3274 (Cordial 0.34.2) on integration/cordial-0342 and
fast-forwarded local main. Roblox 2.748.1527 has 18 new imports relative to
2.742.1059. Four are weak linker section boundaries. Leave those to the loader.
The Orbis runtime supplies its own Android, codec, descriptor and binary128
math providers. Build and exercise those adapters before deploying.

Package 0.75 uses Roblox Android 2.748.1527 (engine 2.748.0.1527).
The APK SHA-256 is 6674ca356ed366c3b30f03112c859422e22cb436c850a48a04b6598f35fad786.
The tested package was built from the local development tree, including
existing local runtime and profiling changes. Keep this exact PKG for comparison.

- Robdux-Client-Update-0.75.pkg SHA-256 is fd9120db3a4b2f428586c3e37f55ed28fde23d2547e341cc297c06d912ced6b2.
- Package extraction verified 640 files. shadPS4 showed its first frame after
  23.175 seconds and reached 493 presentations during the smoke test.
- FTP readback verified the package at /data/pkg/Robdux-Client-Update-0.75.pkg.
- Physical PS4 test reported on 2026-11-23: graphics appeared in color.
  Roblox still displayed a missing-files error that prevented play. The
  numeric code was not independently captured for this run.
- The 0.75 shadPS4 game attempt used a fresh activity directory and reached
  DNS lookup for gamejoin.roblox.com. The activity cache occupied 78 MiB
  during the attempt. Neither observation proves a successful server join.
- The physical client log reported engine 2.748.0.1527 and successful writable
  working-directory setup. FTP could list the private activity directory in
  /data but could not enter it. Its on-console cache contents remain unverified.
- Compared all 605 APK asset files with the loose copies in the extracted
  package by exact name and SHA-256. All matched. Both runtime logs show
  ENOENT for /app0/assets/StudioContent/ and successful directory lookup for
  ExtraContent. No file-level failure unique to the PS4 has been identified.
  Compare failed opens and short reads during the same game's join on both
  platforms before changing asset resolution.
- The emulator reported a start notification and a subsequent load notification.
  Its input bridge dispatched three W presses and two D presses, with releases.
  The tester observed no avatar movement. These events confirm input dispatch
  but do not establish that the game accepted movement.

## 0.76 file diagnostics

The client-asset-io-trace package marker enables /data/cordial-asset-io.log.
The file starts fresh when the client launches. Capture it before relaunching.
Compare the same game and the interval around its start on each platform.
The timestamp is local monotonic time in milliseconds. Compare relative times.
The trace captures failed native opens through the Android open/fopen bridges
and incomplete read/pread/fread calls for tracked descriptors. An error of zero
on a short read can be ordinary EOF. For fread the result is the byte size of
complete elements. Queries of APK entries through AAssetManager use a separate
API. Safe paths below /app0/assets are shown on failed opens. Other paths
have stable fingerprints; the trace excludes file contents. The maximum is
32768 event lines per launch.

The host regression exercised a missing file and a short EOF read. Both
android_block_io tests passed. Package extraction verified 641 files.
Package SHA-256: e4ff8ed17518ffb2b4df78f5bd2e503c8e7238d9f2ba48da30914d72d8894567.

### Physical 0.76 capture with the Roblox 304 dialog visible

The tester observed 304 in a different game after the search box crashed.
Five logs were captured before closing the dialog (local capture
build/physical-076-jk2fmb0z). The search crash was a separate run.
The console trace contained 2,466 ENOENT opens under /data, versus 14 in
the emulator capture. Nine console misses match names that exist under the
emulator's cache/rbx-storage tree. The traces cover different games,
durations and cache histories. A failed cache lookup alone does not
establish failure to fetch or persist the replacement. No failed open under
/app0 was recorded by the descriptor/stdio trace. Among the APK manager's
failed resource keys, 98 appeared on both systems and nine were observed
only on PS4. None of the PS4 failed keys matched an exact APK asset name.
The eight short data reads on the console reported error zero.
To test the cache hypothesis, correlate each miss with its subsequent cache
write, close, rename and reopen, and the engine disconnect timestamp.
Preserve the existing console cache for that comparison.

### 0.77 cache permissions

This diagnostic uses the existing activity cache. The app tries a uniquely
named file directly under cache/rbx-storage, before Roblox starts and when
the game-loaded notification count changes. A new profile may initially
report ENOENT until Roblox creates this directory. The probe reserves both
names exclusively, writes 19 known bytes, closes, renames, reopens, compares
the bytes and removes its files. See CACHE_PROBE in cordial-client-probe.log.
The guest mkdir and rename bridges write results and path fingerprints to
/data/cordial-cache-mutations.log. Compare those fingerprints with the 0.77
file-open trace from the same run. EEXIST during mkdir can be normal.
Host tests distinguished ENOENT, success with verified contents and EACCES.
The extracted package has 642 verified files. Its SHA-256 is
34d7e5b0904bf682da15131a4ef50de80e37d05efee1a6e47abd09ccd4d81443.
On a fresh shadPS4 profile the initial create returned guest errno 30, while
the host backend logged a missing path. After Roblox created the directory,
the first loaded notification ran the entire file check successfully, including
readback and cleanup. Treat early failure separately from a post-load failure.

Physical 0.77 capture (build/physical-077-_gshuxmk): all three in-process
rbx-storage probes passed, including the check at the second loaded
notification. All 830 recorded guest cache-to-cache renames succeeded.
The only unsuccessful recorded mutation was mkdir returning EEXIST.
Of 708 distinct /data path fingerprints with ENOENT at open, 670 also
appeared as successful cache rename destinations in the capture. The two
streams do not establish event order. No access-denied error was recorded.
The logs alone do not establish the visible dialog or engine disconnect reason.

### 0.79 game search keyboard

The PS4 log from 0.77 recorded the first keyboard opening, followed by a
different text-field handle (generation 2 to 3). The next IME init returned
0x80bc0001 (BUSY), and the probe returned and ran its finalizers.
The search fix waits for focus to settle, waits for the old dialog to stop
before terminating it, and retries BUSY. On confirmation the single-line
editor now follows Cordial's sync, return-pressed, and conditional finished
callbacks. Fields requesting manual focus release own their final release.
A host IME simulation exercised delayed abort, one BUSY reply and two
confirmed entries. The activity boundary test verified UTF-16 text, handle,
callback order and the finished flag. Physical acceptance requires two
successive searches, confirming each with the system keyboard, and opening
the same result. This test is separate from error 304.

### 0.80 CPU graphics memory comparison

Physical 0.79 trace from the repeated Build a Keyboard test is under
build/keyboard-textures-py7rnw9d. The final six frame reports cover 12
presentations in 8.409 s. Texture snapshot work occupied 1.679 s of these
intervals and the instrumented ETC2/S3TC decoders had zero calls in that
window. The exact moment an object gained color was not captured.
The physical memory probe read the same 1 MiB twice per trial. CRC took
4.519/4.573 ms on WB_ONION versus 50.147/50.255 ms on WC_GARLIC.

0.80 changes the direct backing used by ps4glBufferAlloc for CPU-side
texture mirrors, mip chains, packed buffers and records to WB_ONION.
Vulkan image allocation and the 128 MiB texture retention budget are
unchanged. Compare time from gray geometry to colored surfaces, frame
timings and disconnect outcome separately on the same game. Keep 0.79
for rollback. The 0.80 package digest is
bcce4f790640791e534ebb76a093b7ce706dec35b28e99e3281a36a1b7c47d3d.

Physical PS4 acceptance, 2026-11-23: the tester reported a clear performance
improvement in Build a Keyboard and requested keeping this build. Some surfaces
remained gray and the same 304 dialog appeared. A private copy of the tested
PKG with the digest above is in build/hardware-accepted/0.80/.

The captured APK asset-manager totals show 111 distinct failed resource keys,
105 also seen in the 0.79 capture. None matched the exact name of a resource
in the packaged APK. The separate open/read trace reached its 32768-event
limit. It cannot exclude a later miss. The last recorded graphics counters
show zero texture-cache budget or slot rejections. These measurements do
not identify the visible surfaces or establish the reason for disconnect.

### 0.81 resource timeline

Start Build a Keyboard and leave the client open at the dialog. Collect
/data/cordial-resource-0.log and, if present, /data/cordial-resource-1.log
before restarting. The logs rotate every 16384 events. Sort by sequence with
ports/orbis/remote/summarize-resource-trace.py. A monotonic timestamp joins
the timeline with the menu profile. Cache open, miss, first nonempty read and
rename destination use the path fingerprint. APK request/result use the APK
entry fingerprint. GL 2D pixel submission, supported block decode and uncached
Vulkan snapshot result use the GL object and revision. GL validation errors
carry a function fingerprint and source line. Engine fetch/failure/disconnect
markers are best effort, extracted from the current player log without logging
raw text. Their timestamps record observation. Stage definitions are in
runtime/resource_event.h. Network traffic and assets are not decrypted.

A matching payload length and 32-byte prefix fingerprint is a candidate link
only. Partial reads and transcoding commonly break that link. A ready Vulkan
snapshot does not establish that a surface appeared on screen. Host fixture
verified miss, publish, open, first read, decode, snapshot and engine failure
ordering, duplicate suppression and filtering of URL parameters.
Exact package SHA-256: 41876885d74bcd41cc1921b407d140749c8127e1fdd649db406bcb2115fe7588.

Physical 0.81 capture in build/physical-081-jv3etdcd. Between the experience
start notification and the first observed engine 304 marker (68.91 s), the
timeline recorded 697 successful GL decode events and 1117 successful Vulkan
snapshot events. No GL error site or failed decode/snapshot was recorded in
that interval. Eleven APK lookup failures also occurred. The single explicit
engine load failure identified asset 17208396156, type 3 in Roblox's economy
API. The earlier shadPS4 player log identifies this exact ID as a sound whose
loading could not start in FMOD. No causal link to disconnect has been shown.
The disconnect marker carries no asset ID. FTP denied access to the engine's
private log directory, so its original disconnect reason text was unavailable.

### 0.82 read the engine disconnect context

The physical 0.81 player log was readable by the game. FTP could not enter its
directory. A read-only attempt to connect to the existing console debugger
was refused. No live memory or raw player log was retrieved. The packaged
client now scans its own activity appData/logs before starting Roblox. It
matches the 0.81 capture by the disconnect markers at byte offsets 1175294,
1176360 and 1179262, even in a rotated .log file. It writes only recognized
diagnostic terms and short numeric status/reason fields surrounding the
first marker to /data/cordial-disconnect-context.log. Unknown wording is
omitted. New 304 markers also trigger extraction while the client runs.
A retained log may already have rotated out. archive_scanned and matched
distinguish recovery from a new reproduction. An isolated shadPS4 profile
matched a synthetic rotated log at all three offsets before engine startup.

Physical 0.82 recovered the exact 0.81 player log (58 examined, one match).
Both the recovered and current engine log show repeated timed-out errors,
then connection lost / timeout, disconnect reason 304, and only afterwards
the missing/corrupt message. The filtered context does not identify the
request, socket or peer responsible. In 0.82 the aggregate network counters
increased by 54,418 outbound and 72,955 inbound bytes during a 10.205 s
window ending 1.024 s before the first observed 304 marker. Aggregate
activity cannot establish health of the individual game connection.

### 0.82 physical memory-use review

The 186 frame-timing intervals total 241.41 seconds. Inclusive pack timing
was 57.13 seconds, uniform processing 49.89 seconds and texture snapshots
18.95 seconds. The single readback cost 0.132 seconds. The Vulkan driver
advertises HOST_COHERENT only for Onion, so existing host-coherent upload
pages and readback buffers already select Onion. CPU graphics mirrors and
the main guest and native direct heaps also already use WB_ONION. The
startup screen does read a row back from its Garlic framebuffer to duplicate
it, but this path only paints outside gameplay. For a physical comparison,
measure vertex prefix clearing with pack detail and its existing opt-in
skip control. The prefix counter measures logical attribute coverage, not
bus traffic or time. No memory policy was changed in this review.

### 0.83 physical vertex-packing comparison

The test package enables the existing skip-prefix-zero policy when creating
each graphics context. Check pack_skip_prefix_zero=1 in FRAME_TIMING after
joining. The startup menu expands grayscale into a CPU-side row and writes
it to both VideoOut rows; MENU paint_us covers file reading and painting,
excluding the presentation wait. Both versions retain the same bulk graphics
memory policy. Baseline 0.82 has no paint-only timer.

Compare complete frame intervals within the first 60 seconds after the first
experience-start notification (stop earlier on the first 304 marker).
The captured 0.82 control yielded 52 frames in 59.56 s and 47.13 ms pack
time per frame with skip=0. Repeat Build a Keyboard with the same cache and
similar camera position. Compare visible geometry and failure timing as well
as pack time. Package SHA-256:
738d26822452b099fc9182111e066dc4c6b8241e15b2c5d57d19f82ddc342674.

Physical 0.83 run: the package policy reported skip=1 throughout the comparison.
Within the first 60 s after experience start, complete intervals in 0.82
covered 59.56 s, 52 presentations (0.87 FPS), 47.13 ms packing per frame.
In 0.83 they covered 58.93 s, 45 presentations (0.76 FPS), 44.75 ms packing
per frame. First observed 304 followed start by 65.46 s and 66.20 s
respectively. The tester thought 0.83 possibly felt more responsive.
One run per version, with uncontrolled scene and cache state, cannot establish
an overall FPS regression or an improvement in input latency. Physical 0.83
startup menu paint took 50.29 ms; 0.82 has no comparable paint-only sample.

### 0.85 physical network comparison and production vertex default

The client now skips unused vertex prefix zeroing at graphics initialization
and reset without a package marker. The explicit zero-fill control is
/data/cordial-pack-zero-prefix. The 0.83 timings remain the performance evidence.

In 0.85, /data/cordial-socket-activity.log records per-socket generations,
type, last destination port when available, cumulative bytes, last successful
I/O start times, would-block counts, EOF/zero reads and actual I/O errors.
Samples and the game's first observed 304 share a monotonic microsecond clock.
Combine with the resource and disconnect context files. A UDP flow alone does
not identify the game server, and a stale inactivity counter does not prove
a lost packet. The context extractor recognizes known HTTP, network/replicator,
service and timeout terms in the previous 0.83 player log and the current run.
Observe avatar disappearance separately; currently this is user-reported and
there is no engine marker for it. Package SHA-256:
e401239f87070e8fb9c220800f44dce3dfcd0ba6418f526f09fc821371eb0432.

On physical 0.85 the first observed 304 followed the experience-start marker
by 64.89 s. The current player log recorded repeated timeouts, then connection
lost / timeout, disconnect reason 304, ID_DISCONNECTION_NOTIFICATION and the
corrupt/missing message, in that order. The socket snapshot 8.7 ms after the
first 304 marker puts the last successful receive and send on UDP generation
43 about 0.575 s before the marker (3,609,885 bytes received, 328,233 sent,
zero recorded I/O errors). Generation 44 exchanged data about 0.234 s before
the marker and continued for at least a minute afterwards. Several TCP/443
connections also transferred bytes in the preceding ten seconds. The role of
each UDP flow and the operation that timed out remain unidentified. For the
next comparison, identify the first timed-out operation in the player log
and check whether the same operation completes on a successful join.

The emulator 0.85 player log contains “Connection timed out” on failed
fallocate calls for mmap-backed local storage. The same wording can thus
occur on a local operation. The diagnostic client now records the first
timeout-worded line in each of four groups (fallocate, Network log, HTTP
or curl text, other), with byte offset and allowlisted terms only. It also
revisits the physical 0.85 disconnect window if its log is still present.

Physical 0.86: the experience-start marker precedes the first observed
304 by 66.41 s. The first classified timeout text was a failed fallocate
for mmap of _memProfStorage (player-log offset 1699). The client later logged
RakNet timeout wording and a curl connection timeout. Seven timeout-worded
errors in the first disconnect window before 304 all identify the same
memory-profile allocation operation. The Network log then records connection
lost timeout, reason 304, and subsequently corrupt/missing. UDP generations
45 and 46 still exchanged bytes in the final ten seconds, without recorded
socket errors. Neither the curl request nor the trigger of the game-session
timeout has been identified. Correlate curl operation, service class, result
and monotonic completion time with the join and disconnect on the next run.

### 0.87 physical storage comparison

In the physical 0.86 client report, all three observed getAllocatableBytes
queries failed with guest EPERM and returned zero. The cache write/rename/read
probe succeeded. These observations do not establish the volume's capacity
or link the storage failure to 304.

0.87 tries an exclusively created regular file in the same activity directory
if querying the directory returns EPERM/EACCES. It logs whether the file
opened, the descriptor query result, and the measured available byte count
on success. Native guest statvfs64, fstatvfs and fstatvfs64 use the same
conversion as statvfs on the supported 64-bit client. The cache probe also
records the Android return code from the same posix_fallocate adapter using a
102400-byte request on its own scratch file. The allocator backend remains
the SDK implementation. On a failed query the JNI fallback remains zero.
Test physical hardware for both a positive measured capacity and a successful
allocation before crediting either path. The three Linux descriptor/activity
tests passed and all 645 package payloads passed extraction verification.

Physical 0.87, menu checkpoint: all three directory queries returned EPERM.
The scratch file opened on every retry, but its descriptor query also
returned EPERM each time. The JNI result remained zero with measured=0.
Both independent 102400-byte posix_fallocate probes returned Android ENOSYS
(38). The ordinary cache write/read/rename probe passed both times. These
failures already occur before starting an experience; this checkpoint
establishes neither actual disk capacity nor the cause of disconnect 304.

UT99-Orbis comparison: its trace_interpreter_entry.c forwards a guest
fallocate request to the Linux host. The native Orbis resource bridge handles
ftruncate for its private memory object. Neither path supplies a measured
free-space value or a disk reservation for a regular PS4 cache file. No
hardware-verified implementation of either operation was found in that port.

### Emulator-only storage prototype after 0.87

The existing shadPS4 binary returns a constant 1048576 KiB from the
temporary AppContent space query. SaveData provides an observable quota on
a separate application volume. A standalone Orbis guest created a private
1024-block SaveData volume. In two independent profiles the free block
sequence was 1024, 768, 1024 across an 8 MiB synced write and unlink.
On an exclusively created second file it wrote and synced 102400 bytes,
verified every byte via mmap, modified the final byte via MAP_SHARED,
synced, unmapped, reopened and verified the byte. Unmount and reopen of
the existing volume returned the original quota. CREATE on first use and
RDWR when reopening worked. CREATE2 alone returned NOT_FOUND on this
emulated title/firmware combination. No user saves or session state used.
Reproduction: build/storage-lab/probe.c and build/storage-lab/run.sh.
This measures the save volume's quota. It does not measure /data, replace
general posix_fallocate or establish a change to the Roblox join outcome.

### 0.89 integrated SaveData cache

Weekend packages can enable client-save-cache (--save-cache in the package
builder). The client opens the user's RobduxCacheV1 SaveData area or creates
it when missing. The 8192-block quota is 256 MiB. Roblox's cache directory
and the two observed scratch-file families use this mount. The JNI available
byte query reads its free block count. Mount/query setup failures fall back
to the activity directory and are logged. Authentication state stays in its
existing private storage. This quota describes only the cache volume.

For SDK ENOSYS on an eligible writable, freshly truncated scratch descriptor,
the client writes the requested zero bytes and syncs the file. It preserves
the guest descriptor position and checks file identity and final size.
Other descriptors and ranges retain the native result. The early 0.88 trial
handled the large allocation but rejected repeated profile-file allocations
after descriptors were reopened. Use 0.89 for the comparison. Measure mount
status, quota reads, requested/actual bytes, error, duration and sample count
in cordial-client-probe.log. The older generic allocation probe still
exercises a different file and can correctly report ENOSYS.

0.89 cold shadPS4: actual Roblox allocations succeeded for 102400 and
104857600 bytes. The large write and sync took 45 ms. Quota samples went
from 268435456 to 144211968 available bytes. The engine rendered and its
player log contained zero failed-to-fallocate messages in the captured run.
All 646 package payloads passed extraction checks. Package SHA-256:
95f90154b44b71376bd5a23543c8967d9508967cd74b151d52c271d0c0c65a1c.

The same 0.89 package reopened a copy of that cache on the second shadPS4
launch. Initial available space was 143392768 bytes and the 100 MiB write
and sync took 78 ms. Roblox presented frames on both launches. The final
player logs for both launches contained zero failed-to-fallocate messages.
These are startup tests; neither joins an experience or reproduces 304.

### 0.90 startup directory handling

Physical 0.89 successfully mounted SaveData. Its first query reported 8148
free blocks out of 8192 (266993664 bytes). JNI_OnLoad returned, then the
client logged FAIL Activity directory, ran guest finalizers and produced no
resource timeline. The console generated a 0.89 crash report. The directory
loop combined obb, external and cache; neither the failed path nor the
terminal fault location is established by the 0.89 log.

0.90 checks the native directory type before creation and after a native
sceKernelMkdir attempt. Logs include directory role, mkdir result and lookup
errno. SaveData cache activation follows directory checks and a successful
scratch write, rename and readback on that mount. An unusable cache mount
is released and startup uses the original activity directory. The fallback
cannot report SaveData quota or claim successful SaveData allocations.

Verified the exact extracted 0.90 package in two isolated shadPS4 runs.
The normal run presented after 26.224 s, succeeded on both observed scratch
allocations and logged no failed-to-fallocate player messages. In the second
run, an ordinary file at the cache directory name triggered the fallback;
the client presented after 25.941 s and passed the activity cache probe.
This is a controlled directory conflict, not a reproduction of the unknown
physical directory error. All 646 package payloads passed verification.

### Physical 0.90 disconnect and 0.91 recovery

The physical 0.90 menu and join completed through activity-directory fallback.
Mount returned 0x809f000f (BROKEN). Three JNI storage checks returned zero
on EPERM and three generic 100 KiB allocation probes returned ENOSYS.
First observed 304 followed the experience-start marker by 64.17 s.
The engine recorded connection lost timeout, reason 304 and then corrupt/missing.
This run did not exercise SaveData during the join. The console's mount error
and the later Roblox disconnect are distinct events.

0.91 opens RobduxCacheV2 only if opening the original RobduxCacheV1 returns
BROKEN. Both cache names and mount return codes are logged. Only NOT_FOUND
triggers creation. No cache deletion or formatting is requested.

Both 0.91 shadPS4 starts presented frames. An isolated invalid primary save
and backup produced the same 0x809f000f as the physical 0.90 mount. The exact
packaged client then mounted V2, materialized the 100 MiB app cache (50 ms)
and the 100 KiB profile allocation, with no failed-to-fallocate messages in
the captured player log. With an empty profile it mounted V1. Both runs
exercised startup only. All 646 packaged payloads passed extraction checks.

### Physical 0.91 input and 0.93 Shift Lock mapping

The first observed 304 occurred 67.09 s after the physical 0.91 experience
start, compared with 64.17 s on 0.90. V1 returned BROKEN and V2 mounted,
but cache directory creation on V2 returned 0x80020016. The client therefore
used the activity directory. This join did not test an active SaveData cache.

Physical input reported direct=0 with a connected controller and full left
stick deflection. The package did contain client-direct-pad. The input
startup now checks that marker using the same file-open test as the other
package markers. The intermediate 0.92 enabled gameplay routing. In 0.93
clicking L3 forwards left Shift (evdev 42); holding it generates no repeat,
and release sends key up. Camera lock behavior belongs to the experience.
Left stick maps to WASD, right stick to camera drag, Square to Space,
Triangle to E, D-pad to pointer, Cross to click and Circle to Back.

Verified the 0.93 package (646 payload files) and its full FTP readback.
In an isolated shadPS4 input test, two L3 presses and releases produced
exactly two key=42 down/up pairs through the running client's JNI callback.
The host input regression also checked that a held L3 generates no repeat.
Avatar movement and camera lock in an experience on hardware remain unverified.

### Error 304 and the 0.94 fallback allocation test

The physical 0.91 trace recorded reason 304 at 67.09 seconds after the
experience start. Roblox's archived ConnectionError enum assigns 304 to
AndroidAnticheatKick, 266 to DisconnectTimeout, and 298 to NetworkTimeout.
The packaged engine contains the AndroidAnticheatKick name. The timeout
wording in the physical player log does not identify the trigger.
[Roblox ConnectionError definitions](https://github.com/Roblox/creator-docs/blob/b1fd57aade163877ed5438a6a4d7f59a00ce0d26/content/en-us/reference/engine/enums/ConnectionError.yaml#L296-L298)

Android apksigner verified the local source APK. The extracted PS4 packages
for 0.91, 0.93 and 0.94 each contained a byte-identical APK, x86_64
libroblox.so and all 605 loose APK assets at the original paths. These checks
cover bundled resources. They do not measure later downloads or physical disk
reads. The missing StudioContent directory seen on the PS4 was also absent
from the signed APK and from the emulator run.

0.94 keeps scratch allocation available when SaveData cache setup fails and
the port uses its activity directory. The emulator tests used Build a Keyboard!,
a conflicting cache entry to force fallback, and EPERM for file and directory
capacity queries. The guest saw zero available bytes. In 0.94 the 100 MiB
cache allocation succeeded and the player log contained zero failed-to-fallocate
messages through 151.59 seconds after experience start. The console has not
run this candidate.

With the same two injected storage faults and the same experience, the older
0.93 client logged 2,875 failed-to-fallocate messages and no 304 through
150.85 seconds after experience start. The emulator therefore reproduced
the allocation failure but did not reproduce the console disconnect in either
run. The physical trigger remains unknown.

Physical 0.94 captured in build/physical-094-304-99v_g1f3. The first 304
marker followed experience start by 66.28 s. In the activity-directory fallback
the app-cache reservation wrote 104857600 bytes in 4264 ms with error zero.
The memory-profile reservation reported success through sample 1024. The three
activity capacity queries still returned EPERM and zero measured bytes.
In the current disconnect window the engine continued to report errors naming
_memProfStorage, without the failed-to-fallocate wording seen in archived
runs. The sanitized entries do not identify the failing operation. No specific
missing resource was identified. The storage fix worked on hardware and the
disconnect persisted.

In that 0.94 capture, SaveData V2 reported 8,148 free 32 KiB blocks
(266,993,664 bytes). Creation of both cache directories succeeded. The
exclusive creation of the first probe file inside rbx-storage returned EINVAL.
The probe used a dot-prefixed filename and mode 0600. The trace does not
distinguish filename, mode and open flags. The port then unmounted V2 and
queried capacity on the activity filesystem. A PS4 storage-only test can
vary one file-creation parameter at a time, then sync, reopen and verify
on V2 and measure its quota before and after a multi-block write. Only route
the measured V2 quota to a caller whose data actually lives on V2.

A later physical 0.94 run, captured in build/physical-094-playing-u823tqof,
reached 230.31 seconds after experience start with zero 304 markers and
continuing presentations. It still used activity-directory fallback and its
capacity queries returned EPERM and zero. This observation rules out zero
reported capacity as a sufficient condition for the earlier disconnect in
all sessions. Read-only VideoOut captures show large black silhouettes and
fine horizontal artifacts across colored 3D surfaces, while HUD text remains
readable. Display metadata changed during capture, so tearing from readback
remains a limitation. Screenshots remain private in build/.

### Physical SaveData mode diagnosis during successful gameplay

Read-only capture with the CPU paused for 1.06 seconds preserved VideoOut
metadata and still showed the black silhouettes and horizontal artifacts.
The process was detached successfully. The earlier tearing limitation no
longer accounts for the entire visual symptom.

A debugger RPC test in verified RBDX00002 PID 132 mounted the otherwise unused
RobduxCacheV2. With identical exclusive-create flags, mode 0600 failed for
both dot-prefixed and ordinary filenames. Modes 0666 and 0777 succeeded for
both names. Each successful case wrote 65536 bytes, synced, reopened, read
and compared all bytes, then unlinked the file. Free blocks went from 8146
to 8144 and returned to 8146 in all four cases. The volume was unmounted.
The first test attempt used an undersized readback scratch region and failed
readback. Its file was explicitly removed before the corrected test, which
reused its allocated scratch and RPC stub. Private results are under
build/storage-rpc-094. The test allocated 128 KiB of debugger scratch that
remains until process exit.

The port now uses 0666 for its SaveData preparation probe and for guest-created
files translated onto that title-private volume, and 0777 for its directories.
Other filesystem paths retain their caller modes. Host tests passed 32/32.
This corrects the demonstrated reason the preparation probe discarded the
measurable volume. Gameplay with the changed port remains unverified. It does
not establish a cause for error 304 or the rendering defects.

0.95 local candidate uses the SaveData mode correction and the same client
markers as 0.94, including the 128 MiB texture budget and disconnect/resource
instrumentation. The package is Robdux-SaveData-Modes-0.95.pkg. It requires a
full client run to verify mounted-cache usage and measured capacity.

The final captured 60.244 s of the successful 0.94 gameplay run contained
902 presented frames (14.972 FPS). Inclusive adapter time per frame was
32.91 ms draw, 16.87 ms uniforms, 9.07 ms texture, 5.50 ms vertex packing,
4.73 ms wait and 14.12 ms presentation. Nested phases overlap. The window
was captured after the debugger screenshot. It establishes a baseline for
this scene, without identifying the cause of the black surfaces.

### Physical 0.95 with invisible avatar and 304

User reported movement and jumping with an invisible avatar before disconnect.
Capture build/physical-095-304-0jspkaw9 records the first 304 at 63.05 s after
experience start. SaveData V2 mounted and remained active. Capacity queries
succeeded, reporting 266108928 bytes before the large cache reservation and
152797184 bytes later. The 100 MiB cache reservation succeeded in 24760 ms.
Memory-profile allocations succeeded through sample 1024. This demonstrates
that the observed 304 persists with measured positive available capacity and
successful reservation. The physical storage correction is verified, while
its 100 MiB write is substantially slower than the previous activity-path
write. Rendering varied between black geometry and an invisible avatar,
according to the user. The trigger of either rendering symptom is unresolved.

### Shared writable mapping failure and 0.96

A 12-second diagnostic capture in the running 0.95 process recorded repeated
mmap rejection with bytes=114688, protection=3, flags=1, file_backed=1,
shared=1 and Android errno=95. This is a shared writable file mapping.
The size is consistent with 102400 bytes rounded to 16 KiB pages. The trace
contains no filename, so the association with _memProfStorage is an inference.

A separate native test on the same physical PS4 mounted-cache path successfully
mapped a new 128 KiB regular file shared/read-write. Bytes written through
the mapping were verified through file read after fsync. The mapping was
unmapped, file closed and test file deleted. The existing runtime explicitly
rejected this supported operation.

The mapping bridge now supports non-fixed shared file mappings with read/write
protection through the native kernel. It validates descriptor access, tracks
whether each file region was initially writable across splits/protection
changes, and forwards msync for file-backed regions. Read-only file mappings
retain their protection guard. Private/fixed file mapping behavior is unchanged.

Host shared_file_mapping, android_descriptors, android_descriptors_readonly and
direct_backing_ownership passed. The updated native file_mapping_probe passed
in shadPS4 with exit zero in run-ksbn3wtp. Tests cover aliases, mapped writes,
sync, close/reopen persistence and permissions. Earlier emulator attempts
exposed a protection assertion and a missing descriptor permission check in
that emulator, addressed with explicit bridge guards. Physical msync through
the updated bridge and Roblox gameplay remain unverified.

The live diagnostic restored its original logging sink. A diagnostic FILE
and two 4 KiB RPC scratch allocations remain until process exit. Full gameplay
logs and proprietary data remain local. Error 304 and the black geometry are
not established as consequences of the mapping rejection. The deliverable
candidate is build/update-096-release/manifest.json. Earlier 0.96 directories
are intermediate artifacts and must not be installed.

### Physical 0.96 follow-up

User reported an invisible avatar and 304 on the first join. On rejoining the
same experience, the avatar appeared and could move and pick up a package,
then geometry became black and 304 followed. Capture
build/physical-096-304-b52oq6el records BROKEN (0x809f000f) for both V1 and V2,
with activity-directory fallback and EPERM/zero capacity. The cause of the
new V2 failure is unknown. Preserve these volumes for investigation.
The current disconnect-context windows contain 304 without the previous
_memProfStorage/fallocate phrases. This is limited to sampled windows, and
does not prove all mappings succeeded. The circular resource trace has
already overwritten the experience-start and disconnect markers, preventing
reliable join-to-disconnect timing for this capture. Error 304 and rendering
corruption persist despite the shared-mapping implementation.

### Upstream comparison after 0.96

Upstream docs/HANDOVER.md documents 304 on Linux Cordial at approximately
60 seconds per individual server connection. It also retracts a seemingly
successful 100-second session after discovering three shorter connections
caused by teleports. Our 230-second physical session and 150-second emulator
observations measured elapsed experience time, not individual connection
lifetimes. They remain observations of no captured 304 in those windows,
but cannot alone establish a connection survived the reported deadline.
https://github.com/luohoa97/cordial/blob/main/docs/HANDOVER.md

Apollo's own settings implementation mounts SaveData, writes settings and
unmounts immediately. Our long-lived scratch/cache usage requires a separate
lifecycle review. That comparison identifies a design difference and does not
prove the cause of the observed BROKEN volumes.
https://github.com/bucanero/apollo-ps4/blob/main/source/settings.c

Cache/graphics hypothesis review: black geometry appeared both during 0.94
activity-directory fallback and in the user's later reports. This does not
exclude stale/incomplete cached assets, but does not isolate SaveData as the
cause. The 0.95 post-start cache probe failures were create/EINVAL with the
old default 0600 mode. Both recurring client_probe.cpp call sites now select
0666 for paths inside the mounted title cache, matching the startup probe.
The corrected client target builds. This diagnostic correction is local and
is not included in the already delivered 0.96 package. A future comparison
must hold APK, executable, experience and camera constant while using isolated
fresh cache directories and preserving the existing caches.

### Cache A/B preparation on unchanged 0.96

After the user restarted to the native Robdux menu, the debugger verified the
0.96 executable fingerprints, zero client presentations and an inactive
Activity. In PID 77, native rename preserved the old activity cache at
/data/robdux-weekend-activity-v2/cache-before-ab-1795436086922017231.
Native mkdir successfully created an empty replacement cache with mode 0700.
Both operations returned zero. Account/session files and shader-cache paths
were not moved. The test covers the activity cache directory only, not every
client storage location. Journal and preparation script are in build/cache-ab-096.
The first attempt had refused mutation because Roblox had already presented
frames. The successful attempt left 4 KiB of RPC scratch until process exit.
Before interpreting the two runs, verify that startup actually uses activity
fallback rather than a recovered SaveData mount. Preserve the new cache between
first and second joins. Capture each run before restarting to avoid log loss.

First fresh-cache run captured in build/cache-ab-first-playing-zo789z1_.
Startup confirmed both SaveData mounts BROKEN and activity-cache fallback,
so the newly created activity cache was selected. All three captured cache
probes passed. At 148.17 seconds after experience start there were zero 304
markers and presentations continued. User reported black corruption while
play remained possible. A subsequent unpaused screenshot shows a visible
colored avatar carrying a colored crate and thin horizontal lines. Metadata
changed during the read, limiting interpretation of those lines. This capture
supports intermittent/view-dependent appearance; it does not show the earlier
large black silhouette at that instant. Preserve this newly filled cache for
run two. Session duration still does not establish individual connection age.

A controlled user rotation in the same running fresh-cache session reproduced
the graphics defect. Stable paused captures at frames 4033 and 4546 show black
world/character silhouettes and dense horizontal bands. After the user turned
back right, stable capture frame 5026 shows the avatar, road, trees and crate
colored without those bands. All captures used the same PID 77 and executable,
with unchanged VideoOut metadata per capture and successful detach. Pauses
were 1.155, 1.161 and 1.254 seconds. These images demonstrate reversible
view-dependent corruption. They prioritize rendering-state/depth/shader/resource
sampling investigation; they do not isolate a particular pipeline stage.
Private captures are in build/cache-ab-first-playing-zo789z1_/display-*.

Fresh-cache run subsequently stopped presenting after user pressed Leave.
Capture build/leave-096-mtdhl4ql contains two snapshots eight seconds apart:
presentations stayed 8407 while main polls increased from 42139 to 42670.
The process remained alive as PID 77. A fingerprinted debugger snapshot of
29 threads detached successfully. Symbolized frames in our adapter show the
main thread in poll_event, network event loops in polling, and many worker
threads in futex waits. This single snapshot does not identify a deadlock or
its owner. Cache A/B run two remains pending. Preserve the filled test cache
through restart; the Leave failure is a separate observed completion failure.

Follow-up user report of 304 captured in build/cache-ab-late-304-g2lm2_8x.
Current trace records experience start at 148977654 us and first 304 at
212331728 us, a 63.354074-second interval. The latest presentation count is
1008, compared with 8407 in the previous Leave capture, and monotonic times
are reset. These logs therefore must not be treated as one continuous Leave
hang. Activity fallback remains selected. The assistant made no cache changes
between captures. Whether the user restarted after Leave should be confirmed
before labelling this a fully controlled second-run result. A fresh-cache
session followed by 304 on reuse strengthens the cache-state hypothesis but
does not identify a causal file or exclude session/connection differences.

User confirmed the subsequent 304 attempts were after restarting both the
console and Roblox following the crash. Two retries both produced 304.
The fresh activity-cache run had allowed substantially longer gameplay before
Leave stopped presentation. This strengthens a persistent-state/cache or
crash-recovery hypothesis. It does not distinguish contents written during
normal play from changes caused by the crash or startup recovery. Preserve
both cache-before-ab-1795436086922017231 and the currently filled activity
cache. A causal comparison needs file inventory/readability/hash evidence and
one controlled cache-state change with the same executable and experience.
Do not treat the console restart as a cache-only experimental variable.

## 2026-11-24: `1.04`–`1.07` storage/AppBridge/ELF RX/Android identity and `304` kernel boundary

### `1.08` raw-syscall physical result — retired, do not relaunch

- `build/update-108-raw-syscall/Robdux-Guarded-1.08.pkg`, SHA-256
  `a689e248c52b57bb344fd67b4527fe81cbd7b177ff444d4536f1020dcf9e1368`,
  `538,116,096` bytes, full extraction verified (`645` entries).
- Uses the exact preserved `1.07` engine `2.748.0.1527`, APK and settings. The
  payload comparison differs only in the new probe marker, executable and SFO.
- Full installed-package FTP readback matched the candidate hash. The package
  launched as PID 183 and wrote `RAW_SYSCALL begin`, then blocked in the first
  raw syscall 257 before `libroblox.so` loaded. No return-value line was
  written. A fingerprinted register/stack snapshot placed its only thread at
  `raw_syscall_probe.cpp:29`, immediately after the syscall instruction, called
  from `main`; debugger detach succeeded. ps4debug-NG 1.3.2 was loaded and owns
  custom syscall slots 257 through 262, so this run measures a collision with
  that live owner, not the original Orbis `lio_listio` entry.
- A system-service close request timed out and an independent process inventory
  still showed PID 183. It was not retried. Evidence is under
  `build/raw-syscall-108-physical/`. Do not launch `1.08` again.

### Summary of `1.04`–`1.07` physical PS4 results (`2.748.0.1527`)

- **`1.04` (`Robdux-Storage-Policy-1.04.pkg`, `build/physical-104-304-capture`):**
  - `RbxStorage` SQLite initialized (`dbopencount=1`), `SharedPreferences` persisted cleanly, and `"WAITING FOR FIRST FRAME"` stalled for `78.49 s` (`60,336 ms + 18,150 ms`) due to `--save-cache` zero-filling + `fsync`ing `100 MiB` + `63.5 MiB` on encrypted `/savedata0`, plus `lstat` `EPERM` on `/savedata0`.
  - Disconnected with `reason=304` at `217,723 - 157,291 = 60,432 ms` (`60.43 s`).
- **`1.05` (`Robdux-Surface-Bridge-1.05.pkg`, SHA-256 `5a74338127202c715216703b5ebdeadfff8fdef969c1f82e7e803c799aba4a7c`, `build/physical-105-304-capture`):**
  - Restored fast `/data` cache mode (`6.14 s + 3.31 s` allocation, `0` `STORAGE_IO_ERR`), added `/savedata0` to `cordial_loader_lstat` `EPERM -> stat` fallback, wired all 9 `JNIActivityLifecycleCallbacks`, and added `ActivityBoundary::update_surfaces` (`surfaces updated app=1 game=1`).
  - Disconnected with `reason=304` at `107,554 - 47,070 = 60,484 ms` (`60.48 s`), with `0` socket errors in `cordial-native-network.log`.
- **`1.06` (`Robdux-Boundary-Trace-1.06.pkg`, SHA-256 `6e8ef0ddeb8fdf9123888534d2a9c8b5c0806e3331f00220f88a54bd45fccd77`, `build/physical-106-304-capture`):**
  - Added deduplicated `BOUNDARY_TRACE` instrumentation across `open`, `fopen`, `stat`, `lstat`, `statvfs`, `access`, `readlink`, `opendir`, `syscall`, `prctl`, `sysinfo`, `ptrace`, and `waitpid`.
  - Recorded **zero** `libc` calls to `/proc`, `/sys`, `/dev`, `/etc`, or `syscall()` between `11.19 s` and disconnect (`110,247 - 49,688 = 60,559 ms`, `60.56 s`).
- **`1.07` (`Robdux-Android-Identity-1.07.pkg`, SHA-256 `1a551759f4a5166463e99481db184822f2d780eb48f6c0527a41f725fe96302c`, `build/physical-107-304-capture`):**
  - Enabled upstream `patches/0001-map-engine-text-read-only.patch` in `ports/orbis/linker/prepare.rs` and `W^X` anonymous `PROT_EXEC` support in `ports/orbis/linker/io.c` so `libroblox.so` `.text` maps `PROT_READ | PROT_EXEC` (`RX`, never `RWX`).
  - Aligned `CordialIdentityDiagnostic`, `InitParams`, `SessionBoundary::getPlatformName`, and `properties.cpp` (`ro.build.version.sdk=33`, `ro.build.version.release=13`, `ro.build.type=user`, `ro.build.tags=release-keys`, `ro.debuggable=0`, `ro.secure=1`) to a consistent `android-tablet` Cordial profile, plus `PROP_TRACE`.
  - `PROP_TRACE` recorded **zero** `__system_property_get` calls, `BOUNDARY_TRACE` recorded **zero** `libc` calls after `13.09 s`, `JNI_THROWABLE` = `0`, and `reason=304` still arrived at `101,094 - 40,576 = 60,518 ms` (`60.52 s`).

### `reason=304` root cause: raw Linux syscalls vs FreeBSD/Orbis kernel

- **Observed upstream (`docs/vr/dynarmic-design.md` §9.6):** Approximately 62–67 s after joining, an engine worker thread executes raw Linux syscalls directly (`openat("/proc/self/maps")` -> `fstatfs` -> `read` -> `lseek` -> `read` -> `close`) without calling `libc.so`. When `openat` or `fstatfs` fails (`ENOSYS`), the client does not crash and the server disconnects with `reason=304` at ~67 s; when answered by real Linux `procfs`, 6/6 300 s runs pass. Upstream's control also showed the check does not run in every session (1 stop in 2), explaining occasional longer runs (`0.94`, `0.96` fresh cache).
- **Linux vs Orbis OS:** Android uses the Linux kernel, Linux syscall numbers, and `procfs` (`/proc/self/maps`), so Linux hosts (including `shadPS4` on Linux) execute raw `x86_64` `syscall 257` (`openat`) and `138` (`fstatfs`) against a real `/proc/self/maps`. Native PS4 Orbis OS runs a FreeBSD 9-derived kernel; the installed OpenOrbis syscall table maps `257` to `lio_listio` and `138` to `utimes`, and Linux `procfs` does not exist. In the physical `1.08` run, ps4debug-NG 1.3.2 owned slots 257 through 262; the raw call collided with that live owner and blocked. Stock `lio_listio` behaviour remains unmeasured.
- **`INFERRED` & project boundary:** It is **inferred** from the matching ~60.5 s `reason=304` deadline, zero post-startup `libc`/`__system_property_get` calls, and upstream §9.6 that `2.748.0.1527` (`x86_64`) fails the same inlined raw-syscall `/proc/self/maps` check on Orbis OS. Per `AGENTS.md` and `ADR-001`, `libroblox.so` is never patched/hooked and synthetic `/proc/self/maps` state is never fabricated; native Orbis OS therefore remains blocked on `reason=304` whenever the server schedules that check.
