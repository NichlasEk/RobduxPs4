/* Hints contain indices, never owners. Validate the complete existing key on
 * every use, including after retirement, slot reuse and sampler changes. */
static int texture_snapshot_matches(const PS4GLTextureSnapshot *t, const PS4GLTexture *s) {
  return t->sampler && !s->deleted && t->source_name==s->name &&
    t->source_revision==s->revision && t->source_target==s->render_target &&
    t->min_filter==s->min_filter && t->mag_filter==s->mag_filter &&
    t->wrap_s==s->wrap_s && t->wrap_t==s->wrap_t && t->wrap_r==s->wrap_r;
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
    unsigned hint=ctx->texture_frame_hints[bucket];
    if(!ctx->texture_lookup_scan && hint && (hint-1)/PS4GL_MAX_SAMPLERS<ctx->snapshot_count) {
      const PS4GLTextureSnapshot *t=&ctx->snapshots[(hint-1)/PS4GL_MAX_SAMPLERS].textures[(hint-1)%PS4GL_MAX_SAMPLERS];
      if(texture_snapshot_matches(t,source)) {
        if(ctx->timing.enabled)++ctx->texture_frame_hint_hits;
        return t;
      }
    }
    for(unsigned i=0;i<ctx->snapshot_count;++i) for(unsigned j=0;j<PS4GL_MAX_SAMPLERS;++j) {
      const PS4GLTextureSnapshot *t=&ctx->snapshots[i].textures[j];
      if(texture_snapshot_matches(t,source)) {
        unsigned index=i*PS4GL_MAX_SAMPLERS+j+1;
        if(!ctx->texture_lookup_scan)ctx->texture_frame_hints[bucket]=index;
        if(ctx->timing.enabled)ctx->texture_frame_probes+=index;
        return t;
      }
    }
    if(ctx->timing.enabled)ctx->texture_frame_probes+=(uint64_t)ctx->snapshot_count*PS4GL_MAX_SAMPLERS;
  }
  return NULL;
}
