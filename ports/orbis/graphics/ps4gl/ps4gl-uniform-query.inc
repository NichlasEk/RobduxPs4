/* Public indices are dense and independent of uniform locations. Compiler
 * helpers (FragCoord transform, atlas dimensions) must never leak into them. */
static int public_uniform(const PS4GLUniform *u){return strncmp(u->name,"ps4gl_",6)!=0;}
static unsigned public_uniform_count(const PS4GLProgram *p){
  unsigned n=0;for(unsigned i=0;i<p->uniform_count;++i)n+=public_uniform(&p->uniforms[i]);return n;
}
static const PS4GLUniform *uniform_at_index(const PS4GLProgram *p,GLuint index){
  for(unsigned i=0;i<p->uniform_count;++i)if(public_uniform(&p->uniforms[i])){if(!index)return &p->uniforms[i];--index;}return NULL;
}
static GLint uniform_name_length(const PS4GLUniform *u){return (GLint)strlen(u->name)+(u->array_length?4:1);}
static GLenum uniform_type(const PS4GLProgram *p,const PS4GLUniform *u){
  if(u->sampler_binding){unsigned bit=1u<<(u->sampler_binding-PS4GL_SAMPLER_BINDING);return p->volume_sampler_mask&bit?GL_SAMPLER_3D:p->cube_sampler_mask&bit?GL_SAMPLER_CUBE:p->rectangle_sampler_mask&bit?GL_SAMPLER_2D_RECT:p->one_dimensional_sampler_mask&bit?GL_SAMPLER_1D:GL_SAMPLER_2D;}
  if(u->integer==2)return GL_BOOL;
  if(u->integer==1)return u->width==1?GL_INT:GL_INT_VEC2+u->width-2;
  if(u->integer==3)return u->width==1?GL_UNSIGNED_INT:GL_UNSIGNED_INT_VEC2+u->width-2;
  return u->width==16?GL_FLOAT_MAT4:u->width==1?GL_FLOAT:GL_FLOAT_VEC2+u->width-2;
}
static PS4GLProgram *uniform_query_program(GLuint name){
  PS4GLProgram *p=program(name);if(!p){error(GL_INVALID_VALUE);return NULL;}
  if(!p->pipeline){error(GL_INVALID_OPERATION);return NULL;}return p;
}
void glGetUniformIndices(GLuint name,GLsizei count,const GLchar* const* names,GLuint *indices){
  if(!current)return;PS4GLProgram *p=uniform_query_program(name);if(!p)return;
  if(count<0||(count&&(!names||!indices))){error(GL_INVALID_VALUE);return;}
  for(GLsizei i=0;i<count;++i)if(!names[i]){error(GL_INVALID_VALUE);return;}
  for(GLsizei i=0;i<count;++i){
    indices[i]=GL_INVALID_INDEX;unsigned index=0;
    for(unsigned j=0;j<p->uniform_count;++j){const PS4GLUniform *u=&p->uniforms[j];if(!public_uniform(u))continue;
      size_t n=strlen(u->name);
      if(!strcmp(names[i],u->name)||(u->array_length&&!strncmp(names[i],u->name,n)&&!strcmp(names[i]+n,"[0]"))){indices[i]=index;break;}++index;
    }
  }
}
void glGetActiveUniformsiv(GLuint name,GLsizei count,const GLuint *indices,GLenum pname,GLint *values){
  if(!current)return;PS4GLProgram *p=uniform_query_program(name);if(!p)return;
  if(count<0||(count&&(!indices||!values))){error(GL_INVALID_VALUE);return;}
  if(pname<GL_UNIFORM_TYPE||pname>GL_UNIFORM_IS_ROW_MAJOR){error(GL_INVALID_ENUM);return;}
  for(GLsizei i=0;i<count;++i)if(!uniform_at_index(p,indices[i])){error(GL_INVALID_VALUE);return;}
  for(GLsizei i=0;i<count;++i){
    const PS4GLUniform *u=uniform_at_index(p,indices[i]);unsigned stage=u->offset[0]>=0?0:1;
    switch(pname){
      case GL_UNIFORM_TYPE:values[i]=uniform_type(p,u);break;
      case GL_UNIFORM_SIZE:values[i]=u->array_length?u->array_length:1;break;
      case GL_UNIFORM_NAME_LENGTH:values[i]=uniform_name_length(u);break;
      case GL_UNIFORM_BLOCK_INDEX:values[i]=u->block?(GLint)u->block-1:-1;break;
      case GL_UNIFORM_OFFSET:values[i]=u->block?u->offset[stage]:-1;break;
      case GL_UNIFORM_ARRAY_STRIDE:values[i]=u->block?(GLint)u->array_stride[stage]:-1;break;
      case GL_UNIFORM_MATRIX_STRIDE:values[i]=u->block?(u->width==16?16:0):-1;break;
      case GL_UNIFORM_IS_ROW_MAJOR:values[i]=0;break;
    }
  }
}
void glGetActiveUniform(GLuint name,GLuint index,GLsizei capacity,GLsizei *length,GLint *size,GLenum *type,GLchar *text){
  if(!current)return;PS4GLProgram *p=uniform_query_program(name);if(!p)return;
  const PS4GLUniform *u=uniform_at_index(p,index);
  if(!u||capacity<0||(capacity&&!text)||!size||!type){error(GL_INVALID_VALUE);return;}
  char full[68];snprintf(full,sizeof(full),"%s%s",u->name,u->array_length?"[0]":"");
  size_t n=capacity?(size_t)capacity-1:0,len=strlen(full);if(n>len)n=len;
  if(capacity){memcpy(text,full,n);text[n]=0;}if(length)*length=n;
  *size=u->array_length?u->array_length:1;*type=uniform_type(p,u);
}
