/* SPDX-License-Identifier: Apache-2.0 */
/* Pointer-bearing ES3 calls that cannot be derived from scalar prototypes. */
static unsigned extension_count(void)
{
    if (!state->extension_list) {
        const char *s=(const char *)glGetString(GL_EXTENSIONS);
        if (!s || !(state->extension_list=strdup(s))) return 0;
        char *save=NULL;
        for (char *word=strtok_r(state->extension_list," ",&save);
             word && state->extension_count<64;word=strtok_r(NULL," ",&save))
            state->extensions[state->extension_count++]=word;
    }
    return state->extension_count;
}
const GLubyte *glGetStringi(GLenum name,GLuint index)
{
    GL_GUARD(NULL);
    if (name!=GL_EXTENSIONS) { fail_gl(GL_INVALID_ENUM); return NULL; }
    if (index>=extension_count()) { fail_gl(GL_INVALID_VALUE); return NULL; }
    return (const GLubyte *)state->extensions[index];
}
void glBindVertexArray(GLuint vao)
{
    GL_GUARD();
    if (!state->vao) state->saved_ebo=state->ebo;
    GLuint ebo=call(VERTEX_BIND,ARGS(vao),NULL,0);
    if (answer.bytes==4) {
        memcpy(&state->vao,output,4);
        state->ebo=ebo;
    }
}
void glDeleteVertexArrays(GLsizei n,const GLuint *v)
{
    GL_GUARD();
    if (n<0 || (unsigned)n>(REGION-sizeof(struct command))/4 || (n && !v)) {
        fail_gl(GL_INVALID_VALUE); return;
    }
    for (int i=0;i<n;i++) if (v[i] && v[i]==state->vao) {
        state->vao=0;
        state->ebo=state->saved_ebo;
    }
    enqueue(VERTEX_DELETE,ARGS(n),v,n*4);
}
void glVertexAttribIPointer(GLuint i,GLint n,GLenum t,GLsizei stride,const void *ptr)
{
    GL_GUARD();
    if (i>=16 || n<1 || n>4 || stride<0) { fail_gl(GL_INVALID_VALUE); return; }
    if (state->vao) {
        if (!state->vbo && ptr) { fail_gl(GL_INVALID_OPERATION); return; }
        enqueue(VERTEX_POINTER,ARGS(i,n,t,0,stride,(uintptr_t)ptr,1),NULL,0);
    } else array(ATTR+i,n,t,2,stride,ptr);
}
void glDrawRangeElements(GLenum mode,GLuint first,GLuint last,GLsizei n,GLenum type,const void *ptr)
{
    GL_GUARD();
    if (last<first) { fail_gl(GL_INVALID_VALUE); return; }
    indexed(mode,n,type,ptr,2,first,last);
}
void glDrawElementsInstanced(GLenum mode,GLsizei n,GLenum type,const void *ptr,GLsizei instances)
{
    GL_GUARD();
    if (instances<0) { fail_gl(GL_INVALID_VALUE); return; }
    indexed(mode,n,type,ptr,1,instances,0);
}
void glInvalidateSubFramebuffer(GLenum t,GLsizei n,const GLenum *v,GLint x,GLint y,GLsizei w,GLsizei h)
{
    GL_GUARD();
    if (n<0 || (unsigned)n>(REGION-sizeof(struct command))/4) { fail_gl(GL_INVALID_VALUE); return; }
    enqueue(ES3_INVALIDATE,ARGS(t,n,x,y,w,h),v,n*4);
}

/* Mapping pointers remain local. Explicit flushes publish exactly the
 * supplied range, other writes become visible at unmap. */
