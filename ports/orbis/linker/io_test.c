#include "io.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <poll.h>

#define REQUIRE(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL line=%d: %s (errno=%d)\n", __LINE__, #x, errno); \
    exit(1); \
} } while (0)

int main(void) {
    FILE *file = tmpfile();
    REQUIRE(file);
    int fd = fileno(file);
    unsigned char data[16384 + 79];
    memset(data, 0x5a, sizeof(data));
    REQUIRE(write(fd, data, sizeof(data)) == sizeof(data));
    struct stat metadata;
    REQUIRE(cordial_loader_fstat(fd, &metadata) == 0);
    REQUIRE(metadata.st_size == sizeof(data));
    REQUIRE(cordial_loader_fstat(-1, &metadata) == -1 && errno == EBADF);
    REQUIRE(cordial_loader_fcntl(fd, F_SETFD, FD_CLOEXEC) == 0);
    REQUIRE(cordial_loader_fcntl(fd, F_GETFD) & FD_CLOEXEC);
    REQUIRE(cordial_loader_fcntl(fd, -123) == -1 && errno == ENOTSUP);

    /* A real second process distinguishes kernel locks from successful no-ops. */
    struct flock lock={.l_type=F_WRLCK,.l_whence=SEEK_SET,.l_start=((off_t)1<<33)+7,.l_len=16};
    REQUIRE(cordial_loader_fcntl(fd,F_SETLK,&lock)==0);
    int ready[2],done[2];REQUIRE(pipe(ready)==0&&pipe(done)==0);pid_t child=fork();REQUIRE(child>=0);
    if(!child){
        close(ready[0]);close(done[0]);struct flock conflict=lock;
        REQUIRE(cordial_loader_fcntl(fd,F_GETLK,&conflict)==0&&conflict.l_type==F_WRLCK&&conflict.l_pid==getppid()&&conflict.l_start==lock.l_start&&conflict.l_len==16);
        REQUIRE(cordial_loader_fcntl(fd,F_SETLK,&lock)==-1&&(errno==EAGAIN||errno==EACCES));
        struct flock separate=lock;separate.l_start+=16;REQUIRE(cordial_loader_fcntl(fd,F_SETLK,&separate)==0);
        REQUIRE(write(ready[1],"r",1)==1);REQUIRE(cordial_loader_fcntl(fd,F_SETLKW,&lock)==0);REQUIRE(write(done[1],"d",1)==1);_exit(0);
    }
    close(ready[1]);close(done[1]);char signal;REQUIRE(read(ready[0],&signal,1)==1);
    struct pollfd pending={.fd=done[0],.events=POLLIN};REQUIRE(poll(&pending,1,30)==0);
    lock.l_type=F_UNLCK;REQUIRE(cordial_loader_fcntl(fd,F_SETLK,&lock)==0);REQUIRE(poll(&pending,1,3000)==1&&read(done[0],&signal,1)==1);
    int status;REQUIRE(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);close(ready[0]);close(done[0]);

    unsigned char *mapped = cordial_loader_mmap(NULL, 79, PROT_READ | PROT_WRITE,
                                               MAP_PRIVATE, fd, 16384);
    REQUIRE(mapped != MAP_FAILED);
    for (size_t i = 0; i < 79; ++i) REQUIRE(mapped[i] == 0x5a);
    for (size_t i = 79; i < 16384; ++i) REQUIRE(mapped[i] == 0);
    memset(mapped + 79, 0xa5, 16384 - 79);
    REQUIRE(munmap(mapped, 16384) == 0);
    /* A short source must fail rather than masquerade as valid ELF bytes. */
    REQUIRE(cordial_loader_mmap(NULL, 80, PROT_READ, MAP_PRIVATE, fd, 16384) == MAP_FAILED);
    REQUIRE(errno == EIO);
    REQUIRE(cordial_loader_mmap(NULL, 1, PROT_READ, MAP_PRIVATE, fd, 4096) == MAP_FAILED);
    REQUIRE(errno == EINVAL);
    REQUIRE(cordial_loader_mmap(NULL, 1, PROT_READ, MAP_SHARED, fd, 0) == MAP_FAILED);
    REQUIRE(errno == EINVAL);
    REQUIRE(cordial_loader_mmap(NULL, SIZE_MAX, PROT_READ, MAP_PRIVATE, fd, 0) == MAP_FAILED);
    REQUIRE(cordial_loader_mmap(NULL, 1, PROT_READ, MAP_PRIVATE, -1, 0) == MAP_FAILED);
    REQUIRE(errno == EBADF);
    REQUIRE(fclose(file) == 0);
    puts("PASS private file mapping, zero tail, metadata, and failure paths");
    return 0;
}
