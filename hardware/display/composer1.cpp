// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sync/sync.h>
#include <cutils/atomic.h>
#include <cutils/properties.h>
#include "dpu.h"
#include "layers.h"
#include "rotation.h"
#include "vblank.h"

namespace timelm {
namespace {
typedef hwc_composer_device_1_t Device;
typedef hwc_display_contents_1_t List;
enum { PERIOD=16666667 };
struct Composer {
    Device device;
    const gralloc_module_t *gralloc;
    framebuffer_device_t *fb;
    List *prepared;
    int promoted;
    bool mixed, front;
    int64_t freeze;
    volatile int32_t software, held, overlays, blends, waits, failures;
    volatile int32_t hwTicks, timerTicks;
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    const hwc_procs_t *callbacks;
    bool enabled, blank, exiting;
};
static Composer *self(Device *d) { return reinterpret_cast<Composer *>(d); }
static int64_t now() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static void *dispatch(void *arg) {
    Composer *c=static_cast<Composer *>(arg);
    VBlank source;
    Request request={};
    int pipe=c->gralloc->perform(c->gralloc,PIPE,&request);
    int64_t last=0, retry=0;
    pthread_mutex_lock(&c->lock);
    for (;;) {
        while (!c->exiting && (!c->enabled || c->blank || !c->callbacks))
            pthread_cond_wait(&c->wake,&c->lock);
        if (c->exiting) break;
        pthread_mutex_unlock(&c->lock);
        int64_t t=now(), event=0;
        if (pipe>=0 && t>=retry) {
            event=source.wait();
            if (event==-ENODEV && source.openPipe(pipe)) event=source.wait();
            t=now();
            if (event<=0 || event>t+2000000 || t-event>PERIOD*2) {
                source.reset();
                retry=t+500000000;
                event=0;
            }
        }
        if (event>last) {
            last=event;
            android_atomic_inc(&c->hwTicks);
        } else {
            if (!last || last+PERIOD<t) last=t-t%PERIOD;
            last+=PERIOD;
            int64_t delay=last-t;
            if (delay>0) usleep((delay+999)/1000);
            android_atomic_inc(&c->timerTicks);
        }
        pthread_mutex_lock(&c->lock);
        const hwc_procs_t *cb=c->callbacks;
        if (cb && cb->vsync && c->enabled && !c->blank && !c->exiting) {
            pthread_mutex_unlock(&c->lock);
            cb->vsync(cb,HWC_DISPLAY_PRIMARY,last);
            pthread_mutex_lock(&c->lock);
        }
    }
    pthread_mutex_unlock(&c->lock);
    return NULL;
}
static int events(Device *dev,int disp,int event,int enabled) {
    if (disp!=HWC_DISPLAY_PRIMARY || event!=HWC_EVENT_VSYNC) return -EINVAL;
    Composer *c=self(dev);
    pthread_mutex_lock(&c->lock);
    c->enabled=enabled!=0;
    pthread_cond_signal(&c->wake);
    pthread_mutex_unlock(&c->lock);
    return 0;
}
static int blank(Device *dev,int disp,int blanked) {
    if (disp!=HWC_DISPLAY_PRIMARY) return -EINVAL;
    Composer *c=self(dev);
    pthread_mutex_lock(&c->lock);
    c->blank=blanked!=0;
    pthread_cond_signal(&c->wake);
    pthread_mutex_unlock(&c->lock);
    return 0;
}
static void callbacks(Device *dev,const hwc_procs_t *procs) {
    Composer *c=self(dev);
    pthread_mutex_lock(&c->lock);
    c->callbacks=procs;
    pthread_cond_signal(&c->wake);
    pthread_mutex_unlock(&c->lock);
}
static int query(Device *,int what,int *value) {
    if (!value) return -EINVAL;
    switch (what) {
    case HWC_BACKGROUND_LAYER_SUPPORTED: *value=0; break;
    case HWC_VSYNC_PERIOD: *value=PERIOD; break;
    case HWC_DISPLAY_TYPES_SUPPORTED: *value=HWC_DISPLAY_PRIMARY_BIT; break;
    default: return -EINVAL;
    }
    return 0;
}
static int configs(Device *,int display,uint32_t *cfg,size_t *count) {
    if (!count || display!=HWC_DISPLAY_PRIMARY) return -EINVAL;
    if (cfg && *count) cfg[0]=0;
    *count=1;
    return 0;
}
static int attributes(Device *,int display,uint32_t cfg,const uint32_t *attr,int32_t *v) {
    if (display!=HWC_DISPLAY_PRIMARY || cfg || !attr || !v) return -EINVAL;
    for (;*attr!=HWC_DISPLAY_NO_ATTRIBUTE;++attr,++v) {
        switch (*attr) {
        case HWC_DISPLAY_VSYNC_PERIOD: *v=PERIOD; break;
        case HWC_DISPLAY_WIDTH: *v=WIDTH; break;
        case HWC_DISPLAY_HEIGHT: *v=HEIGHT; break;
        case HWC_DISPLAY_DPI_X:
        case HWC_DISPLAY_DPI_Y: *v=DENSITY*1000; break;
        default: return -EINVAL;
        }
    }
    return 0;
}
static void copyLayer(hwc_layer_t &to,const hwc_layer_1_t &from) {
    to.handle=from.handle;
    to.flags=from.flags;
    to.blending=from.blending;
    to.transform=from.transform;
    to.sourceCrop=from.sourceCrop;
    to.displayFrame=from.displayFrame;
    to.visibleRegionScreen=from.visibleRegionScreen;
}
// The adapter passes geometry to the same SDE planner as the legacy HAL.
// A mixed plan can promote only a contiguous suffix above the client target.
static bool plan(Composer *c,List *l,int n,int count) {
    union { uint64_t align; char data[sizeof(hwc_layer_list_t)+MAX_LAYERS*sizeof(hwc_layer_t)]; } raw={};
    hwc_layer_list_t *layers=reinterpret_cast<hwc_layer_list_t *>(raw.data);
    layers->numHwLayers=count;
    for (int i=0;i<count;++i) copyLayer(layers->hwLayers[i],l->hwLayers[n-count+i]);
    Request r={layers,NULL,0,NULL,&l->hwLayers[n-count]};
    if (c->gralloc->perform(c->gralloc,count==n ? PLAN : MIX,&r)) return false;
    for (int i=n-count;i<n;++i) l->hwLayers[i].compositionType=HWC_OVERLAY;
    c->promoted=count;
    c->mixed=count!=n;
    return true;
}
static int prepare(Device *dev,size_t displays,List **lists) {
    Composer *c=self(dev);
    List *l=displays && lists ? lists[0] : NULL;
    c->prepared=NULL;
    c->promoted=0;
    c->mixed=false;
    if (!l || !l->numHwLayers) return 0;
    int n=l->numHwLayers-1;
    if (l->hwLayers[n].compositionType!=HWC_FRAMEBUFFER_TARGET) return -EINVAL;
    c->prepared=l;
    for (int i=0;i<n;++i) {
        l->hwLayers[i].compositionType=HWC_FRAMEBUFFER;
        l->hwLayers[i].hints=0;
    }
    char mode[PROPERTY_VALUE_MAX];
    property_get("debug.timelm.compose",mode,"");
    if (!strcmp(mode,"client")) return 0;
    if (n>0 && n<=MAX_LAYERS && plan(c,l,n,n)) return 0;
    for (int k=n<MAX_LAYERS ? n-1 : MAX_LAYERS-1;k>0;--k)
        if (plan(c,l,n,k)) break;
    return 0;
}
static bool snapshot(Composer *c,List *l,int n) {
    hwc_layer_t layer={};
    if (n>1) copyLayer(layer,l->hwLayers[n-1]);
    if (c->front && snapshotLayer(layer)) {
        for (int i=0;i<n-1;++i) if (l->hwLayers[i].handle) {
            int64_t t=now();
            if (!c->freeze) c->freeze=t;
            return t-c->freeze<350000000LL;
        }
    }
    c->freeze=0;
    return false;
}
static int present(Device *dev,size_t displays,List **lists) {
    Composer *c=self(dev);
    int err=0;
    for (size_t i=0;lists && i<displays;++i) {
        List *l=lists[i];
        if (!l) continue;
        // Only release descriptors for successfully submitted planes escape.
        l->retireFenceFd=-1;
        for (size_t k=0;k<l->numHwLayers;++k) {
            hwc_layer_1_t &a=l->hwLayers[k];
            a.releaseFenceFd=-1;
            int fence=a.acquireFenceFd;
            if (fence<0) continue;
            android_atomic_inc(&c->waits);
            // Leave the promoted suffix and any mixed client target
            // available to the planner until the atomic ioctl returns.
            if (!i && c->prepared==l && c->promoted>0 &&
                k+c->promoted+1>=l->numHwLayers && (k+1<l->numHwLayers || c->mixed))
                continue;
            a.acquireFenceFd=-1;
            if (!i && sync_wait(fence,1000)<0) err=-errno;
            close(fence);
        }
    }
    List *l=displays && lists ? lists[0] : NULL;
    if (!l || !l->numHwLayers) return 0;
    if (l!=c->prepared) err=-EINVAL;
    c->prepared=NULL;
    int n=l->numHwLayers-1;
    buffer_handle_t fb=l->hwLayers[n].handle;
    if (!err && c->promoted) {
        Request r={NULL,NULL,0,c->mixed ? fb : NULL,&l->hwLayers[n-c->promoted],
                   c->mixed ? &l->hwLayers[n] : NULL,&l->retireFenceFd};
        err=c->gralloc->perform(c->gralloc,PRESENT,&r);
        if (!err) android_atomic_inc(c->mixed ? &c->blends : &c->overlays);
        c->freeze=0;
    } else if (!err && fb) {
        if (snapshot(c,l,n)) {
            Request r={NULL,NULL,0,fb};
            err=c->gralloc->perform(c->gralloc,HOLD,&r);
            if (!err) android_atomic_inc(&c->held);
        } else {
            err=c->fb->post(c->fb,fb);
            if (!err) android_atomic_inc(&c->software);
        }
    }
    // HWC owns the original descriptors on success and failure.
    for (int k=0;k<=n;++k) {
        int &fd=l->hwLayers[k].acquireFenceFd;
        if (fd>=0) { close(fd); fd=-1; }
    }
    if (err) {
        android_atomic_inc(&c->failures);
        if (c->callbacks && c->callbacks->invalidate) c->callbacks->invalidate(c->callbacks);
    } else if (fb || c->promoted) c->front=true;
    return err;
}
static void dump(Device *dev,char *out,int size) {
    Composer *c=self(dev);
    if (!out || size<=0) return;
    int n=snprintf(out,size,"  timelm HWC 1.2 software=%d held=%d full=%d mixed=%d waits=%d failures=%d hwVsync=%d timer=%d\n",
                   c->software,c->held,c->overlays,c->blends,c->waits,c->failures,c->hwTicks,c->timerTicks);
    if (n<=0 || n>=size) return;
    Request r={NULL,out+n,size-n,NULL};
    c->gralloc->perform(c->gralloc,REPORT,&r);
}
static int closeDevice(hw_device_t *dev) {
    Composer *c=reinterpret_cast<Composer *>(dev);
    pthread_mutex_lock(&c->lock);
    c->exiting=true;
    pthread_cond_signal(&c->wake);
    pthread_mutex_unlock(&c->lock);
    pthread_join(c->thread,NULL);
    pthread_cond_destroy(&c->wake);
    pthread_mutex_destroy(&c->lock);
    framebuffer_close(c->fb);
    free(c);
    return 0;
}
}
int openComposer1(const hw_module_t *module,const gralloc_module_t *gralloc,hw_device_t **out) {
    Composer *c=static_cast<Composer *>(calloc(1,sizeof(*c)));
    if (!c) return -ENOMEM;
    c->gralloc=gralloc;
    int err=framebuffer_open(&gralloc->common,&c->fb);
    if (err) { free(c); return err; }
    c->device.common.tag=HARDWARE_DEVICE_TAG;
    c->device.common.version=HWC_DEVICE_API_VERSION_1_2;
    c->device.common.module=const_cast<hw_module_t *>(module);
    c->device.common.close=closeDevice;
    c->device.prepare=prepare;
    c->device.set=present;
    c->device.eventControl=events;
    c->device.blank=blank;
    c->device.query=query;
    c->device.dump=dump;
    c->device.registerProcs=callbacks;
    c->device.getDisplayConfigs=configs;
    c->device.getDisplayAttributes=attributes;
    pthread_mutex_init(&c->lock,NULL);
    pthread_cond_init(&c->wake,NULL);
    err=pthread_create(&c->thread,NULL,dispatch,c);
    if (err) {
        pthread_cond_destroy(&c->wake);
        pthread_mutex_destroy(&c->lock);
        framebuffer_close(c->fb);
        free(c);
        return -err;
    }
    *out=&c->device.common;
    return 0;
}
}
