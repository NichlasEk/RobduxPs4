#define _GNU_SOURCE 1
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include <time.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdatomic.h>
_Static_assert(sizeof(struct epoll_event)==12 && offsetof(struct epoll_event,data)==4,"Android epoll ABI");
_Static_assert(EPOLL_CLOEXEC==0x80000 && EPOLLET==0x80000000u && EPOLLONESHOT==0x40000000u,"Android event bits");
#define CHECK(x) do {if(!(x))return __LINE__;}while(0)
static void* delayed_event(void* p){struct timespec t={0,50000000};nanosleep(&t,0);uint64_t value=7;return write((int)(intptr_t)p,&value,8)==8?0:(void*)1;}
struct drain_job { int fd; atomic_int start; size_t bytes; };
static void* drain_after_queue(void* arg) {
    struct drain_job* job=arg;
    struct timespec delay={0,1000000};
    while(!atomic_load(&job->start))nanosleep(&delay,0);
    delay.tv_nsec=50000000;nanosleep(&delay,0);
    // Must acquire epoll ownership while fclose is blocked on the full peer.
    int queue=epoll_create1(0);if(queue<0)return (void*)1;
    if(close(queue))return (void*)2;
    char data[4096];ssize_t n;
    while((n=read(job->fd,data,sizeof(data)))>0)job->bytes+=(size_t)n;
    return n==0?0:(void*)3;
}
int cordial_epoll_stream_close_result, cordial_epoll_stream_close_errno;
int cordial_epoll_test(void) {
    errno=77;int eq=epoll_create1(EPOLL_CLOEXEC);CHECK(eq>=0 && errno==77 && fcntl(eq,F_GETFD)==FD_CLOEXEC);
    CHECK(fcntl(eq,F_GETFL)==O_RDWR);
    CHECK(fcntl(eq,F_SETFL,O_NONBLOCK|O_APPEND)==0);
    CHECK(fcntl(eq,F_GETFL)==(O_RDWR|O_NONBLOCK|O_APPEND));
    CHECK(fcntl(eq,F_GETFD)==FD_CLOEXEC);
    CHECK(fcntl(eq,F_SETFL,O_DIRECT)==-1 && errno==EINVAL);
    CHECK(fcntl(eq,F_GETFL)==(O_RDWR|O_NONBLOCK|O_APPEND));
    CHECK(fcntl(eq,F_SETFL,O_CREAT|O_TRUNC|O_ASYNC)==0 && fcntl(eq,F_GETFL)==O_RDWR);
    CHECK(fcntl(eq,F_SETFD,0)==0 && fcntl(eq,F_GETFD)==0);
    CHECK(fcntl(eq,F_SETFD,FD_CLOEXEC)==0);
    char queue_byte=0;struct stat queue_stat;
    CHECK(read(eq,&queue_byte,1)==-1 && errno==EINVAL);
    CHECK(write(eq,&queue_byte,1)==-1 && errno==EINVAL);
    CHECK(pread(eq,&queue_byte,1,0)==-1 && errno==ESPIPE);
    CHECK(pwrite(eq,&queue_byte,1,0)==-1 && errno==ESPIPE);
    CHECK(lseek(eq,123,SEEK_SET)==0);
    CHECK(ftruncate(eq,0)==-1 && errno==EINVAL);
    CHECK(fsync(eq)==-1 && errno==EINVAL);
    CHECK(fdopen(eq,"r")==0 && errno==ENOTSUP);
    CHECK(fstat(eq,&queue_stat)==-1 && errno==ENOTSUP);
    CHECK(epoll_create(0)==-1&&errno==EINVAL);
    CHECK(epoll_create1(1)==-1&&errno==EINVAL);
    int plain=epoll_create(1);CHECK(plain>=0 && fcntl(plain,F_GETFD)==0 && close(plain)==0);
    struct {uint64_t before;struct epoll_event events[2];uint64_t after;} out={123,{{0}},456};
    struct epoll_event event={.events=EPOLLIN,.data.u64=0xfedcba9876543210ULL};
    int pair[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,pair)==0);
    errno=77;CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,pair[0],&event)==0&&errno==77);
    CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,pair[0],&event)==-1&&errno==EEXIST);
    CHECK(epoll_ctl(eq,EPOLL_CTL_MOD,pair[0],0)==-1&&errno==EFAULT);
    event.events=EPOLLIN|EPOLLEXCLUSIVE;CHECK(epoll_ctl(eq,EPOLL_CTL_MOD,pair[0],&event)==-1&&errno==ENOTSUP);event.events=EPOLLIN;
    CHECK(epoll_wait(eq,out.events,0,0)==-1&&errno==EINVAL);
    CHECK(epoll_wait(eq,0,1,0)==-1&&errno==EFAULT);
    CHECK(epoll_wait(eq,out.events,INT_MAX,0)==-1&&errno==EINVAL);
    errno=77;CHECK(epoll_wait(eq,out.events,2,0)==0&&errno==77);
    CHECK(write(pair[1],"ab",2)==2 && epoll_wait(eq,out.events,2,0)==1 && out.events[0].events==EPOLLIN && out.events[0].data.u64==event.data.u64);
    char byte;CHECK(read(pair[0],&byte,1)==1 && epoll_wait(eq,out.events,2,0)==1);
    CHECK(read(pair[0],&byte,1)==1 && epoll_wait(eq,out.events,2,0)==0);
    event.events=EPOLLIN|EPOLLET;event.data.u64=0x123456789abcdef0ULL;
    CHECK(epoll_ctl(eq,EPOLL_CTL_MOD,pair[0],&event)==0 && write(pair[1],"c",1)==1);
    CHECK(epoll_wait(eq,out.events,2,0)==1 && out.events[0].data.u64==event.data.u64);
    CHECK(epoll_wait(eq,out.events,2,0)==0 && read(pair[0],&byte,1)==1);
    event.events=EPOLLIN|EPOLLONESHOT;
    CHECK(epoll_ctl(eq,EPOLL_CTL_MOD,pair[0],&event)==0 && write(pair[1],"d",1)==1);
    CHECK(epoll_wait(eq,out.events,2,0)==1 && epoll_wait(eq,out.events,2,0)==0);
    CHECK(epoll_ctl(eq,EPOLL_CTL_MOD,pair[0],&event)==0 && epoll_wait(eq,out.events,2,0)==1);
    CHECK(read(pair[0],&byte,1)==1 && epoll_ctl(eq,EPOLL_CTL_DEL,pair[0],0)==0);
    CHECK(epoll_ctl(eq,EPOLL_CTL_DEL,pair[0],0)==-1 && errno==ENOENT);
    event.events=EPOLLIN|EPOLLRDHUP;
    CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,pair[0],&event)==0);
    CHECK(write(pair[1],"e",1)==1 && shutdown(pair[1],SHUT_WR)==0);
    int eof_count=epoll_wait(eq,out.events,2,1000);
    CHECK(eof_count==1 && (out.events[0].events&(EPOLLIN|EPOLLRDHUP))==(EPOLLIN|EPOLLRDHUP));
    CHECK(read(pair[0],&byte,1)==1 && byte=='e' && read(pair[0],&byte,1)==0);
    CHECK(epoll_wait(eq,out.events,2,0)==1 && (out.events[0].events&EPOLLRDHUP));
    CHECK(close(pair[1])==0 && epoll_wait(eq,out.events,2,1000)==1 && (out.events[0].events&EPOLLHUP));
    CHECK(close(pair[0])==0 && epoll_wait(eq,out.events,2,0)==0);
    int counter=eventfd(0,EFD_NONBLOCK|EFD_CLOEXEC);CHECK(counter>=0);
    event.events=EPOLLIN;event.data.u64=0xaabbccddeeff1234ULL;
    CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,counter,&event)==0 && epoll_wait(eq,out.events,2,0)==0);
    pthread_t worker;CHECK(pthread_create(&worker,0,delayed_event,(void*)(intptr_t)counter)==0);
    CHECK(epoll_wait(eq,out.events,2,1000)==1&&out.events[0].data.u64==event.data.u64&&out.events[0].events==EPOLLIN);
    void* result=(void*)1;CHECK(pthread_join(worker,&result)==0&&!result);
    uint64_t value=0;CHECK(read(counter,&value,8)==8&&value==7&&epoll_wait(eq,out.events,2,0)==0);
    value=9;CHECK(write(counter,&value,8)==8 && close(counter)==0 && epoll_wait(eq,out.events,2,0)==0);
    int again=eventfd(0,EFD_NONBLOCK);CHECK(again>=0);
    CHECK(write(again,&value,8)==8&&epoll_wait(eq,out.events,2,0)==0);
    CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,again,&event)==0 && epoll_wait(eq,out.events,2,0)==1);
    CHECK(read(again,&value,8)==8 && value==9 && close(again)==0);
    // fclose must flush while removing the watched descriptor exactly once.
    int streams[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,streams)==0);
    FILE* stream=fdopen(streams[0],"w");CHECK(stream);
    char buffer[4096];CHECK(setvbuf(stream,buffer,_IOFBF,sizeof(buffer))==0);
    event.events=EPOLLOUT;event.data.u64=0xfeed1234abcdef00ULL;
    CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,streams[0],&event)==0);
    CHECK(epoll_wait(eq,out.events,2,0)==1 && out.events[0].data.u64==event.data.u64);
    CHECK(fwrite("flush",1,5,stream)==5);
    errno=77;cordial_epoll_stream_close_result=fclose(stream);cordial_epoll_stream_close_errno=errno;
    CHECK(cordial_epoll_stream_close_result==0 && cordial_epoll_stream_close_errno==77);
    char flushed[6]={0};CHECK(read(streams[1],flushed,5)==5);
    CHECK(flushed[0]=='f' && flushed[4]=='h' && read(streams[1],flushed,1)==0);
    CHECK(epoll_wait(eq,out.events,2,0)==0 && close(streams[1])==0);
    CHECK(close(streams[0])==-1 && errno==EBADF);
    int replacement[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,replacement)==0);
    CHECK(replacement[0]==streams[0] && epoll_wait(eq,out.events,2,0)==0);
    CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,replacement[0],&event)==0);
    CHECK(epoll_wait(eq,out.events,2,0)==1 && out.events[0].data.u64==event.data.u64);
    CHECK(close(replacement[0])==0 && close(replacement[1])==0);
    // Even a failed buffered flush must close and forget the watched socket.
    CHECK(socketpair(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0,streams)==0);
    stream=fdopen(streams[0],"w");CHECK(stream);
    CHECK(setvbuf(stream,buffer,_IOFBF,sizeof(buffer))==0);
    event.events=EPOLLIN;CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,streams[0],&event)==0);
    CHECK(fputc('x',stream)=='x');
    char fill[4096]={0};ssize_t sent=0;int fills=0;
    do {sent=write(streams[0],fill,sizeof(fill));++fills;}while(sent>0 && fills<8192);
    CHECK(sent==-1 && errno==EAGAIN && fills>1 && fills<8192);
    CHECK(fclose(stream)==EOF && errno==EAGAIN);
    CHECK(fcntl(streams[0],F_GETFD)==-1 && errno==EBADF);
    CHECK(epoll_wait(eq,out.events,2,0)==0 && close(streams[1])==0);
    // Blocking flush cannot hold the global epoll ownership lock.
    CHECK(socketpair(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0,streams)==0);
    stream=fdopen(streams[0],"w");CHECK(stream);
    CHECK(setvbuf(stream,buffer,_IOFBF,sizeof(buffer))==0 && fputc('x',stream)=='x');
    size_t filled=0;fills=0;
    do {sent=write(streams[0],fill,sizeof(fill));if(sent>0)filled+=(size_t)sent;++fills;}while(sent>0 && fills<8192);
    CHECK(sent==-1 && errno==EAGAIN && fills>1 && fills<8192);
    CHECK(fcntl(streams[0],F_SETFL,0)==0 && fcntl(streams[1],F_SETFL,0)==0);
    event.events=EPOLLIN;CHECK(epoll_ctl(eq,EPOLL_CTL_ADD,streams[0],&event)==0);
    struct drain_job job={.fd=streams[1],.start=0,.bytes=0};
    CHECK(pthread_create(&worker,0,drain_after_queue,&job)==0);
    atomic_store(&job.start,1);
    CHECK(fclose(stream)==0);
    result=(void*)1;CHECK(pthread_join(worker,&result)==0 && !result && job.bytes==filled+1);
    CHECK(epoll_wait(eq,out.events,2,0)==0 && close(streams[1])==0);
    errno=77;CHECK(close(eq)==0&&errno==77);
    CHECK(epoll_wait(eq,out.events,2,0)==-1&&errno==EBADF);
    CHECK(out.before==123&&out.after==456);
    return 0;
}
