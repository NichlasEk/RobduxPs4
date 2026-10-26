# Remaining client imports, grouped by dependency

Baseline: b2abd60, 39 strong imports absent from the executed provider inventory.
The groups below are an exact partition of that list, not an estimate of work
or a measure of gameplay readiness. Optional weak imports are separate in the
verification ledger. Existing registered functions can still have unsupported
paths, including native sysinfo, process creation and general file mappings.

| Group | Count at baseline | Symbols |
|---|---:|---|
| Logging | 3 | `openlog`, `syslog`, `closelog` |
| Locale foundation | 4 | `newlocale`, `freelocale`, `uselocale`, `__ctype_get_mb_cur_max` |
| Multibyte conversion | 9 | `btowc`, `wctob`, `mbrlen`, `mbrtowc`, `mbsnrtowcs`, `mbsrtowcs`, `mbtowc`, `wcrtomb`, `wcsnrtombs` |
| Wide stream I/O | 3 | `fputwc`, `getwc`, `ungetwc` |
| Wide classification and case | 12 | `iswalpha_l`, `iswblank_l`, `iswcntrl_l`, `iswdigit_l`, `iswlower_l`, `iswprint_l`, `iswpunct_l`, `iswspace_l`, `iswupper_l`, `iswxdigit_l`, `towlower_l`, `towupper_l` |
| Collation and time | 5 | `strcoll_l`, `strxfrm_l`, `wcscoll_l`, `wcsxfrm_l`, `strftime_l` |
| Binary128 | 3 | `powl`, `fmal`, `strtold_l` |

## Verified next steps and dependency order

Logging reuses log.cpp's real serialised Android output and format.cpp's checked
ordinary variadic ABI, plus the existing Android errno text table. The syslog
increment adds openlog/syslog/closelog and verifies the related vsyslog and
setlogmask APIs. See runtime/SYSLOG.md and the new reports in verification.json.
It removes three strong-import gaps; this does not prove client startup.

Next establish locale object ownership, thread-local selection and the supported
C/UTF-8 semantics before adding the locale-sensitive wrappers. locale.cpp currently
only provides localeconv; it is not a locale-handle implementation. Classification
must match the chosen Android Unicode/C contract, not silently inherit host locale.

The multibyte group needs an explicitly pinned Android mbstate_t representation,
resumable UTF-8 decoding, invalid/incomplete sequences, output capacity rules and
source-pointer updates. wide_memory.cpp already has 32-bit wide memory primitives,
which are reusable but do not implement decoding. Wide stream I/O additionally
needs the existing guest FILE ownership, buffering and pushback model.

Collation and time can reuse verified byte/wide string and calendar routines only
after their locale behaviour is explicit. Test size-only, truncation, terminators,
locale independence and malformed inputs; do not merely ignore locale handles.

Binary128 is a separate ABI/math task: Android long double is not native Orbis
extended80. powl/fmal require real binary128 arithmetic and exception/rounding
behaviour; strtold_l also needs locale-aware parsing and range handling. Never
forward them by casting native function pointers or narrowing to double.

For each group, use independent NDK fixtures through the Bionic loader, a control
that must fail, a real client relocation attempt and refreshed import inventory.
MCP becomes usable only after the actual client can start. Constructor/JNI and
rendering/input/audio/network operation remain later gates, not implied by an
empty symbol-gap list. Physical PS4 remains a separate verification stage.
