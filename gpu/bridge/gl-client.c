/* SPDX-License-Identifier: Apache-2.0 */
#include <GLES/gl.h>
#include <GLES3/gl3.h>
#include <stdlib.h>
#include "transport.h"
#include "guard.h"
#include "ops.h"
#include "formats.h"

enum { POSITION=0, NORMAL=1, COLOR=2, TEX=3, ATTR=11, POINT=ATTR+16, LIMIT=POINT+1 };
struct array {
    const void *ptr;
    unsigned size, type, normalized, stride, buffer, enabled;
};
/* A draw can mix a GL element buffer with application-memory vertices.
 * Keep the uploaded indices so the client copies only the referenced span.
 * Bound all mirrors together to the existing command payload budget. */
struct elements {
    struct elements *next;
    unsigned buffer, size, valid;
    uint8_t bytes[];
};
struct mapping {
    struct mapping *next;
    GLuint buffer;
    GLsizei size;
    GLbitfield flags;
    uint8_t data[];
};
struct client {
    struct mapping *maps;
    unsigned vao, saved_ebo, pbo_in, pbo_out;
    struct pixel_store input, output;
    char *extension_list;
    const char *extensions[64];
    unsigned extension_count;
    struct elements *indices;
    unsigned mirrored;
    struct array array[LIMIT];
    unsigned vbo, ebo, unit, pack, unpack, error, transport_error;
    char *strings[5];
    struct { GLenum name; GLint value; } limits[16];
};
static struct client states[SLOTS], *state = states;
void select_state(unsigned id)
{
    state = &states[id];
    if (!state->pack) state->pack = state->unpack = 4;
}
void drop_state(unsigned id)
{
    for (unsigned i=0; i<5; ++i) free(states[id].strings[i]);
    free(states[id].extension_list);
    while (states[id].maps) {
        struct mapping *m=states[id].maps;
        states[id].maps=m->next;
        free(m);
    }
    while (states[id].indices) {
        struct elements *v=states[id].indices;
        states[id].indices=v->next;
        free(v);
    }
    memset(&states[id], 0, sizeof(struct client));
}
static void fail_gl(GLenum e) { if (!state->error) state->error = e; }
static void enqueue(uint32_t op, const uint32_t *a, const void *p, size_t size)
{
    if (!queue(op,a,p,size)) fail_gl(GL_OUT_OF_MEMORY);
}
static void binding(GLenum target, GLuint id)
{
    if (target==GL_PIXEL_UNPACK_BUFFER) state->pbo_in=id;
    if (target==GL_PIXEL_PACK_BUFFER) state->pbo_out=id;
    if (target == GL_ARRAY_BUFFER) state->vbo = id;
    if (target == GL_ELEMENT_ARRAY_BUFFER) state->ebo = id;
}
static struct elements **find_indices(unsigned id)
{
    struct elements **it=&state->indices;
    while (*it && (*it)->buffer!=id) it=&(*it)->next;
    return it;
}
static void discard_indices(unsigned id)
{
    struct elements **it=find_indices(id);
    struct elements *v=*it;
    if (v) {
        *it=v->next;
        state->mirrored-=sizeof(*v)+v->size;
        free(v);
    }
}
static struct mapping **map_for(GLuint id);
static void deleted_buffers(int count, const GLuint *names)
{
    for (int i=0;i<count;++i) {
        unsigned id=names[i];
        if (!id) continue;
        discard_indices(id);
        struct mapping **link=map_for(id);
        if (*link) {
            struct mapping *m=*link;
            *link=m->next;
            free(m);
        }
        if (state->pbo_in==id) state->pbo_in=0;
        if (state->pbo_out==id) state->pbo_out=0;
        if (state->saved_ebo==id) state->saved_ebo=0;
        if (state->ebo==id) state->ebo=0;
        if (state->vbo==id) state->vbo=0;
    }
}
static unsigned buffer_name(GLenum target)
{
    return target==GL_ELEMENT_ARRAY_BUFFER ? state->ebo :
           target==GL_ARRAY_BUFFER ? state->vbo : 0;
}
static void alignment(GLenum name, GLint value)
{
    if (value>=0) switch (name) {
    case GL_PACK_ROW_LENGTH: state->output.row=value; break;
    case GL_PACK_SKIP_ROWS: state->output.y=value; break;
    case GL_PACK_SKIP_PIXELS: state->output.x=value; break;
    case GL_UNPACK_ROW_LENGTH: state->input.row=value; break;
    case GL_UNPACK_SKIP_ROWS: state->input.y=value; break;
    case GL_UNPACK_SKIP_PIXELS: state->input.x=value; break;
    case GL_UNPACK_IMAGE_HEIGHT: state->input.height=value; break;
    case GL_UNPACK_SKIP_IMAGES: state->input.z=value; break;
    }
    if (value != 1 && value != 2 && value != 4 && value != 8) return;
    if (name == GL_PACK_ALIGNMENT) state->pack = value;
    if (name == GL_UNPACK_ALIGNMENT) state->unpack = value;
}
static void client_unit(GLenum texture)
{
    if (texture-GL_TEXTURE0 < 8) state->unit = texture-GL_TEXTURE0;
}
static void enable_attrib(GLuint idx, int on)
{
    if (!state->vao && idx < 16) state->array[ATTR+idx].enabled = on;
}
static void enable_array(GLenum which, int on)
{
    switch (which) {
    case GL_POINT_SIZE_ARRAY_OES: state->array[POINT].enabled = on; break;
    case GL_VERTEX_ARRAY: state->array[POSITION].enabled = on; break;
    case GL_NORMAL_ARRAY: state->array[NORMAL].enabled = on; break;
    case GL_COLOR_ARRAY: state->array[COLOR].enabled = on; break;
    case GL_TEXTURE_COORD_ARRAY: state->array[TEX+state->unit].enabled = on; break;
    }
}

