# Case-insensitive byte strings

The shared libc provider implements strcasecmp/strncasecmp using the existing
ASCII-only tolower mapping. Input bytes are unsigned; only A through Z fold.
The return is the difference of the first unequal folded bytes. Equality ends
at NUL, or at the size_t bound for strncasecmp; zero length reads no input.
Neither function changes guest/native errno or consults the host locale.

The public Bionic source audited for this contract is:
https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libc/upstream-openbsd/lib/libc/string/strcasecmp.c
No upstream code was copied. These are byte comparisons, not Unicode case
folding, and no locale-suffixed exports are introduced.

The existing NDK memory fixture exhausts all 65,536 unsigned-byte pairs with
both APIs, checks mixed-case paths, prefixes, zero/exact bounds using buffers
without terminators, and early NUL with SIZE_MAX. Its native/guest errno
sentinels remain unchanged. Substituting strcmp/strncmp fails memory result
510, proving that case folding is exercised. Guard-page access and concurrent
mutation of input strings are not tested. Cordial MCP is unavailable before
client relocation succeeds, so the real loader and native probe provide this
evidence instead. Host tests, shadPS4 and physical hardware remain separate.
