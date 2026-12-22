/* SPDX-License-Identifier: Apache-2.0 */
#include <EGL/egl.h>
#include <GLES/gl.h>
#include <GLES3/gl3.h>
#include <stdlib.h>
#include <stdio.h>
#include "wire.h"
#include "ops.h"
#include "formats.h"

static GLsync syncs[SLOTS];
void reset_syncs(void) { memset(syncs,0,sizeof(syncs)); }
static int vertex_array(const uint32_t *a, const void *data, uint32_t bytes)
{
    /* Preserve each snapshot even when a large draw spans multiple batches.
     * The client resends every enabled descriptor on the next draw. */
    static void *arrays[28];
    unsigned slot = a[0];
    if (slot >= 28 || a[1] > 4 || !a[1] || a[8] >= 8) return 0;
    const void *ptr;
    if (a[5]) {
        if (bytes) return 0;
        ptr = (const void *)(uintptr_t)a[6];
    } else {
        if (!bytes) return 0;
        void *next = realloc(arrays[slot], bytes);
        if (!next) return 0;
        arrays[slot] = next;
        memcpy(next, data, bytes);
        ptr = next;
    }
    glBindBuffer(GL_ARRAY_BUFFER, a[5]);
    if (slot == 0) glVertexPointer(a[1],a[2],a[4],ptr);
    else if (slot == 1) glNormalPointer(a[2],a[4],ptr);
    else if (slot == 2) glColorPointer(a[1],a[2],a[4],ptr);
    else if (slot == 27) glPointSizePointerOES(a[2],a[4],ptr);
    else if (slot < 11) {
        glClientActiveTexture(GL_TEXTURE0+slot-3);
        glTexCoordPointer(a[1],a[2],a[4],ptr);
        glClientActiveTexture(GL_TEXTURE0+a[8]);
    } else if (a[3]==2) glVertexAttribIPointer(slot-11,a[1],a[2],a[4],ptr);
    else glVertexAttribPointer(slot-11,a[1],a[2],a[3],a[4],ptr);
    glBindBuffer(GL_ARRAY_BUFFER, a[7]);
    return 1;
}

/* GLES queries return a single array element. Determine its actual size
 * before copying any bytes back to the client's output pointer. */
static unsigned uniform_size(GLuint program, GLint location)
{
    GLint count=0, cap=0;
    if (location<0) return 0;
    glGetProgramiv(program,GL_ACTIVE_UNIFORMS,&count);
    glGetProgramiv(program,GL_ACTIVE_UNIFORM_MAX_LENGTH,&cap);
    if (cap<=0 || cap>65536) return 0;
    char *s=malloc(cap+16);
    if (!s) return 0;
    unsigned result=0;
    for (GLint i=0; i<count && !result; ++i) {
        GLsizei len=0;
        GLenum type=0;
        GLint n=0;
        glGetActiveUniform(program,i,cap,&len,&n,&type,s);
        char *suffix=strstr(s,"[0]");
        for (int j=0; j<n; ++j) {
            if (j && suffix) snprintf(suffix,cap+16-(suffix-s),"[%d]",j);
            if (glGetUniformLocation(program,s)!=location) continue;
            switch (type) {
            case GL_FLOAT_MAT2x3: case GL_FLOAT_MAT3x2: result=6; break;
            case GL_FLOAT_MAT2x4: case GL_FLOAT_MAT4x2: result=8; break;
            case GL_FLOAT_MAT3x4: case GL_FLOAT_MAT4x3: result=12; break;
            case GL_UNSIGNED_INT_VEC2: case GL_BOOL_VEC2: case GL_FLOAT_VEC2: case GL_INT_VEC2: result=2; break;
            case GL_UNSIGNED_INT_VEC3: case GL_BOOL_VEC3: case GL_FLOAT_VEC3: case GL_INT_VEC3: result=3; break;
            case GL_UNSIGNED_INT_VEC4: case GL_BOOL_VEC4: case GL_FLOAT_VEC4: case GL_INT_VEC4:
            case GL_FLOAT_MAT2: result=4; break;
            case GL_FLOAT_MAT3: result=9; break;
            case GL_FLOAT_MAT4: result=16; break;
            default: result=1; break;
            }
            break;
        }
    }
    free(s);
    return result*4;
}