#ifdef TIMELM_WINDOW
#include <ETC1/etc1.h>
/* The ES1 Zink path can fail ETC1 KTX uploads with GL_OUT_OF_MEMORY.
 * Expand individual mip levels once with the platform decoder. */
static void upload_etc1(GLenum target, GLint level, int w, int h, GLint border,
                        GLsizei bytes, const void *source)
{
    if (w<=0 || h<=0 || w>16384 || h>16384 || border || bytes<=0 ||
        !source || (unsigned)bytes!=etc1_get_encoded_data_size(w,h)) {
        fail_gl(GL_INVALID_VALUE);
        return;
    }
    unsigned align=state->unpack;
    unsigned stride=(w*3+align-1)&~(align-1);
    /* ETC1 blocks span four rows. Keep scratch under 512 KiB on
     * large levels instead of expanding a whole wallpaper or atlas. */
    unsigned rows=(512u*1024/stride)&~3u;
    if (rows>(unsigned)h) rows=h;
    void *pixels=calloc(rows,stride);
    if (!pixels) { fail_gl(GL_OUT_OF_MEMORY); return; }
    glTexImage2D(target,level,GL_RGB,w,h,0,GL_RGB,GL_UNSIGNED_BYTE,NULL);
    for (unsigned y=0;y<(unsigned)h;y+=rows) {
        unsigned lines=h-y<rows ? h-y : rows;
        size_t off=(size_t)(y/4)*((w+3)/4)*8;
        if (etc1_decode_image((const uint8_t *)source+off,pixels,w,lines,3,stride)) {
            fail_gl(GL_INVALID_VALUE);
            break;
        }
        glTexSubImage2D(target,level,0,y,w,lines,GL_RGB,GL_UNSIGNED_BYTE,pixels);
    }
    free(pixels);
}
#endif

#ifdef TIMELM_APPS
#include "image-client.h"
#include "external-shader.h"
#endif
/* Immutable limits belong to a context, never to the process or
 * share group. Do not cache GL errors, binding state or driver failures. */
static GLint *limit_slot(GLenum name)
{
    switch (name) {
    case 0x0d33: case 0x84e8: case 0x8869: case 0x8872: case 0x8b4c:
    case 0x8b4d: case 0x8dfb: case 0x8dfc: case 0x8dfd: case 0x851c:
        for (unsigned i=0;i<16;i++) {
            if (!state->limits[i].name) state->limits[i].name=name;
            if (state->limits[i].name==name) return &state->limits[i].value;
        }
    }
    return NULL;
}
static int snapshot(uint32_t vertices);
extern int timelm_es3(void);
static unsigned extension_count(void);
static unsigned client_count(GLenum p)
{
    unsigned result=query_count(p);
    if (result) return result;
    GLint n=0;
    glGetIntegerv(p==0x86a3 ? 0x86a2 : p==0x8df8 ? 0x8df9 : 0x87fe,&n);
    return n>0 && n<4096 ? (unsigned)n : 0;
}
#include "encode.inc"

