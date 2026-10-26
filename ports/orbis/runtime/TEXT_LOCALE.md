# Android text and locale adapters

The Android ABI uses 32-bit wchar_t and an 8-byte, alignment-1 mbstate_t.
The SDK archive contains incompatible 16-bit wide functions despite its headers;
these adapters never forward wide operations to that archive.

Bionic conversion sources are vendored with provenance in third_party/bionic/utf8.
The decoder rejects overlong UTF-8, surrogates and values above U+10FFFF.
The upstream encoder deliberately retains its legacy acceptance of surrogates
and values up to 0x1FFFFF; it rejects 0x200000 and above. Bounded mbsnrtowcs
retains Bionic's EILSEQ on incomplete input. Reserved state bytes are preserved.
Null-state functions use upstream static storage; concurrent callers must provide
separate explicit states. Tests cover every Unicode scalar, split input, invalid
sequences, source-pointer updates, output bounds and four concurrent workers.

getwc/fgetwc, fputwc and ungetwc translate legacy FILE pointers and lock the native
stream around each complete character. They use the shared UTF-8 implementation
and byte stream operations. Partial input at EOF sets EILSEQ and the stream error
indicator. A partial write or failed multi-byte pushback can leave partial bytes;
there is no rollback. Backing streams remain byte oriented: guest fwide, wide
formatted I/O and a complete ISO stream orientation model are not implemented.
API-21 and API-26 fixtures check byte readback, supplementary characters, EOF,
error flags, read-only output, invalid encoding and standard-stream pushback.

Locale handles own their width; thread selection uses the existing pthread-key
state, and the global C/UTF-8 selection is atomic. Supported names are C, POSIX,
C.UTF-8, en_US.UTF-8 and the empty name. As in the referenced Bionic locale.cpp,
newlocale ignores its base, and formatting/collation remains C-only. Locale
handles must not be freed while selected. New-thread locale inheritance is not
established; worker tests explicitly select their handles. Allocation failures
return guest ENOMEM. Native locale and native errno are preserved. strftime_l
uses the existing calendar bridge; string transforms are identity transforms.

The twelve wide classification/case exports ignore the locale argument, matching
Bionic's ICU-based design. Checked-in Unicode 17.0 tables provide the ten property
masks and simple case mappings; no native ICU dependency is added. This pins a
Unicode version, not the unknown version in any particular Android installation.
Every code point is compared through an aggregate oracle generated with ICU 78.3;
known Greek, Cyrillic, Arabic and whitespace examples also have explicit checks.
Invalid values above U+10FFFF classify false and preserve their case value.
See third_party/icu/README.md for regeneration and licensing.

The MCP cannot attach before client relocation, so these are independent NDK
fixtures loaded by the real Bionic loader. Mutated encoding, constant locale
width and disabled alphabetic classification are negative controls. Reports and
artifact hashes are recorded in verification.json. Passing these probes does
not establish client startup, gameplay or physical PS4 compatibility.
