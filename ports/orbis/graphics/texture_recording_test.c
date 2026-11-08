/* Real borrowing/retirement/eviction policy; native tests verify GPU storage. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ps4gl/ps4gl.h"
#include "ps4gl/ps4gl-recording.h"
static unsigned destroyed;
static void destroy_texture_snapshot(VkDevice d,PS4GLTextureSnapshot *t){
  (void)d;assert(!t->borrowed_snapshot);if(t->sampler)++destroyed;*t=(PS4GLTextureSnapshot){0};
}
#include "ps4gl/ps4gl-texture-cache.h"
static PS4GLContext ctx;
static PS4GLRecordingResources a,b;
static unsigned char pixel[4];
static void setup(unsigned count,size_t bytes){
  memset(&ctx,0,sizeof(ctx));memset(&a,0,sizeof(a));memset(&b,0,sizeof(b));destroyed=0;
  ctx.texture_cache_epoch=2;
  ctx.textures[0]=(PS4GLTexture){.name=7,.pixels=pixel,.revision=1};
  for(unsigned i=0;i<count;++i){
    ctx.texture_cache[i]=(PS4GLTextureSnapshot){.sampler=(VkSampler)(uintptr_t)(i+1),.source_name=7,.source_revision=1,.allocation_bytes=bytes};
    ctx.texture_cache_used[i]=1;ctx.texture_cache_bytes+=bytes;
  }
}
static void borrow(unsigned slot){
  PS4GLTextureSnapshot out={0},again={0};
  borrow_texture_snapshot(&ctx,&ctx.texture_cache[slot],&out);
  assert(out.borrowed_snapshot&&out.sampler==ctx.texture_cache[slot].sampler);
  /* A frame-local copy does not create another reference or another owner. */
  borrow_texture_snapshot(&ctx,&out,&again);assert(again.sampler==out.sampler);
}
static void sampler_variants(void){
  setup(0,0);ctx.textures[0].min_filter=GL_NEAREST;
  PS4GLTextureSnapshot first={.sampler=(VkSampler)(uintptr_t)1,.source_name=7,.source_revision=1,
    .min_filter=GL_LINEAR,.allocation_bytes=4096};
  cache_retired_texture(&ctx,&first);assert(!ctx.texture_cache_bytes&&!first.borrowed_snapshot);
  ctx.texture_sampler_variants=1;cache_retired_texture(&ctx,&first);
  assert(ctx.texture_cache_bytes==4096&&first.borrowed_snapshot);
  PS4GLTexture effective=ctx.textures[0];effective.min_filter=GL_LINEAR;
  assert(find_texture_snapshot(&ctx,&effective)==&ctx.texture_cache[0]);
  assert(!find_texture_snapshot(&ctx,&ctx.textures[0]));
  PS4GLTextureSnapshot second=ctx.texture_cache[0];second.min_filter=GL_NEAREST;
  cache_retired_texture(&ctx,&second);assert(ctx.texture_cache_bytes==8192);
  assert(find_texture_snapshot(&ctx,&ctx.textures[0])==&ctx.texture_cache[1]);
  borrow(0);assert(ps4glMoveRecordingResources(&a,&ctx.recording));
  ctx.textures[0].revision=2;retire_texture_cache(&ctx,0);
  assert(destroyed==1&&ctx.texture_cache_refs[0]==1&&ctx.texture_cache[0].sampler);
  effective.revision=2;assert(!find_texture_snapshot(&ctx,&effective));
  complete_texture_recording(&ctx,&a);retire_texture_cache(&ctx,0);
  assert(destroyed==2&&!ctx.texture_cache_bytes);
  setup(1,4096);ctx.texture_sampler_variants=1;ctx.textures[0].deleted=1;
  retire_texture_cache(&ctx,0);assert(destroyed==1&&!ctx.texture_cache_bytes);
  setup(1,4096);ctx.texture_sampler_variants=1;ctx.texture_cache[0].min_filter=GL_LINEAR;
  retire_texture_cache(&ctx,0);assert(!destroyed);
  ctx.texture_sampler_variants=0;retire_texture_cache(&ctx,0);assert(destroyed==1);
}
int main(void){
  sampler_variants();
  for(unsigned reverse=0;reverse<2;++reverse){
    setup(128,1024*1024);ctx.texture_cache_large=ctx.texture_cache_extended=1;
    unsigned slots[]={31,32,127};
    for(unsigned j=0;j<3;++j){borrow(slots[j]);borrow(slots[j]);assert(ctx.texture_cache_refs[slots[j]]==1);}
    assert(ctx.recording.texture_cache_pins[0]==UINT32_C(0x80000000)&&ctx.recording.texture_cache_pins[1]==1&&ctx.recording.texture_cache_pins[3]==UINT32_C(0x80000000));
    assert(ps4glMoveRecordingResources(&a,&ctx.recording));
    for(unsigned j=0;j<3;++j){borrow(slots[j]);assert(ctx.texture_cache_refs[slots[j]]==2);}
    assert(ps4glMoveRecordingResources(&b,&ctx.recording));assert(!ps4glMoveRecordingResources(&b,&a));
    ctx.textures[0].revision=2;retire_texture_cache(&ctx,0);assert(destroyed==125);
    complete_texture_recording(&ctx,reverse?&b:&a);complete_texture_recording(&ctx,reverse?&b:&a);
    retire_texture_cache(&ctx,1);assert(destroyed==125);
    for(unsigned j=0;j<3;++j)assert(ctx.texture_cache_refs[slots[j]]==1&&ctx.texture_cache[slots[j]].sampler);
    complete_texture_recording(&ctx,reverse?&a:&b);retire_texture_cache(&ctx,0);
    assert(destroyed==128&&!ctx.texture_cache_bytes);
  }
  /* Admission cannot count pinned storage as reclaimable, even with an old epoch. */
  setup(128,PS4GL_TEXTURE_CACHE_BUDGET/128);
  for(unsigned i=0;i<128;++i)borrow(i);
  assert(ps4glMoveRecordingResources(&a,&ctx.recording));borrow(0);
  assert(ps4glMoveRecordingResources(&b,&ctx.recording));
  assert(!texture_cache_room(&ctx,4*1024*1024)&&!destroyed);
  complete_texture_recording(&ctx,&a);
  assert(texture_cache_room(&ctx,4*1024*1024)&&destroyed==16);
  assert(ctx.texture_cache[0].sampler&&ctx.texture_cache_refs[0]==1);
  retire_texture_cache(&ctx,1);assert(destroyed==127);
  complete_texture_recording(&ctx,&b);retire_texture_cache(&ctx,1);assert(destroyed==128&&!ctx.texture_cache_bytes);
  /* Shrinking the budget may defer reclamation until the last owner completes. */
  setup(4,PS4GL_TEXTURE_CACHE_BUDGET);borrow(0);borrow(3);
  assert(ps4glMoveRecordingResources(&b,&ctx.recording));
  trim_texture_cache_budget(&ctx);assert(destroyed==2&&ctx.texture_cache_bytes==2*PS4GL_TEXTURE_CACHE_BUDGET);
  assert(ctx.texture_cache[0].sampler&&ctx.texture_cache[3].sampler);
  assert(!texture_cache_room(&ctx,1));
  complete_texture_recording(&ctx,&b);trim_texture_cache_budget(&ctx);
  assert(destroyed==3&&ctx.texture_cache_bytes==PS4GL_TEXTURE_CACHE_BUDGET);
  retire_texture_cache(&ctx,1);assert(!ctx.texture_cache_bytes&&destroyed==4);
  puts("PASS texture recording pins: deduplication, local borrow, transfer, completion order, stale/all retirement, eviction and budget shrink");
  return 0;
}
