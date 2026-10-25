# Native MediaCodec bring-up

The shared provider supplies the 14 MediaCodec names imported by the inspected
Android client. It decodes H.264 (`video/avc`) through real FFmpeg into leased,
contiguous YUV420P byte buffers, with presentation timestamps, output-format
notification, EOS, flush and restart. Unsupported MIME types and encoders return
null; surfaces, crypto, encoder configuration and output rendering are refused.
This is not a complete Android MediaCodec implementation.

Input capacity defaults to 1 MiB (configurable up to 16 MiB); dimensions must be
even and at most 4096x4096. One input lease, eight packet slots and one output
lease bound storage. Handles are checked against a registry and are not reused.
The registry mutex serializes operations, with condition-variable notification.
Only one-thread decoder execution is enabled, and SIMD is disabled. Performance,
multiple simultaneous callers, B-frame streams, separate codec-configuration
packets, arbitrary client streams and Java/Surface integration remain unverified.
Configure accepts copied csd-0/csd-1 data but that path is not yet fixture-tested.

Native dependencies are the existing Pacbrew libavcodec 59.18.100, libavutil
57.17.100, libswresample 4.3.100, bz2 and zlib archives. They have not been rebuilt
from source in this checkout. Installed FFmpeg was built with encoders disabled.
Host testing uses the host FFmpeg installation, so it is a separate gate.

The NDK-compiled guest uses real media headers and library import declarations.
It checks every byte of two original decoded frames across flush and restart,
PTS, EOS, output metadata, lease invalidation, wrong-state calls and timed input
unavailability. The backend-only fixture independently checks decoding. See
FIXTURE.md for generated-data provenance. Tests do not start the Roblox client.

The native libc++ timed condition wait threw on an ordinary timeout (native
ETIMEDOUT=60), observed in run-e5j12o27 and run-rdlgp0b6. The adapter uses native
pthread wait calls directly on Orbis and handles this error value explicitly.
Finite waits use at most one-second realtime waits with monotonic deadline
accounting; realtime clock jumps during a wait and concurrent teardown are not
yet tested. Actual synchronization errors return UNKNOWN, not TRY_AGAIN.

Run `ctest --test-dir build/orbis-loader-host --output-on-failure`, or
`python3 ports/orbis/run-emulator.py --emulator /path/to/shadPS4 --probe codec_probe`.
The codec probe is opt-in in the emulator runner; it is part of host CTest.
Cordial MCP cannot exercise this pre-client Android/native ABI boundary, hence
these standalone probes. Verification metadata records exact run artifacts.
