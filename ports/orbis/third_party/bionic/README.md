# Android error descriptions

`bionic_errdefs.h` is from the Android Open Source Project at commit
`731631f300090436d7f5df80d50b6275c8c60a93`:

https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libc/private/bionic_errdefs.h

Source SHA-256: `20adad662c5df1b785d28396b96b7509e1179a45d4c8957c5211682fb077e050`.
Its BSD licence and copyright notice are preserved in both the original header
and the generated table. These are public libc descriptions, not Roblox data.

`error_strings.inc` expands its symbolic errno constants with Android x86-64
NDK headers. Using native Orbis errno macros would assign some descriptions to
the wrong numbers. Regenerate or check it from the repository root with:

```
python3 ports/orbis/runtime/generate-error-strings.py \
  ports/orbis/third_party/bionic/bionic_errdefs.h /usr/bin/clang \
  /opt/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot \
  ports/orbis/third_party/bionic/error_strings.inc --check
```

The matching behaviour reference for the adapters is
https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libc/bionic/strerror.cpp
(SHA-256 `892a4fabfa869098f284b9d3e6b2fba6418f2d356690b342eb832ded24f2fd7a`).
Only the error table is vendored; the runtime wrappers are local code.

## BSD random reference

`random.c` is the unchanged public AOSP/NetBSD reference at the same pinned
commit, `libc/upstream-netbsd/common/lib/libc/stdlib/random.c`. Its BSD notice is
preserved. SHA-256: `568d7659fb4b44570f826b0a6bd2bdfab2b83bd776f62ad07313e9c91092941b`.
It is compiled only as an independent test-vector oracle, not linked into the
runtime. Android's `libc/bionic/rand.cpp` maps rand/srand to random/srandom.
The local runtime implements the default 31-word engine; initstate/setstate
are not exported. See runtime/RANDOM.md.

## Address resolver error descriptions

`gai_errors.inc` retains the 16 public descriptions and WIDE Project BSD licence
from Android tag `android-15.0.0_r1`, libc/dns/net/getaddrinfo.c:

https://android.googlesource.com/platform/bionic/+/refs/tags/android-15.0.0_r1/libc/dns/net/getaddrinfo.c

Source SHA-256: `2ebeccfd986134c281cb127002f9040f72bc17990af0fbfa022be1ce97846a9d`.
Only the descriptions are copied; resolver adapters are local code.

## Built-in Android services

`services.h` is the unchanged generated service/port/protocol/alias database
from the same Android tag, libc/dns/net/services.h:

https://android.googlesource.com/platform/bionic/+/refs/tags/android-15.0.0_r1/libc/dns/net/services.h

SHA-256: `a45600bebd2e5effb67b0ab8516b2bfc7472b3e129fa84a8c81ecab23a6eb0e0`. The generated data carries
no separate copyright header. The local bounded decoder is original code.
There are 545 entries; no host /etc/services is required.
