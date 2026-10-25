/* Local correction for the hash-pinned OpenOrbis libc, not Android FILE ABI. */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/uio.h>

/* Audited __stdio_write/__stdout_write offsets in the pinned SDK archive.
 * Its fd 0..2 special case fails on a NULL, zero-length vector during flush
 * and ignores actual write errors. Use the native vector syscall instead. */
struct native_stream_prefix {
    unsigned flags;
    unsigned char *read_position, *read_end;
    void *close_function;
    unsigned char *write_end, *write_position;
    void *padding;
    unsigned char *write_base;
    void *read_function, *write_function, *seek_function;
    unsigned char *buffer;
    size_t buffer_size;
    void *previous, *next;
    int descriptor;
};
_Static_assert(offsetof(struct native_stream_prefix,write_end)==32,"SDK write_end");
_Static_assert(offsetof(struct native_stream_prefix,write_position)==40,"SDK write_position");
_Static_assert(offsetof(struct native_stream_prefix,write_base)==56,"SDK write_base");
_Static_assert(offsetof(struct native_stream_prefix,buffer)==88,"SDK buffer");
_Static_assert(offsetof(struct native_stream_prefix,descriptor)==120,"SDK descriptor");
size_t __wrap___stdio_write(struct native_stream_prefix *stream,const unsigned char *data,size_t size) {
    size_t buffered=stream->write_base?(size_t)(stream->write_position-stream->write_base):0;
    struct iovec vectors[2];int count=0;
    if(buffered)vectors[count++]=(struct iovec){stream->write_base,buffered};
    if(size)vectors[count++]=(struct iovec){(void *)data,size};
    size_t consumed=0;int first=0;
    while(first<count){
        ssize_t result=writev(stream->descriptor,vectors+first,count-first);
        if(result<0&&errno==EINTR)continue;
        if(result<=0){
            if(result==0)errno=EIO;
            stream->flags|=32; /* SDK F_ERR */
            stream->write_end=stream->write_position=stream->write_base=NULL;
            return consumed>buffered?consumed-buffered:0;
        }
        consumed+=(size_t)result;
        size_t advance=(size_t)result;
        while(first<count&&advance>=vectors[first].iov_len){advance-=vectors[first].iov_len;++first;}
        if(first<count){vectors[first].iov_base=(unsigned char *)vectors[first].iov_base+advance;vectors[first].iov_len-=advance;}
    }
    stream->write_base=stream->write_position=stream->buffer;
    stream->write_end=stream->buffer?stream->buffer+stream->buffer_size:NULL;
    return size;
}
