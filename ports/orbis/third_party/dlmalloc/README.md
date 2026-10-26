# dlmalloc mspace backend

Source: https://gee.cs.oswego.edu/pub/misc/malloc.c
Retrieved 2026-10-26. The upstream file identifies version 2.8.6 and retains
Doug Lea's copyright and permissive licence at its beginning.
SHA-256: be7be56b40b4b31417e74e77687f9b96127ea6cae534cf236aee40a4c739508d

Built only with mspace entry points; it does not replace the SDK allocator.
The runtime heap adapter serialises calls and ownership bookkeeping. Native
Orbis uses 16 KiB pages; no MORECORE or mremap path is enabled. Guest allocations
and mallinfo use this heap; native-owned pointers are recognised by absence from
the ownership table and remain with the native allocator.
