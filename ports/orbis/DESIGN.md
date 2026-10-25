# Native Orbis bootstrap

Status: initial implementation, 2026-10-25.

Orbis is a separate platform target. A native PKG cannot depend on a Linux
kernel, glibc, Wayland, GTK or desktop D-Bus services. Rather than pretend those
services exist, the first build isolates Cordial's existing loader and JNI
dependency and gives them observable tests.

ADR-011's GTK window and ADR-002's desktop shell remain unchanged for Linux.
This directory is an additional bootstrap target, not a replacement UI or a
working second runtime. The Rust application is not cross-compiled yet.

Use the pinned mcpelauncher/Bionic loader with the same RELR patches as the
desktop build. Platform changes are applied to a generated overlay; never edit
the submodules or discard Android validation to make an ELF load. Every new OS
bridge must preserve failure, and unsupported operations must remain visible.

The current file-mapping adapter eagerly copies private file bytes into whole
Orbis pages. It is deliberately limited: it does not supply shared mappings,
arbitrary 4 KiB protection changes, or an Android guest allocator. Kernel stat
layout is converted at the C boundary. An emulator success does not resolve
physical executable-memory permissions or validate arbitrary client binaries.

Next, measure a supplied Android client's ELF alignment, imports, TLS and dynamic
tags without executing it. Keep account data out of this phase. Extend the own
fixture to cover each required feature before enabling that feature for a client.
Only after the loader and ABI gates hold should Android activity/JNI bootstrap
and a renderer be connected.
