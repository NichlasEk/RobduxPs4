#ifndef CORDIAL_ORBIS_LINKER_IO_H
#define CORDIAL_ORBIS_LINKER_IO_H
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#ifdef __cplusplus
extern "C" {
#endif
void *cordial_loader_mmap(void *, size_t, int, int, int, off_t);
int cordial_loader_stat(const char *, struct stat *);
int cordial_loader_lstat(const char *, struct stat *);
int cordial_loader_fstat(int, struct stat *);
int cordial_loader_fcntl(int, int, ...);
#ifdef __cplusplus
}
#endif
#endif
