/* Metadata/ownership tests only. Native integer_vertex_probe verifies pixels. */
#include "ps4gl/ps4gl.h"
#include <stdio.h>
#include <string.h>
static unsigned destroyed;
static void destroy_texture_snapshot(VkDevice device,PS4GLTextureSnapshot *t) {
  (void)device;++destroyed;memset(t,0,sizeof(*t));
}
#include "ps4gl/ps4gl-texture-cache.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL texture cache policy line %d\n",__LINE__);return 1;}}while(0)
static PS4GLContext ctx;
static void full(size_t bytes) {
  memset(&ctx,0,sizeof(ctx));destroyed=0;ctx.texture_cache_epoch=10;ctx.timing.enabled=1;
  for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i){
    ctx.texture_cache[i].sampler=(VkSampler)(uintptr_t)(i+1);
    ctx.texture_cache[i].allocation_bytes=bytes;
    ctx.texture_cache_used[i]=10;ctx.texture_cache_bytes+=bytes;
  }
}
int main(void) {
  size_t unit=PS4GL_TEXTURE_CACHE_BUDGET/PS4GL_TEXTURE_CACHE_SLOTS;
  full(unit);CHECK(!texture_cache_room(&ctx,1));CHECK(!destroyed&&ctx.texture_cache_bytes==PS4GL_TEXTURE_CACHE_BUDGET);
  ctx.texture_cache_used[7]=9;
  CHECK(!texture_cache_room(&ctx,unit+1));CHECK(!destroyed); /* Insufficient eligible bytes: no partial eviction. */
  ctx.texture_cache_used[3]=8;
  CHECK(texture_cache_room(&ctx,unit+1));CHECK(destroyed==2&&!ctx.texture_cache[3].sampler&&!ctx.texture_cache[7].sampler);
  CHECK(ctx.texture_cache[0].sampler&&ctx.texture_cache_bytes==PS4GL_TEXTURE_CACHE_BUDGET-2*unit);
  full(unit);ctx.texture_cache_used[3]=8;ctx.texture_cache_used[7]=9;
  CHECK(texture_cache_room(&ctx,1));CHECK(destroyed==1&&!ctx.texture_cache[3].sampler&&ctx.texture_cache[7].sampler); /* Oldest first. */
  full(64);ctx.texture_cache_used[7]=9;
  CHECK(texture_cache_room(&ctx,64));CHECK(destroyed==1&&!ctx.texture_cache[7].sampler); /* Slot pressure without byte pressure. */
  full(unit);ctx.texture_cache_used[7]=9;ctx.texture_cache_keep_first=1;
  CHECK(!texture_cache_room(&ctx,1));CHECK(!destroyed); /* Historical-policy control. */
  full(unit);for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i)ctx.texture_cache_used[i]=0;
  CHECK(!texture_cache_room(&ctx,PS4GL_TEXTURE_CACHE_BUDGET+1));CHECK(!destroyed); /* Oversized item must not flush cache. */
  memset(&ctx,0,sizeof(ctx));destroyed=0;CHECK(texture_cache_room(&ctx,PS4GL_TEXTURE_CACHE_BUDGET));CHECK(!destroyed);
  full(unit);ctx.texture_cache_large=1;ctx.texture_cache_used[7]=9;
  CHECK(texture_cache_room(&ctx,unit));CHECK(destroyed==1); /* Larger byte limit still respects slots. */
  full(unit*2);ctx.texture_cache_large=1;CHECK(!texture_cache_room(&ctx,1));CHECK(!destroyed);
  ctx.texture_cache_large=0;CHECK(!texture_cache_room(&ctx,1));CHECK(!destroyed); /* No unsigned underflow before retirement. */
  trim_texture_cache_budget(&ctx);CHECK(ctx.texture_cache_bytes==PS4GL_TEXTURE_CACHE_BUDGET);CHECK(destroyed==PS4GL_TEXTURE_CACHE_SLOTS/2);
  full(unit*2);ctx.texture_cache_large=1;ctx.texture_cache_used[7]=9;
  CHECK(!texture_cache_room(&ctx,unit*2+1));CHECK(!destroyed); /* Atomic admission at the larger limit. */
  memset(&ctx,0,sizeof(ctx));ctx.texture_cache_large=1;
  CHECK(texture_cache_room(&ctx,2*PS4GL_TEXTURE_CACHE_BUDGET));
  CHECK(!texture_cache_room(&ctx,2*PS4GL_TEXTURE_CACHE_BUDGET+1));
  full(unit*4);ctx.texture_cache_large=ctx.texture_cache_extended=1;
  CHECK(!texture_cache_room(&ctx,17));CHECK(!destroyed);
  CHECK(ctx.texture_profile_budget_rejects==1&&ctx.texture_profile_rejected_bytes==17&&ctx.texture_profile_largest_reject==17);
  ctx.timing.enabled=0;CHECK(!texture_cache_room(&ctx,23));CHECK(ctx.texture_profile_rejected_bytes==17);
  ctx.texture_cache_extended=0;trim_texture_cache_budget(&ctx);
  CHECK(ctx.texture_cache_bytes==2*PS4GL_TEXTURE_CACHE_BUDGET&&destroyed==PS4GL_TEXTURE_CACHE_SLOTS/2);
  memset(&ctx,0,sizeof(ctx));ctx.texture_cache_large=ctx.texture_cache_extended=1;
  CHECK(texture_cache_room(&ctx,4*PS4GL_TEXTURE_CACHE_BUDGET));
  CHECK(!texture_cache_room(&ctx,4*PS4GL_TEXTURE_CACHE_BUDGET+1));
  ctx.texture_cache_large=0;CHECK(texture_cache_budget(&ctx)==PS4GL_TEXTURE_CACHE_BUDGET); /* Compact wins. */
  puts("PASS texture cache current-submission protection, atomic admission, oldest selection, byte/slot limits and policy control");return 0;
}
