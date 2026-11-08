/* Differential metadata checks. The native fixture checks GPU pixels. */
#include "ps4gl/ps4gl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ps4gl/ps4gl-texture-lookup.h"
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL frame index line %d\n",__LINE__);return 1;} } while(0)
static PS4GLContext ctx;
static PS4GLTexture source(unsigned n) {
  PS4GLTexture s={0};s.name=(n%7)*PS4GL_TEXTURE_LOOKUP_HINTS+n%3;
  s.revision=n%5;s.render_target=n%2;s.min_filter=GL_NEAREST;
  s.mag_filter=GL_LINEAR;s.wrap_s=s.wrap_t=s.wrap_r=GL_CLAMP_TO_EDGE;return s;
}
static PS4GLTextureSnapshot record(PS4GLTexture s) {
  PS4GLTextureSnapshot t={0};t.sampler=(VkSampler)(uintptr_t)1;
  t.source_name=s.name;t.source_revision=s.revision;t.source_target=s.render_target;
  t.min_filter=s.min_filter;t.mag_filter=s.mag_filter;
  t.wrap_s=s.wrap_s;t.wrap_t=s.wrap_t;t.wrap_r=s.wrap_r;return t;
}
static int compare(const PS4GLTexture *s) {
  ctx.texture_frame_index=0;ctx.texture_lookup_scan=1;
  const PS4GLTextureSnapshot *scan=find_texture_snapshot(&ctx,s);
  ctx.texture_frame_index=1;
  return scan==find_texture_snapshot(&ctx,s);
}
int main(void) {
  ctx.recording.snapshots=calloc(PS4GL_MAX_SNAPSHOTS,sizeof(*ctx.recording.snapshots));CHECK(ctx.recording.snapshots);
  ctx.timing.enabled=1;ctx.texture_frame_index=1;ctx.texture_lookup_scan=1;
  ctx.recording.snapshot_count=PS4GL_MAX_SNAPSHOTS;
  PS4GLTexture missing=source(99);
  CHECK(!find_texture_snapshot(&ctx,&missing));
  uint64_t build=ctx.texture_frame_index_build_probes,probes=ctx.texture_frame_probes;
  CHECK(build==(PS4GL_MAX_SNAPSHOTS-1)*PS4GL_MAX_SAMPLERS);
  CHECK(!find_texture_snapshot(&ctx,&missing));
  CHECK(ctx.texture_frame_index_build_probes==build);
  CHECK(ctx.texture_frame_probes-probes==PS4GL_MAX_SAMPLERS);
  /* A miss must not hide a sampler added later to the same current record. */
  ctx.recording.snapshots[ctx.recording.snapshot_count-1].textures[3]=record(missing);
  CHECK(compare(&missing));CHECK(find_texture_snapshot(&ctx,&missing));
  reset_texture_frame_index(&ctx);memset(ctx.recording.snapshots,0,PS4GL_MAX_SNAPSHOTS*sizeof(*ctx.recording.snapshots));
  ctx.recording.snapshot_count=0;
  for(unsigned i=0;i<64;++i) {
    ++ctx.recording.snapshot_count;
    for(unsigned j=0;j<PS4GL_MAX_SAMPLERS;++j) {
      PS4GLTexture s=source(i*PS4GL_MAX_SAMPLERS+j);
      CHECK(compare(&s));
      if(j%3)ctx.recording.snapshots[i].textures[j]=record(s);
      CHECK(compare(&s));
    }
    for(unsigned q=0;q<80;++q) {
      PS4GLTexture s=source(q);CHECK(compare(&s));
      for(unsigned field=0;field<8;++field) {
        PS4GLTexture changed=s;
        switch(field){case 0:changed.revision+=100;break;case 1:changed.render_target+=5;break;
          case 2:changed.min_filter=GL_LINEAR;break;case 3:changed.mag_filter=GL_NEAREST;break;
          case 4:changed.wrap_s=GL_REPEAT;break;case 5:changed.wrap_t=GL_REPEAT;break;
          case 6:changed.wrap_r=GL_REPEAT;break;case 7:changed.deleted=1;break;}
        CHECK(compare(&changed));
      }
    }
    if(i==31) {
      PS4GLSnapshot *moved=calloc(PS4GL_MAX_SNAPSHOTS,sizeof(*moved));CHECK(moved);
      memcpy(moved,ctx.recording.snapshots,ctx.recording.snapshot_count*sizeof(*moved));free(ctx.recording.snapshots);ctx.recording.snapshots=moved;
    }
  }
  /* Persistent owners still win and update their use epoch. */
  PS4GLTexture s=source(13);ctx.texture_cache[7]=record(s);ctx.texture_cache_epoch=91;
  CHECK(compare(&s));CHECK(find_texture_snapshot(&ctx,&s)==&ctx.texture_cache[7]);
  CHECK(ctx.texture_cache_used[7]==91);memset(ctx.texture_cache,0,sizeof(ctx.texture_cache));
  /* Failed current uploads may remove their record and then reuse that slot. */
  memset(&ctx.recording.snapshots[--ctx.recording.snapshot_count],0,sizeof(*ctx.recording.snapshots));CHECK(compare(&s));
  ++ctx.recording.snapshot_count;ctx.recording.snapshots[ctx.recording.snapshot_count-1].textures[0]=record(s);CHECK(compare(&s));
  /* Retirement must clear the index even if address and record count repeat. */
  reset_texture_frame_index(&ctx);memset(ctx.recording.snapshots,0,PS4GL_MAX_SNAPSHOTS*sizeof(*ctx.recording.snapshots));
  CHECK(compare(&s));CHECK(!find_texture_snapshot(&ctx,&s));
  ctx.recording.snapshots[0].textures[0]=record(s);reset_texture_frame_index(&ctx);CHECK(compare(&s));
  ctx.recording.snapshot_count=0;CHECK(compare(&s));CHECK(!find_texture_snapshot(&ctx,&s));
  free(ctx.recording.snapshots);
  puts("PASS texture frame index: scan equivalence, collisions, full keys, growing record, relocation, rollback, retirement and bounded repeated misses");
  return 0;
}