GLenum glGetError(void)
{
    GL_GUARD(0);
    if (state->error) { unsigned e = state->error; state->error = 0; return e; }
    uint32_t e = call(GET_VALUES, ARGS(0), NULL, 0);
    // HWUI drains errors in a loop. A dead worker cannot clear its queue.
    if (answer.error) {
        if (state->transport_error) return GL_NO_ERROR;
        state->transport_error = 1;
        return GL_INVALID_OPERATION;
    }
    state->transport_error = 0;
    return e;
}
// Mesa advertises the worker's extension set. Keep format and shader
// capabilities that use core API calls. Never advertise unforwarded entry
// points (notably QCOM tiling and debug markers).
static void filter_extensions(char *s,int programmable)
{
    static const char *const keep[] = {
        "GL_OES_vertex_array_object", "GL_EXT_map_buffer_range",
        "GL_OES_get_program_binary", "GL_EXT_discard_framebuffer",
        "GL_OES_draw_texture", "GL_OES_texture_npot", "GL_OES_element_index_uint",
        "GL_OES_packed_depth_stencil", "GL_OES_rgb8_rgba8",
        "GL_OES_depth24", "GL_OES_depth32", "GL_OES_standard_derivatives",
        "GL_OES_texture_float", "GL_OES_texture_half_float",
        "GL_OES_texture_float_linear", "GL_OES_texture_half_float_linear",
        "GL_EXT_texture_format_BGRA8888", "GL_EXT_texture_filter_anisotropic",
        "GL_EXT_texture_rg", "GL_EXT_shader_texture_lod", NULL
    };
    char *dst=s, *src=s;
    while (*src) {
        while (*src==' ') ++src;
        size_t n=strcspn(src," ");
        for (int i=programmable ? 0 : 4; keep[i]; ++i) {
            if (strlen(keep[i])==n && !memcmp(src,keep[i],n)) {
                if (dst!=s) *dst++=' ';
                memmove(dst,src,n);
                dst+=n;
                break;
            }
        }
        src+=n;
    }
    *dst=0;
}
extern int timelm_es2(void);
const GLubyte *glGetString(GLenum name)
{
    GL_GUARD(0);
    /* Keep HWUI on its requested ES2 path even if Mesa offers ES 3.2. */
    if (timelm_es3()) {
        if (name==GL_VERSION) return (const GLubyte *)"OpenGL ES 3.0 Timelm";
        if (name==GL_SHADING_LANGUAGE_VERSION) return (const GLubyte *)"OpenGL ES GLSL ES 3.00";
    } else if (timelm_es2()) {
        if (name == GL_VERSION) return (const GLubyte *)"OpenGL ES 2.0 Timelm";
        if (name == 0x8b8c) return (const GLubyte *)"OpenGL ES GLSL ES 1.00";
    }
    unsigned idx = name == 0x8b8c ? 4 : name - GL_VENDOR;
    if (idx > 4 || (idx==4 && name!=GL_SHADING_LANGUAGE_VERSION)) { fail_gl(GL_INVALID_ENUM); return NULL; }
    if (!state->strings[idx] && call(GL_STRING, ARGS(name), NULL, 0)) {
        state->strings[idx] = strdup((char *)output);
        if (name == GL_EXTENSIONS && state->strings[idx]) {
            filter_extensions(state->strings[idx],timelm_es2());
#ifdef TIMELM_APPS
            static const char extra[] = " GL_OES_EGL_image GL_OES_EGL_image_external";
            size_t len = strlen(state->strings[idx]);
            char *all = realloc(state->strings[idx], len + sizeof(extra));
            if (all) {
                memcpy(all + len, extra, sizeof(extra));
                state->strings[idx] = all;
            }
#endif
        }
    }
    return (const GLubyte *)state->strings[idx];
}

