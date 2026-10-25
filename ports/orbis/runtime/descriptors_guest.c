#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/stat.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(off_t)==8&&sizeof(ssize_t)==8,"NDK 64-bit file ABI");
int cordial_descriptors_test(const char* dir,const char* path,const char* moved) {
    char cwd[4096],expected[4096];
    size_t rootlen=strlen(dir)-strlen("/work");memcpy(expected,dir,rootlen);expected[rootlen]=0;
    errno=77;CHECK(getcwd(cwd,sizeof(cwd))==cwd&&!strcmp(cwd,expected)&&errno==77);
    struct {char before;char bytes[2];char after;} small={'a',{'x','y'},'z'};
    errno=0;CHECK(!getcwd(small.bytes,2)&&errno==ERANGE);
    CHECK(small.before=='a'&&small.bytes[0]=='x'&&small.bytes[1]=='y'&&small.after=='z');
    errno=0;CHECK(!getcwd(cwd,0)&&errno==EINVAL);
    errno=77;char* allocated=getcwd(NULL,0);CHECK(allocated&&!strcmp(allocated,expected)&&errno==77);free(allocated);CHECK(errno==77);free(NULL);CHECK(errno==77);
    allocated=getcwd(NULL,rootlen+1);CHECK(allocated&&!strcmp(allocated,expected));free(allocated);
    errno=0;CHECK(!getcwd(NULL,1)&&errno==ERANGE);
    errno=0;CHECK(access("",F_OK)==-1&&errno==ENOENT);
    errno=77;CHECK(mkdir("work",0700)==0&&errno==77);
    errno=0;CHECK(mkdir(dir,0700)==-1&&errno==EEXIST);
    errno=0;CHECK(open(path,O_RDONLY)==-1&&errno==ENOENT);
    errno=0;CHECK(access(path,F_OK)==-1&&errno==ENOENT);
    errno=77;int fd=open("work/payload",O_CREAT|O_EXCL|O_RDWR,0600);CHECK(fd>=0&&errno==77);
    errno=0;CHECK(open(path,O_CREAT|O_EXCL|O_RDWR,0600)==-1&&errno==EEXIST);
    errno=77;CHECK(access(path,F_OK)==0&&access("work/payload",R_OK|W_OK)==0&&errno==77);
    errno=0;CHECK(access(path,X_OK)==-1&&errno==EACCES);
    errno=0;CHECK(access(path,8)==-1&&errno==EINVAL);
    struct {unsigned char a;char data[16];unsigned char b;} buf={0x5a,{0},0xa5};
    const char bytes[]={'a',0,'b','c','d'};
    errno=77;CHECK(write(fd,bytes,5)==5&&errno==77);
    CHECK(lseek(fd,0,SEEK_CUR)==5&&lseek(fd,0,SEEK_SET)==0);
    CHECK(read(fd,buf.data,16)==5&&!memcmp(buf.data,bytes,5)&&read(fd,buf.data,16)==0);
    CHECK(buf.a==0x5a&&buf.b==0xa5);
    CHECK(pwrite(fd,"XYZ",3,1)==3&&lseek(fd,0,SEEK_CUR)==5);
    CHECK(pread(fd,buf.data,5,0)==5&&!memcmp(buf.data,"aXYZd",5)&&lseek(fd,0,SEEK_CUR)==5);
    CHECK(write(fd,"",0)==0&&read(fd,buf.data,0)==0);
    errno=0;CHECK(pread(fd,buf.data,1,-1)==-1&&errno==EINVAL);
    errno=0;CHECK(ftruncate(fd,-1)==-1&&errno==EINVAL);
    errno=0;CHECK(lseek(fd,0,99)==-1&&errno==EINVAL);
    errno=77;const off_t big=((off_t)1<<33)+123;
    CHECK(ftruncate(fd,big+1)==0&&lseek(fd,0,SEEK_END)==big+1);
    CHECK(pwrite(fd,"Q",1,big)==1&&pread(fd,buf.data,1,big)==1&&buf.data[0]=='Q');
    CHECK(lseek(fd,0,SEEK_CUR)==big+1);
    CHECK(pread(fd,buf.data,4,big-4)==4&&!memcmp(buf.data,"\0\0\0\0",4));
    CHECK(ftruncate(fd,5)==0&&lseek(fd,0,SEEK_END)==5);
    CHECK(fsync(fd)==0&&errno==77);
    CHECK(close(fd)==0);errno=0;CHECK(close(fd)==-1&&errno==EBADF);
    errno=0;CHECK(read(fd,buf.data,1)==-1&&errno==EBADF);
    errno=0;CHECK(write(fd,"x",1)==-1&&errno==EBADF);
    errno=0;CHECK(fsync(fd)==-1&&errno==EBADF);
    fd=open(path,O_WRONLY|O_APPEND);CHECK(fd>=0&&lseek(fd,0,SEEK_SET)==0&&write(fd,"!",1)==1&&close(fd)==0);
    fd=open(path,O_RDONLY);CHECK(fd>=0&&read(fd,buf.data,16)==6&&!memcmp(buf.data,"aXYZd!",6));
    CHECK(close(fd)==0);
    fd=open(path,O_RDWR|O_TRUNC);CHECK(fd>=0&&lseek(fd,0,SEEK_END)==0);
    // Descriptor ownership passes to the existing stdio adapter.
    FILE* stream=fdopen(fd,"w+");CHECK(stream&&fwrite("stream",1,6,stream)==6&&fflush(stream)==0);
    CHECK(pread(fd,buf.data,6,0)==6&&!memcmp(buf.data,"stream",6));
    CHECK(fclose(stream)==0);errno=0;CHECK(close(fd)==-1&&errno==EBADF);
    errno=0;CHECK(open(path,O_RDONLY|0x80000000u)==-1&&errno==ENOTSUP);
    FILE* relative=fopen("work/payload","rb");CHECK(relative&&fread(buf.data,1,6,relative)==6&&!memcmp(buf.data,"stream",6)&&fclose(relative)==0);
    CHECK(rename("work/payload","work/renamed")==0);
    errno=0;CHECK(open(path,O_RDONLY)==-1&&errno==ENOENT);
    errno=0;CHECK(rmdir(dir)==-1&&errno==ENOTEMPTY);
    CHECK(unlink("work/renamed")==0&&rmdir("work")==0);
    errno=0;CHECK(unlink(moved)==-1&&errno==ENOENT);
    return 0;
}

// Keep the exact read-only error contract separately executable: the pinned
// emulator currently loses backend errno here. Never accept EIO as EBADF.
int cordial_descriptors_readonly_test(const char* path) {
    int fd=open(path,O_CREAT|O_TRUNC|O_RDWR,0600);CHECK(fd>=0);
    CHECK(write(fd,"R",1)==1&&close(fd)==0);
    fd=open(path,O_RDONLY);CHECK(fd>=0);
    errno=0;ssize_t result=write(fd,"x",1);int error=errno;
    CHECK(close(fd)==0&&unlink(path)==0);
    if(result!=-1)return 1000+(int)result;
    return error==EBADF?0:2000+error;
}
