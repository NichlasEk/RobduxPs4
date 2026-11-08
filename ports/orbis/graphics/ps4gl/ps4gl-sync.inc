/* Bounded fences for the single-context owner. Default tokens represent
 * completed work; the guarded diagnostic can attach a submission serial.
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
  uint64_t serial=0;
  if(current->diagnostic_async_sync){
    if(!current->insert_sync || !current->wait_sync || !current->insert_sync(current,&serial)){
      error(GL_INVALID_OPERATION);return NULL;
    }
    ++current->async_sync_fences;
  }else if(!finish_current_commands())return NULL;
  uintptr_t token=next_sync_token++;
  current->sync_tokens[slot]=token;current->sync_serials[slot]=serial;
  return (GLsync)token;
}
GLboolean glIsSync(GLsync sync){return fixed_outside()&&sync_slot(sync)>=0?GL_TRUE:GL_FALSE;}
void glDeleteSync(GLsync sync){
  if(!fixed_outside()||!sync)return;
  int slot=sync_slot(sync);if(slot<0){error(GL_INVALID_VALUE);return;}
  current->sync_tokens[slot]=0;current->sync_serials[slot]=0;
}
static int sync_wait_slot(int slot,uint64_t timeout){
  uint64_t serial=current->sync_serials[slot];
  if(!serial)return 0;
  return current->wait_sync?current->wait_sync(current,serial,timeout):-1;
}
GLenum glClientWaitSync(GLsync sync,GLbitfield flags,GLuint64 timeout){
  if(!fixed_outside())return GL_WAIT_FAILED;
  int slot=sync_slot(sync);
  if(slot<0||(flags&~GL_SYNC_FLUSH_COMMANDS_BIT)){error(GL_INVALID_VALUE);return GL_WAIT_FAILED;}
  int result=sync_wait_slot(slot,timeout);
  if(result<0){error(GL_INVALID_OPERATION);return GL_WAIT_FAILED;}
  return result==0?GL_ALREADY_SIGNALED:result==1?GL_TIMEOUT_EXPIRED:GL_CONDITION_SATISFIED;
}
void glWaitSync(GLsync sync,GLbitfield flags,GLuint64 timeout){
  if(!fixed_outside())return;
  int slot=sync_slot(sync);
  if(slot<0||flags||timeout!=GL_TIMEOUT_IGNORED){error(GL_INVALID_VALUE);return;}
  // A blocking server wait is stronger than required but preserves ordering.
  int result=sync_wait_slot(slot,UINT64_MAX);
  if(result<0||result==1)error(GL_INVALID_OPERATION);
}
void glGetSynciv(GLsync sync,GLenum pname,GLsizei count,GLsizei* length,GLint* values){
  if(!fixed_outside())return;
  if(sync_slot(sync)<0||count<0){error(GL_INVALID_VALUE);return;}
  GLint value;
  switch(pname){
    case GL_OBJECT_TYPE:value=GL_SYNC_FENCE;break;
    case GL_SYNC_CONDITION:value=GL_SYNC_GPU_COMMANDS_COMPLETE;break;
    case GL_SYNC_STATUS:{
      int result=sync_wait_slot(sync_slot(sync),0);
      if(result<0){error(GL_INVALID_OPERATION);return;}
      value=result==1?GL_UNSIGNALED:GL_SIGNALED;break;
    }
    case GL_SYNC_FLAGS:value=0;break;
    default:error(GL_INVALID_ENUM);return;
  }
  if(count && !values){error(GL_INVALID_VALUE);return;}
  if(count)values[0]=value;
  if(length)*length=count?1:0;
}
