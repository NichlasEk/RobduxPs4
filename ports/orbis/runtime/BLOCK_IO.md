# Fortified fread/fwrite and overflow

The stdio provider now implements __fread_chk and __fwrite_chk using Android's
size_t ABI and existing opaque FILE translation. For a non-overflowing product,
a compiler-known buffer capacity below size*count triggers abort before I/O.
Multiplication overflow takes the ordinary fread/fwrite failure path instead:
zero elements, Android EOVERFLOW and the stream error flag. Both plain adapters
now enforce that policy before native I/O; native libc must not receive a wrapped
byte count. Zero-size transfers retain their normal no-op behavior.

The overflow helper locks the native stream while setting its error flag.
Orbis uses the existing SDK __fseterr function, audited in the hash-pinned
libc.a ext2.lo: it sets F_ERR (0x20) without touching cursor/buffer state.
The glibc host uses _IO_ERR_SEEN under the same stream lock. Other host libcs
need an explicit adapter; no guessed FILE layout is applied to Android memory.
ErrnoScope keeps native errno isolated and reports the Android error.

The NDK fixture tests full and partial element reads, embedded binary bytes,
EOF/clearerr, exact capacities, zero transfers, and two overflowing products
(including a product that would wrap to zero) through all four entry points.
It verifies canaries, unchanged bytes and file position, stream error/EOF flags,
standard-stream identity translation, and independent native file readback.
The error-flag-omission control fails the fixture. Separate host subprocesses
verify SIGABRT for fread/fwrite buffer-bound violations; removing those bounds
checks fails that control. Fatal behavior is not tested on physical PS4.

Behavior references are AOSP bionic commit
731631f300090436d7f5df80d50b6275c8c60a93, libc/bionic/fortify.cpp and
libc/stdio/stdio.cpp. Local reference snapshots stay under ignored build/.
The Cordial MCP cannot start before client relocation, so actual NDK ELF and
standalone loader probes are used. See verification.json for exact reports.
