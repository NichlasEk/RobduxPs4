/* Buffer names may be reused while an inactive VAO still owns the old object.
 * Keep stable object pointers; the public name lookup excludes deleted objects. */
static PS4GLVertexArray *vertex_array(PS4GLContext *ctx, GLuint name) {
  if(!name) return &ctx->vertex_arrays[0];
  for(unsigned i=1;i<=PS4GL_MAX_VERTEX_ARRAYS;++i)
    if(ctx->vertex_arrays[i].name==name) return &ctx->vertex_arrays[i];
  return NULL;
}
static void collect_buffer(PS4GLContext *ctx, PS4GLBuffer *b) {
  if(!b->deleted) return;
  if(ctx->element_object==b) return;
  for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a) if(ctx->attribs[a].object==b) return;
  for(unsigned i=0;i<=PS4GL_MAX_VERTEX_ARRAYS;++i) {
    PS4GLVertexArray *v=&ctx->vertex_arrays[i];
    /* The bound array's live state is in ctx, not its previous snapshot. */
    if((i && !v->name) || v->name==ctx->vertex_array) continue;
    if(v->element_object==b) return;
    for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a) if(v->attribs[a].object==b) return;
  }
  --ctx->deleted_buffer_count;
  invalidate_packed_buffer(ctx,b);
  end_buffer_mapping(ctx,b,0);ps4glBufferFree(b->data); *b=(PS4GLBuffer){0};
}
static void collect_vertex_buffers(PS4GLContext *ctx) {
  /* Most VAO switches have no pending deletions. Only retained objects
   * can become collectible when a VAO releases its last reference. */
  if(!ctx->deleted_buffer_count)return;
  for(unsigned i=0;i<PS4GL_MAX_BUFFERS;++i) collect_buffer(ctx,&ctx->buffers[i]);
}
void glGenVertexArrays(GLsizei n, GLuint *names) {
  if(!current) return;
  if(n<0 || (n && !names)) {error(GL_INVALID_VALUE);return;}
  unsigned available=0;
  for(unsigned i=1;i<=PS4GL_MAX_VERTEX_ARRAYS;++i) available+=!current->vertex_arrays[i].name;
  if((unsigned)n>available || (n && (!current->next_vertex_array || (uint64_t)current->next_vertex_array+(unsigned)n-1>UINT32_MAX))) {error(GL_OUT_OF_MEMORY);return;}
  for(GLsizei j=0;j<n;++j) for(unsigned i=1;i<=PS4GL_MAX_VERTEX_ARRAYS;++i) if(!current->vertex_arrays[i].name) {
    PS4GLVertexArray *v=&current->vertex_arrays[i];v->name=names[j]=current->next_vertex_array++;
    for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a) {v->attribs[a].size=4;v->attribs[a].type=GL_FLOAT;}
    break;
  }
}
GLboolean glIsVertexArray(GLuint name) {
  PS4GLVertexArray *v=current && name ? vertex_array(current,name) : NULL;
  return v && v->created;
}
void glBindVertexArray(GLuint name) {
  if(!current) return;
  PS4GLVertexArray *next=vertex_array(current,name);
  if(!next) {error(GL_INVALID_OPERATION);return;}
  if(name==current->vertex_array) return;
  PS4GLVertexArray *old=vertex_array(current,current->vertex_array);
  memcpy(old->attribs,current->attribs,sizeof(old->attribs));
  old->element_buffer=current->element_buffer;old->element_object=current->element_object;
  /* Current generic values and GL_ARRAY_BUFFER are context state, not VAO state. */
  for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a) {
    memcpy(next->attribs[a].constant,current->attribs[a].constant,sizeof(current->attribs[a].constant));
    memcpy(next->attribs[a].iconstant,current->attribs[a].iconstant,sizeof(current->attribs[a].iconstant));
  }
  memcpy(current->attribs,next->attribs,sizeof(current->attribs));
  current->element_buffer=next->element_buffer;current->element_object=next->element_object;
  current->vertex_array=name;next->created=GL_TRUE;
  collect_vertex_buffers(current);
}
void glDeleteVertexArrays(GLsizei n, const GLuint *names) {
  if(!current) return;
  if(n<0 || (n && !names)) {error(GL_INVALID_VALUE);return;}
  for(GLsizei j=0;j<n;++j) {
    PS4GLVertexArray *v=names[j] ? vertex_array(current,names[j]) : NULL;
    if(!v) continue;
    if(current->vertex_array==names[j]) glBindVertexArray(0);
    *v=(PS4GLVertexArray){0};
  }
  collect_vertex_buffers(current);
}
