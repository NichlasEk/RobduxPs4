#ifndef PS4GL_SNAPSHOT_POOL_H
#define PS4GL_SNAPSHOT_POOL_H
#include "ps4gl.h"
#include "ps4gl-buffer-memory.h"
/* Completed CPU metadata only. Never retain images, descriptors or GPU pages.
 * Two slots of at most 1024 records bound idle storage independently of draws. */
static inline void ps4glClearSnapshotPool(PS4GLContext *ctx){
  for(unsigned i=0;i<2;++i){ps4glBufferFree(ctx->snapshot_pool[i]);ctx->snapshot_pool[i]=NULL;ctx->snapshot_pool_capacity[i]=0;}
}
static inline void ps4glPoolCompletedSnapshots(PS4GLContext *ctx,PS4GLRecordingResources *r){
  if(!ctx->snapshot_pool_enabled)ps4glClearSnapshotPool(ctx);
  if(ctx->snapshot_pool_enabled && r->snapshots && r->snapshot_capacity<=1024){
    for(unsigned i=0;i<2;++i)if(!ctx->snapshot_pool[i]){
      ctx->snapshot_pool[i]=r->snapshots;ctx->snapshot_pool_capacity[i]=r->snapshot_capacity;
      r->snapshots=NULL;break;
    }
  }
  ps4glBufferFree(r->snapshots);r->snapshots=NULL;r->snapshot_capacity=0;
}
static inline void ps4glTakeSnapshotPool(PS4GLContext *ctx){
  if(!ctx->snapshot_pool_enabled){ps4glClearSnapshotPool(ctx);return;}
  if(ctx->recording.snapshots || ctx->recording.snapshot_count || ctx->recording.snapshot_capacity)return;
  unsigned slot=ctx->snapshot_pool_capacity[1]>ctx->snapshot_pool_capacity[0]?1:0;
  if(!ctx->snapshot_pool[slot])return;
  ctx->recording.snapshots=ctx->snapshot_pool[slot];ctx->recording.snapshot_capacity=ctx->snapshot_pool_capacity[slot];
  ctx->snapshot_pool[slot]=NULL;ctx->snapshot_pool_capacity[slot]=0;++ctx->snapshot_record_reuses;
}
#endif
