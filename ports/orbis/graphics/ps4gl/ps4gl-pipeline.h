#ifndef PS4GL_PIPELINE_H
#define PS4GL_PIPELINE_H
#include "ps4gl-frame.h"
#include <time.h>
/* One context thread and one ordered queue. Slots retain acquired images until
 * ordered presentation. Public GL tokens use bridge serials, never slot serials. */
typedef struct PS4GLPipeline {
  PS4GLFrameOwner slots[2];
  unsigned current,enabled;
  int queued; /* -1, or the older image awaiting presentation. */
  uint64_t serial,completed,seen[2],submitted[2];
} PS4GLPipeline;
static inline void ps4glPipelineObserve(PS4GLPipeline *p){
  for(unsigned i=0;i<2;++i)if(p->seen[i]!=p->slots[i].submitted_serial){
    p->seen[i]=p->slots[i].submitted_serial;p->submitted[i]=++p->serial;
  }
  uint64_t completed=p->serial;
  for(unsigned i=0;i<2;++i)if(p->slots[i].state==3 && p->submitted[i] && p->submitted[i]-1<completed)
    completed=p->submitted[i]-1;
  if(completed>p->completed)p->completed=completed;
}
static inline unsigned ps4glPipelinePresents(const PS4GLPipeline *p){return p->slots[0].frames+p->slots[1].frames;}
static inline int ps4glPipelineSubmit(PS4GLPipeline *p,unsigned i){
  PS4GLFrameOwner *f=&p->slots[i];ps4glPipelineObserve(p);
  if(!f->state)return 0;
  if(p->serial==UINT64_MAX && f->state==1)return -1;
  unsigned close=f->allow_overlap && f->state==1;
  if(ps4glFrameSubmitPending(f))return -1;
  if(close){
    PS4GLContext *c=f->context;
    c->upload_sample_count=0;c->upload_sample_frame_bytes=0;c->allocation_failure=NULL;
    if(c->timing.enabled){c->texture_profile_builds+=c->texture_snapshot_uploads;c->texture_profile_reuses+=c->texture_snapshot_reuses;}
    c->texture_snapshot_uploads=c->texture_snapshot_reuses=0;
  }
  ps4glPipelineObserve(p);return 0;
}
static inline uint64_t ps4glPipelineClock(void){
  struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000u+t.tv_nsec;
}
static inline VkResult ps4glPipelineWait(PS4GLPipeline *p,uint64_t serial,uint64_t timeout){
  ps4glPipelineObserve(p);if(serial>p->serial)return VK_ERROR_INITIALIZATION_FAILED;
  uint64_t start=timeout && timeout!=UINT64_MAX?ps4glPipelineClock():0;
  while(p->completed<serial){
    int next=-1;
    for(unsigned i=0;i<2;++i)if(p->slots[i].state==3 && (next<0 || p->submitted[i]<p->submitted[next]))next=(int)i;
    if(next<0 || p->submitted[next]>serial)return VK_ERROR_INITIALIZATION_FAILED;
    uint64_t remaining=timeout;
    if(start){uint64_t elapsed=ps4glPipelineClock()-start;remaining=elapsed>=timeout?0:timeout-elapsed;}
    VkResult result=ps4glFrameWait(&p->slots[next],remaining);
    ps4glPipelineObserve(p);if(result!=VK_SUCCESS)return result;
  }
  return VK_SUCCESS;
}
static inline int ps4glPipelineFinish(PS4GLPipeline *p){
  if(ps4glPipelineSubmit(p,p->current))return -1;
  return ps4glPipelineWait(p,p->serial,5000000000ULL)==VK_SUCCESS?0:-1;
}
static inline int ps4glPipelinePresentSlot(PS4GLPipeline *p,unsigned slot){
  /* Keep the original serial present path, including its profiling scopes. */
  if(!p->slots[slot].allow_overlap){int result=ps4glFramePresent(&p->slots[slot]);ps4glPipelineObserve(p);return result;}
  /* Submit explicitly so profiling closes at enqueue even during drain. */
  if(ps4glPipelineSubmit(p,slot))return -1;
  int result=ps4glFramePresent(&p->slots[slot]);ps4glPipelineObserve(p);return result;
}
static inline int ps4glPipelineDrain(PS4GLPipeline *p){
  if(ps4glPipelineFinish(p))return -1;
  if(p->queued>=0){if(ps4glPipelinePresentSlot(p,(unsigned)p->queued))return -1;p->queued=-1;}
  return ps4glPipelinePresentSlot(p,p->current);
}
static inline int ps4glPipelinePresent(PS4GLPipeline *p){
  if(!p->enabled)return ps4glPipelinePresentSlot(p,p->current);
  PS4GLFrameOwner *f=&p->slots[p->current];
  if(!f->state){
    if(p->queued>=0){if(ps4glPipelinePresentSlot(p,(unsigned)p->queued))return -1;p->queued=-1;}
    return 0;
  }
  if(ps4glPipelineSubmit(p,p->current))return -1;
  if(p->queued>=0 && ps4glPipelinePresentSlot(p,(unsigned)p->queued))return -1;
  p->queued=(int)p->current;p->current^=1u;return 0;
}
#endif
