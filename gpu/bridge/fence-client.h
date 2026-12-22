/* SPDX-License-Identifier: Apache-2.0 */
/* Included once in egl-client.c. Handles never expose a process fd. */
#include <EGL/eglext.h>
#include <errno.h>
#include <poll.h>
#include <time.h>
#include <fcntl.h>

struct fence { unsigned token; EGLenum type,condition; int fd; };
static struct fence fences[SLOTS];
static unsigned next_token;

static int valid_display(EGLDisplay d)
{
    if (d!=DISPLAY) { error=EGL_BAD_DISPLAY; return 0; }
    if (!initialized) { error=EGL_NOT_INITIALIZED; return 0; }
    return 1;
}
static struct fence *get_fence(EGLDisplay d,EGLSyncKHR s)
{
    if (!valid_display(d)) return NULL;
    struct fence *f=&fences[ID(s)%SLOTS];
    if (!s || f->token!=ID(s)) { error=EGL_BAD_PARAMETER; return NULL; }
    return f;
}
static void reset_fences(void)
{
    for (unsigned i=0;i<SLOTS;i++) if (fences[i].token) {
        close(fences[i].fd);
        fences[i].token=0;
    }
}
EGLSyncKHR eglCreateSyncKHR(EGLDisplay d,EGLenum type,const EGLint *attrs)
{
    CLIENT_GUARD;
    if (!valid_display(d)) return EGL_NO_SYNC_KHR;
    if (type!=EGL_SYNC_FENCE_KHR && type!=EGL_SYNC_NATIVE_FENCE_ANDROID) {
        error=EGL_BAD_ATTRIBUTE;
        return EGL_NO_SYNC_KHR;
    }
    int fd=-1;
    if (attrs && attrs[0]!=EGL_NONE) {
        if (type!=EGL_SYNC_NATIVE_FENCE_ANDROID || attrs[0]!=EGL_SYNC_NATIVE_FENCE_FD_ANDROID ||
            attrs[1]<-1 || attrs[2]!=EGL_NONE) {
            error=EGL_BAD_ATTRIBUTE;
            return EGL_NO_SYNC_KHR;
        }
        fd=attrs[1];
    }
    if (!current) { error=EGL_BAD_MATCH; return EGL_NO_SYNC_KHR; }
    for (unsigned i=0;i<SLOTS;i++) {
        if (!++next_token) ++next_token;
        struct fence *f=&fences[next_token%SLOTS];
        if (f->token) continue;
        EGLenum cond=fd<0 ? EGL_SYNC_PRIOR_COMMANDS_COMPLETE_KHR : EGL_SYNC_NATIVE_FENCE_SIGNALED_ANDROID;
        if (fd<0) fd=export_sync_file();
        if (fd<0) break;
        *f=(struct fence){next_token,type,cond,fd};
        return (EGLSyncKHR)(uintptr_t)next_token;
    }
    error=EGL_BAD_ALLOC;
    return EGL_NO_SYNC_KHR;
}
EGLBoolean eglDestroySyncKHR(EGLDisplay d,EGLSyncKHR s)
{
    CLIENT_GUARD;
    struct fence *f=get_fence(d,s);
    if (!f) return EGL_FALSE;
    close(f->fd);
    f->token=0;
    return EGL_TRUE;
}
static int copy_fence(int fd)
{
    int n=dup(fd);
    if (n>=0 && fcntl(n,F_SETFD,FD_CLOEXEC)) { close(n); n=-1; }
    if (n<0) error=EGL_BAD_ALLOC;
    return n;
}
EGLint eglDupNativeFenceFDANDROID(EGLDisplay d,EGLSyncKHR s)
{
    CLIENT_GUARD;
    struct fence *f=get_fence(d,s);
    if (!f) return -1;
    if (f->type!=EGL_SYNC_NATIVE_FENCE_ANDROID) { error=EGL_BAD_PARAMETER; return -1; }
    return copy_fence(f->fd);
}
static uint64_t monotonic_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (uint64_t)ts.tv_sec*1000000000+ts.tv_nsec;
}
static int poll_fence(int fd,EGLTimeKHR timeout)
{
    uint64_t start=monotonic_ns(),elapsed=0;
    struct pollfd p={fd,POLLIN,0};
    do {
        uint64_t left=timeout-elapsed;
        int ms=left>60000000000ULL ? 60000 : (int)((left+999999)/1000000);
        int n=poll(&p,1,ms);
        if (n>0) return p.revents&POLLIN ? 1 : -1;
        if (n<0 && errno!=EINTR) return -1;
        elapsed=monotonic_ns()-start;
    } while (elapsed<timeout);
    return 0;
}
EGLint eglClientWaitSyncKHR(EGLDisplay d,EGLSyncKHR s,EGLint flags,EGLTimeKHR timeout)
{
    CLIENT_GUARD;
    struct fence *f=get_fence(d,s);
    if (!f) return EGL_FALSE;
    if (flags&~EGL_SYNC_FLUSH_COMMANDS_BIT_KHR) { error=EGL_BAD_PARAMETER; return EGL_FALSE; }
    if (flags && current && !submit()) { error=EGL_BAD_ACCESS; return EGL_FALSE; }
    /* Another thread can submit work or destroy its handle during a wait. */
    int fd=copy_fence(f->fd);
    if (fd<0) return EGL_FALSE;
    leave_client(&guard);
    int done=poll_fence(fd,timeout);
    close(fd);
    guard=enter_client();
    if (done<0) { error=EGL_BAD_ACCESS; return EGL_FALSE; }
    return done ? EGL_CONDITION_SATISFIED_KHR : EGL_TIMEOUT_EXPIRED_KHR;
}
EGLint eglWaitSyncKHR(EGLDisplay d,EGLSyncKHR s,EGLint flags)
{
    CLIENT_GUARD;
    struct fence *f=get_fence(d,s);
    if (!f) return EGL_FALSE;
    if (flags) { error=EGL_BAD_PARAMETER; return EGL_FALSE; }
    if (!current) { error=EGL_BAD_MATCH; return EGL_FALSE; }
    if (!wait_sync_file(f->fd)) { error=EGL_BAD_ACCESS; return EGL_FALSE; }
    return EGL_TRUE;
}
EGLBoolean eglGetSyncAttribKHR(EGLDisplay d,EGLSyncKHR s,EGLint key,EGLint *value)
{
    CLIENT_GUARD;
    struct fence *f=get_fence(d,s);
    if (!f) return EGL_FALSE;
    if (!value) { error=EGL_BAD_PARAMETER; return EGL_FALSE; }
    switch (key) {
    case EGL_SYNC_TYPE_KHR: *value=f->type; break;
    case EGL_SYNC_CONDITION_KHR: *value=f->condition; break;
    case EGL_SYNC_STATUS_KHR: {
        int done=poll_fence(f->fd,0);
        if (done<0) { error=EGL_BAD_ACCESS; return EGL_FALSE; }
        *value=done ? EGL_SIGNALED_KHR : EGL_UNSIGNALED_KHR;
        break;
    }
    default: error=EGL_BAD_ATTRIBUTE; return EGL_FALSE;
    }
    return EGL_TRUE;
}
