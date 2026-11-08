/* Production query API/backend with deterministic GPU completion/failure. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ps4gl/ps4gl-recording.h"
static PS4GLContext ctx,*current=&ctx;
static PS4GLRecordingResources a,b;
static unsigned resets,begins,ends,destroys,reads;
static int prepare_ok=1,create_ok=1,available=1;
static void error(GLenum e){current->error=e;}
static int fixed_outside(void){return 1;}
static void end_render_target(PS4GLContext* c){c->pass_open=0;}
static int prepare_render_target(PS4GLContext* c){c->pass_open=prepare_ok;return prepare_ok;}
#include "ps4gl/ps4gl-query-vulkan.h"
#include "ps4gl/ps4gl-query.inc"
VKAPI_ATTR VkResult VKAPI_CALL vkCreateQueryPool(VkDevice d,const VkQueryPoolCreateInfo* p,const VkAllocationCallbacks* a,VkQueryPool* o){(void)d;(void)p;(void)a;if(!create_ok)return VK_ERROR_OUT_OF_DEVICE_MEMORY;*o=(VkQueryPool)(uintptr_t)(resets+1);return VK_SUCCESS;}
VKAPI_ATTR void VKAPI_CALL vkDestroyQueryPool(VkDevice d,VkQueryPool p,const VkAllocationCallbacks* a){(void)d;(void)p;(void)a;++destroys;}
VKAPI_ATTR void VKAPI_CALL vkCmdResetQueryPool(VkCommandBuffer c,VkQueryPool p,uint32_t f,uint32_t n){
 (void)c;(void)f;(void)n;unsigned found=0;
 for(unsigned i=0;i<PS4GL_MAX_QUERIES;++i)if(ctx.queries[i].pool==p){assert(ctx.queries[i].recorded);assert(ctx.recording.query_pins[i/32]&(UINT32_C(1)<<(i%32)));found=1;}
 assert(found);++resets;
}
VKAPI_ATTR void VKAPI_CALL vkCmdBeginQuery(VkCommandBuffer c,VkQueryPool p,uint32_t q,VkQueryControlFlags f){(void)c;(void)p;(void)q;(void)f;++begins;}
VKAPI_ATTR void VKAPI_CALL vkCmdEndQuery(VkCommandBuffer c,VkQueryPool p,uint32_t q){(void)c;(void)p;(void)q;++ends;}
VKAPI_ATTR VkResult VKAPI_CALL vkGetQueryPoolResults(VkDevice d,VkQueryPool p,uint32_t f,uint32_t n,size_t z,void* o,VkDeviceSize s,VkQueryResultFlags flags){
 (void)d;(void)p;(void)f;(void)n;(void)z;(void)s;(void)flags;++reads;uint64_t* v=o;v[0]=UINT64_MAX;v[1]=available;return available?VK_SUCCESS:VK_NOT_READY;
}
static void setup(void){
 memset(&ctx,0,sizeof(ctx));memset(&a,0,sizeof(a));memset(&b,0,sizeof(b));
 ctx.command=(VkCommandBuffer)(uintptr_t)1;ctx.managed_frame=1;ctx.next_query=1;ctx.query_command=query_command;
 resets=begins=ends=destroys=reads=0;prepare_ok=create_ok=available=1;
}
static void retire(PS4GLRecordingResources* r){assert(ps4glMoveRecordingResources(&ctx.recording,r));release_queries(&ctx);}
int main(void){
 for(unsigned reverse=0;reverse<2;++reverse){
  setup();GLuint names[128];glGenQueries(128,names);
  unsigned slots[]={31,32,127};
  for(unsigned j=0;j<3;++j){glBeginQuery(GL_SAMPLES_PASSED,names[slots[j]]);glEndQuery(GL_SAMPLES_PASSED);}
  assert(!ctx.error&&resets==3&&begins==3&&ends==3);assert(ps4glMoveRecordingResources(&a,&ctx.recording));
  glBeginQuery(GL_SAMPLES_PASSED,names[0]);glEndQuery(GL_SAMPLES_PASSED);assert(!ctx.error);assert(ps4glMoveRecordingResources(&b,&ctx.recording));
  glBeginQuery(GL_SAMPLES_PASSED,names[31]);assert(ctx.error==GL_INVALID_OPERATION&&resets==4);ctx.error=0;
  glDeleteQueries(128,names);assert(!destroys&&ctx.queries[31].deleted);
  PS4GLRecordingResources *first=reverse?&b:&a,*second=reverse?&a:&b;
  complete_queries(&ctx,first);assert(reads==(reverse?1:3));
  assert(ctx.queries[reverse?31:0].pending&&!ctx.queries[reverse?31:0].available);
  assert(ctx.queries[reverse?0:31].result==UINT32_MAX);retire(first);
  assert(destroys==(reverse?1:3)&&ctx.queries[reverse?31:0].recorded);
  complete_queries(&ctx,second);retire(second);assert(reads==4&&destroys==4);
  release_queries(&ctx);assert(destroys==4);
 }
 /* A reset survives a failed begin; deletion/reuse must wait for retirement. */
 setup();GLuint name;glGenQueries(1,&name);prepare_ok=0;glBeginQuery(GL_SAMPLES_PASSED,name);
 assert(ctx.error==GL_INVALID_OPERATION&&resets==1&&!begins&&ctx.queries[0].recorded&&!ctx.active_query);
 glDeleteQueries(1,&name);assert(!destroys);assert(ps4glMoveRecordingResources(&a,&ctx.recording));
 complete_queries(&ctx,&a);assert(!reads);retire(&a);assert(destroys==1&&!ctx.queries[0].name);
 /* Allocation failure references nothing. */
 setup();glGenQueries(1,&name);create_ok=0;glBeginQuery(GL_SAMPLES_PASSED,name);
 assert(ctx.error==GL_INVALID_OPERATION&&!resets&&!ctx.queries[0].recorded&&!ctx.recording.query_pins[0]);
 glDeleteQueries(1,&name);assert(!ctx.queries[0].name&&!destroys);
 /* An end in another recording cannot bind the first owner's pool. */
 setup();glGenQueries(1,&name);glBeginQuery(GL_SAMPLES_PASSED,name);assert(ps4glMoveRecordingResources(&a,&ctx.recording));
 glEndQuery(GL_SAMPLES_PASSED);assert(ctx.error==GL_INVALID_OPERATION&&!ends&&ctx.active_query);
 assert(ps4glMoveRecordingResources(&ctx.recording,&a));ctx.error=0;glEndQuery(GL_SAMPLES_PASSED);assert(!ctx.error&&ends==1);
 assert(ps4glMoveRecordingResources(&a,&ctx.recording));available=0;complete_queries(&ctx,&a);
 assert(reads==1&&!ctx.queries[0].pending&&!ctx.queries[0].available);retire(&a);
 glDeleteQueries(1,&name);assert(destroys==1);
 a.query_pins[3]=UINT32_C(0x80000000);b.query_pins[0]=1;assert(!ps4glMoveRecordingResources(&a,&b)&&b.query_pins[0]);
 puts("PASS query ownership: completion isolation, deletion, reset-before-failure, cross-recording rejection and unavailable results");
 return 0;
}
