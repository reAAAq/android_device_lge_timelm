/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <hardware/gralloc.h>
#include <system/window.h>
#include <sync/sync.h>
#include <android/log.h>
#include <unistd.h>
#include "../bridge/transport.h"
#include "window.h"
#include "layout.h"

static struct target {
    ANativeWindow *win;
    int width, height, active;
    unsigned posted, deferred;
    int direct, acquired, format, stride;
    android_native_buffer_t *buffers[FRAME_SLOTS];
} targets[SLOTS];
static const gralloc_module_t *mapper;
static const int usage=GRALLOC_USAGE_SW_READ_OFTEN|GRALLOC_USAGE_SW_WRITE_OFTEN;
#ifdef TIMELM_APPS
#define PROBE_USAGE (usage | TIMELM_LINEAR_USAGE)
#else
#define PROBE_USAGE usage
#endif

/* This transport has one command stream and one current draw surface.
 * Record commands while the display still owns the next slot, but never
 * submit those commands until the release fence has signalled. */
static struct target *pending;
static int pending_fd=-1;

static int wait_buffer(ANativeWindow *w, android_native_buffer_t *b, int fd)
{
    if (fd>=0) {
        if (sync_wait(fd,3000)) {
            w->cancelBuffer(w,b,fd);
            return -1;
        }
        close(fd);
    }
    return 0;
}

int wait_window_batch(void)
{
    struct target *t=pending;
    if (!t) return 1;
    int fd=pending_fd;
    pending=NULL;
    pending_fd=-1;
    if (!wait_buffer(t->win,t->buffers[t->acquired],fd)) return 1;
    t->acquired=-1;
    return 0;
}

static int acquire(ANativeWindow *w, android_native_buffer_t **b)
{
    int fd=-1;
    if (w->dequeueBuffer(w,b,&fd) || !*b) return -1;
    return wait_buffer(w,*b,fd);
}

/* Dequeue to observe the current dimensions across rotation. */
int window_geometry(ANativeWindow *w, int *width, int *height, int *format)
{
    android_native_buffer_t *b=NULL;
    if (!w || w->common.magic!=ANDROID_NATIVE_WINDOW_MAGIC ||
        !w->cancelBuffer || native_window_set_usage(w,PROBE_USAGE) ||
        acquire(w,&b)) return 0;
    *width=b->width;
    *height=b->height;
    *format=b->format;
    return !w->cancelBuffer(w,b,-1);
}

int has_window(unsigned id) { return id<SLOTS && targets[id].win!=NULL; }
int attach_window(unsigned id, ANativeWindow *win, int w, int h, int format)
{
    if (!id || id>=SLOTS || targets[id].win || !win ||
        win->common.magic!=ANDROID_NATIVE_WINDOW_MAGIC) return 0;
    if (!mapper) {
        const hw_module_t *module=NULL;
        if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID,&module) || !module) return 0;
        mapper=(const gralloc_module_t *)module;
    }
    struct target *t=&targets[id];
    *t=(struct target){.width=w,.height=h,.acquired=-1};
#ifdef TIMELM_APPS
    t->direct=1;
    int minimum=0;
    if (win->query(win,NATIVE_WINDOW_MIN_UNDEQUEUED_BUFFERS,&minimum) ||
        minimum>=FRAME_SLOTS || native_window_set_buffer_count(win,FRAME_SLOTS)) return 0;
#else
    t->direct=!access("/data/local/tmp/timelm-e105/direct",F_OK);
    if (t->direct && !access("/data/local/tmp/timelm-e105/triple",F_OK) &&
        native_window_set_buffer_count(win,FRAME_SLOTS)) return 0;
