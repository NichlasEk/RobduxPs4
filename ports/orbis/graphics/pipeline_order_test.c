#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "ps4gl/ps4gl-pipeline.h"
static PS4GLContext ctx;
static unsigned events[32],count,timeout_slot=9;
static unsigned id(PS4GLFrameOwner* f){return (unsigned)(uintptr_t)f->command;}
int ps4glFrameSubmitPending(PS4GLFrameOwner* f){
 if(f->state!=1)return 0;if(ctx.active_query)return -1;
 events[count++]=10+id(f);++f->submitted_serial;f->state=3;ctx.command=VK_NULL_HANDLE;return 0;
}
VkResult ps4glFrameWait(PS4GLFrameOwner* f,uint64_t timeout){
 (void)timeout;if(f->state==2)return VK_SUCCESS;
 assert(f->state==3);if(id(f)==timeout_slot)return VK_TIMEOUT;
 events[count++]=20+id(f);f->state=2;f->completed_serial=f->submitted_serial;return VK_SUCCESS;
}
int ps4glFramePresent(void* data){
 PS4GLFrameOwner* f=data;if(!f->state)return 0;
 if(ps4glFrameSubmitPending(f)||ps4glFrameWait(f,1)!=VK_SUCCESS)return -1;
 events[count++]=30+id(f);++f->frames;f->state=0;return 0;
}
static void draw(PS4GLPipeline* p){
 PS4GLFrameOwner* f=&p->slots[p->current];assert(!f->state);f->state=1;ctx.command=f->command;
 ctx.texture_snapshot_uploads=2;ctx.texture_snapshot_reuses=3;ctx.upload_sample_count=4;
}
int main(void){
 PS4GLPipeline p={.enabled=1,.queued=-1};ctx.timing.enabled=1;
 for(unsigned i=0;i<2;++i){p.slots[i].command=(VkCommandBuffer)(uintptr_t)(i+1);p.slots[i].context=&ctx;p.slots[i].allow_overlap=1;}
 draw(&p);assert(!ps4glPipelinePresent(&p));uint64_t a=p.serial;
 assert(p.current==1&&p.queued==0&&!ps4glPipelinePresents(&p)&&p.slots[0].state==3);
 assert(ctx.texture_profile_builds==2&&ctx.texture_profile_reuses==3&&!ctx.texture_snapshot_uploads&&!ctx.upload_sample_count);
 draw(&p);assert(!ps4glPipelineSubmit(&p,1));uint64_t b=p.serial;assert(b>a);
 assert(ps4glPipelineWait(&p,a,0)==VK_SUCCESS&&p.slots[1].state==3);
 assert(!ps4glPipelinePresent(&p));assert(p.current==0&&p.queued==1&&ps4glPipelinePresents(&p)==1);
 assert(events[0]==11&&events[1]==12&&events[2]==21&&events[3]==31); /* Enqueue B before presenting A. */
 draw(&p);assert(ps4glPipelineWait(&p,a,0)==VK_SUCCESS&&ctx.command==p.slots[0].command);
 assert(!ps4glPipelineSubmit(&p,0));uint64_t c=p.serial;assert(c>b);
 timeout_slot=2;assert(ps4glPipelineWait(&p,c,0)==VK_TIMEOUT&&p.slots[0].state==3&&p.slots[1].state==3);
 assert(p.completed==a);timeout_slot=9;
 assert(!ps4glPipelineDrain(&p)&&ps4glPipelinePresents(&p)==3&&p.queued==-1&&p.completed==c);
 assert(events[count-2]==32&&events[count-1]==31); /* Drain presents older B before current A. */
 draw(&p);ctx.active_query=1;unsigned previous=count;assert(ps4glPipelinePresent(&p)<0&&count==previous&&p.current==0&&p.queued==-1);ctx.active_query=0;
 assert(!ps4glPipelinePresent(&p)&&p.queued==0&&p.current==1);
 assert(!ps4glPipelinePresent(&p)&&p.queued==-1&&ps4glPipelinePresents(&p)==4); /* Empty swap flushes last image. */
 assert(!ps4glPipelinePresent(&p)&&ps4glPipelinePresents(&p)==4);
 assert(ps4glPipelineWait(&p,p.serial+1,0)==VK_ERROR_INITIALIZATION_FAILED);
 puts("PASS pipeline order: enqueue before flip, global sync serials, old fences, pending timeout, ordered drain, empty swaps and query rejection");return 0;
}
