/* A sampler still needs a valid native descriptor when its shader branch is
 * inactive. Texture name zero is reserved for this opaque-black 2D fallback. */
static const PS4GLTexture *unbound_texture_2d(void) {
  static unsigned char black[4]={0,0,0,255};
  static const PS4GLTexture texture={.name=0,.created=1,.pixels=black,
    .width=1,.height=1,.min_filter=GL_NEAREST,.mag_filter=GL_NEAREST,
    .wrap_s=GL_CLAMP_TO_EDGE,.wrap_t=GL_CLAMP_TO_EDGE,.wrap_r=GL_CLAMP_TO_EDGE,
    .cpu_contents_defined=1,.internal_format=GL_RGBA,.target=GL_TEXTURE_2D,.revision=1};
  return &texture;
}
/* Call retirement helpers only after the frame's GPU work has completed. */
static int texture_snapshot_matches(const PS4GLTextureSnapshot *t, const PS4GLTexture *s) {
  return t->sampler && !s->deleted && t->source_name==s->name &&
    t->source_revision==s->revision && t->source_target==s->render_target &&
    t->min_filter==s->min_filter && t->mag_filter==s->mag_filter &&
    t->wrap_s==s->wrap_s && t->wrap_t==s->wrap_t && t->wrap_r==s->wrap_r;
}
static int texture_snapshot_current(const PS4GLContext *ctx, const PS4GLTextureSnapshot *t) {
  if(t->source_target || t->borrowed_view) return 0;
  if(!t->source_name) return texture_snapshot_matches(t,unbound_texture_2d());
  for(unsigned i=0;i<PS4GL_MAX_TEXTURES;++i)
    if(ctx->textures[i].pixels && texture_snapshot_matches(t,&ctx->textures[i])) return 1;
  return 0;
}
static size_t texture_cache_budget(const PS4GLContext *ctx) {
  return PS4GL_TEXTURE_CACHE_BUDGET*(ctx->texture_cache_large?(ctx->texture_cache_extended?4u:2u):1u);
}
/* Only called after GPU completion. Shrinking the diagnostic budget must also
 * release current-frame owners whose borrowed descriptors are no longer in GPU use. */
static void trim_texture_cache_budget(PS4GLContext *ctx) {
  while(ctx->texture_cache_bytes>texture_cache_budget(ctx)){
    unsigned oldest=PS4GL_TEXTURE_CACHE_SLOTS;
    for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i)
      if(ctx->texture_cache[i].sampler && (oldest==PS4GL_TEXTURE_CACHE_SLOTS ||
         ctx->texture_cache_used[i]<ctx->texture_cache_used[oldest]))oldest=i;
    if(oldest==PS4GL_TEXTURE_CACHE_SLOTS)break;
    ctx->texture_cache_bytes-=ctx->texture_cache[oldest].allocation_bytes;
    destroy_texture_snapshot(ctx->program_device,&ctx->texture_cache[oldest]);
    if(ctx->timing.enabled)++ctx->texture_profile_evictions;
  }
}
static void retire_texture_cache(PS4GLContext *ctx, int all) {
  for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i) {
    PS4GLTextureSnapshot *t=&ctx->texture_cache[i];
    if(t->sampler && (all || !texture_snapshot_current(ctx,t))) {
      ctx->texture_cache_bytes-=t->allocation_bytes;
      destroy_texture_snapshot(ctx->program_device,t);
    }
  }
}
/* A completed submission may replace old cache owners, but never evict an
 * entry used in this submission merely to admit another member of that set.
 * Preflight capacity before discarding anything if the working set cannot fit. */
static int texture_cache_room(PS4GLContext *ctx,size_t bytes) {
  const size_t budget=texture_cache_budget(ctx);
  if(ctx->texture_cache_bytes>budget)return 0;
  size_t available=budget-ctx->texture_cache_bytes;
  unsigned free_slots=0,eligible=0;
  size_t reclaimable=0;
  for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i){
    if(!ctx->texture_cache[i].sampler)++free_slots;
    else if(!ctx->texture_cache_keep_first && ctx->texture_cache_used[i]<ctx->texture_cache_epoch){
      ++eligible;reclaimable+=ctx->texture_cache[i].allocation_bytes;
    }
  }
  if(bytes>available+reclaimable){
    if(ctx->timing.enabled){
      ++ctx->texture_profile_budget_rejects;ctx->texture_profile_rejected_bytes+=bytes;
      if(bytes>ctx->texture_profile_largest_reject)ctx->texture_profile_largest_reject=bytes;
    }
    return 0;
  }
  if(!free_slots&&!eligible){if(ctx->timing.enabled)++ctx->texture_profile_slot_rejects;return 0;}
  while(bytes>available || !free_slots){
    unsigned oldest=PS4GL_TEXTURE_CACHE_SLOTS;
    for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i)
      if(ctx->texture_cache[i].sampler && ctx->texture_cache_used[i]<ctx->texture_cache_epoch &&
         (oldest==PS4GL_TEXTURE_CACHE_SLOTS || ctx->texture_cache_used[i]<ctx->texture_cache_used[oldest]))oldest=i;
    if(oldest==PS4GL_TEXTURE_CACHE_SLOTS)return 0;
    PS4GLTextureSnapshot *old=&ctx->texture_cache[oldest];
    available+=old->allocation_bytes;ctx->texture_cache_bytes-=old->allocation_bytes;
    destroy_texture_snapshot(ctx->program_device,old);
    if(ctx->timing.enabled)++ctx->texture_profile_evictions;
    ++free_slots;
  }
  return 1;
}
static void cache_retired_texture(PS4GLContext *ctx, PS4GLTextureSnapshot *t) {
  if(!t->sampler || t->borrowed_snapshot || !texture_snapshot_current(ctx,t) ||
     !t->allocation_bytes || !texture_cache_room(ctx,t->allocation_bytes)) return;
  for(unsigned i=0;i<PS4GL_TEXTURE_CACHE_SLOTS;++i) if(!ctx->texture_cache[i].sampler) {
    ctx->texture_cache[i]=*t;
    ctx->texture_cache_used[i]=ctx->texture_cache_epoch;
    ctx->texture_cache_bytes+=t->allocation_bytes;
    t->borrowed_snapshot=1; /* Ownership moved; retiring the frame must not free it. */
    return;
  }
}