static unsigned width(unsigned type)
{
    switch (type) {
    case GL_BYTE: case GL_UNSIGNED_BYTE: return 1;
    case GL_HALF_FLOAT: case GL_SHORT: case GL_UNSIGNED_SHORT: return 2;
    case GL_FLOAT: case GL_FIXED: case 0x1404: case 0x1405: return 4;
    default: return 0;
    }
}
static void array(unsigned slot, int n, GLenum t, int norm, int stride, const void *p)
{
    if (slot >= LIMIT || n < 1 || n > 4 || stride < 0 || !width(t)) {
        fail_gl(GL_INVALID_VALUE); return;
    }
    struct array *v = &state->array[slot];
    *v = (struct array){p,n,t,norm,stride,state->vbo,v->enabled};
}
void glVertexPointer(GLint n, GLenum t, GLsizei s, const void *p) { GL_GUARD(); array(POSITION,n,t,0,s,p); }
void glColorPointer(GLint n, GLenum t, GLsizei s, const void *p) { GL_GUARD(); array(COLOR,n,t,0,s,p); }
void glNormalPointer(GLenum t, GLsizei s, const void *p) { GL_GUARD(); array(NORMAL,3,t,0,s,p); }
void glTexCoordPointer(GLint n, GLenum t, GLsizei s, const void *p)
{
    GL_GUARD();
    array(TEX+state->unit,n,t,0,s,p);
}
void glVertexAttribPointer(GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei s, const void *p)
{
    GL_GUARD();
    if (i >= 16) { fail_gl(GL_INVALID_VALUE); return; }
    if (state->vao) {
        if (!state->vbo && p) { fail_gl(GL_INVALID_OPERATION); return; }
        enqueue(VERTEX_POINTER,ARGS(i,n,t,norm,s,(uintptr_t)p,0),NULL,0);
    } else array(ATTR+i,n,t,norm,s,p);
}

void glPointSizePointerOES(GLenum type, GLsizei stride, const void *data)
{
    GL_GUARD();
    array(POINT,1,type,0,stride,data);
}
void glGetPointerv(GLenum pname, void **ptr)
{
    GL_GUARD();
    unsigned i;
    switch (pname) {
    case GL_VERTEX_ARRAY_POINTER: i=POSITION; break;
    case GL_COLOR_ARRAY_POINTER: i=COLOR; break;
    case GL_NORMAL_ARRAY_POINTER: i=NORMAL; break;
    case GL_TEXTURE_COORD_ARRAY_POINTER: i=TEX+state->unit; break;
    case GL_POINT_SIZE_ARRAY_POINTER_OES: i=POINT; break;
    default: fail_gl(GL_INVALID_ENUM); return;
    }
    *ptr=(void *)state->array[i].ptr;
}
void glGetVertexAttribPointerv(GLuint i, GLenum pname, void **ptr)
{
    GL_GUARD();
    if (i>=16 || pname!=0x8645) { fail_gl(GL_INVALID_VALUE); return; }
    *ptr=(void *)state->array[ATTR+i].ptr;
}

/* Client memory is sampled at draw time. A VBO pointer is a byte offset. */
static int snapshot(uint32_t vertices)
{
    if (state->vao) return 1;
    for (unsigned i=0; i<LIMIT; ++i) {
        const struct array *v = &state->array[i];
        if (!v->enabled) continue;
        uint32_t element = v->size*width(v->type);
        uint64_t bytes = 0;
        if (!v->buffer) {
            if (!v->ptr || !vertices || !element) { fail_gl(GL_INVALID_OPERATION); return 0; }
            bytes = (uint64_t)(vertices-1)*(v->stride ? v->stride : element)+element;
            if (bytes > REGION-sizeof(struct command)) { fail_gl(GL_OUT_OF_MEMORY); return 0; }
        }
        enqueue(ARRAY, ARGS(i, v->size, v->type, v->normalized, v->stride,
                v->buffer, v->buffer ? (uintptr_t)v->ptr : 0, state->vbo, state->unit), v->ptr, bytes);
    }
    return 1;
}
void glDrawArrays(GLenum mode, GLint first, GLsizei count)
{
    GL_GUARD();
    if (first < 0 || count < 0) { fail_gl(GL_INVALID_VALUE); return; }
#ifdef TIMELM_APPS
    if (count) prepare_external();
#endif
    if (count && snapshot((unsigned)first+count)) enqueue(DRAW,ARGS(mode,first,count),NULL,0);
}
static void indexed(GLenum mode, GLsizei count, GLenum type, const void *indices,
                    unsigned kind, GLuint first, GLuint last)
{
    unsigned stride = width(type), max = 0;
    if (count < 0 || (type != GL_UNSIGNED_BYTE && type != GL_UNSIGNED_SHORT && type != 0x1405) ||
        (!state->ebo && (unsigned)count > (REGION-sizeof(struct command))/stride)) { fail_gl(GL_INVALID_VALUE); return; }
    if (!count) return;
    const uint8_t *source=indices;
    if (state->ebo) {
        source=NULL;
        for (unsigned i=0; i<LIMIT; ++i) {
            if (!state->array[i].enabled || state->array[i].buffer) continue;
            struct elements *v=*find_indices(state->ebo);
            uintptr_t offset=(uintptr_t)indices;
            if (!v || offset>v->valid || (uint64_t)count*stride>v->valid-offset) {
                fail_gl(GL_INVALID_OPERATION);
                return;
            }
            source=v->bytes+offset;
            break;
        }
    } else if (!indices) { fail_gl(GL_INVALID_VALUE); return; }
    if (source) {
        for (int i=0; i<count; ++i) {
            unsigned index = 0;
            memcpy(&index, source+i*stride, stride);
            if (index==UINT32_MAX) { fail_gl(GL_INVALID_VALUE); return; }
            if (index > max) max = index;
        }
    }
    if (snapshot(source ? max+1 : 0))
        enqueue(INDEXED, ARGS(mode,count,type,state->ebo,state->ebo ? (uintptr_t)indices : 0,kind,first,last),
                indices, state->ebo ? 0 : count*stride);
}

