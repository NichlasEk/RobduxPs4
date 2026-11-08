/* Native adapters; queue/image ownership lives in the generated swapchain TU. */
#include <gnm_helpers.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
#include <string.h>
GnmError cordial_flip_submit(GnmVideoOut *vo,uint32_t index,int64_t arg){
    if(!vo || vo->handle<0 || index>=vo->numbuffers || !vo->flipqueue)return GNM_ERROR_INVALID_ARGS;
    return (GnmError)sceVideoOutSubmitFlip(vo->handle,(int32_t)index,GNM_VIDEO_OUT_FLIP_VSYNC,arg);
}
GnmError cordial_flip_wait(GnmVideoOut *vo,uint32_t index,int64_t arg){
    if(!vo || !vo->flipqueue)return GNM_ERROR_INVALID_ARGS;
    OrbisKernelEvent event;memset(&event,0,sizeof(event));int32_t count=0;
    int32_t result=sceKernelWaitEqueue((OrbisKernelEqueue)vo->flipqueue,&event,1,&count,0);
    if(result)return (GnmError)result;
    OrbisVideoOutFlipStatus status={0};result=sceVideoOutGetFlipStatus(vo->handle,&status);
    if(result)return (GnmError)result;
    return count==1 && status.flipArg==arg && status.currentBuffer==(int32_t)index?GNM_ERROR_OK:GNM_ERROR_INVALID_ARGS;
}
