/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <GLES2/gl2.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <string.h>
#define __user
#include "msm_kgsl.h"
#include "native.h"
#include "layout.h"
#include "../bridge/wire.h"

#define ASHMEM_GET_SIZE _IO(0x77, 4)

/* Mesa calls both hooks synchronously during creation in the render worker.
 * Keep ashmem imports and ION dma-bufs on their respective KGSL paths. */
static _Thread_local struct native_frame *pending;

int timelm_native_target(int width, int height, int *pitch)
{
    if (!pending || width!=pending->w || height!=pending->h) return -1;
    *pitch=pending->pitch;
    return pending->fd;
}

int timelm_kgsl_import(int gpu, int fd, uint64_t size, uint32_t *id)
{
    struct native_frame *f=pending;
    if (!f) return 0;
    if (f->dma) {
        if (f->id || size>f->bytes) { errno=EINVAL; return -1; }
        struct kgsl_gpuobj_import_dma_buf dma={.fd=fd};
        struct kgsl_gpuobj_import req={
            .priv=(uintptr_t)&dma, .priv_len=sizeof(dma),
            .type=KGSL_USER_MEM_TYPE_DMABUF,
        };
        if (ioctl(gpu,IOCTL_KGSL_GPUOBJ_IMPORT,&req)) return -1;
        f->gpu=gpu;
        *id=f->id=req.id;
        return 1;
    }
    int bytes=ioctl(fd,ASHMEM_GET_SIZE);
    if (f->id || bytes<=0 || (size_t)bytes!=f->bytes || size>f->bytes) {
        fprintf(stderr,"native allocation=%llu ashmem=%d expected=%zu\n",
                (unsigned long long)size,bytes,f->bytes);
        errno=EINVAL;
        return -1;
    }
    struct kgsl_gpuobj_import_useraddr addr={.virtaddr=(uintptr_t)f->map};
    /* On the timelm 4.19 UAPI priv_len is the page-aligned span for ADDR. */
    struct kgsl_gpuobj_import req={
        .priv=(uintptr_t)&addr, .priv_len=f->bytes, .type=KGSL_USER_MEM_TYPE_ADDR,
        .flags=(uint64_t)KGSL_CACHEMODE_WRITEBACK << KGSL_CACHEMODE_SHIFT,
    };
    if (ioctl(gpu,IOCTL_KGSL_GPUOBJ_IMPORT,&req)) {
        perror("KGSL ashmem import");
        return -1;
    }
    f->gpu=gpu;
    *id=f->id=req.id; /* Turnip owns and frees this handle. */
    return 1;
}

void free_frame(struct native_frame *f, EGLDisplay display)
{
    if (f->surface) eglDestroySurface(display,f->surface);
    if (f->map) munmap(f->map,f->bytes);
    memset(f,0,sizeof(*f));
}

int import_frame(struct native_frame *f, EGLDisplay display, EGLConfig config,
                 int fd, int w, int h, int stride)
{
    EGLint red=0, green=0, blue=0;
    if (!eglGetConfigAttrib(display,config,EGL_RED_SIZE,&red) ||
        !eglGetConfigAttrib(display,config,EGL_GREEN_SIZE,&green) ||
        !eglGetConfigAttrib(display,config,EGL_BLUE_SIZE,&blue)) return 0;
    int bpp=(red==5 && green==6 && blue==5) ? 2 :
            (red==8 && green==8 && blue==8) ? 4 : 0;
    if (!bpp || f->surface || fd<0 || w<1 || h<1 || h>4096 || stride<w || stride>4096 ||
        (stride*bpp)%64 || (uint64_t)stride*linear_rows(h)*bpp>MAX_IMPORT) return 0;
    int bytes=ioctl(fd,ASHMEM_GET_SIZE);
    int dma=bytes<0;
    int expected=(stride*linear_rows(h)*bpp+4095)&~4095;
    void *ptr=NULL;
    if (dma) {
        if (lseek(fd,0,SEEK_END)!=expected || lseek(fd,0,SEEK_SET)!=0) return 0;
        uint64_t flags=1;
        if (ioctl(fd,_IOW('b',0,uint64_t),&flags)) return 0;
        flags|=4;
        if (ioctl(fd,_IOW('b',0,uint64_t),&flags)) return 0;
        bytes=expected;
    } else {
        if (bytes!=expected) return 0;
        ptr=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        if (ptr==MAP_FAILED) return 0;
    }
    *f=(struct native_frame){.fd=fd,.w=w,.h=h,.pitch=stride*bpp,.bytes=bytes,.map=ptr,.dma=dma};
    const EGLint attrs[]={EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE};
    pending=f;
    f->surface=eglCreatePbufferSurface(display,config,attrs);
    pending=NULL;
    f->fd=-1;
    if (!f->surface || !f->id) {
        fprintf(stderr,"no native image id=%u egl=%04x\n",f->id,eglGetError());
        free_frame(f,display);
        return 0;
    }
    printf("imported %dx%d pitch=%d bytes=%d KGSL id=%u\n",w,h,stride*bpp,bytes,f->id);
    return 1;
}

