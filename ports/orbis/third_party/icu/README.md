# Unicode property tables

Generated on 2026-10-26 using system ICU 78.3, Unicode 17.0. The checked-in
unicode_ranges.inc contains 3632 contiguous ranges and simple case deltas.
LICENSE is the installed ICU Unicode License V3. Bionic's wctype.cpp at
https://android.googlesource.com/platform/bionic/+/8880cab65/libc/bionic/wctype.cpp
supplies the property selection; no Roblox source or data is used.

Regenerate from the repository root using the matching ICU version:

```sh
c++ -O2 ports/orbis/tools/generate-unicode.cpp -licuuc -o build/generate-unicode
build/generate-unicode > ports/orbis/third_party/icu/unicode_ranges.inc
```

The generator reports its ICU/Unicode versions, range count and exhaustive
little-endian FNV-64 oracle. This snapshot's oracle is 0x74cdd734b8cd1a2f.
Runtime probes recompute it via all twelve guest exports over U+0000..U+10FFFF.
Updates must revise the oracle and inspect property/version changes. This is a
pinned Unicode snapshot, not proof of version parity with a specific device.