void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices)
{
    GL_GUARD();
    indexed(mode,count,type,indices,0,0,0);
}
/* Keep the fast single-command upload for ordinary meshes. Large game
 * buffers cross the shared region as bounded subranges of one GL store. */
static void buffer_write(GLenum t,GLintptr offset,GLsizeiptr n,const void *p)
{
    const unsigned limit=REGION-sizeof(struct command);
    for (unsigned i=0;i<(unsigned)n;) {
        unsigned size=(unsigned)n-i;
        if (size>limit) size=limit;
        if (!queue(BUFFER,ARGS(t,size,offset+i,1),(const uint8_t *)p+i,size)) {
            fail_gl(GL_OUT_OF_MEMORY);
            return;
        }
        i+=size;
    }
}

void glBufferData(GLenum t, GLsizeiptr n, const void *p, GLenum usage)
{
    GL_GUARD();
    if (n < 0) { fail_gl(GL_INVALID_VALUE); return; }
    unsigned id=buffer_name(t);
    discard_indices(id);
    if (id && t==GL_ELEMENT_ARRAY_BUFFER && n && (unsigned)n<=REGION-state->mirrored &&
        sizeof(struct elements)+(unsigned)n<=REGION-state->mirrored) {
        struct elements *v=malloc(sizeof(*v)+n);
        if (v) {
            v->buffer=id;
            v->size=n;
            v->valid=p ? n : 0;
            if (p) memcpy(v->bytes,p,n);
            v->next=state->indices;
            state->indices=v;
            state->mirrored+=sizeof(*v)+n;
        }
    }
    if (p && (unsigned)n>REGION-sizeof(struct command)) {
        if (!queue(BUFFER,ARGS(t,n,usage,0),NULL,0)) { fail_gl(GL_OUT_OF_MEMORY); return; }
        buffer_write(t,0,n,p);
    } else enqueue(BUFFER,ARGS(t,n,usage,0),p,p ? n : 0);
}
void glBufferSubData(GLenum t, GLintptr off, GLsizeiptr n, const void *p)
{
    GL_GUARD();
    if (off < 0 || n < 0 || off>INT32_MAX-n || (n && !p)) { fail_gl(GL_INVALID_VALUE); return; }
    struct elements *v=*find_indices(buffer_name(t));
    if (v && n && (unsigned)off<=v->valid && (unsigned)n<=v->size-off) {
        memcpy(v->bytes+off,p,n);
        if ((unsigned)(off+n)>v->valid) v->valid=off+n;
    }
    if ((unsigned)n>REGION-sizeof(struct command)) buffer_write(t,off,n,p);
    else enqueue(BUFFER,ARGS(t,n,off,1),p,n);
}
/* A full MIUI wallpaper can exceed the command area. Allocate the level
 * once, then send whole rows with the original GL_UNPACK_ALIGNMENT. */
