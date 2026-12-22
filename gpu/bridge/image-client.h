/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <system/window.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/log.h>
#include <unistd.h>
#include <fcntl.h>

/* Only the GLES1 SurfaceFlinger path defers an import until draw time.
 * TextureView, AssetAtlas and GLES2 attach to the currently active unit. */
extern int timelm_es2(void);
static int compositor(void)
{
    static int mode=-1;
    if (mode<0) {
        char cmd[64]={0};
        int fd=open("/proc/self/cmdline",O_RDONLY|O_CLOEXEC);
        mode=getuid()==1000 && fd>=0 && read(fd,cmd,sizeof(cmd)-1)>0 &&
             !strcmp(cmd,"/system/bin/surfaceflinger");
        if (fd>=0) close(fd);
    }
    return mode;
}
#define EXTERNAL_TARGET 0x8d65
/* Android may recycle the same numeric fd for another buffer. Only an
 * EGLImage lifetime, pinned by a reference, identifies a reusable import. */
struct image {
    android_native_buffer_t *buffer;
    uint32_t token, refs;
};
static uint32_t next_image;
static void put_image(struct image *i)
{
    if (!i || --i->refs) return;
    i->buffer->common.decRef(&i->buffer->common);
    free(i);
}
static int bind_image(struct image *i)
{
    android_native_buffer_t *b=i->buffer;
    return import_texture(b->handle->data[0],ARGS(b->width,b->height,b->stride,b->format,i->token));
}
struct attachment {
    GLuint name;
    struct image *image;
    int dirty;
    struct attachment *next;
};
static struct attachment *textures;
static GLuint external_name;
static int using_external;
static struct attachment *find_texture(GLuint name)
{
    for (struct attachment *t=textures;t;t=t->next) if (t->name==name) return t;
    return NULL;
}

EGLImageKHR eglCreateImageKHR(EGLDisplay d, EGLContext ctx, EGLenum target,
                             EGLClientBuffer pixels, const EGLint *attrs)
{
    CLIENT_GUARD;
    (void)attrs;
    android_native_buffer_t *b=(android_native_buffer_t *)pixels;
    if (!d || ctx || target!=EGL_NATIVE_BUFFER_ANDROID || !b ||
        b->common.magic!=ANDROID_NATIVE_BUFFER_MAGIC || !b->handle ||
        b->handle->numFds!=1 || !b->common.incRef || !b->common.decRef)
        return EGL_NO_IMAGE_KHR;
    struct image *i=malloc(sizeof(*i));
    if (!i) return EGL_NO_IMAGE_KHR;
    *i=(struct image){b,++next_image,1};
    b->common.incRef(&b->common);
    return (EGLImageKHR)i;
}
EGLBoolean eglDestroyImageKHR(EGLDisplay d, EGLImageKHR image)
{
    CLIENT_GUARD;
    if (!d || !image) return EGL_FALSE;
    put_image(image);
    return EGL_TRUE;
}
void glEGLImageTargetTexture2DOES(GLenum target, void *image)
{
    GL_GUARD();
    struct image *i=image;
    android_native_buffer_t *b=i ? i->buffer : NULL;
    if (b && (target==GL_TEXTURE_2D || (target==EXTERNAL_TARGET &&
                                         (timelm_es2() || !compositor())))) {
        int result=bind_image(i);
        if (!result) fail_gl(GL_INVALID_OPERATION);
        return;
    }
    if (target!=EXTERNAL_TARGET || !external_name || !b) {
        fail_gl(GL_INVALID_OPERATION);
        return;
    }
    struct attachment *t=find_texture(external_name);
    if (!t) {
        t=calloc(1,sizeof(*t));
        if (!t) { fail_gl(GL_OUT_OF_MEMORY); return; }
        t->name=external_name;
        t->next=textures;
        textures=t;
    }
    ++i->refs;
    put_image(t->image);
    t->image=i;
    t->dirty=1;
}
static void release_textures(GLsizei n, const GLuint *names)
{
    if (!textures || !names) return;
    for (GLsizei i=0;i<n;i++) {
        struct attachment **it=&textures;
        while (*it && (*it)->name!=names[i]) it=&(*it)->next;
        if (*it) {
            struct attachment *t=*it;
            *it=t->next;
            put_image(t->image);
            free(t);
        }
    }
}
static void prepare_external(void)
{
    if (!using_external) return;
    struct attachment *t=find_texture(external_name);
    if (!t || !t->dirty) return;
    struct image *i=t->image;
    android_native_buffer_t *b=i->buffer;
    int result=bind_image(i);
    if (!result) { fail_gl(GL_INVALID_OPERATION); return; }
    t->dirty=0;
    static unsigned count;
    if (++count<=12 || count%120==0)
        __android_log_print(ANDROID_LOG_INFO,"TimelmImage","import=%u mode=%d %dx%d fmt=%d",
                            count,result,b->width,b->height,b->format);
}

void reset_images(void)
{
    while (textures) release_textures(1,&textures->name);
    external_name=using_external=0;
}
