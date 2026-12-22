/* SPDX-License-Identifier: Apache-2.0 */
/* A private three-slot consumer. No SurfaceFlinger or displayed buffers. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <hardware/gralloc.h>
#include <system/window.h>
#include <sync/sync.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../window/layout.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"window probe %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { SIZE=64, BYTES=SIZE*SIZE*4 };
static struct ANativeWindowBuffer buffers[3];
static int refs, front, posted;
static void inc(struct android_native_base_t *b) { (void)b; refs++; }
static void dec(struct android_native_base_t *b) { (void)b; refs--; }
static int query(const struct ANativeWindow *w,int key,int *result)
{
    (void)w;
    CHECK(key==NATIVE_WINDOW_MIN_UNDEQUEUED_BUFFERS);
    *result=1;
    return 0;
}
static int perform(struct ANativeWindow *w,int op,...)
{
    (void)w;
    CHECK(op==NATIVE_WINDOW_SET_USAGE || op==NATIVE_WINDOW_SET_BUFFER_COUNT);
    return 0;
}
static int dequeue(struct ANativeWindow *w,struct ANativeWindowBuffer **buf,int *fd)
{
    (void)w;
    *fd=-1;
    *buf=&buffers[front];
    return 0;
}
static int cancel(struct ANativeWindow *w,struct ANativeWindowBuffer *b,int fd)
{
    (void)w; (void)b;
    if (fd>=0) close(fd);
    return 0;
}
static int consume(struct ANativeWindow *w,struct ANativeWindowBuffer *b,int fence)
{
    (void)w;
    CHECK(b==&buffers[front] && fence>=0);
    CHECK(!sync_wait(fence,2000));
    close(fence);
    int fd=b->handle->data[0];
    uint64_t flags=1;
    CHECK(!ioctl(fd,_IOW('b',0,uint64_t),&flags));
    unsigned *data=mmap(NULL,BYTES,PROT_READ,MAP_SHARED,fd,0);
    CHECK(data!=MAP_FAILED);
    for (unsigned i=0;i<SIZE*SIZE;i++) CHECK(data[i]==(0xff00ff00u|(posted%2 ? 255 : 0)));
    munmap(data,BYTES);
    flags=5;
    CHECK(!ioctl(fd,_IOW('b',0,uint64_t),&flags));
    posted++;
    front=posted%3;
    return 0;
}
static struct ANativeWindow win={
    .common={.magic=ANDROID_NATIVE_WINDOW_MAGIC,.version=sizeof(struct ANativeWindow),.incRef=inc,.decRef=dec},
    .query=query,.perform=perform,.dequeueBuffer=dequeue,.queueBuffer=consume,.cancelBuffer=cancel,
};
static void sync_api(EGLDisplay d)
{
    PFNEGLCREATESYNCKHRPROC create=(void *)eglGetProcAddress("eglCreateSyncKHR");
    PFNEGLDESTROYSYNCKHRPROC destroy=(void *)eglGetProcAddress("eglDestroySyncKHR");
    PFNEGLCLIENTWAITSYNCKHRPROC client=(void *)eglGetProcAddress("eglClientWaitSyncKHR");
    PFNEGLWAITSYNCKHRPROC wait=(void *)eglGetProcAddress("eglWaitSyncKHR");
    PFNEGLGETSYNCATTRIBKHRPROC get=(void *)eglGetProcAddress("eglGetSyncAttribKHR");
    PFNEGLDUPNATIVEFENCEFDANDROIDPROC copy=(void *)eglGetProcAddress("eglDupNativeFenceFDANDROID");
    CHECK(create && destroy && client && wait && get && copy);
    CHECK(strstr(eglQueryString(d,EGL_EXTENSIONS),"EGL_ANDROID_native_fence_sync"));
    glClear(GL_COLOR_BUFFER_BIT);
    EGLSyncKHR fence=create(d,EGL_SYNC_NATIVE_FENCE_ANDROID,NULL);
    CHECK(fence);
    int fd=copy(d,fence);
    CHECK(fd>=0 && destroy(d,fence));
    EGLint status;
    CHECK(!get(d,fence,EGL_SYNC_STATUS_KHR,&status) && eglGetError()==EGL_BAD_PARAMETER);
    EGLint attrs[]={EGL_SYNC_NATIVE_FENCE_FD_ANDROID,fd,EGL_NONE};
    EGLSyncKHR imported=create(d,EGL_SYNC_NATIVE_FENCE_ANDROID,attrs);
    CHECK(imported && wait(d,imported,0));
    CHECK(client(d,imported,0,2000000000ULL)==EGL_CONDITION_SATISFIED_KHR);
    CHECK(get(d,imported,EGL_SYNC_STATUS_KHR,&status) && status==EGL_SIGNALED_KHR);
    CHECK(destroy(d,imported) && fcntl(fd,F_GETFD)<0);
    EGLSyncKHR khr=create(d,EGL_SYNC_FENCE_KHR,NULL);
    CHECK(khr && client(d,khr,EGL_SYNC_FLUSH_COMMANDS_BIT_KHR,2000000000ULL)==EGL_CONDITION_SATISFIED_KHR);
    CHECK(destroy(d,khr));
    puts("PASS EGL native fence export, reimport, GPU wait, client wait and KHR fence");
}

int main(void)
{
    int ion=open("/dev/ion",O_RDWR);
    CHECK(ion>=0);
    for (int i=0;i<3;i++) {
        struct ion_req { uint64_t size; uint32_t mask, flags, fd, reserved; };
        struct ion_req req={BYTES,1u<<25,1,0,0};
        CHECK(!ioctl(ion,_IOWR('I',0,struct ion_req),&req));
        native_handle_t *h=calloc(1,sizeof(*h)+7*sizeof(int));
        CHECK(h);
        h->version=sizeof(*h); h->numFds=1; h->numInts=6;
        h->data[0]=req.fd; h->data[1]=0x3141592; h->data[2]=TIMELM_DMA;
        buffers[i]=(struct ANativeWindowBuffer){
            .common={.magic=ANDROID_NATIVE_BUFFER_MAGIC,.version=sizeof(buffers[i]),.incRef=inc,.decRef=dec},
            .width=SIZE,.height=SIZE,.stride=SIZE,.format=HAL_PIXEL_FORMAT_RGBA_8888,.handle=h};
    }
    close(ion);
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(d && eglInitialize(d,NULL,NULL));
    EGLConfig cfg;
    EGLint n,attrs[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    CHECK(eglChooseConfig(d,attrs,&cfg,1,&n) && n==1);
    EGLint api[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLContext ctx=eglCreateContext(d,cfg,NULL,api);
    EGLSurface s=eglCreateWindowSurface(d,cfg,&win,NULL);
    CHECK(s && ctx && eglMakeCurrent(d,s,s,ctx));
    sync_api(d);
    for (int i=0;i<180;i++) {
        glClearColor(i%2,1,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (i==1) {
            unsigned result=0;
            GLint format=0;
            glGetIntegerv(GL_IMPLEMENTATION_COLOR_READ_FORMAT,&format);
            glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,&result);
            printf("Window read format=%x pixel=%08x\n",format,result);
            CHECK(glGetError()==GL_NO_ERROR && result==0xff00ffffu);
        }
        CHECK(eglSwapBuffers(d,s));
    }
    CHECK(posted==180);
    PFNEGLCREATEIMAGEKHRPROC create=(void *)eglGetProcAddress("eglCreateImageKHR");
    PFNEGLDESTROYIMAGEKHRPROC destroy=(void *)eglGetProcAddress("eglDestroyImageKHR");
    void (*image)(GLenum,void *)=(void *)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    CHECK(create && destroy && image);
    GLuint texture,fb;
    glGenFramebuffers(1,&fb);
    glBindFramebuffer(GL_FRAMEBUFFER,fb);
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    EGLImageKHR held[3];
    for (unsigned i=0;i<3;i++) {
        held[i]=create(d,EGL_NO_CONTEXT,EGL_NATIVE_BUFFER_ANDROID,&buffers[i],NULL);
        CHECK(held[i]!=EGL_NO_IMAGE_KHR);
    }
    for (unsigned i=0;i<9;i++) {
        unsigned slot=i%3;
        image(GL_TEXTURE_2D,held[slot]);
        CHECK(glGetError()==GL_NO_ERROR);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
        unsigned pixel=0;
        glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,&pixel);
        CHECK(glGetError()==GL_NO_ERROR && pixel==(slot==1 ? 0xff00ff00u : 0xff00ffffu));
    }
    for (unsigned i=0;i<3;i++) CHECK(destroy(d,held[i]));
    glDeleteFramebuffers(1,&fb);
    glDeleteTextures(1,&texture);
    puts("PASS three EGLImage buffers rebound nine times and read through an FBO");
    CHECK(eglReleaseThread() && eglDestroySurface(d,s) && eglDestroyContext(d,ctx));
    CHECK(eglTerminate(d) && !refs);
    for (int i=0;i<3;i++) {
        close(buffers[i].handle->data[0]);
        free((void *)buffers[i].handle);
    }
    puts("PASS 180 native acquire fences and three ION slots with exact pixels");
    return 0;
}