static void upload_texture(GLenum t, GLint level, GLint internal, GLint x, GLint y,
                           GLsizei w, GLsizei h, GLint border, GLenum f, GLenum type,
                           const void *p, int sub)
{
    const unsigned limit = REGION - sizeof(struct command);
    unsigned align = state->unpack;
    if (state->pbo_in) {
        enqueue(UPLOAD,ARGS(t,level,sub ? x : internal,w,h,sub ? y : border,f,type,sub,align,
                            1,(uintptr_t)p),NULL,0);
        return;
    }
    uint32_t size=span(&state->input,w,h,1,f,type,align,0);
    if (size == UINT32_MAX || (sub && size && !p)) {
        fail_gl(GL_INVALID_VALUE);
        return;
    }
    if (!p || size <= limit) {
        enqueue(UPLOAD,ARGS(t,level,sub ? x : internal,w,h,sub ? y : border,f,type,sub,align),
                p,p ? size : 0);
        return;
    }
    uint32_t row = image_bytes(w,1,f,type,align);
    uint32_t pitch = (row + align - 1) & ~(align - 1);
    if (state->input.row || state->input.x || state->input.y || !pitch || pitch > limit || x < 0 || y < 0 || y > INT32_MAX-(h-1) || border) {
        fail_gl(GL_INVALID_VALUE);
        return;
    }
    if (!sub && !queue(UPLOAD,ARGS(t,level,internal,w,h,0,f,type,0,align),NULL,0)) {
        fail_gl(GL_OUT_OF_MEMORY);
        return;
    }
    GLsizei rows = limit / pitch;
    for (GLsizei first=0; first<h; first+=rows) {
        GLsizei count = h-first < rows ? h-first : rows;
        if (!queue(UPLOAD,ARGS(t,level,x,w,count,y+first,f,type,1,align),
                   (const uint8_t *)p + (size_t)first*pitch,image_bytes(w,count,f,type,align))) {
            fail_gl(GL_OUT_OF_MEMORY);
            return;
        }
    }
}
void glTexImage2D(GLenum t, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border,
                  GLenum f, GLenum type, const void *p)
{
    GL_GUARD();
    upload_texture(t,level,internal,0,0,w,h,border,f,type,p,0);
}
void glTexSubImage2D(GLenum t, GLint level, GLint x, GLint y, GLsizei w, GLsizei h,
                     GLenum f, GLenum type, const void *p)
{
    GL_GUARD();
    upload_texture(t,level,0,x,y,w,h,0,f,type,p,1);
}
void glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum type, void *p)
{
    GL_GUARD();
    if (state->pbo_out) {
        enqueue(READ_PIXELS,ARGS(x,y,w,h,f,type,state->pack,1,(uintptr_t)p),NULL,0);
        return;
    }
    uint32_t n=span(&state->output,w,h,1,f,type,state->pack,0);
    if (!p || n == UINT32_MAX) { fail_gl(GL_INVALID_VALUE); return; }
    if (state->output.row || state->output.x || state->output.y) {
        if (n>REGION) { fail_gl(GL_OUT_OF_MEMORY); return; }
        call(READ_PIXELS,ARGS(x,y,w,h,f,type,state->pack),NULL,0);
        if (answer.bytes!=n) { fail_gl(GL_INVALID_OPERATION); return; }
        unsigned bpp=image_bytes(1,1,f,type,1);
        unsigned row=state->output.row ? state->output.row : (unsigned)w;
        unsigned pitch=(bpp*row+state->pack-1)&~(state->pack-1);
        for (int i=0;i<h;i++) {
            size_t off=(state->output.y+i)*pitch+state->output.x*bpp;
            memcpy((uint8_t *)p+off,output+off,w*bpp);
        }
        return;
    }
    /* The 1088 x 2460 RGBA capture exceeds our shared reply area.
     * Keep GL_PACK_ALIGNMENT between batches, without padding the final row. */
    GLsizei rows = h;
    uint32_t pitch = 0;
    if (n > REGION) {
        uint32_t row = image_bytes(w,1,f,type,state->pack);
        pitch = (row + state->pack - 1) & ~(state->pack - 1);
        if (!pitch || pitch > REGION || y > INT32_MAX - (h-1)) {
            fail_gl(GL_INVALID_VALUE);
            return;
        }
        rows = REGION / pitch;
    }
    GLsizei first = 0;
    do {
        GLsizei count = h-first < rows ? h-first : rows;
        uint32_t size = image_bytes(w,count,f,type,state->pack);
        call(READ_PIXELS, ARGS(x,y+first,w,count,f,type,state->pack),NULL,0);
        if (answer.bytes != size) { fail_gl(GL_INVALID_OPERATION); return; }
        memcpy((uint8_t *)p + (size_t)first*pitch, output, size);
        first += count;
    } while (first < h);
}

