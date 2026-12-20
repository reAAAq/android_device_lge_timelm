// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cutils/log.h>
#include "gralloc_priv.h"
#include "gr.h"
#include "display.h"

// The generic allocator only needs the geometry in single-buffer mode.
// It returns separate ashmem allocations for the native window.
int mapFrameBufferLocked(private_module_t *m) {
    if (m->framebuffer) return 0;
    m->framebuffer = new private_handle_t(-1, FRAME_BYTES, private_handle_t::PRIV_FLAGS_FRAMEBUFFER);
    m->info.xres = WIDTH;
    m->info.yres = HEIGHT;
    m->info.bits_per_pixel = 32;
    m->finfo.line_length = WIDTH * 4;
    m->numBuffers = 1; // gralloc allocates independent ashmem back buffers
    m->xdpi = m->ydpi = DENSITY;
    m->fps = 60.0f;
    LOGI("DSI display %dx%d RGBX8888", WIDTH, HEIGHT);
    return 0;
}

void timelmPost(const void *);
static int post(framebuffer_device_t *dev, buffer_handle_t handle) {
    private_module_t *m = reinterpret_cast<private_module_t *>(dev->common.module);
    if (private_handle_t::validate(handle)) return -EINVAL;
    const private_handle_t *h = static_cast<const private_handle_t *>(handle);
    if (h->size < WIDTH*HEIGHT*4 || h->offset || !m->framebuffer) return -EINVAL;
    void *src = NULL;
    int err = m->base.lock(&m->base, handle, GRALLOC_USAGE_SW_READ_OFTEN,
                           0, 0, WIDTH, HEIGHT, &src);
    if (err) return err;
    if (src) timelmPost(src);
    int unlock = m->base.unlock(&m->base, handle);
    return src ? unlock : -EFAULT;
}

static int interval(framebuffer_device_t *, int n) { return n == 1 ? 0 : -EINVAL; }
static int closeDevice(hw_device_t *dev) { free(dev); return 0; }

int fb_device_open(const hw_module_t *module, const char *name, hw_device_t **out) {
    if (!out || strcmp(name, GRALLOC_HARDWARE_FB0)) return -EINVAL;
    hw_module_t *mod = const_cast<hw_module_t *>(module);
    private_module_t *m = reinterpret_cast<private_module_t *>(mod);
    pthread_mutex_lock(&m->lock);
    int err = mapFrameBufferLocked(m);
    pthread_mutex_unlock(&m->lock);
    if (err) return err;
    framebuffer_device_t *d = static_cast<framebuffer_device_t *>(calloc(1, sizeof(*d)));
    if (!d) return -ENOMEM;
    d->common.tag = HARDWARE_DEVICE_TAG;
    d->common.module = mod;
    d->common.close = closeDevice;
    d->setSwapInterval = interval;
    d->post = post;
    const_cast<uint32_t&>(d->width) = WIDTH;
    const_cast<uint32_t&>(d->height) = HEIGHT;
    const_cast<int&>(d->stride) = WIDTH;
    const_cast<int&>(d->format) = HAL_PIXEL_FORMAT_RGBX_8888;
    const_cast<float&>(d->xdpi) = m->xdpi;
    const_cast<float&>(d->ydpi) = m->ydpi;
    const_cast<float&>(d->fps) = m->fps;
    const_cast<int&>(d->minSwapInterval) = 1;
    const_cast<int&>(d->maxSwapInterval) = 1;
    *out = &d->common;
    return 0;
}