#endif
    if (!t->direct && (uint64_t)w*h*4>REGION) return 0;
    if (t->direct) {
        /* SurfaceTextureClient clears crop on a geometry change. Leave
         * the window at its real size and let gralloc align the storage. */
        int bpp=format==HAL_PIXEL_FORMAT_RGB_565 ? 2 : 4;
        if (format!=HAL_PIXEL_FORMAT_RGBA_8888 && format!=HAL_PIXEL_FORMAT_RGBX_8888 &&
            format!=HAL_PIXEL_FORMAT_RGB_565) return 0;
        t->format=format;
        t->stride=linear_stride(w,bpp);
        if ((uint64_t)t->stride*linear_rows(h)*bpp>MAX_IMPORT) return 0;
    }
    win->common.incRef(&win->common);
    t->win=win;
    return 1;
}
int bind_window(unsigned id, int active)
{
    if (!has_window(id) || targets[id].active==active) return 1;
    ANativeWindow *w=targets[id].win;
    if (active) {
        /* libEGL owns connect/disconnect for the entire surface lifetime. */
        if (native_window_set_usage(w,usage | (direct_window(id) ? TIMELM_LINEAR_USAGE : 0))) {
            return 0;
        }
    } else {
        struct target *t=&targets[id];
        if (t->acquired>=0) {
            int fd=-1;
            if (pending==t) {
                fd=pending_fd;
                pending=NULL;
                pending_fd=-1;
            }
            w->cancelBuffer(w,t->buffers[t->acquired],fd);
            t->acquired=-1;
        }
    }
    targets[id].active=active;
    return 1;
}
void release_window(unsigned id)
{
    if (!has_window(id)) return;
    ANativeWindow *w=targets[id].win;
    bind_window(id,0);
    struct target *t=&targets[id];
    for (int i=0;i<FRAME_SLOTS;i++) {
        android_native_buffer_t *b=t->buffers[i];
        if (b) b->common.decRef(&b->common);
    }
    w->common.decRef(&w->common);
    memset(&targets[id],0,sizeof(targets[id]));
}

int direct_window(unsigned id) { return has_window(id) && targets[id].direct; }

static int next_window(unsigned id,int batch)
{
    if (!direct_window(id)) return 1;
    struct target *t=&targets[id];
    ANativeWindow *w=t->win;
    if (t->acquired<0) {
        android_native_buffer_t *b=NULL;
        int fd=-1;
        if (!t->active || w->dequeueBuffer(w,&b,&fd) || !b) return 0;
        int slot=0;
        while (slot<FRAME_SLOTS && t->buffers[slot] && t->buffers[slot]!=b) slot++;
        const native_handle_t *handle=b->handle;
        const int reset=slot==FRAME_SLOTS || b->width!=t->width || b->height!=t->height;
        // New buffers, resize and explicit make-current still complete
        // synchronously. Only a validated, imported slot can be batched.
        if (batch && !pending && !reset && t->buffers[slot]==b) {
            if (!queue(FRAME_SELECT,ARGS(id,slot,1),NULL,0)) {
                w->cancelBuffer(w,b,fd);
                return 0;
            }
            if (fd>=0) pending=t;
            pending_fd=fd;
            t->acquired=slot;
            ++t->deferred;
            return 1;
        }
        if (wait_buffer(w,b,fd)) return 0;
        if (reset) slot=0;
        const int bytes=t->format==HAL_PIXEL_FORMAT_RGB_565 ? 2 : 4;
        if (b->width<1 || b->width>4096 || b->height<1 || b->height>4096 ||
            b->stride!=linear_stride(b->width,bytes) || b->format!=t->format ||
            (uint64_t)b->stride*linear_rows(b->height)*bytes>MAX_IMPORT ||
            !handle || handle->numFds!=1 || handle->numInts!=6 ||
            handle->data[1]!=0x3141592 || handle->data[4] ||
            (handle->data[2] && handle->data[2]!=TIMELM_DMA &&
                !(handle->data[2]==1 && (b->usage&GRALLOC_USAGE_HW_FB))) ||
            ((reset || !t->buffers[slot]) && !import_buffer(handle->data[0],
                ARGS(id,slot,b->stride,b->width,b->height,reset)))) {
            __android_log_print(ANDROID_LOG_ERROR,"TimelmWindow",
                "native import rejected %dx%d stride=%d format=%d slot=%d",
                b->width,b->height,b->stride,b->format,slot);
            w->cancelBuffer(w,b,-1);
            return 0;
        }
        if (reset) {
            for (int j=0;j<FRAME_SLOTS;++j) {
                android_native_buffer_t *old=t->buffers[j];
                if (old) old->common.decRef(&old->common);
                t->buffers[j]=NULL;
            }
            t->width=b->width;
            t->height=b->height;
            t->stride=b->stride;
            __android_log_print(ANDROID_LOG_INFO,"TimelmWindow","rebind %dx%d",t->width,t->height);
        }
        if (!t->buffers[slot]) {
            b->common.incRef(&b->common);
            t->buffers[slot]=b;
        }
        t->acquired=slot;
    }
    return call(FRAME_SELECT,ARGS(id,t->acquired),NULL,0)!=0;
}

