/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <hardware/gralloc.h>
#include <ui/android_native_buffer.h>
#include <android/log.h>
#include <unistd.h>
#include "../bridge/transport.h"
#include "window.h"
#include "layout.h"

static struct target {
    ANativeWindow *win;
    int width, height, active;
    unsigned posted;
    int direct, acquired, format, stride;
    int last, replace;
    android_native_buffer_t *buffers[FRAME_SLOTS];
} targets[SLOTS];
static const gralloc_module_t *mapper;
static const int usage=GRALLOC_USAGE_SW_READ_OFTEN|GRALLOC_USAGE_SW_WRITE_OFTEN;
#ifdef TIMELM_APPS
#define PROBE_USAGE (usage | TIMELM_LINEAR_USAGE)
#else
#define PROBE_USAGE usage
#endif

/* Gingerbread caches Surface::query dimensions until a new dequeue. */
int window_geometry(ANativeWindow *w, int *width, int *height, int *format)
{
    android_native_buffer_t *b=NULL;
    if (!w || w->common.magic!=ANDROID_NATIVE_WINDOW_MAGIC ||
        !w->cancelBuffer || native_window_set_usage(w,PROBE_USAGE) ||
        w->dequeueBuffer(w,&b) || !b) return 0;
    *width=b->width;
    *height=b->height;
    *format=b->format;
    return !w->cancelBuffer(w,b);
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
    *t=(struct target){.width=w,.height=h,.acquired=-1,.last=-1};
#ifdef TIMELM_APPS
    t->direct=1;
    if (native_window_set_buffer_count(win,FRAME_SLOTS)) return 0;
#else
    t->direct=!access("/data/local/tmp/timelm-e105/direct",F_OK);
    if (t->direct && !access("/data/local/tmp/timelm-e105/triple",F_OK) &&
        native_window_set_buffer_count(win,FRAME_SLOTS)) return 0;
#endif
    android_native_rect_t crop={0,0,w,h};
    if (native_window_set_crop(win,&crop)) return 0;
    if (!t->direct && (uint64_t)w*h*4>REGION) return 0;
    if (t->direct) {
        /* Layer::lockPageFlip requires the exact requested size. Keep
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
        if (native_window_connect(w,NATIVE_WINDOW_API_EGL)) return 0;
        if (native_window_set_usage(w,usage | (direct_window(id) ? TIMELM_LINEAR_USAGE : 0))) {
            native_window_disconnect(w,NATIVE_WINDOW_API_EGL);
            return 0;
        }
    } else {
        struct target *t=&targets[id];
        if (t->acquired>=0) {
            w->cancelBuffer(w,t->buffers[t->acquired]);
            t->acquired=-1;
        }
        native_window_disconnect(w,NATIVE_WINDOW_API_EGL);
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

int begin_window(unsigned id)
{
    if (!direct_window(id)) return 1;
    struct target *t=&targets[id];
    ANativeWindow *w=t->win;
    if (t->acquired<0) {
        android_native_buffer_t *b=NULL;
        if (!t->active || w->dequeueBuffer(w,&b) || !b) return 0;
        int slot=0;
        while (slot<FRAME_SLOTS && t->buffers[slot] && t->buffers[slot]!=b) slot++;
        // The queue depth is fixed, but Surface may reallocate individual
        // GraphicBuffers on rotation. Never evict the current EGL target.
        if (slot==FRAME_SLOTS) {
            slot=t->replace;
            if (slot==t->last) slot=(slot+1)%FRAME_SLOTS;
            t->replace=(slot+1)%FRAME_SLOTS;
        }
        android_native_buffer_t *old=t->buffers[slot];
        const native_handle_t *handle=b->handle;
        if (b->width!=t->width || b->height!=t->height ||
            b->stride!=t->stride || b->format!=t->format ||
            !handle || handle->numFds!=1 || handle->numInts!=6 ||
            handle->data[1]!=0x3141592 || handle->data[2] || handle->data[4] ||
            w->lockBuffer(w,b) ||
            (old!=b && !import_buffer(handle->data[0],ARGS(id,slot,b->stride)))) {
            __android_log_print(ANDROID_LOG_ERROR,"TimelmWindow",
                "native import rejected %dx%d stride=%d format=%d slot=%d",
                b->width,b->height,b->stride,b->format,slot);
            w->cancelBuffer(w,b);
            return 0;
        }
        if (old!=b) {
            b->common.incRef(&b->common);
            t->buffers[slot]=b;
            if (old) old->common.decRef(&old->common);
        }
        t->acquired=slot;
    }
    if (!call(FRAME_SELECT,ARGS(id,t->acquired),NULL,0)) return 0;
    t->last=t->acquired;
    return 1;
}

int present_window(unsigned id)
{
    struct target *t=&targets[id];
    int slot=t->acquired;
    if (slot<0 || !call(FRAME_DONE,ARGS(id,slot),NULL,0)) return 0;
    android_native_buffer_t *b=t->buffers[slot];
    int stride=b->stride;
    if (t->win->queueBuffer(t->win,b)) return 0;
    t->acquired=-1;
    if (++t->posted==1 || !(t->posted%300))
        __android_log_print(ANDROID_LOG_INFO,"TimelmWindow","direct=%u %dx%d stride=%d",
                            t->posted,t->width,t->height,stride);
    return begin_window(id);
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
        w->dequeueBuffer(w,&b) || !b) return 0;
    int err=-EINVAL;
    if (b->width==t->width && b->height==t->height && !w->lockBuffer(w,b)) {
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
        w->cancelBuffer(w,b);
        return 0;
    }
    int format=b->format, stride=b->stride;
    if (w->queueBuffer(w,b)) return 0;
    if (++t->posted==1 || !(t->posted%300))
        __android_log_print(ANDROID_LOG_INFO,"TimelmWindow","posted=%u %dx%d stride=%d format=%d",
                            t->posted,t->width,t->height,stride,format);
    return 1;
}
