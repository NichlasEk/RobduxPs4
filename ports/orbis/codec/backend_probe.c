#include <libavcodec/avcodec.h>
#include <libavutil/cpu.h>
#include <stdio.h>
#include <string.h>
#include "fixture.h"
int main(void) {
    FILE* log=stdout;
#ifdef CORDIAL_ORBIS
    log=fopen("/data/cordial-codec-backend.log","w");if(!log)return 1;
#endif
    setvbuf(log,NULL,_IONBF,0);
    av_force_cpu_flags(0);
    fprintf(log,"BEGIN FFmpeg %u; scalar H264 decoder\n",avcodec_version());
    const AVCodec* decoder=avcodec_find_decoder(AV_CODEC_ID_H264);
    if(!decoder){fprintf(log,"FAIL H264 decoder absent\n");return 1;}
    AVCodecContext* ctx=avcodec_alloc_context3(decoder);
    AVPacket* packet=av_packet_alloc();AVFrame* frame=av_frame_alloc();
    if(!ctx||!packet||!frame)return 1;
    ctx->thread_count=1;ctx->thread_type=0;
    if(avcodec_open2(ctx,decoder,NULL)<0){fprintf(log,"FAIL decoder open\n");return 1;}
    const unsigned char* inputs[]={codec_packet_0,codec_packet_1};
    const int sizes[]={sizeof(codec_packet_0),sizeof(codec_packet_1)};
    const unsigned char expected[2][3]={{81,90,240},{145,54,34}};
    for(int round=0;round<2;++round) {
        for(int i=0;i<2;++i) {
            if(av_new_packet(packet,sizes[i])<0)return 1;
            memcpy(packet->data,inputs[i],sizes[i]);packet->pts=i*1000000;
            int sent=avcodec_send_packet(ctx,packet);av_packet_unref(packet);
            if(sent<0){fprintf(log,"FAIL send %d\n",sent);return 1;}
            int received=avcodec_receive_frame(ctx,frame);
            if(received<0){fprintf(log,"FAIL receive %d\n",received);return 1;}
            if(frame->width!=16||frame->height!=16||frame->format!=AV_PIX_FMT_YUV420P||frame->pts!=i*1000000)return 1;
            for(int p=0;p<3;++p)for(int y=0;y<(p?8:16);++y)for(int x=0;x<(p?8:16);++x)
                if(frame->data[p][y*frame->linesize[p]+x]!=expected[i][p]){fprintf(log,"FAIL YUV pixel\n");return 1;}
            fprintf(log,"PASS round=%d frame=%d YUV=%u,%u,%u pts=%lld\n",round,i,expected[i][0],expected[i][1],expected[i][2],(long long)frame->pts);
            av_frame_unref(frame);
        }
        avcodec_flush_buffers(ctx);
    }
    av_frame_free(&frame);av_packet_free(&packet);avcodec_free_context(&ctx);
    fprintf(log,"PASS native H264 decode/two-frame exact YUV/flush/reuse; client NOT started\n");
    if(log!=stdout)fclose(log);return 0;
}
