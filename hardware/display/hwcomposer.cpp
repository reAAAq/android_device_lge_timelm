// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <EGL/egl.h>
#include <cutils/atomic.h>
#include <cutils/log.h>
#include "dpu.h"
#include "layers.h"
#include <cutils/properties.h>
#include "rotation.h"

namespace {
struct Composer {
    hwc_composer_device_t device;
    const gralloc_module_t *gralloc;
    const hwc_procs_t *callbacks;
    hwc_layer_list_t *prepared;
    volatile int32_t software;
    volatile int32_t held, full, mixed, failures;
    bool blend;
    bool displayed;
    int64_t freezeStart;
};

// Leave both the KMS front and EGL back buffer in place while the stock
// rotation surface would cover the screen with an uninitialised texture.
// Never change HWC_SKIP_LAYER or retain input handles across set().
static bool keepFront(Composer *c, const hwc_layer_list_t *list) {
    if (!c->displayed || !list ||
        !timelm::snapshotOnTop(list->hwLayers,list->numHwLayers)) {
        c->freezeStart=0;
        return false;
    }
    timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return false;
    int64_t ms=(int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
    if (!c->freezeStart) c->freezeStart=ms;
    // Fail open if a different synthetic surface has matching geometry.
    return ms-c->freezeStart<350;
}

int prepare(hwc_composer_device_t *device, hwc_layer_list_t *list) {
    Composer *c=reinterpret_cast<Composer *>(device);
    c->prepared=NULL;
    if (!list || !list->numHwLayers) return 0;
    for (size_t i=0;i<list->numHwLayers;++i) {
        list->hwLayers[i].compositionType=HWC_FRAMEBUFFER;
        list->hwLayers[i].hints=0;
    }
    c->blend=false;
    char mode[PROPERTY_VALUE_MAX];
    property_get("debug.timelm.compose",mode,"auto");
    if (!strcmp(mode,"client")) return 0;
    int n=list->numHwLayers;
    // The 0.1 ABI presents the client target via framebuffer->post inside
    // eglSwapBuffers. Submit a contiguous suffix only, preserving z order.
    for (int k=n<=timelm::MAX_LAYERS ? n : timelm::MAX_LAYERS-1;k>0;--k) {
        union { uint64_t align; char bytes[sizeof(hwc_layer_list_t)+
            timelm::MAX_LAYERS*sizeof(hwc_layer_t)]; } tmp={};
        hwc_layer_list_t *sub=reinterpret_cast<hwc_layer_list_t *>(tmp.bytes);
        sub->numHwLayers=k;
        memcpy(sub->hwLayers,list->hwLayers+n-k,sizeof(hwc_layer_t)*k);
        timelm::Request r={sub,NULL,0};
        if (c->gralloc->perform(c->gralloc,k==n ? timelm::PLAN : timelm::MIX,&r))
            continue;
        for (int i=n-k;i<n;++i) list->hwLayers[i].compositionType=HWC_OVERLAY;
        c->prepared=list;
        c->blend=k!=n;
        break;
    }
    return 0;
}

int present(hwc_composer_device_t *device, hwc_display_t display,
            hwc_surface_t surface, hwc_layer_list_t *list) {
    Composer *c=reinterpret_cast<Composer *>(device);
    bool overlay=list && c->prepared==list && list->numHwLayers;
    c->prepared=NULL;
    if (!display && !surface && !list) {
        c->displayed=false;
        c->freezeStart=0;
        return 0;
    }
    if (keepFront(c,list)) {
        android_atomic_inc(&c->held);
        return 0;
    }
    if (!overlay || c->blend) {
        timelm::Request request={};
        if (overlay && c->gralloc->perform(c->gralloc,timelm::ARM_MIX,&request)) return -EINVAL;
        bool posted=eglSwapBuffers((EGLDisplay)display,(EGLSurface)surface);
        if (overlay) c->gralloc->perform(c->gralloc,timelm::DISARM_MIX,&request);
        if (!posted) { android_atomic_inc(&c->failures); return HWC_EGL_ERROR; }
        android_atomic_inc(overlay ? &c->mixed : &c->software);
        c->displayed=true;
        return 0;
    }
    timelm::Request r={list,NULL,0};
    int err=c->gralloc->perform(c->gralloc,timelm::PRESENT,&r);
    if (!err) { c->displayed=true; android_atomic_inc(&c->full); }
    else android_atomic_inc(&c->failures);
    // A failed real commit leaves the previous scanout intact. The mixer
    // latches into software mode. Request an immediate complete redraw.
    if (err && c->callbacks && c->callbacks->invalidate)
        c->callbacks->invalidate(const_cast<hwc_procs_t *>(c->callbacks));
    return err;
}

void dump(hwc_composer_device_t *device, char *out, int size) {
    if (!out || size<=0) return;
    Composer *c=reinterpret_cast<Composer *>(device);
    int n=snprintf(out,size,"  timelm HWC 0.1 software=%d held=%d full=%d mixed=%d failures=%d\n",
                   c->software,c->held,c->full,c->mixed,c->failures);
    if (n<=0 || n>=size) return;
    timelm::Request r={NULL,out+n,size-n};
    c->gralloc->perform(c->gralloc,timelm::REPORT,&r);
}
void callbacks(hwc_composer_device_t *device, const hwc_procs_t *procs) {
    reinterpret_cast<Composer *>(device)->callbacks=procs;
}
int closeDevice(hw_device_t *device) { free(device); return 0; }

int openDevice(const hw_module_t *module, const char *name, hw_device_t **out) {
    if (!name || !out || strcmp(name,HWC_HARDWARE_COMPOSER)) return -EINVAL;
    const hw_module_t *allocator=NULL;
    if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID,&allocator) || !allocator) return -ENODEV;
    const gralloc_module_t *gralloc=reinterpret_cast<const gralloc_module_t *>(allocator);
    if (!gralloc->perform) return -ENODEV;
    Composer *c=static_cast<Composer *>(calloc(1,sizeof(*c)));
    if (!c) return -ENOMEM;
    c->gralloc=gralloc;
    c->device.common.tag=HARDWARE_DEVICE_TAG;
    c->device.common.version=HWC_API_VERSION;
    c->device.common.module=const_cast<hw_module_t *>(module);
    c->device.common.close=closeDevice;
    c->device.prepare=prepare;
    c->device.set=present;
    c->device.dump=dump;
    c->device.registerProcs=callbacks;
    *out=&c->device.common;
    return 0;
}
static hw_module_methods_t methods={ open: openDevice };
}

hwc_module_t HAL_MODULE_INFO_SYM={
    common: {
        tag: HARDWARE_MODULE_TAG,
        version_major: 1,
        version_minor: 0,
        id: HWC_HARDWARE_MODULE_ID,
        name: "Timelm SDE hardware composer",
        author: "Timelm",
        methods: &methods
    }
};
