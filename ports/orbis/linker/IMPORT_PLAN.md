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

The next five groups are now implemented with shared Bionic UTF-8 conversion,
Android state/layout translation, byte-backed wide streams, owned locale handles,
C-only collation/time and pinned Unicode 17.0 classification/case tables.
Independent NDK fixtures and four deliberately broken controls are recorded under
text_locale in verification.json. All 69 host tests pass. See runtime/TEXT_LOCALE.md
for exact semantics and limits, including stream orientation and Unicode version.
The following parser increment also implements strtold_l with direct gdtoa
binary128 output and MXCSR control. The subsequent SoftFloat increment implements fmal with 512 independent
result/flag vectors, native NDK tests and a rejected return-addend control.
The final powl adapter uses isolated SoftFloat arithmetic and the Bionic/FreeBSD
polynomial implementation; 512 independent references show max 1 ULP in shadPS4,
with a 4-ULP finite test bound. All seven baseline groups are now registered.

The current inventory has zero strong-import gaps. Relocation and constructors
return after translating Android CPU sysconf selectors to the native API.
JNI_OnLoad is now entered in an explicit diagnostic, but cannot complete because
NativeGLJavaInterface and its Java class-loader/framework are absent. See
runtime/CLIENT_BOOTSTRAP.md; no rendering/login/gameplay is established.

Binary128 is a separate ABI/math task: Android long double is not native Orbis
extended80. powl/fmal require real binary128 arithmetic and exception/rounding
behaviour; strtold_l now implements C-locale parsing and range handling, verified by 320
independent vectors plus error/rounding/thread controls. Never
forward them by casting native function pointers or narrowing to double.

For each group, use independent NDK fixtures through the Bionic loader, a control
that must fail, a real client relocation attempt and refreshed import inventory.
MCP becomes usable only after the actual client can start. Constructor/JNI and
rendering/input/audio/network operation remain later gates, not implied by an
empty symbol-gap list. Physical PS4 remains a separate verification stage.
