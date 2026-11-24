#include <unistd.h>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/mman.h>
#include <pthread.h>
extern int __open_2(const char*,int);
extern ssize_t __read_chk(int,void*,size_t,size_t);
extern ssize_t __write_chk(int,const void*,size_t,size_t);
extern ssize_t __readlink_chk(const char*,char*,size_t,size_t);
int cordial_open2_fatal(int which){
    char buffer[8]={0};
    if(which==4)return __read_chk(-1,buffer,5,4);
    if(which==5)return __write_chk(-1,buffer,5,4);
    if(which==6)return __read_chk(-1,buffer,(size_t)1<<63,(size_t)-1);
    if(which==7)return __write_chk(-1,buffer,(size_t)1<<63,(size_t)-1);
    if(which==8)return __readlink_chk("missing",buffer,5,4);
    if(which==9)return __readlink_chk("missing",buffer,(size_t)1<<63,(size_t)-1);
    const int modes[]={O_CREAT,O_CREAT|O_RDWR,O_TMPFILE,O_TMPFILE|O_RDWR};
    return __open_2("fortify-unexpected",modes[which]);
}
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(off_t)==8&&sizeof(ssize_t)==8,"NDK 64-bit file ABI");
_Static_assert(sizeof(struct stat)==144&&_Alignof(struct stat)==8,"NDK stat ABI");
_Static_assert(offsetof(struct stat,st_nlink)==16&&offsetof(struct stat,st_mode)==24&&offsetof(struct stat,st_size)==48&&offsetof(struct stat,st_atim)==72,"NDK stat fields");
int cordial_stat_layout_test(const struct stat* s) {
    CHECK(s->st_dev==0xf1234567u&&s->st_ino==0xfedcba98u&&s->st_nlink==0x7654);
    CHECK(s->st_mode==(S_IFREG|0640)&&s->st_uid==123456789u&&s->st_gid==987654321u&&s->st_rdev==0xe1234567u);
    CHECK(s->st_size==0x20000007bLL&&s->st_blksize==65536&&s->st_blocks==0x100000003LL);
    CHECK(s->st_atim.tv_sec==-123456789&&s->st_atim.tv_nsec==123456789);
    CHECK(s->st_mtim.tv_sec==0x100000001LL&&s->st_mtim.tv_nsec==987654321);
    CHECK(s->st_ctim.tv_sec==3141592653LL&&s->st_ctim.tv_nsec==246813579);
    const unsigned char* bytes=(const unsigned char*)s;
    for(size_t i=36;i<40;++i)CHECK(bytes[i]==0);
    for(size_t i=120;i<144;++i)CHECK(bytes[i]==0);
    return 0;
}
int cordial_descriptors_test(const char* dir,const char* path,const char* moved) {
    errno=0;CHECK(fchmod(-1,0600)==-1&&errno==EBADF);
    errno=0;CHECK(fcntl(-1,F_GETFL)==-1&&errno==EBADF);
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
    struct {uint64_t before;struct stat value;uint64_t after;} metadata={0x123456789abcdef0ULL,{0},0xfedcba9876543210ULL};
    errno=77;CHECK(stat("work",&metadata.value)==0&&S_ISDIR(metadata.value.st_mode)&&errno==77);
    memset(&metadata.value,0xa5,sizeof(metadata.value));
    errno=0;CHECK(stat(path,&metadata.value)==-1&&errno==ENOENT);
    for(size_t i=0;i<sizeof(metadata.value);++i)CHECK(((unsigned char*)&metadata.value)[i]==0xa5);
    errno=0;CHECK(fstat(-1,&metadata.value)==-1&&errno==EBADF);
    for(size_t i=0;i<sizeof(metadata.value);++i)CHECK(((unsigned char*)&metadata.value)[i]==0xa5);
    CHECK(metadata.before==0x123456789abcdef0ULL&&metadata.after==0xfedcba9876543210ULL);
    errno=0;CHECK(chmod(path,0600)==-1&&errno==ENOENT);
    errno=0;CHECK(open(path,O_RDONLY)==-1&&errno==ENOENT);
    errno=0;CHECK(access(path,F_OK)==-1&&errno==ENOENT);
    errno=77;int fd=open("work/payload",O_CREAT|O_EXCL|O_RDWR,0600);CHECK(fd>=0&&errno==77);
    errno=0;CHECK(open(path,O_CREAT|O_EXCL|O_RDWR,0600)==-1&&errno==EEXIST);
    errno=77;CHECK(access(path,F_OK)==0&&access("work/payload",R_OK|W_OK)==0&&errno==77);
    errno=0;CHECK(access(path,X_OK)==-1&&errno==EACCES);
    errno=77;CHECK(fchmod(fd,0700)==0&&errno==77);
    CHECK(fstat(fd,&metadata.value)==0&&(metadata.value.st_mode&07777)==0700&&S_ISREG(metadata.value.st_mode));
    CHECK(stat("work/payload",&metadata.value)==0&&(metadata.value.st_mode&07777)==0700);
    CHECK(access("work/payload",X_OK)==0);
    CHECK(chmod("work/payload",0400)==0&&errno==77);
    CHECK(fstat(fd,&metadata.value)==0&&(metadata.value.st_mode&07777)==0400);
    errno=0;CHECK(access(path,X_OK)==-1&&errno==EACCES);
    CHECK(fchmod(fd,0600)==0);
    CHECK(chmod("work",0500)==0&&stat("work",&metadata.value)==0&&(metadata.value.st_mode&07777)==0500&&S_ISDIR(metadata.value.st_mode));
    CHECK(chmod("work",0700)==0);
    errno=0;CHECK(access(path,8)==-1&&errno==EINVAL);
    struct {unsigned char a;char data[16];unsigned char b;} buf={0x5a,{0},0xa5};
    const char bytes[]={'a',0,'b','c','d'};
    errno=77;CHECK(write(fd,bytes,5)==5&&errno==77);
    CHECK(lseek(fd,0,SEEK_CUR)==5&&lseek(fd,0,SEEK_SET)==0);
    CHECK(read(fd,buf.data,16)==5&&!memcmp(buf.data,bytes,5)&&read(fd,buf.data,16)==0);
    CHECK(buf.a==0x5a&&buf.b==0xa5);
    errno=77;int checked=__open_2("work/payload",O_RDONLY|O_CLOEXEC);CHECK(checked>=0&&errno==77);
    CHECK((fcntl(checked,F_GETFD)&FD_CLOEXEC)&&read(checked,buf.data,5)==5&&!memcmp(buf.data,bytes,5));
    errno=0;CHECK(write(checked,"!",1)==-1&&errno==EBADF);CHECK(!close(checked));
    errno=77;checked=__open_2("work",O_RDONLY|O_DIRECTORY);CHECK(checked>=0&&errno==77);
    CHECK(!fstat(checked,&metadata.value)&&S_ISDIR(metadata.value.st_mode)&&!close(checked));
    errno=77;CHECK(__open_2("work/absent",O_RDONLY)==-1&&errno==ENOENT);
    errno=77;CHECK(__open_2("work/payload",O_RDONLY|O_DIRECTORY)==-1&&errno==ENOTDIR);
    errno=77;CHECK(__open_2("work/payload",3)==-1&&errno==EINVAL);
    errno=77;CHECK(__open_2("work/payload",0x40000000)==-1&&errno==ENOTSUP);
    errno=77;

    CHECK(pwrite(fd,"XYZ",3,1)==3&&lseek(fd,0,SEEK_CUR)==5);
    CHECK(pread(fd,buf.data,5,0)==5&&!memcmp(buf.data,"aXYZd",5)&&lseek(fd,0,SEEK_CUR)==5);
    CHECK(write(fd,"",0)==0&&read(fd,buf.data,0)==0);
    errno=77;CHECK(lseek(fd,0,SEEK_SET)==0&&__write_chk(fd,"aXYZd",5,5)==5&&errno==77);
    CHECK(lseek(fd,0,SEEK_SET)==0&&__read_chk(fd,buf.data,5,5)==5&&!memcmp(buf.data,"aXYZd",5));
    CHECK(buf.a==0x5a&&buf.b==0xa5);
    CHECK(__read_chk(fd,0,0,0)==0&&__write_chk(fd,0,0,0)==0&&errno==77);
    errno=77;CHECK(__read_chk(-1,buf.data,1,sizeof(buf.data))==-1&&errno==EBADF);
    errno=77;CHECK(__write_chk(-1,buf.data,1,sizeof(buf.data))==-1&&errno==EBADF);

    errno=0;CHECK(pread(fd,buf.data,1,-1)==-1&&errno==EINVAL);
    errno=0;CHECK(ftruncate(fd,-1)==-1&&errno==EINVAL);
    errno=0;CHECK(lseek(fd,0,99)==-1&&errno==EINVAL);
    errno=77;const off_t big=((off_t)1<<33)+123;
    CHECK(ftruncate(fd,big+1)==0&&lseek(fd,0,SEEK_END)==big+1);
    CHECK(pwrite(fd,"Q",1,big)==1&&pread(fd,buf.data,1,big)==1&&buf.data[0]=='Q');
    buf.data[0]=0;errno=77;CHECK(pread64(fd,buf.data,1,(off64_t)big)==1&&buf.data[0]=='Q'&&errno==77);
    CHECK(pread64(fd,buf.data,1,-1)==-1&&errno==EINVAL);
    errno=77;
    CHECK(lseek(fd,0,SEEK_CUR)==big+1);
    errno=77;CHECK(fstat(fd,&metadata.value)==0&&S_ISREG(metadata.value.st_mode)&&metadata.value.st_size==big+1&&errno==77);
    CHECK(lseek(fd,0,SEEK_CUR)==big+1);
    // Lock offsets exceed 32 bits; all calls traverse the Android/native ABI boundary.
    struct {uint64_t before;struct flock lock;uint64_t after;} region={0x123456789abcdef0ULL,{0},0xfedcba9876543210ULL};
    region.lock.l_type=F_WRLCK;region.lock.l_whence=SEEK_SET;region.lock.l_start=big+7;region.lock.l_len=16;
    errno=77;CHECK(fcntl(fd,F_SETLK,&region.lock)==0&&errno==77);
    CHECK(fcntl(fd,F_GETLK,&region.lock)==0&&region.lock.l_type==F_UNLCK);
    region.lock.l_type=F_UNLCK;CHECK(fcntl(fd,F_SETLK,&region.lock)==0);
    region.lock.l_type=F_RDLCK;CHECK(fcntl(fd,F_SETLKW,&region.lock)==0);
    region.lock.l_type=F_UNLCK;region.lock.l_len=0;CHECK(fcntl(fd,F_SETLK,&region.lock)==0);
    region.lock.l_type=99;errno=0;CHECK(fcntl(fd,F_SETLK,&region.lock)==-1&&errno==EINVAL);
    region.lock.l_type=F_WRLCK;region.lock.l_whence=99;errno=0;CHECK(fcntl(fd,F_SETLK,&region.lock)==-1&&errno==EINVAL);
    region.lock.l_whence=SEEK_SET;errno=0;CHECK(fcntl(-1,F_SETLK,&region.lock)==-1&&errno==EBADF);
    errno=0;CHECK(fcntl(fd,F_GETLK,(void*)0)==-1&&errno==EFAULT);
    CHECK(region.before==0x123456789abcdef0ULL&&region.after==0xfedcba9876543210ULL);
    errno=77;
    struct stat named;CHECK(stat("work/payload",&named)==0&&named.st_size==metadata.value.st_size);
    CHECK(named.st_nlink==1&&metadata.value.st_nlink==1&&named.st_ino==metadata.value.st_ino&&named.st_dev==metadata.value.st_dev);
    CHECK(named.st_mtim.tv_sec==metadata.value.st_mtim.tv_sec&&named.st_mtim.tv_nsec==metadata.value.st_mtim.tv_nsec);
    CHECK(metadata.value.st_atim.tv_nsec>=0&&metadata.value.st_atim.tv_nsec<1000000000);
    CHECK(metadata.before==0x123456789abcdef0ULL&&metadata.after==0xfedcba9876543210ULL);
    CHECK(pread(fd,buf.data,4,big-4)==4&&!memcmp(buf.data,"\0\0\0\0",4));
    CHECK(ftruncate(fd,5)==0&&lseek(fd,0,SEEK_END)==5);
    CHECK(fsync(fd)==0&&errno==77);
    CHECK(close(fd)==0);errno=0;CHECK(close(fd)==-1&&errno==EBADF);
    errno=0;CHECK(read(fd,buf.data,1)==-1&&errno==EBADF);
    errno=0;CHECK(write(fd,"x",1)==-1&&errno==EBADF);
    errno=0;CHECK(fsync(fd)==-1&&errno==EBADF);
    fd=open(path,O_WRONLY|O_APPEND|O_NONBLOCK);CHECK(fd>=0);
    CHECK((fcntl(fd,F_GETFL)&(O_ACCMODE|O_APPEND|O_NONBLOCK))==(O_WRONLY|O_APPEND|O_NONBLOCK));
    CHECK(lseek(fd,0,SEEK_SET)==0&&write(fd,"!",1)==1);
    CHECK(fcntl(fd,F_SETFL,0)==0&&!(fcntl(fd,F_GETFL)&(O_APPEND|O_NONBLOCK)));
    CHECK(lseek(fd,0,SEEK_SET)==0&&write(fd,"a",1)==1&&close(fd)==0);
    fd=open(path,O_RDONLY);CHECK(fd>=0&&read(fd,buf.data,16)==6&&!memcmp(buf.data,"aXYZd!",6));
    CHECK(close(fd)==0);
    fd=open(path,O_RDWR|O_TRUNC);CHECK(fd>=0&&lseek(fd,0,SEEK_END)==0);
    // Descriptor ownership passes to the existing stdio adapter.
    FILE* stream=fdopen(fd,"w+");CHECK(stream&&fwrite("stream",1,6,stream)==6&&fflush(stream)==0);
    CHECK(pread(fd,buf.data,6,0)==6&&!memcmp(buf.data,"stream",6));
    CHECK(fclose(stream)==0);errno=0;CHECK(close(fd)==-1&&errno==EBADF);
    fd=open("work/payload",O_RDWR|O_CLOEXEC);CHECK(fd>=0);
    errno=77;CHECK((fcntl(fd,F_GETFL)&O_ACCMODE)==O_RDWR&&errno==77);
    CHECK(fcntl(fd,F_GETFD)==FD_CLOEXEC&&errno==77);
    CHECK(fcntl(fd,F_SETFD,0)==0&&fcntl(fd,F_GETFD)==0);
    CHECK(fcntl(fd,F_SETFD,FD_CLOEXEC)==0&&fcntl(fd,F_GETFD)==FD_CLOEXEC);
    int original=fcntl(fd,F_GETFL);
    CHECK(fcntl(fd,F_SETFL,original|O_APPEND|O_NONBLOCK)==0);
    CHECK((fcntl(fd,F_GETFL)&(O_APPEND|O_NONBLOCK|O_ACCMODE))==(O_APPEND|O_NONBLOCK|O_RDWR));
    CHECK(lseek(fd,0,SEEK_SET)==0&&write(fd,"!",1)==1);
    CHECK(pread(fd,buf.data,7,0)==7&&!memcmp(buf.data,"stream!",7));
    CHECK(fcntl(fd,F_SETFL,original)==0&&!(fcntl(fd,F_GETFL)&(O_APPEND|O_NONBLOCK)));
    CHECK(lseek(fd,0,SEEK_SET)==0&&write(fd,"S",1)==1&&pread(fd,buf.data,7,0)==7&&!memcmp(buf.data,"Stream!",7));
    CHECK(lseek(fd,0,SEEK_SET)==0&&write(fd,"s",1)==1&&ftruncate(fd,6)==0);
    errno=0;CHECK(fcntl(fd,F_SETFD,2)==-1&&errno==EINVAL);
    errno=0;CHECK(fcntl(fd,0x7fffffff)==-1&&errno==ENOTSUP);
    errno=0;CHECK(fcntl(fd,F_SETFL,O_ASYNC)==-1&&errno==ENOTSUP);
    CHECK(close(fd)==0);errno=0;CHECK(fcntl(fd,F_GETFD)==-1&&errno==EBADF);
    errno=0;CHECK(open(path,O_RDONLY|0x80000000u)==-1&&errno==ENOTSUP);
    FILE* relative=fopen("work/payload","rb");CHECK(relative&&fread(buf.data,1,6,relative)==6&&!memcmp(buf.data,"stream",6)&&fclose(relative)==0);
    CHECK(rename("work/payload","work/renamed")==0);
    errno=0;CHECK(open(path,O_RDONLY)==-1&&errno==ENOENT);
    errno=0;CHECK(rmdir(dir)==-1&&errno==ENOTEMPTY);
    fd=open("work/renamed",O_RDONLY);CHECK(fd>=0);
    CHECK(unlink("work/renamed")==0);
    errno=77;CHECK(fchmod(fd,0700)==0&&errno==77);
    CHECK(fstat(fd,&metadata.value)==0&&(metadata.value.st_mode&07777)==0700&&metadata.value.st_size==6&&metadata.value.st_nlink==0);
    CHECK(close(fd)==0&&rmdir("work")==0);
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

int cordial_ownership_test(const char* path,int unsupported) {
    errno=0;CHECK(fchown(-1,(uid_t)-1,(gid_t)-1)==-1&&errno==(unsupported?ENOSYS:EBADF));
    int fd=open(path,O_CREAT|O_EXCL|O_RDWR,0600);CHECK(fd>=0);
    struct stat before,after;CHECK(fstat(fd,&before)==0&&before.st_uid==geteuid());
    errno=77;int result=fchown(fd,(uid_t)-1,(gid_t)-1);
    CHECK(unsupported?(result==-1&&errno==ENOSYS):(result==0&&errno==77));
    CHECK(fstat(fd,&after)==0&&before.st_uid==after.st_uid&&before.st_gid==after.st_gid);
    errno=77;result=fchown(fd,before.st_uid,before.st_gid);
    CHECK(unsupported?(result==-1&&errno==ENOSYS):(result==0&&errno==77));
    CHECK(fstat(fd,&after)==0&&before.st_uid==after.st_uid&&before.st_gid==after.st_gid);
    CHECK((before.st_mode&07777)==(after.st_mode&07777)&&after.st_size==0);
    CHECK(close(fd)==0&&unlink(path)==0);return 0;
}

int cordial_identity_test(uint32_t real,uint32_t effective,int32_t process,int32_t parent) {
    _Static_assert(sizeof(uid_t)==4&&sizeof(pid_t)==4,"NDK identity argument ABI");
    CHECK(process>0&&parent>=0&&process!=parent);
    for(int i=0;i<4;++i){
        errno=77;CHECK(getuid()==real&&geteuid()==effective&&errno==77);
        CHECK(getpid()==process&&getppid()==parent&&errno==77);
    }
    return 0;
}

extern int cordial_probe_cpu_mode(int) __attribute__((weak));
extern long cordial_probe_cpu_count(int) __attribute__((weak));
int cordial_page_size_test(void) {
    // Independent NDK declarations/selectors, not the adapter's constants.
    errno=77;
    CHECK(getpagesize()==16384 && errno==77);
    CHECK(sysconf(_SC_PAGESIZE)==16384 && errno==77);
    CHECK(sysconf(_SC_PAGE_SIZE)==16384 && errno==77);
    errno=0;CHECK(sysconf(-1)==-1 && errno==EINVAL);
    CHECK(cordial_probe_cpu_count);long configured=cordial_probe_cpu_count(0),online=cordial_probe_cpu_count(1);
    CHECK(configured>0&&online>0);errno=77;
    CHECK(sysconf(_SC_NPROCESSORS_CONF)==configured&&errno==77);
    CHECK(sysconf(_SC_NPROCESSORS_ONLN)==online&&errno==77);
    CHECK(cordial_probe_cpu_mode&&!cordial_probe_cpu_mode(1));errno=77;
    CHECK(sysconf(_SC_NPROCESSORS_CONF)==-1&&errno==EIO);CHECK(cordial_probe_cpu_mode(0)==1);
    CHECK(!cordial_probe_cpu_mode(2));errno=77;CHECK(sysconf(_SC_NPROCESSORS_ONLN)==-1&&errno==ENOSYS);CHECK(cordial_probe_cpu_mode(0)==1);
    CHECK(!cordial_probe_cpu_mode(3));errno=77;CHECK(sysconf(_SC_NPROCESSORS_CONF)==7&&sysconf(_SC_NPROCESSORS_ONLN)==5&&errno==77);CHECK(cordial_probe_cpu_mode(0)==2);
    errno=77;CHECK(getpagesize()==sysconf(_SC_PAGESIZE) && errno==77);
    return 0;
}

int cordial_mapping_test(void) {
    const size_t page=16384;
    errno=0;CHECK(mmap(0,0,PROT_READ,MAP_PRIVATE|MAP_ANONYMOUS,-1,0)==MAP_FAILED&&errno==EINVAL);
    errno=0;CHECK(mmap(0,SIZE_MAX,PROT_READ,MAP_PRIVATE|MAP_ANONYMOUS,-1,0)==MAP_FAILED&&errno==EINVAL);
    errno=0;CHECK(mmap(0,page,PROT_READ,MAP_PRIVATE|MAP_ANONYMOUS,-1,4096)==MAP_FAILED&&errno==EINVAL);
    errno=0;CHECK(mmap(0,page,PROT_READ,MAP_PRIVATE,-1,0)==MAP_FAILED&&errno==ENOTSUP);
    errno=0;CHECK(mmap(0,page,PROT_READ,MAP_SHARED|MAP_ANONYMOUS,-1,0)==MAP_FAILED&&errno==ENOTSUP);
    errno=0;CHECK(mmap(0,page,PROT_READ,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==MAP_FAILED&&errno==ENOTSUP);
    errno=77;
    unsigned char* p=mmap(0,3*page-7,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    CHECK(p!=MAP_FAILED&&((uintptr_t)p%page)==0&&errno==77);
    for(size_t i=0;i<3*page;i++)CHECK(p[i]==0);
    memset(p,0x5a,3*page);
    CHECK(mprotect(p+page,page,PROT_NONE)==0&&errno==77);
    CHECK(mprotect(p+page,page,PROT_READ|PROT_WRITE)==0&&errno==77);
    CHECK(p[page]==0x5a&&p[2*page-1]==0x5a);
    CHECK(mmap(p+page,page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)==p+page);
    for(size_t i=0;i<page;i++)CHECK(p[i]==0x5a&&p[page+i]==0&&p[2*page+i]==0x5a);
    CHECK(mprotect(p,0,PROT_NONE)==0&&errno==77);
    errno=0;CHECK(mprotect(p+4096,page,PROT_READ)==-1&&errno==EINVAL);
    errno=0;CHECK(munmap(p+4096,page)==-1&&errno==EINVAL);
    errno=0;CHECK(munmap(p,0)==-1&&errno==EINVAL);
    errno=0;CHECK(mprotect(p,page,8)==-1&&errno==EINVAL);
    errno=77;CHECK(munmap(p,3*page-7)==0&&errno==77);
    p=mmap(0,page,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    CHECK(p!=MAP_FAILED&&((uintptr_t)p%page)==0);
    CHECK(mprotect(p,page,PROT_READ|PROT_WRITE)==0);p[page-1]=123;CHECK(p[page-1]==123);
    CHECK(munmap(p,page)==0&&errno==77);
    return 0;
}

int cordial_mapping_fault_test(void) {
    volatile unsigned char* p=mmap(0,16384,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if((void*)p==MAP_FAILED)return 1;
    *p=23;
    if(mprotect((void*)p,16384,PROT_READ))return 2;
    *p=42; // The parent must observe SIGSEGV, not this return.
    return 3;
}

int cordial_remap_test(void) {
    const size_t page=16384;
    errno=0;CHECK(mremap((void*)page,page,page,0)==MAP_FAILED&&errno==EFAULT);
    errno=0;CHECK(mremap((void*)page,page,0,0)==MAP_FAILED&&errno==EINVAL);
    errno=0;CHECK(mremap((void*)page,page,page,8)==MAP_FAILED&&errno==EINVAL);
    errno=0;CHECK(mremap((void*)page,page,page,MREMAP_FIXED,(void*)(page*8))==MAP_FAILED&&errno==EINVAL);
    errno=77;unsigned char* p=mmap(0,3*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    CHECK(p!=MAP_FAILED);memset(p,0x31,page);memset(p+page,0x72,page);memset(p+2*page,0x5a,page);
    CHECK(mremap(p,2*page,2*page-1,0)==p&&errno==77);
    errno=0;CHECK(mremap(p,2*page,4*page,MREMAP_FIXED|MREMAP_MAYMOVE,(void*)(page*8))==MAP_FAILED&&errno==ENOTSUP);
    errno=0;CHECK(mremap(p,2*page,2*page,MREMAP_MAYMOVE|4)==MAP_FAILED&&errno==ENOTSUP);
    errno=0;CHECK(mremap(p,0,page,MREMAP_MAYMOVE)==MAP_FAILED&&errno==ENOTSUP);
    errno=0;CHECK(mremap(p,2*page,4*page,0)==MAP_FAILED&&errno==ENOMEM);
    CHECK(p[0]==0x31&&p[page]==0x72&&p[2*page]==0x5a);
    CHECK(mprotect(p+page,page,PROT_NONE)==0);
    errno=77;unsigned char* moved=mremap(p,2*page,4*page,MREMAP_MAYMOVE);
    CHECK(moved!=MAP_FAILED&&moved!=p&&((uintptr_t)moved%page)==0&&errno==77);
    CHECK(p[2*page]==0x5a);
    CHECK(mprotect(moved+page,3*page,PROT_READ|PROT_WRITE)==0&&errno==77);
    for(size_t i=0;i<page;i++)CHECK(moved[i]==0x31&&moved[page+i]==0x72&&moved[2*page+i]==0&&moved[3*page+i]==0);
    errno=0;CHECK(mremap(p,page,page,0)==MAP_FAILED&&errno==EFAULT);
    errno=77;CHECK(mremap(moved,4*page,page-7,0)==moved&&errno==77);
    for(size_t i=0;i<page;i++)CHECK(moved[i]==0x31);
    errno=0;CHECK(mremap(moved+page,page,page,0)==MAP_FAILED&&errno==EFAULT);
    errno=77;CHECK(munmap(moved,page)==0&&munmap(p+2*page,page)==0&&errno==77);
    p=mmap(0,3*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    CHECK(munmap(p+page,page)==0);
    errno=0;CHECK(mremap(p,3*page,4*page,MREMAP_MAYMOVE)==MAP_FAILED&&errno==EFAULT);
    CHECK(mmap(p+page,page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)==p+page);
    errno=0;CHECK(mremap(p,3*page,4*page,MREMAP_MAYMOVE)==MAP_FAILED&&errno==EFAULT);
    CHECK(munmap(p,3*page)==0);
    p=mmap(0,4*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    memset(p,0x64,page);CHECK(munmap(p+page,3*page)==0);
    errno=77;CHECK(mremap(p,page,3*page,0)==p&&errno==77);
    for(size_t i=0;i<page;i++)CHECK(p[i]==0x64&&p[page+i]==0&&p[2*page+i]==0);
    CHECK(munmap(p,3*page)==0);
    return 0;
}
int cordial_remap_fault_test(void) {
    const size_t page=16384;
    unsigned char* p=mmap(0,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(p==MAP_FAILED)return 1;
    p[0]=123;if(mprotect(p,page,PROT_READ))return 2;
    volatile unsigned char* moved=mremap(p,page,3*page,MREMAP_MAYMOVE);
    if((void*)moved==MAP_FAILED||moved[0]!=123)return 3;
    *moved=42;return 4;
}

static void* remap_worker(void* argument) {
    const size_t page=16384;
    unsigned char value=(unsigned char)(uintptr_t)argument;
    errno=77;
    for(int i=0;i<16;i++){
        unsigned char* p=mmap(0,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(p==MAP_FAILED)return (void*)1;
        memset(p,value,2*page);
        unsigned char* moved=mremap(p,page,3*page,MREMAP_MAYMOVE);
        if(moved==MAP_FAILED)return (void*)2;
        for(size_t j=0;j<page;j++)if(moved[j]!=value||moved[page+j]!=0||p[page+j]!=value)return (void*)3;
        if(madvise(moved,page,MADV_DONTNEED))return (void*)5;
        for(size_t j=0;j<page;++j)if(moved[j]!=0||p[page+j]!=value)return (void*)6;
        if(munmap(moved,3*page)||munmap(p+page,page)||errno!=77)return (void*)4;
    }
    return 0;
}
int cordial_remap_threads_test(void) {
    pthread_t a,b;void *ra,*rb;
    CHECK(pthread_create(&a,0,remap_worker,(void*)0x53)==0);
    CHECK(pthread_create(&b,0,remap_worker,(void*)0x27)==0);
    CHECK(pthread_join(a,&ra)==0&&pthread_join(b,&rb)==0);
    CHECK(!ra&&!rb);return 0;
}

int cordial_protect_failure_test(void) {
    const size_t page=16384;
    unsigned char* p=mmap(0,3*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    CHECK(p!=MAP_FAILED);p[0]=23;
    CHECK(munmap(p+page,page)==0);
    errno=0;CHECK(mprotect(p,3*page,PROT_READ)==-1&&errno==ENOMEM);
    p[0]=42;CHECK(p[0]==42); // Failed native mprotect may already have changed this page.
    CHECK(munmap(p,page)==0&&munmap(p+2*page,page)==0);return 0;
}

int cordial_readlink_test(const char* executable,const char* alias,int native_unavailable) {
    size_t length=strlen(executable);
    struct {unsigned char before;char text[4096];unsigned char after;} buffer;
    memset(&buffer,0x5a,sizeof(buffer));
    CHECK(length>0&&length<sizeof(buffer.text));
    errno=77;CHECK(readlink("/proc/self/exe",buffer.text,sizeof(buffer.text))==(ssize_t)length&&errno==77);
    CHECK(!memcmp(buffer.text,executable,length));
    for(size_t i=length;i<sizeof(buffer.text);i++)CHECK(buffer.text[i]==0x5a);
    CHECK(buffer.before==0x5a&&buffer.after==0x5a);
    memset(buffer.text,0x5a,sizeof(buffer.text));
    errno=77;CHECK(__readlink_chk("/proc/self/exe",buffer.text,length,length)==(ssize_t)length&&errno==77);
    CHECK(!memcmp(buffer.text,executable,length)&&buffer.text[length]==0x5a);
    CHECK(__readlink_chk("/proc/self/exe",buffer.text,1,1)==1&&buffer.text[0]==executable[0]&&errno==77);
    CHECK(buffer.before==0x5a&&buffer.after==0x5a);
    struct stat file;CHECK(stat(executable,&file)==0&&S_ISREG(file.st_mode)&&file.st_size>0);
    memset(buffer.text,0x5a,sizeof(buffer.text));
    CHECK(readlink("/proc/self/exe",buffer.text,1)==1&&buffer.text[0]==executable[0]&&buffer.text[1]==0x5a&&errno==77);
    CHECK(readlink("/proc/self/exe",buffer.text,length)==(ssize_t)length&&buffer.text[length]==0x5a);
    memset(buffer.text,0x5a,sizeof(buffer.text));
    errno=0;CHECK(readlink("/proc/self/exe",buffer.text,0)==-1&&errno==EINVAL);
    errno=0;CHECK(readlink("/proc/self/exe",buffer.text,SIZE_MAX)==-1&&errno==EINVAL);
    errno=0;CHECK(readlink("/proc/self/exe",0,16)==-1&&errno==EFAULT);
    errno=0;CHECK(readlink(0,buffer.text,16)==-1&&errno==EFAULT);
    errno=0;CHECK(readlink("absent-readlink",buffer.text,sizeof(buffer.text))==-1&&errno==(native_unavailable?ENOSYS:ENOENT));
    errno=0;CHECK(readlink(executable,buffer.text,sizeof(buffer.text))==-1&&errno==(native_unavailable?ENOSYS:EINVAL));
    for(size_t i=0;i<sizeof(buffer.text);i++)CHECK(buffer.text[i]==0x5a);
    if(!native_unavailable){
        const char* target="missing/../target with space";size_t n=strlen(target);
        errno=77;CHECK(readlink("readlink-alias",buffer.text,sizeof(buffer.text))==(ssize_t)n&&errno==77);
        CHECK(!memcmp(buffer.text,target,n)&&buffer.text[n]==0x5a);
        memset(buffer.text,0x5a,sizeof(buffer.text));
        CHECK(readlink(alias,buffer.text,3)==3&&!memcmp(buffer.text,target,3)&&buffer.text[3]==0x5a&&errno==77);
    }
    CHECK(buffer.before==0x5a&&buffer.after==0x5a);return 0;
}

int cordial_lstat_test(const char* fixture) {
    struct {uint64_t before;struct stat value;uint64_t after;} b;
    b.before=0x123456789abcdef0ULL;b.after=0xfedcba9876543210ULL;
    char path[4096];size_t n=strlen(fixture);CHECK(n+6<=sizeof(path));
    memcpy(path,fixture,n);memcpy(path+n,"/file",6);
    errno=77;CHECK(lstat(path,&b.value)==0&&errno==77&&S_ISREG(b.value.st_mode)&&b.value.st_size==13);
    CHECK(lstat("lstat-fixture/file",&b.value)==0&&S_ISREG(b.value.st_mode)&&b.value.st_size==13);
    CHECK(lstat("lstat-fixture/dir",&b.value)==0&&S_ISDIR(b.value.st_mode));
    CHECK(lstat("lstat-fixture/link",&b.value)==0&&S_ISLNK(b.value.st_mode)&&b.value.st_size==4);
    CHECK(stat("lstat-fixture/link",&b.value)==0&&S_ISREG(b.value.st_mode)&&b.value.st_size==13);
    CHECK(lstat("lstat-fixture/chain",&b.value)==0&&S_ISLNK(b.value.st_mode)&&b.value.st_size==4);
    CHECK(stat("lstat-fixture/chain",&b.value)==0&&S_ISREG(b.value.st_mode)&&b.value.st_size==13);
    CHECK(lstat("lstat-fixture/dirlink",&b.value)==0&&S_ISLNK(b.value.st_mode)&&b.value.st_size==3);
    CHECK(lstat("lstat-fixture/dirlink/",&b.value)==0&&S_ISDIR(b.value.st_mode));
    CHECK(lstat("lstat-fixture/broken",&b.value)==0&&S_ISLNK(b.value.st_mode)&&b.value.st_size==7&&errno==77);
    memset(&b.value,0xa5,sizeof(b.value));
    errno=0;CHECK(stat("lstat-fixture/broken",&b.value)==-1&&errno==ENOENT);
    errno=0;CHECK(lstat("lstat-fixture/missing",&b.value)==-1&&errno==ENOENT);
    errno=0;CHECK(lstat("lstat-fixture/link/",&b.value)==-1&&errno==ENOTDIR);
    errno=0;CHECK(lstat("",&b.value)==-1&&errno==ENOENT);
    errno=0;CHECK(lstat(0,&b.value)==-1&&errno==EFAULT);
    errno=0;CHECK(lstat(path,0)==-1&&errno==EFAULT);
    for(size_t i=0;i<sizeof(b.value);i++)CHECK(((unsigned char*)&b.value)[i]==0xa5);
    CHECK(b.before==0x123456789abcdef0ULL&&b.after==0xfedcba9876543210ULL);
    return 0;
}

int cordial_remove_test(const char* fixture) {
    char absolute[4096];size_t size=strlen(fixture);
    CHECK(size+6<sizeof(absolute));memcpy(absolute,fixture,size);memcpy(absolute+size,"/file",6);
    struct stat metadata;char payload[13];
    errno=0;CHECK(remove("")==-1&&errno==ENOENT);
    errno=0;CHECK(remove("lstat-fixture/missing")==-1&&errno==ENOENT);
    errno=0;CHECK(remove("lstat-fixture/file/child")==-1&&errno==ENOTDIR);
    errno=0;CHECK(remove("lstat-fixture/file/")==-1&&errno==ENOTDIR);
    errno=0;CHECK(remove("lstat-fixture")==-1&&errno==ENOTEMPTY);
    const char* links[]={"chain","link","dirlink","broken"};
    for(unsigned i=0;i<4;++i){
        char name[64]="lstat-fixture/";strcat(name,links[i]);
        errno=77;CHECK(remove(name)==0&&errno==77);
        errno=0;CHECK(lstat(name,&metadata)==-1&&errno==ENOENT);
        CHECK(stat("lstat-fixture/file",&metadata)==0&&S_ISREG(metadata.st_mode)&&metadata.st_size==13);
        CHECK(stat("lstat-fixture/dir",&metadata)==0&&S_ISDIR(metadata.st_mode));
    }
    int fd=open(absolute,O_RDONLY);CHECK(fd>=0);
    errno=77;CHECK(remove(absolute)==0&&errno==77);
    errno=0;CHECK(lstat(absolute,&metadata)==-1&&errno==ENOENT);
    CHECK(read(fd,payload,sizeof(payload))==13&&!memcmp(payload,"payload-bytes",13)&&close(fd)==0);
    errno=77;CHECK(remove("lstat-fixture/dir")==0&&errno==77);
    errno=77;CHECK(remove(fixture)==0&&errno==77);
    errno=0;CHECK(lstat(fixture,&metadata)==-1&&errno==ENOENT);
    return 0;
}

int cordial_remove_denied_test(const char* path) {
    errno=77;CHECK(remove(path)==-1&&errno==EACCES);return 0;
}

int cordial_advice_test(void){
    const size_t page=16384;
    unsigned char* p=mmap(0,4*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    memset(p,0x5a,4*page);errno=77;
    CHECK(!madvise(p+page,page-1,MADV_DONTNEED)&&errno==77);
    for(size_t i=0;i<4*page;++i)CHECK(p[i]==(i>=page&&i<2*page?0:0x5a));
    memset(p,0x6b,4*page);CHECK(!mprotect(p+page,page,PROT_READ));CHECK(!mprotect(p+2*page,page,PROT_NONE));
    CHECK(!madvise(p+page,page+1,MADV_DONTNEED));
    for(size_t i=0;i<page;++i)CHECK(p[i]==0x6b&&p[page+i]==0&&p[3*page+i]==0x6b);
    CHECK(!mprotect(p+page,2*page,PROT_READ|PROT_WRITE));
    for(size_t i=page;i<3*page;++i)CHECK(p[i]==0);
    memset(p+page,0x7c,page);CHECK(!madvise(p+page,page,MADV_FREE));
    for(size_t i=page;i<2*page;++i)CHECK(p[i]==0); // This backend reclaims immediately.
    p[page]=91;CHECK(p[page]==91);
    CHECK(!madvise(p,0,MADV_DONTNEED)&&p[0]==0x6b);
    errno=0;CHECK(madvise(p+1,page,MADV_DONTNEED)==-1&&errno==EINVAL);
    errno=0;CHECK(madvise(p,SIZE_MAX,MADV_DONTNEED)==-1&&errno==EINVAL);
    errno=0;CHECK(madvise((void*)(UINTPTR_MAX-(page-1)),page,MADV_DONTNEED)==-1&&errno==EINVAL);
    errno=0;CHECK(madvise(p,page,0x7fffffff)==-1&&errno==EINVAL);
    errno=0;CHECK(madvise(p,page,MADV_WILLNEED)==-1&&errno==ENOTSUP&&p[0]==0x6b);
    CHECK(!munmap(p+2*page,page));
    errno=0;CHECK(madvise(p+page,3*page,MADV_DONTNEED)==-1&&errno==ENOMEM&&p[page]==91&&p[3*page]==0x6b);
    CHECK(!munmap(p,4*page));
    errno=0;CHECK(madvise(p,page,MADV_DONTNEED)==-1&&errno==ENOMEM);
    p=mmap(0,3*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    CHECK(mmap(p+page,page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)==p+page);
    memset(p,0x42,3*page);CHECK(!madvise(p,3*page,MADV_DONTNEED));
    for(size_t i=0;i<3*page;++i)CHECK(p[i]==0);
    // Independent mapping owners remain distinct after advice.
    errno=0;CHECK(mremap(p,3*page,4*page,MREMAP_MAYMOVE)==MAP_FAILED&&errno==EFAULT);
    CHECK(!munmap(p,3*page));return 0;
}
int cordial_advice_fault_test(void){
    unsigned char* p=mmap(0,16384,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(p==MAP_FAILED)return 1;p[0]=42;
    if(mprotect(p,16384,PROT_READ)||madvise(p,16384,MADV_DONTNEED))return 2;
    *(volatile unsigned char*)p=9;return 3;
}

extern int cordial_probe_lock_check(int) __attribute__((weak));
int cordial_lock_test(void){
    const size_t page=16384;CHECK(cordial_probe_lock_check&&!cordial_probe_lock_check(0));
    unsigned char* p=mmap(0,4*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    memset(p,0x5a,4*page);errno=77;
    CHECK(!mlock(p+1,0)&&errno==77&&!cordial_probe_lock_check(16));
    CHECK(!mlock(p+17,1)&&!cordial_probe_lock_check(16));
    errno=0;CHECK(madvise(p,page,MADV_DONTNEED)==-1&&errno==EINVAL&&p[0]==0x5a);
    CHECK(!mprotect(p,page,PROT_READ));errno=0;
    CHECK(madvise(p,page,MADV_FREE)==-1&&errno==EINVAL&&p[0]==0x5a);
    CHECK(!mprotect(p,page,PROT_READ|PROT_WRITE));
    CHECK(!munlock(p+7,0)&&!cordial_probe_lock_check(0));
    CHECK(!madvise(p,page,MADV_DONTNEED)&&p[0]==0);
    CHECK(!mlock(p+page-1,2)&&!cordial_probe_lock_check(32));
    CHECK(!munlock(p,page)&&!cordial_probe_lock_check(16));
    CHECK(mmap(p+page,page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)==p+page);
    CHECK(!cordial_probe_lock_check(0));
    CHECK(!mlock(p,2*page)&&!cordial_probe_lock_check(32));
    CHECK(!munmap(p,page)&&!cordial_probe_lock_check(16));
    CHECK(!munmap(p+page,3*page)&&!cordial_probe_lock_check(0));
    p=mmap(0,2*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    memset(p,0x63,2*page);CHECK(!mlock(p,page));
    unsigned char* moved=mremap(p,page,3*page,MREMAP_MAYMOVE);
    if(moved==MAP_FAILED){
        CHECK(errno==EAGAIN&&p[0]==0x63&&p[page]==0x63&&!cordial_probe_lock_check(16));
        return __LINE__; // Resource-limit control: original mapping and lock survive.
    }
    CHECK(moved!=p);
    CHECK(moved[0]==0x63&&p[page]==0x63&&!cordial_probe_lock_check(48));
    errno=0;CHECK(madvise(moved,3*page,MADV_DONTNEED)==-1&&errno==EINVAL);
    CHECK(mremap(moved,3*page,page,0)==moved&&!cordial_probe_lock_check(16));
    CHECK(!munlock(moved,page)&&!cordial_probe_lock_check(0));
    CHECK(!madvise(moved,page,MADV_DONTNEED)&&moved[0]==0);
    CHECK(!munmap(moved,page)&&!munmap(p+page,page));
    p=mmap(0,3*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    p[0]=0x51;CHECK(!mlock(p,page)&&!munmap(p+page,2*page));
    CHECK(mremap(p,page,3*page,0)==p&&p[0]==0x51&&!cordial_probe_lock_check(48));
    errno=0;CHECK(madvise(p+2*page,page,MADV_FREE)==-1&&errno==EINVAL);
    CHECK(!munmap(p,3*page)&&!cordial_probe_lock_check(0));
    errno=0;CHECK(mlock((void*)(UINTPTR_MAX-7),16)==-1&&errno==EINVAL);
    p=mmap(0,3*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    CHECK(!munmap(p+page,page));errno=0;CHECK(mlock(p,3*page)==-1&&errno==ENOMEM);
    // A failed native lock may have changed a prefix. Refuse discard until
    // explicit successful unlock establishes known state again.
    errno=0;CHECK(madvise(p,page,MADV_DONTNEED)==-1&&errno==EINVAL);
    errno=0;CHECK(mremap(p,page,4*page,MREMAP_MAYMOVE)==MAP_FAILED&&errno==EAGAIN);
    CHECK(!munlock(p,page)&&!munlock(p+2*page,page)&&!cordial_probe_lock_check(0));
    CHECK(!madvise(p,page,MADV_DONTNEED));
    CHECK(!mlock(p,page)&&!mlock(p+2*page,page)&&!cordial_probe_lock_check(32));
    errno=0;CHECK(munlock(p,3*page)==-1&&errno==ENOMEM);
    errno=0;CHECK(madvise(p+2*page,page,MADV_FREE)==-1&&errno==EINVAL);
    CHECK(!munlock(p,page)&&!munlock(p+2*page,page)&&!cordial_probe_lock_check(0));
    CHECK(!munmap(p,3*page));return 0;
}

int cordial_fallocate_test(const char* path, int expected) {
    errno=77;
    CHECK(posix_fallocate(-1,0,1)==EBADF && errno==77);
    CHECK(posix_fallocate(-1,-1,1)==EINVAL && errno==77);
    CHECK(posix_fallocate(-1,0,0)==EINVAL && errno==77);
    CHECK(posix_fallocate(-1,0,-1)==EINVAL && errno==77);
    CHECK(posix_fallocate(-1,INT64_MAX,1)==EFBIG && errno==77);
    int event=eventfd(7,0);CHECK(event>=0);
    errno=77;CHECK(posix_fallocate(event,0,4096)==ENOTSUP && errno==77);
    uint64_t count=0;CHECK(read(event,&count,sizeof(count))==sizeof(count) && count==7);
    CHECK(close(event)==0);
    int fd=open(path,O_CREAT|O_EXCL|O_RDWR,0600);CHECK(fd>=0);
    CHECK(write(fd,"seed",4)==4 && lseek(fd,2,SEEK_SET)==2);
    errno=77;CHECK(posix_fallocate(fd,1024,64512)==expected && errno==77);
    CHECK(lseek(fd,0,SEEK_CUR)==2);
    struct stat metadata;CHECK(fstat(fd,&metadata)==0 && metadata.st_size==(expected?4:65536));
    CHECK(lseek(fd,0,SEEK_SET)==0);
    char data[4];CHECK(read(fd,data,4)==4 && !memcmp(data,"seed",4));
    if(!expected){
        CHECK(lseek(fd,65532,SEEK_SET)==65532 && read(fd,data,4)==4);
        CHECK(data[0]==0 && data[1]==0 && data[2]==0 && data[3]==0);
        errno=77;CHECK(posix_fallocate64(fd,0,4)==0 && errno==77);
        CHECK(fstat(fd,&metadata)==0 && metadata.st_size==65536);
    }else{errno=77;CHECK(posix_fallocate64(fd,0,4)==expected && errno==77);}
    CHECK(close(fd)==0 && unlink(path)==0);
    return 0;
}

extern int cordial_probe_vector_mode(int,int) __attribute__((weak));
int cordial_writev_test(const char* path){
    _Static_assert(sizeof(struct iovec)==16 && offsetof(struct iovec,iov_len)==8,"Android iovec ABI");
    CHECK(cordial_probe_vector_mode);
    char a[]="ab",b[]={'c',0,'d'};struct iovec vectors[]={{a,2},{0,0},{b,3}};
    int fd=open(path,O_CREAT|O_EXCL|O_RDWR,0600);CHECK(fd>=0);
    errno=77;CHECK(writev(fd,vectors,3)==5 && errno==77);
    char output[8]={0};CHECK(pread(fd,output,5,0)==5 && !memcmp(output,"abc\0d",5));
    CHECK(lseek(fd,0,SEEK_CUR)==5);
    errno=77;CHECK(writev(fd,0,0)==0 && errno==77);
    CHECK(writev(fd,vectors,-1)==-1 && errno==EINVAL);
    CHECK(writev(fd,vectors,1025)==-1 && errno==EINVAL);
    CHECK(writev(fd,0,1)==-1 && errno==EFAULT);
    struct iovec invalid[]={{a,(size_t)INT64_MAX},{b,1}};
    CHECK(writev(fd,invalid,2)==-1 && errno==EINVAL);
    invalid[0].iov_base=0;invalid[0].iov_len=1;
    CHECK(writev(fd,invalid,1)==-1 && errno==EFAULT);
    CHECK(writev(-1,vectors,3)==-1 && errno==EBADF);
    CHECK(ftruncate(fd,0)==0 && lseek(fd,0,SEEK_SET)==0);
    CHECK(cordial_probe_vector_mode(fd,1)==0);errno=77;
    CHECK(writev(fd,vectors,3)==3 && errno==77);
    CHECK(cordial_probe_vector_mode(fd,0)==1);
    CHECK(lseek(fd,0,SEEK_CUR)==3 && pread(fd,output,8,0)==3 && !memcmp(output,"abc",3));
    CHECK(vectors[0].iov_base==a && vectors[0].iov_len==2 && vectors[1].iov_len==0 && vectors[2].iov_base==b && vectors[2].iov_len==3);
    CHECK(cordial_probe_vector_mode(fd,2)==0);errno=77;
    CHECK(writev(fd,vectors,3)==-1 && errno==EAGAIN);
    CHECK(cordial_probe_vector_mode(fd,0)==1);
    CHECK(lseek(fd,0,SEEK_CUR)==3);
    CHECK(close(fd)==0 && unlink(path)==0);
    int event=eventfd(0,EFD_NONBLOCK);CHECK(event>=0);
    uint64_t one=1,two=2,bad=UINT64_MAX,value=0;
    struct iovec entries[]={{&one,8},{&two,8}};
    errno=77;CHECK(writev(event,entries,2)==16 && errno==77);
    CHECK(read(event,&value,8)==8 && value==3);
    entries[1].iov_base=&bad;errno=77;CHECK(writev(event,entries,2)==8 && errno==77);
    CHECK(read(event,&value,8)==8 && value==1);
    entries[0].iov_len=4;entries[1].iov_len=4;
    CHECK(writev(event,entries,2)==-1 && errno==EINVAL);
    CHECK(read(event,&value,8)==-1 && errno==EAGAIN);
    CHECK(close(event)==0);return 0;
}

extern int cordial_probe_pipe_error(int) __attribute__((weak));
int cordial_pipe_test(void){
    struct {int before;int fd[2];int after;} out={123,{-11,-22},456};
    CHECK(cordial_probe_pipe_error);
    errno=77;CHECK(pipe(0)==-1 && errno==EFAULT);
    CHECK(cordial_probe_pipe_error(1)==0);errno=77;
    CHECK(pipe(out.fd)==-1 && errno==EMFILE && out.fd[0]==-11 && out.fd[1]==-22);
    CHECK(cordial_probe_pipe_error(0)==1);
    errno=77;CHECK(pipe(out.fd)==0 && errno==77);
    CHECK(out.before==123 && out.after==456 && out.fd[0]>=0 && out.fd[1]>=0 && out.fd[0]!=out.fd[1]);
    int reader=out.fd[0],writer=out.fd[1];
    CHECK((fcntl(reader,F_GETFL)&O_ACCMODE)==O_RDONLY);
    CHECK((fcntl(writer,F_GETFL)&O_ACCMODE)==O_WRONLY);
    CHECK(!(fcntl(reader,F_GETFD)&FD_CLOEXEC) && !(fcntl(writer,F_GETFD)&FD_CLOEXEC));
    CHECK(!(fcntl(reader,F_GETFL)&O_NONBLOCK) && !(fcntl(writer,F_GETFL)&O_NONBLOCK));
    CHECK(fcntl(reader,F_SETFL,O_NONBLOCK)==0);char data[8]={0};errno=77;
    CHECK(read(reader,data,8)==-1 && errno==EAGAIN);
    const char bytes[5]={'a',0,'b','c','d'};errno=77;
    CHECK(write(writer,bytes,5)==5 && errno==77);
    CHECK(read(reader,data,2)==2 && read(reader,data+2,6)==3 && !memcmp(data,bytes,5));
    CHECK(close(writer)==0);errno=77;CHECK(read(reader,data,8)==0 && errno==77);
    CHECK(close(reader)==0);errno=77;CHECK(read(reader,data,1)==-1 && errno==EBADF);
    return 0;
}

#include <sys/statvfs.h>
int cordial_statvfs_test(const char* path,const uint64_t* expected){
    _Static_assert(sizeof(struct statvfs)==112 && offsetof(struct statvfs,f_flag)==72 && offsetof(struct statvfs,__f_reserved)==88,"Android statvfs layout");
    struct {uint64_t before;struct statvfs value;uint64_t after;} out;
    memset(&out,0xa5,sizeof(out));errno=77;
    CHECK(statvfs(path,&out.value)==0 && errno==77);
    CHECK(out.before==UINT64_C(0xa5a5a5a5a5a5a5a5) && out.after==out.before);
    CHECK(out.value.f_bsize==expected[0] && out.value.f_frsize==expected[1] && out.value.f_blocks==expected[2]);
    CHECK(out.value.f_files==expected[3] && out.value.f_fsid==expected[4] && out.value.f_flag==expected[5] && out.value.f_namemax==expected[6]);
    int fsfd=open(path,O_RDONLY|O_DIRECTORY);
    CHECK(fsfd>=0);
    struct statvfs by_fd;
    CHECK(fstatvfs(fsfd,&by_fd)==0 && by_fd.f_blocks==out.value.f_blocks &&
          by_fd.f_frsize==out.value.f_frsize && by_fd.f_fsid==out.value.f_fsid);
    CHECK(close(fsfd)==0);
    CHECK(fstatvfs(-1,&by_fd)==-1 && errno==EBADF);
    CHECK(out.value.f_bfree<=out.value.f_blocks && out.value.f_bavail<=out.value.f_blocks);
    for(unsigned i=0;i<6;++i)CHECK(out.value.__f_reserved[i]==0);
    memset(&out,0xa5,sizeof(out));errno=77;
    char missing[512];snprintf(missing,sizeof(missing),"%s/cordial-no-statvfs",path);
    CHECK(statvfs(missing,&out.value)==-1 && errno==ENOENT);
    for(unsigned i=0;i<sizeof(out);++i)CHECK(((unsigned char*)&out)[i]==0xa5);
    int (*volatile call)(const char*,struct statvfs*)=statvfs;
    CHECK(call(0,&out.value)==-1 && errno==EFAULT);
    CHECK(call(path,0)==-1 && errno==EFAULT);return 0;
}
int cordial_statvfs_layout_test(const void* pointer){
    const struct statvfs* v=pointer;
    CHECK(v->f_bsize==65536 && v->f_frsize==4096 && v->f_blocks==UINT64_C(0x200000003));
    CHECK(v->f_bfree==UINT64_C(0x100000001) && v->f_bavail==UINT64_MAX-4);
    CHECK(v->f_files==UINT64_C(0x300000007) && v->f_ffree==UINT64_MAX-8 && v->f_favail==v->f_ffree);
    CHECK(v->f_fsid==UINT64_C(0xfedcba9887654321) && v->f_flag==(1|2|8|16|0x400|0x2000) && v->f_namemax==255);
    for(unsigned i=0;i<6;++i)CHECK(v->__f_reserved[i]==0);return 0;
}

int cordial_msync_test(void){
    const size_t page=16384;
    unsigned char* p=mmap(0,4*page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(p!=MAP_FAILED);
    memset(p,0x5b,4*page);
    int flags[]={0,MS_ASYNC,MS_SYNC,MS_INVALIDATE,MS_ASYNC|MS_INVALIDATE,MS_SYNC|MS_INVALIDATE};
    for(unsigned i=0;i<sizeof(flags)/sizeof(flags[0]);++i){errno=77;CHECK(msync(p,2*page+1,flags[i])==0&&errno==77);}
    for(size_t i=0;i<4*page;++i)CHECK(p[i]==0x5b);
    CHECK(mprotect(p+page,page,PROT_NONE)==0);errno=77;
    CHECK(msync(p,4*page,MS_SYNC)==0&&errno==77);
    CHECK(mprotect(p+page,page,PROT_READ|PROT_WRITE)==0);
    errno=0;CHECK(msync(p+1,page,MS_SYNC)==-1&&errno==EINVAL);
    errno=0;CHECK(msync(p,page,MS_SYNC|MS_ASYNC)==-1&&errno==EINVAL);
    errno=0;CHECK(msync(p,page,8)==-1&&errno==EINVAL);
    errno=0;CHECK(msync(p,SIZE_MAX,MS_SYNC)==-1&&errno==ENOMEM);
    CHECK(!mlock(p,page));errno=0;
    CHECK(msync(p,page,MS_SYNC|MS_INVALIDATE)==-1&&errno==EBUSY);
    errno=77;CHECK(msync(p,page,MS_SYNC)==0&&errno==77);
    CHECK(!munlock(p,page));CHECK(!msync(p,page,MS_INVALIDATE));
    CHECK(!munmap(p+page,page));errno=0;
    CHECK(msync(p,4*page,MS_SYNC)==-1&&errno==ENOMEM);
    errno=0;CHECK(msync(p+page,page,MS_ASYNC)==-1&&errno==ENOMEM);
    errno=77;CHECK(!msync(p+page,0,MS_SYNC)&&errno==77);
    CHECK(p[0]==0x5b&&p[2*page]==0x5b&&p[3*page]==0x5b);
    CHECK(!munmap(p,page)&&!munmap(p+2*page,2*page));return 0;
}
