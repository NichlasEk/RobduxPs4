/* Link-time observation of our native driver's calls, not guest code hooks.
 * TLS confines observation to the rendering thread's QueuePresent scope. All
 * original calls, arguments, waits and return values are preserved. */
#include "ps4gl-present-trace.h"
#include <pthread.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>
static pthread_once_t once=PTHREAD_ONCE_INIT;
static pthread_key_t key;
static int ready;
static void init_key(void){if(!pthread_key_create(&key,NULL))__atomic_store_n(&ready,1,__ATOMIC_RELEASE);}
static PS4GLPresentTrace *trace(void){return __atomic_load_n(&ready,__ATOMIC_ACQUIRE)?pthread_getspecific(key):NULL;}
void ps4glPresentTraceBegin(PS4GLPresentTrace *t,PS4GLContext *ctx){
  *t=(PS4GLPresentTrace){.context=ctx,.handle=-1};
  if(!ctx || !ctx->timing.enabled)return;
  pthread_once(&once,init_key);
  if(!__atomic_load_n(&ready,__ATOMIC_ACQUIRE) || pthread_setspecific(key,t))++ctx->present_trace_errors;
}
void ps4glPresentTraceEnd(void){if(__atomic_load_n(&ready,__ATOMIC_ACQUIRE))pthread_setspecific(key,NULL);}
extern int32_t __real_sceVideoOutSubmitFlip(int32_t,int32_t,uint32_t,int64_t);
extern int32_t __real_sceKernelWaitEqueue(OrbisKernelEqueue,OrbisKernelEvent*,int32_t,int32_t*,OrbisKernelUseconds*);
int32_t __wrap_sceVideoOutSubmitFlip(int32_t handle,int32_t index,uint32_t mode,int64_t argument){
  PS4GLPresentTrace *t=trace();
  if(!t)return __real_sceVideoOutSubmitFlip(handle,index,mode,argument);
  PS4GL_PROFILE(&t->context->timing,PS4GL_TIME_FLIP_SUBMIT);
  t->start=ps4glProfileClock();
  int32_t result=__real_sceVideoOutSubmitFlip(handle,index,mode,argument);
  t->submitted=result==0;t->handle=handle;t->index=index;t->argument=argument;
  if(result)++t->context->present_trace_errors;
  return result;
}
int32_t __wrap_sceKernelWaitEqueue(OrbisKernelEqueue queue,OrbisKernelEvent *events,int32_t count,int32_t *out,OrbisKernelUseconds *timeout){
  PS4GLPresentTrace *t=trace();
  if(!t || !t->submitted)return __real_sceKernelWaitEqueue(queue,events,count,out,timeout);
  int32_t result;
  {PS4GL_PROFILE(&t->context->timing,PS4GL_TIME_FLIP_EVENT_WAIT);
   result=__real_sceKernelWaitEqueue(queue,events,count,out,timeout);}
  uint64_t returned=ps4glProfileClock();OrbisVideoOutFlipStatus status={0};int32_t queried;
  {PS4GL_PROFILE(&t->context->timing,PS4GL_TIME_FLIP_STATUS);
   queried=sceVideoOutGetFlipStatus(t->handle,&status);}
  if(result || queried || !out || *out<1 || status.flipArg!=t->argument || status.currentBuffer!=t->index || status.ptime<t->start || status.ptime>returned){
    ++t->context->present_trace_errors;
  }else{
    t->context->last_flip_argument=status.flipArg;
    PS4GLTiming *timing=&t->context->timing;
    timing->us[PS4GL_TIME_FLIP_TO_COMPLETE]+=status.ptime-t->start;++timing->calls[PS4GL_TIME_FLIP_TO_COMPLETE];
    timing->us[PS4GL_TIME_FLIP_WAKEUP]+=returned-status.ptime;++timing->calls[PS4GL_TIME_FLIP_WAKEUP];
  }
  t->submitted=0;return result;
}
