#ifndef CORDIAL_ORBIS_LINKER_COMPAT_H
#define CORDIAL_ORBIS_LINKER_COMPAT_H
/* Applied after upstream compat.h. Tested with 16 KiB-aligned fixtures only;
 * overlapping 4 KiB guest segment permissions still need a mapping policy. */
#undef PAGE_SIZE
#define PAGE_SIZE 16384
#include <orbis/libkernel.h>
#undef gettid
#define gettid() scePthreadGetthreadid()
/* OpenOrbis bits/mman.h removes the Linux overcommit hint. Drop only that
 * hint after including the real header; mapping failures still propagate. */
#include <sys/mman.h>
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif
#include "io.h"
#define mmap cordial_loader_mmap
#undef mmap64
#define mmap64 cordial_loader_mmap
#define fstat cordial_loader_fstat
#define lstat cordial_loader_lstat
#define fcntl cordial_loader_fcntl
#endif
