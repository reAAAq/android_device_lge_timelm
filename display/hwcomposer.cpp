// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <EGL/egl.h>
#include <cutils/atomic.h>
#include <cutils/log.h>
#include "dpu.h"

namespace {
struct Composer {
    hwc_composer_device_t device;
    const gralloc_module_t *gralloc;
    const hwc_procs_t *callbacks;
    hwc_layer_list_t *prepared;
    volatile int32_t software;
};

int prepare(hwc_composer_device_t *device, hwc_layer_list_t *list) {
    Composer *c=reinterpret_cast<Composer *>(device);
    c->prepared=NULL;
    if (!list || !list->numHwLayers) return 0;
    for (size_t i=0;i<list->numHwLayers;++i) {
        list->hwLayers[i].compositionType=HWC_FRAMEBUFFER;
        list->hwLayers[i].hints=0;
    }
    timelm::Request r={list,NULL,0};
    if (!c->gralloc->perform(c->gralloc,timelm::PLAN,&r)) {
        for (size_t i=0;i<list->numHwLayers;++i)
            list->hwLayers[i].compositionType=HWC_OVERLAY;
        c->prepared=list;
    }
    return 0;
}

int present(hwc_composer_device_t *device, hwc_display_t display,
            hwc_surface_t surface, hwc_layer_list_t *list) {
    Composer *c=reinterpret_cast<Composer *>(device);
    bool overlay=list && c->prepared==list && list->numHwLayers;
    c->prepared=NULL;
    if (!display && !surface && !list) return 0; // Display release.
    if (!overlay) {
        android_atomic_inc(&c->software);
        return eglSwapBuffers((EGLDisplay)display,(EGLSurface)surface) ? 0 : HWC_EGL_ERROR;
    }
    timelm::Request r={list,NULL,0};
    int err=c->gralloc->perform(c->gralloc,timelm::PRESENT,&r);
    // A failed real commit leaves the previous scanout intact. The mixer
    // latches into software mode. Request an immediate complete redraw.
    if (err && c->callbacks && c->callbacks->invalidate)
        c->callbacks->invalidate(const_cast<hwc_procs_t *>(c->callbacks));
    return err;
}

void dump(hwc_composer_device_t *device, char *out, int size) {
    if (!out || size<=0) return;
    Composer *c=reinterpret_cast<Composer *>(device);
    int n=snprintf(out,size,"  timelm HWC 0.1 software=%d\n",c->software);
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
