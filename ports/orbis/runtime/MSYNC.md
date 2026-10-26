# msync on owned anonymous mappings

The current mapping provider only creates private anonymous mappings. msync
validates its flags and the whole rounded 16 KiB interval against that registry.
There is no file backing to write back for these mappings. Content and protection
are preserved; sync, async, invalidate and flags=0 are accepted. Simultaneous
sync/async and unknown flags are EINVAL. Invalidation of locked or uncertain-lock
regions is EBUSY. An uncovered range or length/address overflow is ENOMEM.
Zero length succeeds after flag/alignment validation, without inspecting memory.
A mapping mutex serialises validation with guest map/unmap/protect/lock changes.

Linux semantics were checked against the primary implementation:
https://raw.githubusercontent.com/torvalds/linux/master/mm/msync.c
In particular, only shared file mappings require synchronous file writeback.
This adapter does not claim to synchronise files. Foreign/native/loader mappings
are outside the registry and fail ENOMEM, even if they exist natively. General
file mapping, writeback and foreign mapping discovery remain unsupported.
The existing emulator posix_msync is an unconditional-success stub and is not
called. A temporary equivalent false-success control fails fixture 672.

NDK tests cover all valid flag combinations, unaligned/unknown/conflicting
flags, overflow, page rounding, contents, inaccessible pages, locked invalidation,
zero length and unmapping a hole. Host descriptor suites and native shadPS4
probes pass; see verification.json for reports. The client advances to missing
arc4random_buf, before constructors/JNI_OnLoad. MCP cannot attach at this stage.
Physical PS4 and Roblox gameplay are unverified.
