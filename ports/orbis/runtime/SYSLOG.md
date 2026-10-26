# Android syslog family on the shared log sink

openlog, closelog, syslog, vsyslog and setlogmask are registered in the client
and logging probe's libc namespace. They reuse the existing serialised Android
log descriptor and ordinary-argument format validator. They do not connect to
a host syslog daemon or discard all records as a successful placeholder.

The adapter follows the API-26-style Android route: priority 0..3 becomes Android
ERROR, 4 WARN, 5..6 INFO and 7 DEBUG; facility is ignored. openlog retains a
borrowed tag, so callers must keep it valid. closelog resets that tag without
closing the shared output or resetting the mask. A zero mask queries rather
than changes it. Masked records are rejected before examining format arguments.
The default tag is the native executable basename configured by the bootstrap;
it is bridge identity, not a fabricated Android package name.

The installed NDK syslog.h documents LOG_PERROR as ignored before API 34.
This increment targets that older behaviour: options do not add PID prefixes,
console fallback or duplicate stderr output. Modern LOG_PERROR is not implemented.
Relevant primary implementations/documentation:
https://android.googlesource.com/platform/bionic/+/415daa8cca875d348c003a95cf7c44c9231eae75/libc/bionic/syslog.cpp
https://android.googlesource.com/platform/bionic/+/main/libc/include/syslog.h

Both native and Android errno survive each call. Bare %m expands from the saved
Android errno via the existing error table; %%m stays literal. Other formatting
reuses format.cpp, including its rejection of binary128/wide formats and fatal
%n policy. The message buffer holds 1023 bytes plus NUL; tags are capped at 128
bytes by the existing sink. Formats such as width-qualified %m remain unsupported.

syslog has a void API. Formatting/allocation/write failures therefore increment
a native dropped-message counter; they do not emit a fake successful record.
Filtered messages do not increment it. This counter is diagnostic metadata, not
an Android API. A failed write may have emitted a prefix; no rollback is claimed.
The output is not async-signal-safe. All providers must attach the same log module;
libc_symbols alone does not install syslog, just as stdio is attached separately.

Independent NDK tests verify the actual records, every priority, mask/query,
borrowed-tag mutation, close/default tag, integer/float/va_list formatting, %m,
truncation, preserved errno, unsupported-format accounting and a closed output.
Four workers emit 128 syslog records alongside 128 ordinary Android log records;
readback checks each complete line exactly once. A wrong-priority control must
fail. Final host/native reports and artifact hashes are in verification.json.

MCP cannot attach before relocation. The actual client now stops at ungetwc,
before constructors/JNI_OnLoad. No client startup or physical PS4 result is proved.
