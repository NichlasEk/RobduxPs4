/* Bounded synchronous fences for the single-context owner. A published token
 * represents commands already submitted and waited by the actual GPU backend.
 * Tokens are never dereferenced and are not reused across context resets. */
static uintptr_t next_sync_token=1;
static int sync_slot(GLsync sync){
  if(!sync || !current)return -1;
  for(unsigned i=0;i<PS4GL_SYNC_OBJECTS;++i)
    if(current->sync_tokens[i]==(uintptr_t)sync)return (int)i;
  return -1;
}
GLsync glFenceSync(GLenum condition,GLbitfield flags){
  if(!fixed_outside())return NULL;
  if(condition!=GL_SYNC_GPU_COMMANDS_COMPLETE){error(GL_INVALID_ENUM);return NULL;}
  if(flags){error(GL_INVALID_VALUE);return NULL;}
  unsigned slot=0;while(slot<PS4GL_SYNC_OBJECTS&&current->sync_tokens[slot])++slot;
  if(slot==PS4GL_SYNC_OBJECTS||!next_sync_token){error(GL_OUT_OF_MEMORY);return NULL;}
  if(!finish_current_commands())return NULL;
  uintptr_t token=next_sync_token++;
  current->sync_tokens[slot]=token;
  return (GLsync)token;
}
GLboolean glIsSync(GLsync sync){return fixed_outside()&&sync_slot(sync)>=0?GL_TRUE:GL_FALSE;}
void glDeleteSync(GLsync sync){
  if(!fixed_outside()||!sync)return;
  int slot=sync_slot(sync);if(slot<0){error(GL_INVALID_VALUE);return;}
  current->sync_tokens[slot]=0;
}
GLenum glClientWaitSync(GLsync sync,GLbitfield flags,GLuint64 timeout){
  (void)timeout; // Every published fence has already completed, including at timeout zero.
  if(!fixed_outside())return GL_WAIT_FAILED;
  if(sync_slot(sync)<0||(flags&~GL_SYNC_FLUSH_COMMANDS_BIT)){error(GL_INVALID_VALUE);return GL_WAIT_FAILED;}
  return GL_ALREADY_SIGNALED;
}
void glWaitSync(GLsync sync,GLbitfield flags,GLuint64 timeout){
  if(!fixed_outside())return;
  if(sync_slot(sync)<0||flags||timeout!=GL_TIMEOUT_IGNORED){error(GL_INVALID_VALUE);return;}
  // Prior work has completed. Later commands on this owner's queue follow it.
}
void glGetSynciv(GLsync sync,GLenum pname,GLsizei count,GLsizei* length,GLint* values){
  if(!fixed_outside())return;
  if(sync_slot(sync)<0||count<0){error(GL_INVALID_VALUE);return;}
  GLint value;
  switch(pname){
    case GL_OBJECT_TYPE:value=GL_SYNC_FENCE;break;
    case GL_SYNC_CONDITION:value=GL_SYNC_GPU_COMMANDS_COMPLETE;break;
    case GL_SYNC_STATUS:value=GL_SIGNALED;break;
    case GL_SYNC_FLAGS:value=0;break;
    default:error(GL_INVALID_ENUM);return;
  }
  if(count && !values){error(GL_INVALID_VALUE);return;}
  if(count)values[0]=value;
  if(length)*length=count?1:0;
}