static GLuint bound(GLenum t)
{
    GLenum key;
    switch (t) {
    case GL_ELEMENT_ARRAY_BUFFER: case GL_ARRAY_BUFFER: return buffer_name(t);
    case GL_PIXEL_PACK_BUFFER: return state->pbo_out;
    case GL_PIXEL_UNPACK_BUFFER: return state->pbo_in;
    case GL_COPY_READ_BUFFER: case GL_COPY_WRITE_BUFFER: key=t; break;
    case GL_UNIFORM_BUFFER: key=GL_UNIFORM_BUFFER_BINDING; break;
    case GL_TRANSFORM_FEEDBACK_BUFFER: key=GL_TRANSFORM_FEEDBACK_BUFFER_BINDING; break;
    default: fail_gl(GL_INVALID_ENUM); return 0;
    }
    GLint id=0;
    glGetIntegerv(key,&id);
    return id;
}
static struct mapping **map_for(GLuint id)
{
    struct mapping **p=&state->maps;
    while (*p && (*p)->buffer!=id) p=&(*p)->next;
    return p;
}
void *glMapBufferRange(GLenum t,GLintptr off,GLsizeiptr n,GLbitfield flags)
{
    GL_GUARD(NULL);
    GLuint id=bound(t);
    if (off<0 || n<=0 || (unsigned)n>REGION-sizeof(struct command)) {
        fail_gl(GL_INVALID_VALUE); return NULL;
    }
    if (!id || *map_for(id)) { fail_gl(GL_INVALID_OPERATION); return NULL; }
    struct mapping *m=calloc(1,sizeof(*m)+n);
    if (!m) { fail_gl(GL_OUT_OF_MEMORY); return NULL; }
    if (!call(MAP_RANGE,ARGS(t,off,n,flags),NULL,0)) { free(m); return NULL; }
    *m=(struct mapping){state->maps,id,n,flags};
    state->maps=m;
    if (answer.bytes==(unsigned)n) memcpy(m->data,output,n);
    return m->data;
}
void glGetBufferPointerv(GLenum t,GLenum key,void **v)
{
    GL_GUARD();
    if (key!=GL_BUFFER_MAP_POINTER) { fail_gl(GL_INVALID_ENUM); return; }
    struct mapping *m=*map_for(bound(t));
    *v=m ? m->data : NULL;
}
void glFlushMappedBufferRange(GLenum t,GLintptr offset,GLsizeiptr n)
{
    GL_GUARD();
    struct mapping *m=*map_for(bound(t));
    if (!m || !(m->flags&GL_MAP_FLUSH_EXPLICIT_BIT)) { fail_gl(GL_INVALID_OPERATION); return; }
    if (n<0 || offset<0 || offset>m->size-n) { fail_gl(GL_INVALID_VALUE); return; }
    enqueue(MAP_WRITE,ARGS(t,offset),m->data+offset,n);
}
GLboolean glUnmapBuffer(GLenum t)
{
    GL_GUARD(GL_FALSE);
    struct mapping **p=map_for(bound(t)), *m=*p;
    if (!m) { fail_gl(GL_INVALID_OPERATION); return GL_FALSE; }
    int write=(m->flags&GL_MAP_WRITE_BIT) && !(m->flags&GL_MAP_FLUSH_EXPLICIT_BIT);
    GLboolean ok=call(MAP_END,ARGS(t,0),m->data,write ? m->size : 0);
    if (m->flags&GL_MAP_WRITE_BIT) discard_indices(m->buffer);
    *p=m->next;
    free(m);
    return ok;
}

/* A sync token is an index, never a Mesa handle or an ARM64 address. */
GLsync glFenceSync(GLenum condition,GLbitfield flags)
{
    GL_GUARD(NULL);
    return (GLsync)(uintptr_t)call(SYNC_CREATE,ARGS(condition,flags),NULL,0);
}
GLboolean glIsSync(GLsync s)
{
    GL_GUARD(0);
    return call(SYNC_COMMAND,ARGS((uintptr_t)s,0),NULL,0);
}
void glDeleteSync(GLsync s)
{
    GL_GUARD();
    enqueue(SYNC_COMMAND,ARGS((uintptr_t)s,1),NULL,0);
}
GLenum glClientWaitSync(GLsync s,GLbitfield flags,GLuint64 timeout)
{
    GL_GUARD(GL_WAIT_FAILED);
    return call(SYNC_COMMAND,ARGS((uintptr_t)s,2,flags,(uint32_t)timeout,timeout>>32),NULL,0);
}
void glWaitSync(GLsync s,GLbitfield flags,GLuint64 timeout)
{
    GL_GUARD();
    enqueue(SYNC_COMMAND,ARGS((uintptr_t)s,3,flags,(uint32_t)timeout,timeout>>32),NULL,0);
}
void glGetSynciv(GLsync s,GLenum name,GLsizei n,GLsizei *length,GLint *values)
{
    GL_GUARD();
    if (n<0) { fail_gl(GL_INVALID_VALUE); return; }
    call(SYNC_COMMAND,ARGS((uintptr_t)s,4,name,n),NULL,0);
    if (length) *length=answer.bytes/4;
    if (answer.bytes==4 && n) memcpy(values,output,4);
}

