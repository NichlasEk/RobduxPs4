#include "../runtime/media.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/cpu.h>
#include <libavutil/mem.h>
}
#include <array>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <cstring>
#include <limits>
#include <sys/types.h>
#include <cerrno>
#include <pthread.h>
#include <time.h>
namespace {
constexpr int OK=0, BAD_OBJECT=-10003, BAD_PARAMETER=-10004, BAD_STATE=-10005,
              UNSUPPORTED=-10002, UNKNOWN=-10000;
constexpr ssize_t AGAIN=-1, FORMAT_CHANGED=-2;
struct BufferInfo { int32_t offset,size; int64_t pts; uint32_t flags; };
static_assert(sizeof(BufferInfo)==24 && offsetof(BufferInfo,pts)==8 && sizeof(ssize_t)==8,"NDK x86-64 buffer ABI");
struct PacketDelete { void operator()(AVPacket* p) const {av_packet_free(&p);} };
using Packet=std::unique_ptr<AVPacket,PacketDelete>;
struct Codec {
    enum State {Created,Configured,Started} state=Created;
    const AVCodec* decoder=nullptr;
    AVCodecContext* native=nullptr;
    AVFrame* frame=nullptr;
    std::vector<uint8_t> input,extra,output;
    std::array<Packet,8> pending;
    unsigned head=0,count=0;
    bool input_held=false,output_ready=false,output_held=false,eos_queued=false,eos_delivered=false;
    bool notified=false,failed=false;
    int width=0,height=0,format_width=0,format_height=0;
    int64_t eos_pts=0;
    BufferInfo info{};
    void clear_buffers() {
        for(auto& p:pending)p.reset();head=count=0;
        input_held=output_ready=output_held=eos_queued=eos_delivered=false;
        output.clear();failed=false;
    }
    ~Codec(){av_frame_free(&frame);avcodec_free_context(&native);}
};
std::mutex registry_mutex;
std::condition_variable changed;
std::map<uintptr_t,std::unique_ptr<Codec>> registry;
uintptr_t next_handle=0x10000;
Codec* lookup(void* handle) {
    auto it=registry.find(reinterpret_cast<uintptr_t>(handle));
    return it==registry.end()?nullptr:it->second.get();
}
void* create_decoder(const char* mime) {
    if(!mime||std::strcmp(mime,"video/avc"))return nullptr;
    std::lock_guard<std::mutex> lock(registry_mutex);
    av_force_cpu_flags(0); // Initial portable scalar path; SIMD/performance is unverified.
    const AVCodec* decoder=avcodec_find_decoder(AV_CODEC_ID_H264);if(!decoder)return nullptr;
    try {
        auto codec=std::make_unique<Codec>();codec->decoder=decoder;
        if(next_handle==std::numeric_limits<uintptr_t>::max())return nullptr;
        uintptr_t handle=++next_handle;registry.emplace(handle,std::move(codec));return reinterpret_cast<void*>(handle);
    } catch(const std::bad_alloc&) {return nullptr;}
}
void* create_encoder(const char*) {return nullptr;} // Installed PS4 FFmpeg disables encoders.
int32_t destroy(void* handle) {
    std::lock_guard<std::mutex> lock(registry_mutex);
    if(!registry.erase(reinterpret_cast<uintptr_t>(handle)))return BAD_OBJECT;
    changed.notify_all();return OK;
}
int32_t configure(void* handle,void* format,void* window,void* crypto,uint32_t flags) {
    std::lock_guard<std::mutex> lock(registry_mutex);auto* c=lookup(handle);if(!c)return BAD_OBJECT;
    if(c->state==Codec::Started)return BAD_STATE;
    if(!format)return BAD_PARAMETER;
    if(window||crypto||flags)return UNSUPPORTED;
    const char* mime=cordial::media_string(format,"mime");
    int32_t width=0,height=0,capacity=1024*1024,color=19;
    if(!mime||std::strcmp(mime,"video/avc")||!cordial::media_integer(format,"width",&width)||!cordial::media_integer(format,"height",&height))return BAD_PARAMETER;
    cordial::media_integer(format,"max-input-size",&capacity);cordial::media_integer(format,"color-format",&color);
    if(width<=0||height<=0||width>4096||height>4096||width%2||height%2||capacity<1||capacity>16*1024*1024)return BAD_PARAMETER;
    if(color!=19)return UNSUPPORTED;
    try {
        std::vector<uint8_t> input(static_cast<size_t>(capacity)),extra;
        for(const char* key:{"csd-0","csd-1"}) {
            const uint8_t* data=nullptr;size_t size=0;
            if(cordial::media_buffer(format,key,&data,&size)) {
                if(size>1024*1024-extra.size())return BAD_PARAMETER;
                if(size)extra.insert(extra.end(),data,data+size);
            }
        }
        c->input=std::move(input);c->extra=std::move(extra);
    } catch(const std::bad_alloc&) {return UNKNOWN;}
    c->width=width;c->height=height;c->format_width=c->format_height=0;c->notified=false;
    c->clear_buffers();c->state=Codec::Configured;return OK;
}
int32_t start(void* handle) {
    std::lock_guard<std::mutex> lock(registry_mutex);auto* c=lookup(handle);if(!c)return BAD_OBJECT;
    if(c->state!=Codec::Configured)return BAD_STATE;
    AVCodecContext* native=avcodec_alloc_context3(c->decoder);AVFrame* frame=av_frame_alloc();
    if(!native||!frame){avcodec_free_context(&native);av_frame_free(&frame);return UNKNOWN;}
    native->thread_count=1;native->thread_type=0;native->width=c->width;native->height=c->height;
    native->max_pixels=4096*4096;native->pkt_timebase=AVRational{1,1000000};
    if(!c->extra.empty()) {
        native->extradata=static_cast<uint8_t*>(av_mallocz(c->extra.size()+AV_INPUT_BUFFER_PADDING_SIZE));
        if(!native->extradata){avcodec_free_context(&native);av_frame_free(&frame);return UNKNOWN;}
        std::memcpy(native->extradata,c->extra.data(),c->extra.size());native->extradata_size=static_cast<int>(c->extra.size());
    }
    if(avcodec_open2(native,c->decoder,nullptr)<0){avcodec_free_context(&native);av_frame_free(&frame);return UNSUPPORTED;}
    c->native=native;c->frame=frame;c->state=Codec::Started;return OK;
}
int32_t stop(void* handle) {
    std::lock_guard<std::mutex> lock(registry_mutex);auto* c=lookup(handle);if(!c)return BAD_OBJECT;
    if(c->state!=Codec::Started)return BAD_STATE;
    c->clear_buffers();av_frame_free(&c->frame);avcodec_free_context(&c->native);
    c->state=Codec::Created;c->format_width=c->format_height=0;c->notified=false;changed.notify_all();return OK;
}
int32_t flush(void* handle) {
    std::lock_guard<std::mutex> lock(registry_mutex);auto* c=lookup(handle);if(!c)return BAD_OBJECT;
    if(c->state!=Codec::Started)return BAD_STATE;
    avcodec_flush_buffers(c->native);av_frame_unref(c->frame);c->clear_buffers();changed.notify_all();return OK;
}
using Clock=std::chrono::steady_clock;
Clock::time_point deadline_for(int64_t timeout) {
    auto now=Clock::now();
    auto max=std::chrono::duration_cast<std::chrono::microseconds>(Clock::time_point::max()-now).count();
    return timeout>0&&timeout<max ? now+std::chrono::microseconds(timeout) : Clock::time_point::max();
}
int wait_for_change(std::unique_lock<std::mutex>& lock,int64_t timeout,Clock::time_point deadline) {
    if(!timeout)return false;
    if(timeout<0){
#ifdef CORDIAL_ORBIS
        return pthread_cond_wait(changed.native_handle(),lock.mutex()->native_handle()) ? -1 : 1;
#else
        changed.wait(lock);return 1;
#endif
    }
#ifdef CORDIAL_ORBIS
    // The installed libc++ timed wait throws on native ETIMEDOUT=60.
    // Use the SDK POSIX ABI directly; retain monotonic deadline accounting.
    auto remaining=std::chrono::duration_cast<std::chrono::nanoseconds>(deadline-Clock::now()).count();
    if(remaining<=0)return false;
    if(remaining>1000000000LL)remaining=1000000000LL;
    timespec absolute{};
    if(clock_gettime(CLOCK_REALTIME,&absolute))return -1;
    absolute.tv_nsec+=remaining;
    absolute.tv_sec+=absolute.tv_nsec/1000000000LL;absolute.tv_nsec%=1000000000LL;
    int result=pthread_cond_timedwait(changed.native_handle(),lock.mutex()->native_handle(),&absolute);
    if(result && result!=ETIMEDOUT)return -1;
    return Clock::now()<deadline;
#else
    return changed.wait_until(lock,deadline)!=std::cv_status::timeout;
#endif
}
ssize_t dequeue_input(void* handle,int64_t timeout) {
    std::unique_lock<std::mutex> lock(registry_mutex);auto deadline=deadline_for(timeout);
    for(;;) {
        auto* c=lookup(handle);if(!c)return BAD_OBJECT;
        if(c->state!=Codec::Started||c->failed)return BAD_STATE;
        if(!c->input_held&&!c->eos_queued&&c->count<7){c->input_held=true;return 0;}
        int waited=wait_for_change(lock,timeout,deadline);
        if(waited<0)return UNKNOWN;
        if(!waited)return AGAIN;
    }
}
uint8_t* get_input(void* handle,size_t index,size_t* capacity) {
    std::lock_guard<std::mutex> lock(registry_mutex);if(capacity)*capacity=0;auto* c=lookup(handle);
    if(!c||c->state!=Codec::Started||!c->input_held||index||c->failed)return nullptr;
    if(capacity)*capacity=c->input.size();return c->input.data();
}
int32_t queue_input(void* handle,size_t index,off_t offset,size_t size,uint64_t pts,uint32_t flags) {
    std::lock_guard<std::mutex> lock(registry_mutex);auto* c=lookup(handle);if(!c)return BAD_OBJECT;
    if(c->state!=Codec::Started||!c->input_held||c->failed)return BAD_STATE;
    if(index||offset<0||static_cast<uint64_t>(offset)>c->input.size()||size>c->input.size()-static_cast<size_t>(offset)||pts>INT64_MAX)return BAD_PARAMETER;
    if(flags&~7u)return UNSUPPORTED;
    if(size) {
        Packet packet(av_packet_alloc());if(!packet||av_new_packet(packet.get(),static_cast<int>(size))<0)return UNKNOWN;
        std::memcpy(packet->data,c->input.data()+offset,size);packet->pts=packet->dts=static_cast<int64_t>(pts);
        if(flags&1)packet->flags|=AV_PKT_FLAG_KEY;
        c->pending[(c->head+c->count)%8]=std::move(packet);++c->count;
    }
    if(flags&4){c->pending[(c->head+c->count)%8].reset();++c->count;c->eos_queued=true;c->eos_pts=static_cast<int64_t>(pts);}
    c->input_held=false;changed.notify_all();return OK;
}
int pump(Codec* c) {
    for(unsigned attempt=0;attempt<20;++attempt) {
        int result=avcodec_receive_frame(c->native,c->frame);
        if(!result) {
            const AVFrame* f=c->frame;
            if(f->format!=AV_PIX_FMT_YUV420P||f->width<=0||f->height<=0||f->width>4096||f->height>4096||f->width%2||f->height%2){av_frame_unref(c->frame);return UNSUPPORTED;}
            size_t area=static_cast<size_t>(f->width)*f->height;
            c->output.resize(area+area/2);size_t offset=0;
            for(int plane=0;plane<3;++plane) {
                int width=plane?f->width/2:f->width,height=plane?f->height/2:f->height;
                for(int y=0;y<height;++y){std::memcpy(c->output.data()+offset,f->data[plane]+static_cast<ptrdiff_t>(y)*f->linesize[plane],width);offset+=width;}
            }
            if(c->format_width!=f->width||c->format_height!=f->height)c->notified=false;
            c->format_width=f->width;c->format_height=f->height;
            uint32_t flags=0;
#if LIBAVUTIL_VERSION_MAJOR >= 58
            if(f->flags&AV_FRAME_FLAG_KEY)flags=1;
#else
            if(f->key_frame)flags=1;
#endif
            c->info=BufferInfo{0,static_cast<int32_t>(c->output.size()),f->pts==AV_NOPTS_VALUE?0:f->pts,flags};
            c->output_ready=true;av_frame_unref(c->frame);return OK;
        }
        if(result==AVERROR_EOF) {
            if(c->eos_delivered)return AGAIN;
            c->output.clear();c->info=BufferInfo{0,0,c->eos_pts,4};c->output_ready=true;c->eos_delivered=true;return OK;
        }
        if(result!=AVERROR(EAGAIN))return UNKNOWN;
        if(!c->count)return AGAIN;
        result=avcodec_send_packet(c->native,c->pending[c->head].get());
        if(result<0)return UNKNOWN; // receive/send EAGAIN together violates FFmpeg's contract.
        c->pending[c->head].reset();c->head=(c->head+1)%8;--c->count;changed.notify_all();
    }
    return UNKNOWN;
}
ssize_t dequeue_output(void* handle,BufferInfo* info,int64_t timeout) {
    if(!info)return BAD_PARAMETER;
    std::unique_lock<std::mutex> lock(registry_mutex);auto deadline=deadline_for(timeout);
    for(;;) {
        auto* c=lookup(handle);if(!c)return BAD_OBJECT;
        if(c->state!=Codec::Started||c->failed)return BAD_STATE;
        if(!c->output_held) {
            int result=OK;
            if(!c->output_ready)try{result=pump(c);}catch(const std::bad_alloc&){result=UNKNOWN;}
            if(result!=OK&&result!=AGAIN){c->failed=true;return result;}
            if(c->output_ready) {
                if(!c->notified&&c->info.size){c->notified=true;return FORMAT_CHANGED;}
                *info=c->info;c->output_held=true;c->output_ready=false;return 0;
            }
        }
        int waited=wait_for_change(lock,timeout,deadline);
        if(waited<0)return UNKNOWN;
        if(!waited)return AGAIN;
    }
}
uint8_t* get_output(void* handle,size_t index,size_t* size) {
    std::lock_guard<std::mutex> lock(registry_mutex);if(size)*size=0;auto* c=lookup(handle);
    if(!c||c->state!=Codec::Started||!c->output_held||index)return nullptr;
    if(size)*size=c->output.size();return c->output.empty()?nullptr:c->output.data();
}
int32_t release_output(void* handle,size_t index,bool render) {
    std::lock_guard<std::mutex> lock(registry_mutex);auto* c=lookup(handle);if(!c)return BAD_OBJECT;
    if(c->state!=Codec::Started||!c->output_held)return BAD_STATE;
    if(index)return BAD_PARAMETER;
    if(render)return UNSUPPORTED;
    c->output_held=false;c->output.clear();changed.notify_all();return OK;
}
void* codec_by_name(const char*) { return nullptr; }
void* output_format(void* handle) {
    std::lock_guard<std::mutex> lock(registry_mutex);auto* c=lookup(handle);
    if(!c||c->state!=Codec::Started||!c->format_width)return nullptr;
    try{return cordial::media_video_format(c->format_width,c->format_height);}catch(const std::bad_alloc&){return nullptr;}
}
}
namespace cordial {
Symbols codec_symbols() {
    return {
        {"AMediaCodec_createCodecByName", reinterpret_cast<void*>(&codec_by_name)},
        {"AMediaCodec_createDecoderByType",reinterpret_cast<void*>(&create_decoder)},
        {"AMediaCodec_createEncoderByType",reinterpret_cast<void*>(&create_encoder)},
        {"AMediaCodec_delete",reinterpret_cast<void*>(&destroy)},
        {"AMediaCodec_configure",reinterpret_cast<void*>(&configure)},
        {"AMediaCodec_start",reinterpret_cast<void*>(&start)},
        {"AMediaCodec_stop",reinterpret_cast<void*>(&stop)},
        {"AMediaCodec_flush",reinterpret_cast<void*>(&flush)},
        {"AMediaCodec_dequeueInputBuffer",reinterpret_cast<void*>(&dequeue_input)},
        {"AMediaCodec_getInputBuffer",reinterpret_cast<void*>(&get_input)},
        {"AMediaCodec_queueInputBuffer",reinterpret_cast<void*>(&queue_input)},
        {"AMediaCodec_dequeueOutputBuffer",reinterpret_cast<void*>(&dequeue_output)},
        {"AMediaCodec_getOutputBuffer",reinterpret_cast<void*>(&get_output)},
        {"AMediaCodec_releaseOutputBuffer",reinterpret_cast<void*>(&release_output)},
        {"AMediaCodec_getOutputFormat",reinterpret_cast<void*>(&output_format)}
    };
}
}
