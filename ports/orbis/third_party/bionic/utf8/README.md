# Bionic UTF-8 conversion

Source: https://android.googlesource.com/platform/bionic/+/8880cab65/libc/bionic/
Retrieved 2026-10-26; original BSD notices retained. Original source SHA-256:

- wchar.cpp: 642555658b92bc9ed25287a609b9952839eb42f6eba7ff56649abf8ca5999aef
- mbrtoc32.cpp: 96d520b284fc3fc93e01a380a827dea920db328f0b4c664f7485fd5255a70b52
- c32rtomb.cpp: faebfcc29bc4a2101c033cb8c8c792dec65db21c260fca07dba07b9db40fe6c3

Port changes: replace platform includes with utf8_internal.h, put definitions
in cordial::utf8, omit locale aliases, define the exact NDK 8-byte/alignment-1
state, direct error writes to guest errno, and use byte-safe state helpers.
Algorithms and their existing edge behaviour are retained. Internal null-state
storage remains per-function static, as upstream; concurrent use should supply
separate explicit state. Native wchar conversion routines are never invoked.
