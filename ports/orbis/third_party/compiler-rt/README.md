# LLVM emulated TLS

`emutls.c` is unmodified compiler-rt from LLVM llvmorg-17.0.6:
https://github.com/llvm/llvm-project/blob/llvmorg-17.0.6/compiler-rt/lib/builtins/emutls.c

Licensed under Apache-2.0 with LLVM exceptions; see LICENSE.TXT.
`int_lib.h` is a local minimal POSIX build adapter, not the upstream header.
The build renames the entry point to cordial_emutls_get_address to avoid
interposition by the host runtime. The probe explicitly exports that pointer
as __emutls_get_address to the Android guest. No native ELF TLS is implemented.