void glShaderSource(GLuint shader, GLsizei count, const GLchar *const *text, const GLint *lengths)
{
    GL_GUARD();
    if (count < 1 || !text) { fail_gl(GL_INVALID_VALUE); return; }
    size_t total=0;
    for (int i=0; i<count; ++i) {
        size_t n = lengths && lengths[i] >= 0 ? (size_t)lengths[i] : strlen(text[i]);
        if (n > REGION-sizeof(struct command)-total) { fail_gl(GL_OUT_OF_MEMORY); return; }
        total += n;
    }
    char *src = malloc(total+1);
    if (!src) { fail_gl(GL_OUT_OF_MEMORY); return; }
    size_t pos=0;
    for (int i=0; i<count; ++i) {
        size_t n = lengths && lengths[i] >= 0 ? (size_t)lengths[i] : strlen(text[i]);
        memcpy(src+pos, text[i], n);
        pos += n;
    }
#ifdef TIMELM_APPS
    src[total] = 0;
    external_shader(src);
#endif
    enqueue(SHADER, ARGS(shader), src, total);
    free(src);
}
static void log_text(unsigned kind, GLuint id, GLsizei size, GLsizei *n, GLchar *s)
{
    if (size < 0 || (unsigned)size > REGION || (size && !s)) { fail_gl(GL_INVALID_VALUE); return; }
    call(GET_LOG, ARGS(kind,id,size),NULL,0);
    if (n) *n = answer.value;
    if (size && answer.bytes <= (unsigned)size) memcpy(s,output,answer.bytes);
}
void glGetProgramInfoLog(GLuint id, GLsizei m, GLsizei *n, GLchar *s) { GL_GUARD(); log_text(0,id,m,n,s); }
void glGetShaderInfoLog(GLuint id, GLsizei m, GLsizei *n, GLchar *s) { GL_GUARD(); log_text(1,id,m,n,s); }
void glGetShaderSource(GLuint id, GLsizei m, GLsizei *n, GLchar *s) { GL_GUARD(); log_text(2,id,m,n,s); }
void glBindAttribLocation(GLuint p, GLuint i, const GLchar *s)
{
    GL_GUARD();
    enqueue(ATTRIBUTE, ARGS(p,i), s, strlen(s)+1);
}
GLint glGetAttribLocation(GLuint p, const GLchar *s)
{
    GL_GUARD(0);
    return call(GET_LOCATION, ARGS(p,0), s, strlen(s)+1);
}
GLint glGetUniformLocation(GLuint p, const GLchar *s)
{
    GL_GUARD(0);
    return call(GET_LOCATION, ARGS(p,1), s, strlen(s)+1);
}

static void active(GLuint p, GLuint i, GLsizei capacity, GLsizei *length, GLint *size,
                   GLenum *type, GLchar *text, unsigned uniform)
{
    if (capacity<0 || (unsigned)capacity>REGION-8) { fail_gl(GL_INVALID_VALUE); return; }
    call(ACTIVE,ARGS(p,i,capacity,uniform),NULL,0);
    if (answer.bytes < 8 || answer.bytes > 8+(unsigned)capacity) return;
    if (size) memcpy(size,output,4);
    if (type) memcpy(type,output+4,4);
    if (length) *length=answer.value;
    if (text) memcpy(text,output+8,answer.bytes-8);
}
void glGetActiveAttrib(GLuint p, GLuint i, GLsizei m, GLsizei *l, GLint *s, GLenum *t, GLchar *n)
{
    GL_GUARD();
    active(p,i,m,l,s,t,n,0);
}
void glGetActiveUniform(GLuint p, GLuint i, GLsizei m, GLsizei *l, GLint *s, GLenum *t, GLchar *n)
{
    GL_GUARD();
    active(p,i,m,l,s,t,n,1);
}
void glGetAttachedShaders(GLuint p, GLsizei capacity, GLsizei *count, GLuint *shaders)
{
    GL_GUARD();
    if (capacity<0 || (unsigned)capacity>REGION/4) { fail_gl(GL_INVALID_VALUE); return; }
    call(ATTACHED,ARGS(p,capacity),NULL,0);
    if (count) *count=answer.bytes/4;
    if (shaders && answer.bytes<=4u*capacity) memcpy(shaders,output,answer.bytes);
}
void glGetShaderPrecisionFormat(GLenum stage, GLenum precision, GLint *range, GLint *bits_out)
{
    GL_GUARD();
    call(PRECISION,ARGS(stage,precision),NULL,0);
    if (answer.bytes==12) { memcpy(range,output,8); memcpy(bits_out,output+8,4); }
}
static void uniform_value(GLuint p, GLint loc, void *data, unsigned floating)
{
    call(GET_UNIFORM,ARGS(p,loc,floating),NULL,0);
    if (answer.bytes && answer.bytes<=64) memcpy(data,output,answer.bytes);
}
void glGetUniformfv(GLuint p, GLint loc, GLfloat *data) { GL_GUARD(); uniform_value(p,loc,data,1); }
void glGetUniformiv(GLuint p, GLint loc, GLint *data) { GL_GUARD(); uniform_value(p,loc,data,0); }
void glShaderBinary(GLsizei n, const GLuint *ids, GLenum type, const void *data, GLsizei len)
{
    GL_GUARD();
    if (n<=0 || len<0 || 4ULL*n+len>REGION-sizeof(struct command)) {
        fail_gl(GL_INVALID_VALUE); return;
    }
    uint8_t *msg=malloc(4*n+len);
    if (!msg) { fail_gl(GL_OUT_OF_MEMORY); return; }
    memcpy(msg,ids,4*n);
    if (len) memcpy(msg+4*n,data,len);
    enqueue(BINARY,ARGS(n,type,len),msg,4*n+len);
    free(msg);
}

