/* Expose the linked backend's bounded uniform metadata through the GLES ABI.
 * Translator-private uniforms must not appear in the client's enumeration. */
#define GL_ACTIVE_UNIFORMS 0x8B86
#define GL_ACTIVE_UNIFORM_MAX_LENGTH 0x8B87
static void reflection_error(GLenum error) {
    if (context && !context->error) context->error = error;
}
static PS4GLProgram* reflection_program(GLuint name) {
    if (!context) return NULL;
    if (name && name <= PS4GL_MAX_PROGRAMS) {
        PS4GLProgram* p = &context->programs[name-1];
        if ((p->pipeline || p->allocated) && !p->retired) return p;
    }
    reflection_error(glIsShader(name) ? GL_INVALID_OPERATION : GL_INVALID_VALUE);
    return NULL;
}
static int public_uniform(const PS4GLUniform* u) {
    return strcmp(u->name,"ps4gl_fragcoord_y") &&
        strncmp(u->name,"ps4gl_cube_size",15) && strncmp(u->name,"ps4gl_rect_size",15);
}
static size_t uniform_name(const PS4GLUniform* u, char name[68]) {
    size_t n = strlen(u->name);
    memcpy(name,u->name,n);
    if (u->array_length) { memcpy(name+n,"[0]",3); n += 3; }
    name[n] = 0;
    return n;
}
static void get_program(GLuint program, GLenum pname, GLint* value) {
    if (pname != GL_ACTIVE_UNIFORMS && pname != GL_ACTIVE_UNIFORM_MAX_LENGTH) {
        glGetProgramiv(program,pname,value); return;
    }
    PS4GLProgram* p = reflection_program(program);
    if (!p) return;
    if (!value) { reflection_error(GL_INVALID_VALUE); return; }
    GLint count = 0, longest = 0;
    for (unsigned i=0;i<p->uniform_count;++i) if (public_uniform(&p->uniforms[i])) {
        char name[68]; GLint n = (GLint)uniform_name(&p->uniforms[i],name)+1;
        ++count; if (n > longest) longest = n;
    }
    *value = pname == GL_ACTIVE_UNIFORMS ? count : longest;
}
static void get_active_uniform(GLuint program, GLuint index, GLsizei capacity,
                               GLsizei* length, GLint* size, GLenum* type, char* name) {
    PS4GLProgram* p = reflection_program(program);
    if (!p) return;
    if (capacity < 0) { reflection_error(GL_INVALID_VALUE); return; }
    const PS4GLUniform* u = NULL;
    for (unsigned i=0;i<p->uniform_count;++i) if (public_uniform(&p->uniforms[i])) {
        if (!index) { u = &p->uniforms[i]; break; }
        --index;
    }
    if (!u) { reflection_error(GL_INVALID_VALUE); return; }
    GLenum kind;
    if (u->sampler_binding) {
        unsigned bit = 1u << (u->sampler_binding-2);
        kind = p->cube_sampler_mask & bit ? 0x8B60 : 0x8B5E; /* cube / 2D */
    } else if (u->integer) kind = u->integer == 2 ? 0x8B56 : 0x1404; /* bool / int */
    else if (u->width == 16) kind = 0x8B5C; /* mat4 */
    else kind = u->width == 1 ? GL_FLOAT : 0x8B50 + u->width-2; /* vec2..4 */
    char full[68]; size_t n = uniform_name(u,full);
    size_t copied = capacity > 0 ? (n < (size_t)capacity-1 ? n : (size_t)capacity-1) : 0;
    if (capacity > 0) { memcpy(name,full,copied); name[copied] = 0; }
    if (length) *length = (GLsizei)copied;
    *size = u->array_length ? (GLint)u->array_length : 1;
    *type = kind;
}
