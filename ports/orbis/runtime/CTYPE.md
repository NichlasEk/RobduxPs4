# Android byte character operations

The client imports isspace and tolower. Their provider implements Bionic's ASCII
semantics directly, independent of the host process locale. It preserves the int
argument rather than narrowing to char: EOF remains EOF, high bytes are neither
ASCII whitespace nor uppercase, and other integer inputs are not wrapped.
Neither function changes guest or native errno.

The definitions were checked against the installed NDK ctype.h and the vendored
Bionic libc/bionic/ctype.cpp and libc/include/bits/ctype_inlines.h. This does not
implement locale objects, multibyte conversion, or wide character classification.
Those need their own adapters; SDK wide-character objects are not interchangeable
with Android's 32-bit wchar_t ABI.

The existing NDK numeric fixture explicitly imports isspace/tolower through
separately named ABI declarations. It does not invoke the NDK inline functions.
Its ELF dynamic symbol table confirms both imports. A table-driven oracle checks
-256..511 (including every byte and EOF), INT_MIN and INT_MAX while preserving
errno. The host probe independently preserves its native errno. Deliberately
replacing isspace with constant zero or tolower with byte-truncated conversion
makes the fixture fail. The negative switches only affect probe registration.

The runtime change is exercised by the numeric fixture and the real client
relocation probe. Final report hashes and regression scope are in verification.json
under ascii_ctype. Client relocation now reaches missing madvise; client
constructors/JNI_OnLoad, login, gameplay and physical PS4 remain unverified.

Final regression: 33 native probes plus one repeat pass; nine reports from
byte-identical earlier binaries are retained. All 50 host tests, 20 numeric/ctype
repetitions, Cargo release and 1885 Rust tests pass (38 ignored). The existing
emulator patch and original SDK archive are unchanged.