#include "es3-client.h"

static void discard_framebuffer(GLenum target,GLsizei n,const GLenum *attachments)
{
    GL_GUARD();
    if (n<0 || (unsigned)n>(REGION-sizeof(struct command))/4) {
        fail_gl(GL_INVALID_VALUE);
        return;
    }
    enqueue(DISCARD,ARGS(target,n),attachments,n*4);
}
void (*lookup(const char *name))(void)
{
    if (!name) return NULL;
#define ALIAS(alias,func) if (!strcmp(name,#alias)) return (void (*)(void))func
    ALIAS(glBindVertexArrayOES,glBindVertexArray);
    ALIAS(glGenVertexArraysOES,glGenVertexArrays);
    ALIAS(glIsVertexArrayOES,glIsVertexArray);
    ALIAS(glDeleteVertexArraysOES,glDeleteVertexArrays);
    ALIAS(glMapBufferRangeEXT,glMapBufferRange);
    ALIAS(glFlushMappedBufferRangeEXT,glFlushMappedBufferRange);
    ALIAS(glUnmapBufferOES,glUnmapBuffer);
    ALIAS(glGetBufferPointervOES,glGetBufferPointerv);
    ALIAS(glGetProgramBinaryOES,glGetProgramBinary);
    ALIAS(glProgramBinaryOES,glProgramBinary);
    ALIAS(glDiscardFramebufferEXT,discard_framebuffer);
#undef ALIAS
#define ENTRY(func) if (!strcmp(name, #func)) return (void (*)(void))func;
#include "lookup.inc"
#include "es3-lookup.inc"
#ifdef TIMELM_APPS
    ENTRY(eglCreateImageKHR) ENTRY(eglDestroyImageKHR) ENTRY(glEGLImageTargetTexture2DOES)
#endif
    ENTRY(glGetActiveAttrib) ENTRY(glGetActiveUniform) ENTRY(glGetAttachedShaders)
    ENTRY(glGetShaderPrecisionFormat) ENTRY(glGetUniformfv) ENTRY(glGetUniformiv) ENTRY(glShaderBinary)
    ENTRY(glGetPointerv) ENTRY(glPointSizePointerOES) ENTRY(glGetVertexAttribPointerv)
    ENTRY(glGetError) ENTRY(glGetString) ENTRY(glVertexPointer) ENTRY(glColorPointer)
    ENTRY(glNormalPointer) ENTRY(glTexCoordPointer) ENTRY(glVertexAttribPointer)
    ENTRY(glDrawArrays) ENTRY(glDrawElements) ENTRY(glReadPixels)
    ENTRY(glTexImage2D) ENTRY(glTexSubImage2D) ENTRY(glBufferData) ENTRY(glBufferSubData)
    ENTRY(glShaderSource) ENTRY(glGetShaderInfoLog) ENTRY(glGetProgramInfoLog)
    ENTRY(glGetShaderSource) ENTRY(glBindAttribLocation) ENTRY(glGetAttribLocation)
    ENTRY(glGetUniformLocation)
#undef ENTRY
    return NULL;
}