static unsigned worker_count(GLenum p)
{
    unsigned result=query_count(p);
    if (result) return result;
    GLint n=0;
    glGetIntegerv(p==0x86a3 ? 0x86a2 : p==0x8df8 ? 0x8df9 : 0x87fe,&n);
    return n>0 && n<4096 ? (unsigned)n : 0;
}
extern int es3_context(void);
extern int native_read_surface(void);

/* The Mesa surfaceless visual can be BGRA while our imported gralloc
 * storage is DRM_FORMAT_ABGR8888. In that case request native byte order
 * for RGBA. Keep offscreen surfaces, FBOs and RGB565 on Mesa's path. */
static GLenum read_format(GLenum format,GLenum type)
{
    const GLenum bgra=0x80e1;
    if (!native_read_surface() || type!=GL_UNSIGNED_BYTE ||
        (format!=GL_RGBA && format!=bgra)) return format;
    GLint fb=0,red=0;
    glGetIntegerv(es3_context() ? GL_READ_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING,&fb);
    if (fb) return format;
    glGetIntegerv(GL_RED_BITS,&red);
    // RGBX reports RGBA as its preferred read format even though the
    // Mesa 25.0.7 visual is BGRX. Both 8888 and 8880 imports use AB24.
    if (red==8) return format==GL_RGBA ? bgra : GL_RGBA;
    return format;
}
static int has_buffer(GLenum binding)
{
    GLint value=0;
    glGetIntegerv(binding,&value);
    return value!=0;
}
static uint32_t pixel_span(int pack,int w,int h,int d,GLenum format,GLenum type,unsigned alignment,int volume)
{
    if (!es3_context()) return image_bytes(w,h,format,type,alignment);
    struct pixel_store p={0};
    glGetIntegerv(pack ? GL_PACK_ROW_LENGTH : GL_UNPACK_ROW_LENGTH,(GLint *)&p.row);
    glGetIntegerv(pack ? GL_PACK_SKIP_PIXELS : GL_UNPACK_SKIP_PIXELS,(GLint *)&p.x);
    glGetIntegerv(pack ? GL_PACK_SKIP_ROWS : GL_UNPACK_SKIP_ROWS,(GLint *)&p.y);
    if (volume) {
        glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT,(GLint *)&p.height);
        glGetIntegerv(GL_UNPACK_SKIP_IMAGES,(GLint *)&p.z);
    }
    return span(&p,w,h,d,format,type,alignment,volume);
}
int graphics(const struct command *cmd, const uint8_t *data, uint8_t *out, struct answer *r)
{
    const uint32_t *a = cmd->a;
    uint32_t size = cmd->bytes;
    switch (cmd->op) {
#include "decode.inc"
#include "es3-worker.inc"
    case DISCARD: {
        void (*discard)(GLenum,GLsizei,const GLenum *)=(void *)eglGetProcAddress("glDiscardFramebufferEXT");
        if ((uint64_t)a[1]*4!=size || !discard) return 0;
        discard(a[0],a[1],(const GLenum *)data);
        break;
    }
    case GET_VALUES: r->value = glGetError(); break;
    case GL_STRING: {
        const char *s = (const char *)glGetString(a[0]);
        if (s && strlen(s) < REGION) {
            r->bytes = strlen(s)+1;
            memcpy(out, s, r->bytes);
            r->value = 1;
        }
        break;
    }
    case ARRAY: return vertex_array(a, data, size);
    case DRAW: glDrawArrays(a[0],a[1],a[2]); break;
    case INDEXED: {
        if (!a[3] && (uint64_t)a[1]*(a[2] == GL_UNSIGNED_BYTE ? 1 : a[2]==GL_UNSIGNED_SHORT ? 2 : 4) != size) return 0;
        GLint ebo=0;
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&ebo);
        if (!!ebo!=!!a[3]) return 0;
        const void *ptr=ebo ? (const void *)(uintptr_t)a[4] : data;
        if (a[5]==1) glDrawElementsInstanced(a[0],a[1],a[2],ptr,a[6]);
        else if (a[5]==2) glDrawRangeElements(a[0],a[6],a[7],a[1],a[2],ptr);
        else glDrawElements(a[0],a[1],a[2],ptr);
        break;
    }
    case BUFFER:
        if ((size || a[3]) && size != a[1]) return 0;
        if (a[3]) glBufferSubData(a[0],a[2],a[1],data);
        else glBufferData(a[0],a[1],size ? data : NULL,a[2]);
        break;
    case UPLOAD: {
        if (a[10] && !has_buffer(GL_PIXEL_UNPACK_BUFFER_BINDING)) return 0;
        if (!a[10] && (size || a[8]) && size!=pixel_span(0,a[3],a[4],1,a[6],a[7],a[9],0)) return 0;
        const void *ptr=a[10] ? (const void *)(uintptr_t)a[11] : size ? data : NULL;
        if (a[8]) glTexSubImage2D(a[0],a[1],a[2],a[5],a[3],a[4],a[6],a[7],ptr);
        else glTexImage2D(a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],ptr);
        break;
    }
    case READ_PIXELS:
        if (a[7]) {
            if (!has_buffer(GL_PIXEL_PACK_BUFFER_BINDING)) return 0;
            glReadPixels(a[0],a[1],a[2],a[3],read_format(a[4],a[5]),a[5],(void *)(uintptr_t)a[8]);
            break;
        }
        r->bytes = pixel_span(1,a[2],a[3],1,a[4],a[5],a[6],0);
        if (r->bytes > REGION) return 0;
        glReadPixels(a[0],a[1],a[2],a[3],read_format(a[4],a[5]),a[5],out);
        break;
    case SHADER: {
        const char *s = (const char *)data;
        GLint length = size;
        glShaderSource(a[0],1,&s,&length);
        break;
    }
    case GET_LOG: {
        GLsizei len = 0;
        if (a[2] > REGION) return 0;
        if (!a[0]) glGetProgramInfoLog(a[1],a[2],&len,(char *)out);
        else if (a[0]==1) glGetShaderInfoLog(a[1],a[2],&len,(char *)out);
        else if (a[0]==3) glGetActiveUniformBlockName(a[1],a[3],a[2],&len,(char *)out);
        else glGetShaderSource(a[1],a[2],&len,(char *)out);
        r->value = len;
        r->bytes = a[2] ? len+1 : 0;
        break;
    }
    case ACTIVE: {
        GLsizei len=0;
        if (a[2]>REGION-8) return 0;
        if (a[3]==2) glGetTransformFeedbackVarying(a[0],a[1],a[2],&len,(GLsizei *)out,(GLenum *)(out+4),(char *)out+8);
        else if (a[3]) glGetActiveUniform(a[0],a[1],a[2],&len,(GLint *)out,(GLenum *)(out+4),(char *)out+8);
        else glGetActiveAttrib(a[0],a[1],a[2],&len,(GLint *)out,(GLenum *)(out+4),(char *)out+8);
        r->value=len;
        r->bytes=8+(a[2] ? len+1 : 0);
        break;
    }
    case ATTACHED: {
        GLsizei count=0;
        if (a[1]>REGION/4) return 0;
        glGetAttachedShaders(a[0],a[1],&count,(GLuint *)out);
        r->bytes=count*4;
        break;
    }
    case PRECISION:
        glGetShaderPrecisionFormat(a[0],a[1],(GLint *)out,(GLint *)(out+8));
        r->bytes=12;
        break;
    case GET_UNIFORM:
        r->bytes=uniform_size(a[0],a[1]);
        if (a[2]==2) glGetUniformuiv(a[0],a[1],(GLuint *)out);
        else if (a[2]) glGetUniformfv(a[0],a[1],(GLfloat *)out);
        else glGetUniformiv(a[0],a[1],(GLint *)out);
        break;
    case BINARY:
        if (4ULL*a[0]+a[2]!=size) return 0;
        glShaderBinary(a[0],(const GLuint *)data,a[1],data+4*a[0],a[2]);
        break;
    case ATTRIBUTE:
    case GET_LOCATION:
        if (!size || data[size-1]) return 0;
        if (cmd->op == ATTRIBUTE) glBindAttribLocation(a[0],a[1],(const char *)data);
        else if (a[1]==2) r->value=glGetFragDataLocation(a[0],(const char *)data);
        else if (a[1]==3) r->value=glGetUniformBlockIndex(a[0],(const char *)data);
        else if (a[1]) r->value = glGetUniformLocation(a[0],(const char *)data);
        else r->value = glGetAttribLocation(a[0],(const char *)data);
        break;
    default: return 0;
    }
    return 1;
}
