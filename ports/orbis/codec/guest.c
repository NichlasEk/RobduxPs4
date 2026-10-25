#include <media/NdkMediaCodec.h>
#include <string.h>
#include "fixture.h"
#define CHECK(x) do { if (!(x)) return __LINE__; } while(0)
int cordial_codec_test(void) {
 CHECK(!AMediaCodec_createDecoderByType("unknown/test"));
 CHECK(!AMediaCodec_createEncoderByType("video/avc"));
 AMediaCodec* c=AMediaCodec_createDecoderByType("video/avc"); CHECK(c);
 CHECK(AMediaCodec_start(c)!=AMEDIA_OK);
 AMediaFormat* f=AMediaFormat_new();CHECK(f);
 AMediaFormat_setString(f,"mime","video/avc");
 AMediaFormat_setInt32(f,"width",16); AMediaFormat_setInt32(f,"height",16);
 AMediaFormat_setInt32(f,"max-input-size",4096);
 for(int cycle=0;cycle<2;++cycle) {
 CHECK(AMediaCodec_configure(c,f,0,0,0)==AMEDIA_OK);
 CHECK(AMediaCodec_start(c)==AMEDIA_OK);
 CHECK(AMediaCodec_start(c)!=AMEDIA_OK);
 for(int round=0;round<2;++round) {
 for(int frame=0;frame<2;++frame) {
 ssize_t index=AMediaCodec_dequeueInputBuffer(c,0); CHECK(index==0);
 CHECK(AMediaCodec_dequeueInputBuffer(c,1000)==AMEDIACODEC_INFO_TRY_AGAIN_LATER);
 size_t cap=0;uint8_t* in=AMediaCodec_getInputBuffer(c,index,&cap); CHECK(in&&cap==4096);
 const unsigned char* packet=frame?codec_packet_1:codec_packet_0;
 size_t length=frame?sizeof(codec_packet_1):sizeof(codec_packet_0);
 CHECK(AMediaCodec_queueInputBuffer(c,index,-1,length,0,0)!=AMEDIA_OK);
 memcpy(in+7,packet,length);
 CHECK(AMediaCodec_queueInputBuffer(c,index,7,length,frame*1000000,0)==AMEDIA_OK);
 CHECK(!AMediaCodec_getInputBuffer(c,index,&cap)&&cap==0);
 AMediaCodecBufferInfo info;
 index=AMediaCodec_dequeueOutputBuffer(c,&info,0);
 if(index==AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
 AMediaFormat* out=AMediaCodec_getOutputFormat(c);CHECK(out);int32_t v=0;
 CHECK(AMediaFormat_getInt32(out,"width",&v)&&v==16);
 CHECK(AMediaFormat_getInt32(out,"height",&v)&&v==16);
 CHECK(AMediaFormat_getInt32(out,"stride",&v)&&v==16);
 CHECK(AMediaFormat_getInt32(out,"color-format",&v)&&v==19);
 AMediaFormat_delete(out);index=AMediaCodec_dequeueOutputBuffer(c,&info,0);
 }
 CHECK(index==0&&info.size==384&&info.offset==0&&info.presentationTimeUs==frame*1000000);
 size_t size=0;uint8_t* out=AMediaCodec_getOutputBuffer(c,index,&size);CHECK(out&&size==384);
 for(size_t i=0;i<size;++i)CHECK(out[i]==(i<256?(frame?145:81):i<320?(frame?54:90):(frame?34:240)));
 CHECK(AMediaCodec_dequeueOutputBuffer(c,&info,0)==AMEDIACODEC_INFO_TRY_AGAIN_LATER);
 CHECK(AMediaCodec_releaseOutputBuffer(c,index,true)!=AMEDIA_OK);
 CHECK(AMediaCodec_releaseOutputBuffer(c,index,false)==AMEDIA_OK);
 CHECK(!AMediaCodec_getOutputBuffer(c,index,&size)&&size==0);
 }
 ssize_t i=AMediaCodec_dequeueInputBuffer(c,0);CHECK(i==0);
 CHECK(AMediaCodec_queueInputBuffer(c,i,0,0,2000000,AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)==AMEDIA_OK);
 AMediaCodecBufferInfo info;CHECK(AMediaCodec_dequeueOutputBuffer(c,&info,0)==0);
 CHECK(info.size==0&&info.presentationTimeUs==2000000&&(info.flags&AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM));
 CHECK(AMediaCodec_releaseOutputBuffer(c,0,false)==AMEDIA_OK);
 CHECK(AMediaCodec_dequeueInputBuffer(c,0)==AMEDIACODEC_INFO_TRY_AGAIN_LATER);
 CHECK(AMediaCodec_flush(c)==AMEDIA_OK);
 }
 CHECK(AMediaCodec_stop(c)==AMEDIA_OK);
 CHECK(AMediaCodec_flush(c)!=AMEDIA_OK);
 }
 AMediaFormat_delete(f);CHECK(AMediaCodec_delete(c)==AMEDIA_OK);
 CHECK(AMediaCodec_start(c)!=AMEDIA_OK);CHECK(AMediaCodec_delete(c)!=AMEDIA_OK);
 return 0;
}
