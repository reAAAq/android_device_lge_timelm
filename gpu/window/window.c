/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <hardware/gralloc.h>
#include <ui/android_native_buffer.h>
#include <android/log.h>
#include "../bridge/wire.h"
#include "window.h"

static struct target {
    ANativeWindow *win;
    int width, height, active;
    unsigned posted;
} targets[SLOTS];
static const gralloc_module_t *mapper;
static const int usage=GRALLOC_USAGE_SW_READ_OFTEN|GRALLOC_USAGE_SW_WRITE_OFTEN;

/* CM7 caches the previous orientation in Surface::query() until dequeue. */
int window_geometry(ANativeWindow *w, int *width, int *height)
{
    android_native_buffer_t *b=NULL;
    if (!w || w->common.magic!=ANDROID_NATIVE_WINDOW_MAGIC ||
        !w->cancelBuffer || native_window_set_usage(w,usage) ||
        w->dequeueBuffer(w,&b) || !b) return 0;
    *width=b->width;
    *height=b->height;
    return !w->cancelBuffer(w,b);
}

int has_window(unsigned id) { return id<SLOTS && targets[id].win!=NULL; }
int attach_window(unsigned id, ANativeWindow *win, int w, int h)
{
    if (!id || id>=SLOTS || targets[id].win || !win ||
        win->common.magic!=ANDROID_NATIVE_WINDOW_MAGIC) return 0;
    if (!mapper) {
        const hw_module_t *module=NULL;
        if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID,&module) || !module) return 0;
        mapper=(const gralloc_module_t *)module;
    }
    win->common.incRef(&win->common);
    targets[id]=(struct target){win,w,h,0,0};
    return 1;
}
int bind_window(unsigned id, int active)
{
    if (!has_window(id) || targets[id].active==active) return 1;
    ANativeWindow *w=targets[id].win;
    if (active) {
        if (native_window_connect(w,NATIVE_WINDOW_API_EGL)) return 0;
        if (native_window_set_usage(w,usage)) {
            native_window_disconnect(w,NATIVE_WINDOW_API_EGL);
            return 0;
        }
    } else native_window_disconnect(w,NATIVE_WINDOW_API_EGL);
    targets[id].active=active;
    return 1;
}
void release_window(unsigned id)
{
    if (!has_window(id)) return;
    ANativeWindow *w=targets[id].win;
    bind_window(id,0);
    w->common.decRef(&w->common);
    memset(&targets[id],0,sizeof(targets[id]));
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
