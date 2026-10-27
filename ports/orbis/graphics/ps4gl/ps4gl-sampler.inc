/* Bounded sampler objects. Draws copy effective state into native snapshots;
 * the texture object itself is never modified by a sampler binding. */
GLboolean glIsSampler(GLuint name){
  return current && name && name<=PS4GL_SAMPLER_OBJECTS && current->samplers[name-1].live;
}
void glGenSamplers(GLsizei count,GLuint *names){
  if(!current)return;
  if(count<0 || (count&&!names)){error(GL_INVALID_VALUE);return;}
  unsigned available=0;
  for(unsigned i=0;i<PS4GL_SAMPLER_OBJECTS;++i)available+=!current->samplers[i].live;
  if((unsigned)count>available){error(GL_OUT_OF_MEMORY);return;}
  for(unsigned i=0,n=0;n<(unsigned)count;++i)if(!current->samplers[i].live){
    current->samplers[i].live=GL_TRUE;
    current->samplers[i].min_filter=GL_NEAREST_MIPMAP_LINEAR;
    current->samplers[i].mag_filter=GL_LINEAR;
    current->samplers[i].wrap_s=current->samplers[i].wrap_t=current->samplers[i].wrap_r=GL_REPEAT;
    names[n++]=i+1;
  }
}
void glDeleteSamplers(GLsizei count,const GLuint *names){
  if(!current)return;
  if(count<0 || (count&&!names)){error(GL_INVALID_VALUE);return;}
  for(GLsizei i=0;i<count;++i)if(glIsSampler(names[i])){
    for(unsigned u=0;u<PS4GL_TEXTURE_UNITS;++u)if(current->sampler_bindings[u]==names[i])current->sampler_bindings[u]=0;
    memset(&current->samplers[names[i]-1],0,sizeof(current->samplers[0]));
  }
}
void glBindSampler(GLuint unit,GLuint name){
  if(!current)return;
  if(unit>=PS4GL_TEXTURE_UNITS){error(GL_INVALID_VALUE);return;}
  if(name&&!glIsSampler(name)){error(GL_INVALID_OPERATION);return;}
  current->sampler_bindings[unit]=name;
}
static GLenum *sampler_parameter(GLuint name,GLenum pname){
  if(!current)return NULL;
  if(!glIsSampler(name)){error(GL_INVALID_OPERATION);return NULL;}
  switch(pname){
  case GL_TEXTURE_MIN_FILTER:return &current->samplers[name-1].min_filter;
  case GL_TEXTURE_MAG_FILTER:return &current->samplers[name-1].mag_filter;
  case GL_TEXTURE_WRAP_S:return &current->samplers[name-1].wrap_s;
  case GL_TEXTURE_WRAP_T:return &current->samplers[name-1].wrap_t;
  case GL_TEXTURE_WRAP_R:return &current->samplers[name-1].wrap_r;
  default:error(GL_INVALID_ENUM);return NULL;
  }
}
void glSamplerParameteri(GLuint name,GLenum pname,GLint value){
  GLenum *p=sampler_parameter(name,pname);if(!p)return;
  int valid=pname==GL_TEXTURE_MIN_FILTER ? value==GL_NEAREST || value==GL_LINEAR || (value>=GL_NEAREST_MIPMAP_NEAREST && value<=GL_LINEAR_MIPMAP_LINEAR) :
    pname==GL_TEXTURE_MAG_FILTER ? value==GL_NEAREST || value==GL_LINEAR : value==GL_REPEAT || value==GL_CLAMP_TO_EDGE;
  if(!valid){error(GL_INVALID_ENUM);return;}*p=(GLenum)value;
}
void glSamplerParameterf(GLuint name,GLenum pname,GLfloat value){
  /* Supported parameters are enums. Avoid undefined NaN/out-of-range casts. */
  if(!(value>=0 && value<=65535)){if(current)error(GL_INVALID_ENUM);return;}
  glSamplerParameteri(name,pname,(GLint)(value+0.5f));
}
void glSamplerParameteriv(GLuint name,GLenum pname,const GLint *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}glSamplerParameteri(name,pname,*value);
}
void glSamplerParameterfv(GLuint name,GLenum pname,const GLfloat *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}glSamplerParameterf(name,pname,*value);
}
void glGetSamplerParameteriv(GLuint name,GLenum pname,GLint *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}
  GLenum *p=sampler_parameter(name,pname);if(p)*value=(GLint)*p;
}
void glGetSamplerParameterfv(GLuint name,GLenum pname,GLfloat *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}
  GLenum *p=sampler_parameter(name,pname);if(p)*value=(GLfloat)*p;
}
