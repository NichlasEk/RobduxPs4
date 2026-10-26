#include <utime.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <string.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(struct utimbuf)==16&&sizeof(time_t)==8,"NDK timestamp ABI");
int cordial_file_times_cases;
int cordial_file_times_test(void){
    const char* path="timestamp-test";int fd=open(path,O_CREAT|O_EXCL|O_RDWR,0600);CHECK(fd>=0);
    CHECK(write(fd,"payload",7)==7);
    const time_t values[][2]={{1234567890,1234567899},{0x100000001LL,0x100000123LL},{-123456789,1}};
    for(unsigned i=0;i<3;i++){
        struct utimbuf times={values[i][0],values[i][1]},before=times;
        errno=77;CHECK(!utime(path,&times)&&errno==77&&!memcmp(&times,&before,sizeof(times)));
        struct stat info;errno=77;CHECK(!stat(path,&info)&&errno==77);
        CHECK(info.st_atim.tv_sec==times.actime&&info.st_mtim.tv_sec==times.modtime);
        CHECK(!info.st_atim.tv_nsec&&!info.st_mtim.tv_nsec&&info.st_size==7);
        CHECK(!fstat(fd,&info)&&info.st_atim.tv_sec==times.actime&&info.st_mtim.tv_sec==times.modtime);
        cordial_file_times_cases++;
    }
    struct timeval micros[2]={{0x100000001LL,123456},{1234567890,999999}},copy[2];memcpy(copy,micros,sizeof(copy));
    errno=77;CHECK(!utimes(path,micros)&&errno==77&&!memcmp(copy,micros,sizeof(copy)));
    struct stat precise;CHECK(!stat(path,&precise));
    CHECK(precise.st_atim.tv_sec==micros[0].tv_sec&&precise.st_atim.tv_nsec==123456000);
    CHECK(precise.st_mtim.tv_sec==micros[1].tv_sec&&precise.st_mtim.tv_nsec==999999000);
    for(int i=0;i<2;i++)for(int invalid=0;invalid<2;invalid++){
        memcpy(micros,copy,sizeof(copy));micros[i].tv_usec=invalid?-1:1000000;
        errno=77;CHECK(utimes(path,micros)==-1&&errno==EINVAL);
        struct stat unchanged;CHECK(!stat(path,&unchanged));
        CHECK(unchanged.st_atim.tv_sec==precise.st_atim.tv_sec&&unchanged.st_atim.tv_nsec==precise.st_atim.tv_nsec);
        CHECK(unchanged.st_mtim.tv_sec==precise.st_mtim.tv_sec&&unchanged.st_mtim.tv_nsec==precise.st_mtim.tv_nsec);
    }
    time_t microstart=time(0);errno=77;CHECK(!utimes(path,0)&&errno==77);time_t microend=time(0);
    CHECK(!stat(path,&precise)&&precise.st_atim.tv_sec>=microstart&&precise.st_atim.tv_sec<=microend&&precise.st_mtim.tv_sec>=microstart&&precise.st_mtim.tv_sec<=microend);
    time_t start=time(0);errno=77;CHECK(!utime(path,0)&&errno==77);time_t end=time(0);
    struct stat info;CHECK(!stat(path,&info));
    CHECK(info.st_atim.tv_sec>=start&&info.st_atim.tv_sec<=end&&info.st_mtim.tv_sec>=start&&info.st_mtim.tv_sec<=end);
    char data[8]={0};CHECK(lseek(fd,0,SEEK_SET)==0&&read(fd,data,7)==7&&!strcmp(data,"payload"));
    CHECK(!close(fd)&&!unlink(path));
    struct utimbuf times={1,2};errno=77;CHECK(utime(path,&times)==-1&&errno==ENOENT);
    errno=77;CHECK(utime("",&times)==-1&&errno==ENOENT);
    errno=77;CHECK(utime(0,&times)==-1&&errno==EFAULT);
    CHECK(!mkdir("timestamp-directory",0700));errno=77;
    CHECK(!utime("timestamp-directory",&times)&&errno==77);
    CHECK(!stat("timestamp-directory",&info)&&info.st_atim.tv_sec==1&&info.st_mtim.tv_sec==2);
    CHECK(!rmdir("timestamp-directory"));cordial_file_times_cases++;
    return 0;
}
