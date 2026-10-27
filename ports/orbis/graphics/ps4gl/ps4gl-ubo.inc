/* Indexed ranges are context state. Upload snapshots detach recorded draws
 * from later BufferSubData, range rebinding and buffer-name deletion. */
static void uniform_range(GLenum target,GLuint index,GLuint name,GLintptr offset,GLsizeiptr size,int whole){
  if(!current)return;
  if(target!=GL_UNIFORM_BUFFER){error(GL_INVALID_ENUM);return;}
  if(index>=PS4GL_UNIFORM_BINDINGS){error(GL_INVALID_VALUE);return;}
  if(name&&!whole&&(offset<0||offset%256||size<=0)){error(GL_INVALID_VALUE);return;}
  glBindBuffer(target,name);
  PS4GLBuffer *b=name?find_buffer(current,name):NULL;
  if(name&&!b)return;
  current->uniform_ranges[index]=(PS4GLUniformRange){b,whole||!name?0:(size_t)offset,whole||!name?0:(size_t)size,whole};
}
void glBindBufferBase(GLenum target,GLuint index,GLuint name){uniform_range(target,index,name,0,0,1);}
void glBindBufferRange(GLenum target,GLuint index,GLuint name,GLintptr offset,GLsizeiptr size){uniform_range(target,index,name,offset,size,0);}
static int uniform_indexed_value(GLenum target,GLuint index,int64_t *value){
  if(!current)return 0;
  if(index>=PS4GL_UNIFORM_BINDINGS){error(GL_INVALID_VALUE);return 0;}
  const PS4GLUniformRange *r=&current->uniform_ranges[index];
  if(target==GL_UNIFORM_BUFFER_BINDING)*value=r->object?r->object->name:0;
  else if(target==GL_UNIFORM_BUFFER_START)*value=r->offset;
  /* Base uses the full current store for drawing, but its queried size is zero. */
  else if(target==GL_UNIFORM_BUFFER_SIZE)*value=r->size;
  else {error(GL_INVALID_ENUM);return 0;}
  return 1;
}
void glGetInteger64i_v(GLenum target,GLuint index,int64_t *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}
  int64_t v;if(uniform_indexed_value(target,index,&v))*value=v;
}
void glGetIntegeri_v(GLenum target,GLuint index,GLint *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}
  int64_t v;if(uniform_indexed_value(target,index,&v))*value=v>INT32_MAX?INT32_MAX:v<INT32_MIN?INT32_MIN:(GLint)v;
}
static PS4GLProgram *block_program(GLuint name){
  PS4GLProgram *p=program(name);
  if(!p){error(GL_INVALID_VALUE);return NULL;}
  if(!p->pipeline){error(GL_INVALID_OPERATION);return NULL;}
  return p;
}
GLuint glGetUniformBlockIndex(GLuint name,const GLchar *block){
  if(!current)return GL_INVALID_INDEX;
  PS4GLProgram *p=block_program(name);if(!p)return GL_INVALID_INDEX;
  if(!block){error(GL_INVALID_VALUE);return GL_INVALID_INDEX;}
  for(unsigned i=0;i<p->block_count;++i)if(!strcmp(block,p->blocks[i].name))return i;
  return GL_INVALID_INDEX;
}
void glUniformBlockBinding(GLuint name,GLuint block,GLuint binding){
  if(!current)return;PS4GLProgram *p=block_program(name);if(!p)return;
  if(block>=p->block_count||binding>=PS4GL_UNIFORM_BINDINGS){error(GL_INVALID_VALUE);return;}
  p->blocks[block].binding=binding;
}
void glGetActiveUniformBlockiv(GLuint name,GLuint block,GLenum pname,GLint *value){
  if(!current)return;PS4GLProgram *p=block_program(name);if(!p)return;
  if(block>=p->block_count||!value){error(GL_INVALID_VALUE);return;}
  const PS4GLUniformBlock *b=&p->blocks[block];
  if(pname==GL_UNIFORM_BLOCK_BINDING)*value=b->binding;
  else if(pname==GL_UNIFORM_BLOCK_DATA_SIZE)*value=b->size;
  else if(pname==GL_UNIFORM_BLOCK_NAME_LENGTH)*value=strlen(b->name)+1;
  else if(pname==GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER)*value=!!(b->stages&1);
  else if(pname==GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER)*value=!!(b->stages&2);
  else if(pname==GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS||pname==GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES){
    unsigned count=0,index=0;for(unsigned i=0;i<p->uniform_count;++i)if(public_uniform(&p->uniforms[i])){if(p->uniforms[i].block==block+1){if(pname==GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES)value[count]=index;++count;}++index;}
    if(pname==GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS)*value=count;
  }else error(GL_INVALID_ENUM);
}
void glGetActiveUniformBlockName(GLuint name,GLuint block,GLsizei capacity,GLsizei *length,GLchar *text){
  if(!current)return;PS4GLProgram *p=block_program(name);if(!p)return;
  if(block>=p->block_count||capacity<0||(capacity&&!text)){error(GL_INVALID_VALUE);return;}
  size_t n=capacity?(size_t)capacity-1:0,len=strlen(p->blocks[block].name);if(n>len)n=len;
  if(capacity){memcpy(text,p->blocks[block].name,n);text[n]=0;}if(length)*length=n;
}
