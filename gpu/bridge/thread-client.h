/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <pthread.h>

/* Serialize the shared ticket stream, not the lifetime of a current
 * context. A context switch flushes the previous owner's commands before
 * restoring the destination's own pbuffer or imported window slot. */
struct local {
    EGLint last;
    EGLContext ctx;
    EGLSurface write, read;
    unsigned epoch;
};
static pthread_key_t key;
static pthread_once_t init=PTHREAD_ONCE_INIT;
static pthread_mutex_t lock=PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static struct local *active, *owner[SLOTS], *surface_owner[SLOTS];
static unsigned epoch=1;
static unsigned char delete_ctx[SLOTS], delete_surface[SLOTS];
static unsigned initialized;
static void detach_thread(void *ptr);
static void make_key(void) { if (pthread_key_create(&key,detach_thread)) abort(); }

static void unclaim(struct local *t)
{
    if (t->ctx) owner[ID(t->ctx)]=NULL;
    if (t->write) surface_owner[ID(t->write)]=NULL;
    if (t->read) surface_owner[ID(t->read)]=NULL;
}
static void claim(struct local *t)
{
    t->ctx=current;
    t->read=read_surface;
    t->write=draw;
    if (current) owner[ID(current)]=t;
    if (draw) surface_owner[ID(draw)]=t;
    if (read_surface) surface_owner[ID(read_surface)]=t;
}
static void reap_current(EGLContext ctx, EGLSurface w, EGLSurface r)
{
    if (ctx && !owner[ID(ctx)] && delete_ctx[ID(ctx)])
        eglDestroyContext(DISPLAY,ctx);
    if (w && !surface_owner[ID(w)] && delete_surface[ID(w)])
        eglDestroySurface(DISPLAY,w);
    if (r && r!=w && !surface_owner[ID(r)] && delete_surface[ID(r)])
        eglDestroySurface(DISPLAY,r);
}
int enter_client(void)
{
    pthread_once(&init,make_key);
    pthread_mutex_lock(&lock);
    struct local *t=pthread_getspecific(key);
    if (!t) {
        t=calloc(1,sizeof(*t));
        if (!t || pthread_setspecific(key,t)) abort();
    }
    if (t->epoch!=epoch) *t=(struct local){.last=EGL_SUCCESS,.epoch=epoch};
    if (active!=t) {
        if (active) active->last=error;
        if (initialized && (current || t->ctx)) {
            if (!request(DISPLAY,CURRENT,ARGS(ID(t->write),ID(t->read),ID(t->ctx)),NULL)
#ifdef TIMELM_WINDOW
                || !begin_window(ID(t->write))
#endif
                ) {
                close_channel();
                initialized=0;
                t->last=EGL_CONTEXT_LOST;
            }
        }
        active=t;
        error=t->last;
        current=t->ctx;
        draw=t->write;
        read_surface=t->read;
        select_state(ID(current));
    }
    return initialized && current;
}
void leave_client(int *unused)
{
    (void)unused;
    pthread_mutex_unlock(&lock);
}
static void detach_thread(void *ptr)
{
    struct local *t=ptr;
    pthread_mutex_lock(&lock);
    if (t->epoch==epoch && t->ctx) {
        pthread_setspecific(key,t);
        eglReleaseThread();
        pthread_setspecific(key,NULL);
    }
    if (active==t) active=NULL;
    pthread_mutex_unlock(&lock);
    free(t);
}
