/* Hints contain indices, never owners. Validate the complete existing key on
 * every use, including after retirement, slot reuse and sampler changes. */
static int texture_snapshot_content_matches(const PS4GLTextureSnapshot *t,const PS4GLTexture *s) {
  return t->sampler && !s->deleted && t->source_name==s->name &&
    t->source_revision==s->revision && t->source_target==s->render_target;
}
static int texture_snapshot_matches(const PS4GLTextureSnapshot *t, const PS4GLTexture *s) {
  return texture_snapshot_content_matches(t,s) && t->min_filter==s->min_filter && t->mag_filter==s->mag_filter &&
    t->wrap_s==s->wrap_s && t->wrap_t==s->wrap_t && t->wrap_r==s->wrap_r;
}
/* Only records preceding the current upload are immutable. Index those once,
 * preserving scan order; search the still-growing last record directly. No
 * GPU owners or pointers are retained by this index. Retirement clears it even
 * when a later frame reuses the same record count and allocation address. */
static void reset_texture_frame_index(PS4GLContext *ctx) {
  memset(ctx->recording.texture_frame_heads,0,sizeof(ctx->recording.texture_frame_heads));
  memset(ctx->recording.texture_frame_tails,0,sizeof(ctx->recording.texture_frame_tails));
  ctx->recording.texture_frame_indexed=0;
}
static PS4GLTextureSnapshot *texture_frame_record(PS4GLContext *ctx,unsigned index) {
  return &ctx->recording.snapshots[(index-1)/PS4GL_MAX_SAMPLERS].textures[(index-1)%PS4GL_MAX_SAMPLERS];
}
static const PS4GLTextureSnapshot *find_indexed_frame_texture(PS4GLContext *ctx,const PS4GLTexture *source) {
  if(ctx->recording.texture_frame_indexed>ctx->recording.snapshot_count)reset_texture_frame_index(ctx);
  unsigned completed=ctx->recording.snapshot_count?ctx->recording.snapshot_count-1:0;
  while(ctx->recording.texture_frame_indexed<completed) {
    unsigned i=ctx->recording.texture_frame_indexed++;
    for(unsigned j=0;j<PS4GL_MAX_SAMPLERS;++j) {
      PS4GLTextureSnapshot *t=&ctx->recording.snapshots[i].textures[j];
      if(ctx->timing.enabled)++ctx->texture_frame_index_build_probes;
      if(!t->sampler)continue;
      unsigned bucket=t->source_name%PS4GL_TEXTURE_LOOKUP_HINTS,index=i*PS4GL_MAX_SAMPLERS+j+1;
      t->frame_index_next=0;
      unsigned tail=ctx->recording.texture_frame_tails[bucket];
      if(tail)texture_frame_record(ctx,tail)->frame_index_next=index;
      else ctx->recording.texture_frame_heads[bucket]=index;
      ctx->recording.texture_frame_tails[bucket]=index;
    }
  }
  unsigned index=ctx->recording.texture_frame_heads[source->name%PS4GL_TEXTURE_LOOKUP_HINTS];
  while(index) {
    const PS4GLTextureSnapshot *t=texture_frame_record(ctx,index);
    if(ctx->timing.enabled)++ctx->texture_frame_probes;
    if(texture_snapshot_matches(t,source))return t;
    index=t->frame_index_next;
  }
  for(unsigned i=ctx->recording.texture_frame_indexed;i<ctx->recording.snapshot_count;++i)
    for(unsigned j=0;j<PS4GL_MAX_SAMPLERS;++j) {
      const PS4GLTextureSnapshot *t=&ctx->recording.snapshots[i].textures[j];
      if(ctx->timing.enabled)++ctx->texture_frame_probes;
      if(texture_snapshot_matches(t,source))return t;
    }
  return NULL;
}
static const PS4GLTextureSnapshot *find_texture_snapshot(PS4GLContext *ctx, const PS4GLTexture *source) {
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_TEXTURE_LOOKUP);
  const unsigned bucket=source->name%PS4GL_TEXTURE_LOOKUP_HINTS;
  {
    PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_TEXTURE_PERSISTENT_LOOKUP);
    unsigned hint=ctx->texture_persistent_hints[bucket];
    if(!ctx->texture_lookup_scan && hint && hint<=PS4GL_TEXTURE_CACHE_SLOTS &&
       texture_snapshot_matches(&ctx->texture_cache[hint-1],source)) {
      ctx->texture_cache_used[hint-1]=ctx->texture_cache_epoch;
      if(ctx->timing.enabled){++ctx->texture_profile_hits;++ctx->texture_persistent_hint_hits;}
      return &ctx->texture_cache[hint-1];
    }
    for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i)
      if(texture_snapshot_matches(&ctx->texture_cache[i],source)) {
        ctx->texture_cache_used[i]=ctx->texture_cache_epoch;
        if(!ctx->texture_lookup_scan)ctx->texture_persistent_hints[bucket]=i+1;
        if(ctx->timing.enabled){++ctx->texture_profile_hits;ctx->texture_persistent_probes+=i+1;}
        return &ctx->texture_cache[i];
      }
    if(ctx->timing.enabled)ctx->texture_persistent_probes+=PS4GL_TEXTURE_CACHE_SLOTS;
  }
  {
    PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_TEXTURE_FRAME_LOOKUP);
    if(ctx->texture_frame_index)return find_indexed_frame_texture(ctx,source);
    unsigned hint=ctx->recording.texture_frame_hints[bucket];
    if(!ctx->texture_lookup_scan && hint && (hint-1)/PS4GL_MAX_SAMPLERS<ctx->recording.snapshot_count) {
      const PS4GLTextureSnapshot *t=&ctx->recording.snapshots[(hint-1)/PS4GL_MAX_SAMPLERS].textures[(hint-1)%PS4GL_MAX_SAMPLERS];
      if(texture_snapshot_matches(t,source)) {
        if(ctx->timing.enabled)++ctx->texture_frame_hint_hits;
        return t;
      }
    }
    for(unsigned i=0;i<ctx->recording.snapshot_count;++i) for(unsigned j=0;j<PS4GL_MAX_SAMPLERS;++j) {
      const PS4GLTextureSnapshot *t=&ctx->recording.snapshots[i].textures[j];
      if(texture_snapshot_matches(t,source)) {
        unsigned index=i*PS4GL_MAX_SAMPLERS+j+1;
        if(!ctx->texture_lookup_scan)ctx->recording.texture_frame_hints[bucket]=index;
        if(ctx->timing.enabled)ctx->texture_frame_probes+=index;
        return t;
      }
    }
    if(ctx->timing.enabled)ctx->texture_frame_probes+=(uint64_t)ctx->recording.snapshot_count*PS4GL_MAX_SAMPLERS;
  }
  return NULL;
}