int begin_window(unsigned id)
{
    return next_window(id,0);
}

int present_window(unsigned id)
{
    struct target *t=&targets[id];
    int slot=t->acquired;
    if (slot<0) return 0;
    int fence;
    unsigned done=finish_window(id,slot,&fence);
    if (!done) return 0;
    android_native_buffer_t *b=t->buffers[slot];
    int stride=b->stride;
    /* queueBuffer takes ownership even on failure. Ashmem needs the
     * synchronous cache handoff and arrives with fence == -1. */
    t->acquired=-1;
    if (t->win->queueBuffer(t->win,b,fence)) return 0;
    if (++t->posted==1 || !(t->posted%300))
        __android_log_print(ANDROID_LOG_INFO,"TimelmWindow","direct=%u %dx%d stride=%d sync=%s deferred=%u",
                            t->posted,t->width,t->height,stride,done==3 ? "native" : done==2 ? "KHR" : "finish",t->deferred);
    return next_window(id,1);
}

static int copy_rows(const android_native_buffer_t *b, void *dest, const uint8_t *rgba)
{
    const int width=b->width, height=b->height;
    if (b->stride<width || !dest) return -EINVAL;
    /* glReadPixels starts at the bottom. Gralloc stride is in pixels. */
    for (int y=0; y<height; ++y) {
        const uint8_t *src=rgba+4*width*(height-1-y);
        if (b->format==HAL_PIXEL_FORMAT_RGBA_8888 || b->format==HAL_PIXEL_FORMAT_RGBX_8888) {
            memcpy((uint32_t *)dest+y*b->stride,src,width*4);
        } else if (b->format==HAL_PIXEL_FORMAT_RGB_565) {
            uint16_t *row=(uint16_t *)dest+y*b->stride;
            for (int x=0; x<width; ++x, src+=4)
                row[x]=((src[0]&248)<<8)|((src[1]&252)<<3)|(src[2]>>3);
        } else return -EINVAL;
    }
    return 0;
}
int post_window(unsigned id, const unsigned char *rgba, unsigned bytes)
{
    if (!has_window(id)) return 0;
    struct target *t=&targets[id];
    ANativeWindow *w=t->win;
    android_native_buffer_t *b=NULL;
    if (!t->active || bytes!=4u*t->width*t->height ||
        acquire(w,&b) || !b) return 0;
    int err=-EINVAL;
    if (b->width==t->width && b->height==t->height) {
        void *pixels=NULL;
        err=mapper->lock(mapper,b->handle,usage,0,0,b->width,b->height,&pixels);
        if (!err) {
            err=copy_rows(b,pixels,rgba);
            if (mapper->unlock(mapper,b->handle)) err=-EIO;
        }
    }
    if (err) {
        __android_log_print(ANDROID_LOG_ERROR,"TimelmWindow","reject %dx%d vs %dx%d format=%d err=%d",
                            b->width,b->height,t->width,t->height,b->format,err);
        w->cancelBuffer(w,b,-1);
        return 0;
    }
    int format=b->format, stride=b->stride;
    if (w->queueBuffer(w,b,-1)) return 0;
    if (++t->posted==1 || !(t->posted%300))
        __android_log_print(ANDROID_LOG_INFO,"TimelmWindow","posted=%u %dx%d stride=%d format=%d",
                            t->posted,t->width,t->height,stride,format);
    return 1;
}
