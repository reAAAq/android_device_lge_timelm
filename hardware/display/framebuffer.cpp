// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <stdlib.h>
#include "scanout.h"

static int interval(framebuffer_device_t *, int n) { return n == 1 ? 0 : -EINVAL; }

int openFramebuffer(const hw_module_t *module, hw_device_t **out) {
    framebuffer_device_t *d = static_cast<framebuffer_device_t *>(calloc(1, sizeof(*d)));
    if (!d) return -ENOMEM;
    int err = openScreen();
    if (err) {
        free(d);
        return err;
    }
    d->common.tag = HARDWARE_DEVICE_TAG;
    d->common.module = const_cast<hw_module_t *>(module);
    d->common.close = closeScreen;
    d->setSwapInterval = interval;
    d->post = postScanout;
    const_cast<uint32_t&>(d->width) = WIDTH;
    const_cast<uint32_t&>(d->height) = HEIGHT;
    const_cast<int&>(d->stride) = STRIDE;
    const_cast<int&>(d->format) = HAL_PIXEL_FORMAT_RGBX_8888;
    const_cast<float&>(d->xdpi) = DENSITY;
    const_cast<float&>(d->ydpi) = DENSITY;
    const_cast<float&>(d->fps) = 60.0f;
    const_cast<int&>(d->minSwapInterval) = 1;
    const_cast<int&>(d->maxSwapInterval) = 1;
    *out = &d->common;
    return 0;
}