static void names(GLuint p,GLsizei n,const GLchar *const *names,GLenum mode,GLuint *indices)
{
    if (n<0 || n>4096 || (n && !names)) { fail_gl(GL_INVALID_VALUE); return; }
    size_t total=0;
    for (int i=0;i<n;i++) {
        if (!names[i] || strlen(names[i])>=REGION-sizeof(struct command)-total) {
            fail_gl(GL_INVALID_VALUE); return;
        }
        total+=strlen(names[i])+1;
    }
    char *s=malloc(total+1);
    if (!s) { fail_gl(GL_OUT_OF_MEMORY); return; }
    size_t off=0;
    for (int i=0;i<n;i++) {
        size_t len=strlen(names[i])+1;
        memcpy(s+off,names[i],len);
        off+=len;
    }
    if (indices) {
        call(UNIFORM_IDS,ARGS(p,n),s,total);
        if (answer.bytes==4u*n) memcpy(indices,output,answer.bytes);
    } else enqueue(VARYINGS,ARGS(p,n,mode),s,total);
    free(s);
}
void glTransformFeedbackVaryings(GLuint p,GLsizei n,const GLchar *const *v,GLenum mode)
{
    GL_GUARD();
    names(p,n,v,mode,NULL);
}
void glGetUniformIndices(GLuint p,GLsizei n,const GLchar *const *v,GLuint *ids)
{
    GL_GUARD();
    names(p,n,v,0,ids);
}
void glGetActiveUniformsiv(GLuint p,GLsizei n,const GLuint *ids,GLenum key,GLint *params)
{
    GL_GUARD();
    if (n<0 || n>4096) { fail_gl(GL_INVALID_VALUE); return; }
    call(UNIFORM_INFO,ARGS(p,n,key),ids,4*n);
    if (answer.bytes==4u*n && n) memcpy(params,output,answer.bytes);
}
void glGetActiveUniformBlockiv(GLuint p,GLuint i,GLenum key,GLint *params)
{
    GL_GUARD();
    call(BLOCK_INFO,ARGS(p,i,key),NULL,0);
    if (answer.bytes) memcpy(params,output,answer.bytes);
}
void glGetActiveUniformBlockName(GLuint p,GLuint i,GLsizei n,GLsizei *len,GLchar *str)
{
    GL_GUARD();
    if (n<0 || (unsigned)n>REGION) { fail_gl(GL_INVALID_VALUE); return; }
    call(GET_LOG,ARGS(3,p,n,i),NULL,0);
    if (len) *len=answer.value;
    if (n && answer.bytes<=(unsigned)n) memcpy(str,output,answer.bytes);
}
void glGetTransformFeedbackVarying(GLuint p,GLuint i,GLsizei n,GLsizei *len,
                                   GLsizei *size,GLenum *type,GLchar *str)
{
    GL_GUARD();
    active(p,i,n,len,size,type,str,2);
}
GLint glGetFragDataLocation(GLuint p,const GLchar *str)
{
    GL_GUARD(-1);
    return call(GET_LOCATION,ARGS(p,2),str,strlen(str)+1);
}
GLuint glGetUniformBlockIndex(GLuint p,const GLchar *str)
{
    GL_GUARD(GL_INVALID_INDEX);
    return call(GET_LOCATION,ARGS(p,3),str,strlen(str)+1);
}
void glGetUniformuiv(GLuint p,GLint location,GLuint *data)
{
    GL_GUARD();
    uniform_value(p,location,data,2);
}
void glProgramBinary(GLuint p,GLenum format,const void *binary,GLsizei n)
{
    GL_GUARD();
    if (n<0) { fail_gl(GL_INVALID_VALUE); return; }
    enqueue(PROGRAM_BINARY,ARGS(p,n,1,format),binary,n);
}
void glGetProgramBinary(GLuint p,GLsizei n,GLsizei *len,GLenum *format,void *data)
{
    GL_GUARD();
    if (n<0 || (unsigned)n>REGION) { fail_gl(GL_INVALID_VALUE); return; }
    call(PROGRAM_BINARY,ARGS(p,n,0),NULL,0);
    if (len) *len=answer.bytes;
    if (format) *format=answer.value;
    if (answer.bytes && answer.bytes<=(unsigned)n) memcpy(data,output,answer.bytes);
}

/* Keep the pointer or PBO offset in word 11. A compressed transfer
 * carries its byte count instead of an element type. */
static void volume(uint32_t *args,const void *p)
{
    unsigned mode=args[10];
    if (state->pbo_in) {
        args[10]|=4;
        args[11]=(uintptr_t)p;
        enqueue(TEX_VOLUME,args,NULL,0);
        return;
    }
    unsigned size=(mode&2) ? args[9] : span(&state->input,args[5],args[6],args[7],
                                             args[8],args[9],state->unpack,1);
    if (size==UINT32_MAX || ((mode&1) && size && !p)) { fail_gl(GL_INVALID_VALUE); return; }
    args[11]=state->unpack;
    enqueue(TEX_VOLUME,args,p,p ? size : 0);
}
void glTexImage3D(GLenum t,GLint level,GLint internal,GLsizei w,GLsizei h,GLsizei d,
                  GLint border,GLenum f,GLenum type,const void *p)
{
    GL_GUARD();
    volume(ARGS(t,level,internal,border,0,w,h,d,f,type,0),p);
}
void glTexSubImage3D(GLenum t,GLint level,GLint x,GLint y,GLint z,GLsizei w,GLsizei h,GLsizei d,
                     GLenum f,GLenum type,const void *p)
{
    GL_GUARD();
    volume(ARGS(t,level,x,y,z,w,h,d,f,type,1),p);
}
void glCompressedTexImage3D(GLenum t,GLint level,GLenum internal,GLsizei w,GLsizei h,GLsizei d,
                            GLint border,GLsizei bytes,const void *p)
{
    GL_GUARD();
    volume(ARGS(t,level,internal,border,0,w,h,d,0,bytes,2),p);
}
void glCompressedTexSubImage3D(GLenum t,GLint level,GLint x,GLint y,GLint z,GLsizei w,GLsizei h,
                               GLsizei d,GLenum f,GLsizei bytes,const void *p)
{
    GL_GUARD();
    volume(ARGS(t,level,x,y,z,w,h,d,f,bytes,3),p);
}
