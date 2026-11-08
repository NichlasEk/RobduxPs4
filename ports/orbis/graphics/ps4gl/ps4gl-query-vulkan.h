static int destroy_query_pool(PS4GLContext *c,PS4GLQuery *q){
  if(q->recorded || q->pending)return 0;
  if(q->pool)vkDestroyQueryPool(c->program_device,q->pool,NULL);
  q->pool=VK_NULL_HANDLE;return 1;
}
static int query_command(PS4GLContext *c, PS4GLQuery *q, int operation) {
  if(operation==3)return destroy_query_pool(c,q);
  if(!c->command || !c->managed_frame) return 0;
  unsigned slot=(unsigned)(q-c->queries);
  uint32_t bit=UINT32_C(1)<<(slot%32);
  if(operation==1) {
    if(q->recorded || q->pending)return 0;
    if(!q->pool) {
      VkQueryPoolCreateInfo info={.sType=VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_OCCLUSION,.queryCount=1};
      if(vkCreateQueryPool(c->program_device,&info,NULL,&q->pool)!=VK_SUCCESS) return 0;
    }
    end_render_target(c);
    /* Reset already references the pool even if target preparation fails. */
    c->recording.query_pins[slot/32]|=bit;q->recorded=1;q->available=0;
    vkCmdResetQueryPool(c->command,q->pool,0,1);
    if(!prepare_render_target(c)) return 0;
    vkCmdBeginQuery(c->command,q->pool,0,VK_QUERY_CONTROL_PRECISE_BIT);
    return 1;
  }
  if(operation==2 && c->pass_open && (c->recording.query_pins[slot/32]&bit)) {vkCmdEndQuery(c->command,q->pool,0);return 1;}
  return 0;
}
static void complete_queries(PS4GLContext *c,const PS4GLRecordingResources *r) {
  for(unsigned i=0;i<PS4GL_MAX_QUERIES;++i) {
    PS4GLQuery *q=&c->queries[i];
    if(!(r->query_pins[i/32]&(UINT32_C(1)<<(i%32))) || !q->pending) continue;
    uint64_t values[2]={0,0};
    VkResult result=vkGetQueryPoolResults(c->program_device,q->pool,0,1,sizeof(values),values,sizeof(values),
                                    VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    q->available=result==VK_SUCCESS && values[1]!=0;
    if(q->available) q->result=values[0]>UINT32_MAX ? UINT32_MAX : (GLuint)values[0];
    q->pending=0;
  }
}
/* Called only after the owner resets/discards its command buffer. */
static void release_query_recording(PS4GLContext *c,PS4GLRecordingResources *r) {
  for(unsigned i=0;i<PS4GL_MAX_QUERIES;++i) {
    uint32_t bit=UINT32_C(1)<<(i%32);
    if(!(r->query_pins[i/32]&bit))continue;
    r->query_pins[i/32]&=~bit;
    PS4GLQuery *q=&c->queries[i];
    q->recorded=0;q->pending=0;
    if(q->deleted) {destroy_query_pool(c,q);*q=(PS4GLQuery){0};}
  }
}

static void release_queries(PS4GLContext *c){release_query_recording(c,&c->recording);}
