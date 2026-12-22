/* SPDX-License-Identifier: Apache-2.0 */
/* A texture transfer is issued only when SurfaceFlinger really draws a layer.
 * The compositor can keep using its existing texture until the next latch. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES/gl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdlib.h>
#include "wire.h"

/* Pin at most three normal 1080p display buffers per worker. The
 * worker is private to this client and reset at eglTerminate. */
struct import { uint32_t token; EGLImageKHR image; size_t bytes; };
static struct import cache[3];
static unsigned hand;
static PFNEGLDESTROYIMAGEKHRPROC release_image;
void reset_imports(EGLDisplay d)
{
    for (unsigned j=0;j<3;j++) {
        if (cache[j].image) release_image(d,cache[j].image);
        cache[j]=(struct import){0};
    }
    hand=0;
}
static int bind_dma(int fd, unsigned w, unsigned h, unsigned pitch, unsigned format, uint32_t token)
{
    /* DRM AB24, XB24 and RG16. The SDE-specific BG16 quirk applies
     * only to physical scanout, never to Mesa texture imports. */
    EGLint fourcc=format==1 ? 0x34324241 : format==2 ? 0x34324258 :
                  format==4 ? 0x36314752 : 0;
    if (!fourcc || (pitch&63)) return 0;
    PFNEGLCREATEIMAGEKHRPROC create=(void*)eglGetProcAddress("eglCreateImageKHR");
    PFNEGLDESTROYIMAGEKHRPROC destroy=(void*)eglGetProcAddress("eglDestroyImageKHR");
    void (*bind)(GLenum,void*)=(void*)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if (!create || !destroy || !bind) return 0;
    EGLDisplay d=eglGetCurrentDisplay();
    for (unsigned j=0;token && j<3;j++) if (cache[j].token==token) {
        bind(GL_TEXTURE_2D,cache[j].image);
        return 1;
    }
    EGLint attrs[]={EGL_WIDTH,w,EGL_HEIGHT,h,EGL_LINUX_DRM_FOURCC_EXT,fourcc,
        EGL_DMA_BUF_PLANE0_FD_EXT,fd,EGL_DMA_BUF_PLANE0_OFFSET_EXT,0,
        EGL_DMA_BUF_PLANE0_PITCH_EXT,pitch,EGL_NONE};
    EGLImageKHR img=create(d,EGL_NO_CONTEXT,EGL_LINUX_DMA_BUF_EXT,NULL,attrs);
    if (!img) { eglGetError(); return 0; }
    bind(GL_TEXTURE_2D,img);
    if (token && (size_t)pitch*h<=MAX_IMPORT) {
        struct import *entry=&cache[hand++%3];
        release_image=destroy;
        if (entry->image) destroy(d,entry->image);
        *entry=(struct import){token,img,(size_t)pitch*h};
    } else destroy(d,img);
    return 1;
}

static int access_dma(int fd, uint64_t flags)
{
    return ioctl(fd,_IOW('b',0,uint64_t),&flags);
}

int texture_import(const uint32_t *a, int fd)
{
    unsigned width=a[0], height=a[1], stride=a[2], format=a[3];
    if (!eglGetCurrentContext() || !width || !height || width>stride ||
        stride>8192 || height>8192 || format<1 || format>5) return 0;
    unsigned bytes=format==4 ? 2 : format==3 ? 3 : 4;
    size_t len=(size_t)stride*bytes*height;
    if (len>64*1024*1024) return 0;
    int size=ioctl(fd,_IO(0x77,4));
    int dma=size<0;
    if (dma) {
        off_t n=lseek(fd,0,SEEK_END);
        if (n<0 || (size_t)n<len || n>64*1024*1024 || lseek(fd,0,SEEK_SET)) return 0;
        // Only CPU access needs DMA_BUF_IOCTL_SYNC. GPU-to-GPU ownership
        // is already serialized by the acquired Android buffer fence.
        if (bind_dma(fd,width,height,stride*bytes,format,a[4])) return 2;
    } else if ((size_t)size<len) return 0;
    const uint8_t *data=mmap(NULL,len,PROT_READ,MAP_SHARED,fd,0);
    if (data==MAP_FAILED) return 0;
    if (dma && access_dma(fd,1)) { munmap((void*)data,len); return 0; }
    GLint align=4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    GLenum type=format==4 ? GL_UNSIGNED_SHORT_5_6_5 : GL_UNSIGNED_BYTE;
    GLenum rgb=bytes==4 ? GL_RGBA : GL_RGB;
    uint8_t *packed=NULL;
    if (stride!=width || format==5) {
        packed=malloc((size_t)width*height*bytes);
        if (!packed) goto done;
        for (unsigned y=0;y<height;++y) {
            uint8_t *dst=packed+y*width*bytes;
            memcpy(dst,data+y*stride*bytes,width*bytes);
            if (format==5) for (unsigned x=0;x<width;x++) {
                uint8_t tmp=dst[4*x]; dst[4*x]=dst[4*x+2]; dst[4*x+2]=tmp;
            }
        }
    }
    glTexImage2D(GL_TEXTURE_2D,0,rgb,width,height,0,rgb,type,packed ? packed : data);
done:
    glPixelStorei(GL_UNPACK_ALIGNMENT,align);
    int ok=packed || (stride==width && format!=5);
    if (dma && access_dma(fd,5)) ok=0;
    free(packed);
    munmap((void*)data,len);
    return ok;
}
