# Optimised native boundary checks

The original build/orbis-loader cache had no CMAKE_BUILD_TYPE and built the
owned runtime without optimisation. A separate build/orbis-loader-opt uses
RelWithDebInfo (-O2 -g -DNDEBUG); the original artifacts remain the control.
Use the existing native configure command with a separate build directory and
-DCMAKE_BUILD_TYPE=RelWithDebInfo. Pass --build-dir build/orbis-loader-opt to
run-emulator.py. Donor sources/archives and proprietary client inputs are unchanged.

Two failures became visible in the optimised native mutex fixture:

* run-95mkbqdf fails locale_guest.c:72. The locale object's relocation table
  shows a compiler-generated wcslen call replacing the 32-bit code-unit loop.
  SDK headers declare 32-bit wchar_t but its wide-string implementation consumes
  16-bit units. Extend wide_memory.cpp's existing -fno-builtin protection to
  locale.cpp. This preserves the implemented ABI instead of calling that SDK path.
* run-7s13_v92 passes locale, then fails scaling MXCSR controls1. Disassembly of
  our own math object shows ldexp tail-called after both MXCSR restores. Strict
  FP semantics plus -fno-builtin keep the operation inside GradualUnderflow;
  the corrected object calls ldexp between the control change and restoration.

Final optimised native controls all pass with complete runner cleanup:
mutex run-k_yl1boh, looper run-wx3u4nj_, Activity run-qdf2tiim,
TLS run-i324408n, wide-memory run-14gcgk63. GPU integer/ETC2/culling/cube/UBO
fixture run-25o3e3jy also passes with Vulkan validation. Host suite86/86 passes.
The existing fixtures caught both failures; no checks were disabled to pass them.

CPU sampling uses perf cycles:u at99Hz, only against the owned emulator pid.
Raw perf files stay private under ignored build/. Use DEBUGINFOD_URLS= when
reporting to avoid external symbol downloads. For owned eboot samples, subtract
the actual module load address from perf script's IP before llvm-addr2line on
that exact ELF. The memfd file-offset symbol shown by perf report is NOT the
virtual address. Do not interpret client-library addresses as owned code.

Unoptimised run-a93v9wvh: the30-second joined/loading sample has7011 samples,
5166 in owned guest addresses. Address-to-source aggregation attributes17.5%
to donor surface addressing,11.2% looper.cpp,7.2% poll.cpp,5.7% mutex.cpp and3.6%
to mip packing. These are CPU-sample proportions, not wall-time or frame-rate
measurements. The600s run completes normally;661 presentations are not an FPS
benchmark. The standalone Orbis client has no Cordial MCP endpoint; input and
captures use its existing private platform harness.

The optimised real run-o7wr6nyf reaches the textured zoo and responds to Escape,
but W/2000ms plus keepalive still shows no clear displacement. It later exits133
at glTexStorage2D. The new rejection report establishes the cause: CPU texture
budget268435456, resident264492008, requested5592404, replaced0, direct343457792;
the request is a1024x1024 ETC2/EAC texture with11 levels. This was the bridge's
CPU budget, not a native allocation failure. See [CPU texture budget](../graphics/CPU_TEXTURE_BUDGET.md).

Its30-second sample contains6642 samples. The owned surface-addressing source
accounts for21.7%, mutex.cpp8.7%, mip packing4.6% and looper.cpp1.0%. Different
loading/network content and sample proportions prevent a speedup claim; this
is a hotspot direction, not a controlled FPS benchmark. No gameplay success or
physical PS4 claim follows from the optimised ABI tests.
