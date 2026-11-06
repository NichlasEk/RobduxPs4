/* GPU consumers use immutable snapshots, so this CPU store has no pending GPU
 * writer. Staging isolates unflushed edits and bounds every explicit flush. */
void *glMapBufferRange(GLenum target,GLintptr offset,GLsizeiptr length,GLbitfield access){
  if(!current)return NULL;
  PS4GL_PROFILE(&current->timing,PS4GL_TIME_BUFFER_MAP);
  PS4GLBuffer *b=bound_buffer(target);if(!b)return NULL;
  const GLbitfield allowed=GL_MAP_READ_BIT|GL_MAP_WRITE_BIT|GL_MAP_INVALIDATE_RANGE_BIT|
    GL_MAP_INVALIDATE_BUFFER_BIT|GL_MAP_FLUSH_EXPLICIT_BIT|GL_MAP_UNSYNCHRONIZED_BIT;
  if(offset<0 || length<0 || (size_t)offset>b->size || (size_t)length>b->size-(size_t)offset || (access&~allowed)){
    error(GL_INVALID_VALUE);return NULL;
  }
  if(!length || b->map_data || !(access&(GL_MAP_READ_BIT|GL_MAP_WRITE_BIT)) ||
     ((access&GL_MAP_READ_BIT)&&(access&(GL_MAP_INVALIDATE_RANGE_BIT|GL_MAP_INVALIDATE_BUFFER_BIT|GL_MAP_UNSYNCHRONIZED_BIT))) ||
     ((access&GL_MAP_FLUSH_EXPLICIT_BIT)&&!(access&GL_MAP_WRITE_BIT))){error(GL_INVALID_OPERATION);return NULL;}
  size_t capacity=0;unsigned char *data=take_map_staging(current,(size_t)length,&capacity);if(!data){error(GL_OUT_OF_MEMORY);return NULL;}
  // Invalidation permits discarding old bytes; preserving them is also valid.
  memcpy(data,b->data+(size_t)offset,(size_t)length);
  b->map_data=data;b->map_capacity=capacity;b->map_offset=(size_t)offset;b->map_length=(size_t)length;b->map_access=access;
  return data;
}
GLboolean glUnmapBuffer(GLenum target){
  if(!current)return GL_FALSE;PS4GLBuffer *b=bound_buffer(target);if(!b)return GL_FALSE;
  if(!b->map_data){error(GL_INVALID_OPERATION);return GL_FALSE;}
  end_buffer_mapping(current,b,1);return GL_TRUE;
}
void glFlushMappedBufferRange(GLenum target,GLintptr offset,GLsizeiptr length){
  if(!current)return;PS4GLBuffer *b=bound_buffer(target);if(!b)return;
  if(!b->map_data || !(b->map_access&GL_MAP_FLUSH_EXPLICIT_BIT)){error(GL_INVALID_OPERATION);return;}
  if(offset<0 || length<0 || (size_t)offset>b->map_length || (size_t)length>b->map_length-(size_t)offset){error(GL_INVALID_VALUE);return;}
  if(length){invalidate_packed_buffer(current,b);memcpy(b->data+b->map_offset+(size_t)offset,b->map_data+(size_t)offset,(size_t)length);}
}
void glGetBufferPointerv(GLenum target,GLenum pname,void **value){
  if(!current)return;PS4GLBuffer *b=bound_buffer(target);if(!b)return;
  if(pname!=GL_BUFFER_MAP_POINTER){error(GL_INVALID_ENUM);return;}
  if(!value){error(GL_INVALID_VALUE);return;}*value=b->map_data;
}
