# Opt-in file-boundary diagnostics

`run-emulator.py --client-file-trace` stages an explicit marker for client_probe.
Disabled by default. Requires the Activity diagnostic. The standalone Orbis
probe has no Cordial MCP endpoint, so the existing runner and native input
controller are used for this investigation.

Records contain an operation, descriptor/opaque stream identity, requested byte
count, result, native errno, sequence and return address. No paths, buffers,
cookies or identity values are included by this tracer. Existing emulator/client
logs remain private and may independently contain sensitive information.
The first 200000 records are emitted, followed by one explicit limit marker.
Native and Android errno are preserved. Sequence numbers order allocation of
records, not concurrent completion or log flushing. Emulator output may interleave.

Coverage: completed native open/read/pread/lseek/close calls and fopen/fread.
The epoll provider owns the effective close export, so it is traced as well as
the fallback descriptor provider. This is not a complete syscall trace:
validation/virtual descriptor early returns, fgetc, stdio-internal reads, mmap,
and writes are not included. A fortified wrapper may be the recorded caller.
`fread` reports complete elements times element size, not partial final bytes.
Native errno is useful for failed operations; success alone does not guarantee
that a libc implementation cleared it.

## Worker investigation, 2026-10-30

Real saved-session run `run-gmnpmv0l` (build/file-trace-run.log):

- Fresh native capture confirmed populated Home and then Steal An Egg details.
- Play dispatched; experience start count changed from 0 to 1. Loaded count
  was already 1 on Home and is not evidence of a joined game.
- Engine log reaches launchUGCGame, LuaApp pause, experience initialization,
  join with initialized datamodel, replaceDataModel and creation of the new view.
- Worker **A**, rather than B, faults at the same PC `0x20371e503`, reading
  `0x11600`. This does not identify a faulty thread implementation or function.
- Last worker file events include missing proc files. Those occur during Home
  too. No causal short-read explanation was established. A lack of a traced
  read is not evidence that no other I/O path was involved.
- DeviceUtils is absent from all three current APK dex declaration tables.
  docs/NEXT.md and native/init_params.cpp already document the same missing-class
  warning on the upstream client; no invented replacement was added.
- Old bounded shader translation failures remain separately observable; this
  run does not establish that any of them caused the worker fault.

The trace run predates adding effective epoll-close tracing. Final build passes
84 host tests and native block_io_probe `run-x7ye52rm`: existing guest data,
EOF, position, overflow and errno assertions run with tracing enabled, plus
explicit errno preservation at the trace limit. Emulator exit -15 is runner
cleanup after PASS. No physical console or gameplay acceptance.

Next investigation: correlate worker task execution with the datamodel/view
transition, using symbolic stacks and our boundary calls. Do not substitute
fake proc statistics, successful storage reservation, or class stubs merely
because they are the last warnings. The crash is still unresolved.
