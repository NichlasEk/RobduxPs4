# Calendar and time-zone ABI

Nine functions now share native calendar/time-zone state: tzset, gmtime,
gmtime_r, localtime, localtime_r, mktime, time, difftime and strftime. tzname
is the actual native two-pointer array; timezone is a signed 64-bit long and
daylight a signed 32-bit int. The addresses are exported directly, so changing
TZ followed by tzset updates the values observed by Android imports. There
is no disconnected constant time-zone placeholder.

Native time_t and struct tm match Android x86-64. Build assertions verify
64-bit time_t/long, 56-byte tm with alignment 8, all nine integer offsets,
gmtoff at 40 and zone pointer at 48. Independent NDK assertions and adjacent
canaries check the guest boundary. Native errno is preserved; failed calendar
conversion maps native EOVERFLOW to Android 75. mktime returning -1 with no
error is valid (1969-12-31 23:59:59 UTC) and does not clobber guest errno.

Bionic revision 731631f300090436d7f5df80d50b6275c8c60a93 libc/tzcode/localtime.c
uses separate static gmtime/localtime buffers under private.h's default
SUPPORT_C89=0. Its gmtload uses Etc/UTC or the UTC0 fallback. The adapters keep
two separate result buffers and normalize gmtime's zone name to UTC; glibc's
native GMT spelling differs. Native UTC conversions initially failed the
fixture's earlier GMT expectation in shadPS4; that incorrect expectation was
replaced using the Android source. Downloaded sources/hashes are recorded in
verification.json, with no implementation copied into the adapter.

The fixture tests UTC0, EST5EDT,M3.2.0/2,M11.1.0/2, then UTC0 again; defaults
are restored afterward. It checks epoch, negative epoch, leap day, dates past
2038, normalized February 30, seasonal offsets/names, the exact spring DST
transition, separate static buffers, strftime values/bounds, difftime, time
output, overflow and errno isolation. A negative control removing tzset fails
the time-zone data check. Wall time is only checked for a plausible post-2023
value and agreement with its output pointer, not external clock accuracy.

Limits: TZ and the zone database come from native libc. Android's
persist.sys.timezone property and a separate guest environment are not wired.
Named IANA zones on a physical console, leap seconds, ambiguous/nonexistent
mktime local times, arbitrary locale formatting and full tzcode equivalence
are unverified. strftime_l is intentionally unresolved until locale handles
have a compatible implementation. Native time-zone state is process-wide;
these wrappers do not promise independent guest/native time zones or safe
concurrent mutation of TZ. Nonreentrant calendar calls remain nonreentrant.

Cordial MCP cannot execute these pre-client Orbis interfaces, so the existing
native/NDK probes are used. Host, shadPS4 and physical PS4 are separate gates.
Client relocation now stops at environ, before constructors and JNI_OnLoad.