/* Cache ownership must be returned before publishing an ashmem buffer.
 * Scope the wait to the submitted commands. Keep the old synchronous path
 * for Mesa configurations that cannot create a completion fence. */
static int complete_frame(void)
{
    static int initialized;
    static PFNEGLCREATESYNCKHRPROC create;
    static PFNEGLCLIENTWAITSYNCKHRPROC wait;
    static PFNEGLDESTROYSYNCKHRPROC destroy;
    EGLDisplay display=eglGetCurrentDisplay();
    if (!initialized) {
        initialized=1;
        const char *ext=eglQueryString(display,EGL_EXTENSIONS);
        if (ext && strstr(ext,"EGL_KHR_fence_sync")) {
            create=(PFNEGLCREATESYNCKHRPROC)eglGetProcAddress("eglCreateSyncKHR");
            wait=(PFNEGLCLIENTWAITSYNCKHRPROC)eglGetProcAddress("eglClientWaitSyncKHR");
            destroy=(PFNEGLDESTROYSYNCKHRPROC)eglGetProcAddress("eglDestroySyncKHR");
        }
    }
    if (create && wait && destroy) {
        EGLSyncKHR fence=create(display,EGL_SYNC_FENCE_KHR,NULL);
        if (fence!=EGL_NO_SYNC_KHR) {
            EGLint status=wait(display,fence,EGL_SYNC_FLUSH_COMMANDS_BIT_KHR,1000000000ULL);
            destroy(display,fence);
            if (status==EGL_CONDITION_SATISFIED_KHR) return 2;
            if (status==EGL_TIMEOUT_EXPIRED_KHR) return 0;
        }
        eglGetError();
    }
    glFinish();
    return 1;
}

int finish_frame(struct native_frame *f)
{
    if (!f->id || eglGetCurrentSurface(EGL_DRAW)!=f->surface) return 0;
    int done=complete_frame();
    if (!done || f->dma) return done;
    struct kgsl_gpumem_sync_cache sync={.id=f->id,.op=KGSL_GPUMEM_CACHE_FROM_GPU};
    if (ioctl(f->gpu,IOCTL_KGSL_GPUMEM_SYNC_CACHE,&sync)) {
        perror("KGSL invalidate");
        return 0;
    }
    return done;
}

int export_render_fence(EGLDisplay display)
{
    static PFNEGLCREATESYNCKHRPROC create;
    static PFNEGLDESTROYSYNCKHRPROC destroy;
    static PFNEGLDUPNATIVEFENCEFDANDROIDPROC duplicate;
    static int checked;
    if (!checked) {
        const char *ext=eglQueryString(display,EGL_EXTENSIONS);
        if (ext && strstr(ext,"EGL_ANDROID_native_fence_sync")) {
            create=(void *)eglGetProcAddress("eglCreateSyncKHR");
            destroy=(void *)eglGetProcAddress("eglDestroySyncKHR");
            duplicate=(void *)eglGetProcAddress("eglDupNativeFenceFDANDROID");
        }
        checked=1;
    }
    if (!create || !destroy || !duplicate) return -1;
    EGLSyncKHR sync=create(display,EGL_SYNC_NATIVE_FENCE_ANDROID,NULL);
    if (sync==EGL_NO_SYNC_KHR) { eglGetError(); return -1; }
    glFlush();
    int fd=duplicate(display,sync);
    destroy(display,sync);
    if (fd<0) eglGetError();
    return fd;
}
