// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <cutils/ashmem.h>
#include <cutils/log.h>
#include "gralloc_priv.h"
#include "gr.h"
#include "scanout.h"
#include "layers.h"
#include "dpu.h"
#include "ion.h"

#include "../../gpu/window/layout.h"

// Use the platform mapper and the same single-fd private_handle_t ABI
// for all ordinary layer allocations, including KGSL imports.
int gralloc_register_buffer(const gralloc_module_t *, buffer_handle_t);
int gralloc_unregister_buffer(const gralloc_module_t *, buffer_handle_t);
int gralloc_lock(const gralloc_module_t *, buffer_handle_t, int, int, int, int, int, void **);
int gralloc_unlock(const gralloc_module_t *, buffer_handle_t);
int openFramebuffer(const hw_module_t *, hw_device_t **);

static int allocate(alloc_device_t *dev, int w, int h, int format, int usage,
                    buffer_handle_t *out, int *stride) {
    if (!out || !stride || w <= 0 || h <= 0) return -EINVAL;
    if (usage & GRALLOC_USAGE_HW_FB) {
        if (w != WIDTH || h != HEIGHT || (format != HAL_PIXEL_FORMAT_RGBX_8888 &&
            format != HAL_PIXEL_FORMAT_RGBA_8888))
            return -EINVAL;
        return acquireScanout(out, stride);
    }
    int bpp;
    switch (format) {
    case HAL_PIXEL_FORMAT_RGBA_8888:
    case HAL_PIXEL_FORMAT_RGBX_8888:
    case HAL_PIXEL_FORMAT_BGRA_8888: bpp = 4; break;
    case HAL_PIXEL_FORMAT_RGB_888: bpp = 3; break;
    case HAL_PIXEL_FORMAT_RGB_565:
    case HAL_PIXEL_FORMAT_RGBA_5551:
    case HAL_PIXEL_FORMAT_RGBA_4444: bpp = 2; break;
    default: return -EINVAL;
    }
    const int visibleHeight = h;
    uint64_t row = ((uint64_t)w * bpp + 3) & ~3ULL;
    // Keep GraphicBuffer width and height visible. Only the returned
    // stride and the backing allocation include the GPU alignment.
    // AssetAtlasService writes through a texture and shares it with app
    // processes. A per-process snapshot of ashmem would lose that upload.
    const bool atlas = usage == GRALLOC_USAGE_HW_TEXTURE && format == HAL_PIXEL_FORMAT_RGBA_8888;
    // ImageWallpaper uses Surface.lockCanvas(). Its wide RGBX texture
    // travels through BufferQueue without the EGL driver's private bit.
    // Give CPU producers a cacheable buffer that SDE can import directly.
    const int displayUsage = GRALLOC_USAGE_HW_TEXTURE | GRALLOC_USAGE_HW_COMPOSER;
    const bool panorama = (usage & displayUsage) == displayUsage &&
        (usage & GRALLOC_USAGE_SW_WRITE_MASK) && !(usage & GRALLOC_USAGE_PROTECTED) &&
        format == HAL_PIXEL_FORMAT_RGBX_8888 && timelm::panoramic(w,h);
    // SurfaceFlinger creates the rotation snapshot as an EGLImage FBO,
    // outside the EGL window path that normally requests linear storage.
    // An ashmem import uploads a private texture and loses GPU writes.
    const int captureUsage = GRALLOC_USAGE_SW_READ_OFTEN | GRALLOC_USAGE_SW_WRITE_OFTEN |
        GRALLOC_USAGE_HW_RENDER | GRALLOC_USAGE_HW_TEXTURE;
    const bool capture = (usage & captureUsage) == captureUsage &&
        !(usage & GRALLOC_USAGE_PROTECTED) && format == HAL_PIXEL_FORMAT_RGBA_8888 &&
        w <= 4096 && h <= 4096;
    const bool linear = atlas || panorama || capture || (usage & TIMELM_LINEAR_USAGE);
    if (linear) {
        if (w > 4096 || h > 4096 || bpp == 3) return -EINVAL;
        row = linear_stride(w, bpp) * bpp;
        h = linear_rows(h);
    }
    if (row > (INT_MAX - PAGE_SIZE) / (unsigned)h) return -EINVAL;
    size_t bytes = roundUpToPageSize(row * h);
    int fd = linear ? timelm::allocateCached(bytes) : -1;
    bool dma = fd>=0;
    if (capture && !dma) return -ENOMEM;
    if (!dma) fd = ashmem_create_region("gralloc-buffer", bytes);
    if (fd < 0) return -errno;
    private_handle_t *handle = new private_handle_t(fd, bytes, dma ? TIMELM_DMA : 0);
    int err = mapBuffer(reinterpret_cast<gralloc_module_t *>(dev->common.module), handle);
    if (err) {
        close(fd);
        delete handle;
        return err;
    }
    *stride = row / bpp;
    if (usage & GRALLOC_USAGE_HW_TEXTURE) {
        const timelm::Source src = {reinterpret_cast<void *>(handle->base),
                                    w, visibleHeight, *stride, format, 0, dma ? fd : -1};
        timelm::rememberLayer(handle, src);
    }
    *out = handle;
    return 0;
}

static bool isScanout(buffer_handle_t h) {
    return (static_cast<const private_handle_t *>(h)->flags &
            private_handle_t::PRIV_FLAGS_FRAMEBUFFER) != 0;
}
static int release(alloc_device_t *dev, buffer_handle_t h) {
    if (private_handle_t::validate(h)) return -EINVAL;
    if (isScanout(h)) return releaseScanout(h);
    private_handle_t *p = static_cast<private_handle_t *>(const_cast<native_handle_t *>(h));
    timelm::forgetLayer(h);
    int err = terminateBuffer(reinterpret_cast<gralloc_module_t *>(dev->common.module), p);
    close(p->fd);
    delete p;
    return err;
}
static int attach(const gralloc_module_t *m, buffer_handle_t h) {
    if (private_handle_t::validate(h) || isScanout(h)) return -EINVAL;
    return gralloc_register_buffer(m, h);
}
static int detach(const gralloc_module_t *m, buffer_handle_t h) {
    if (private_handle_t::validate(h) || isScanout(h)) return -EINVAL;
    return gralloc_unregister_buffer(m, h);
}
static int lockBuffer(const gralloc_module_t *m, buffer_handle_t h, int usage,
                      int x, int y, int w, int height, void **addr) {
    if (!addr || private_handle_t::validate(h)) return -EINVAL;
    if (isScanout(h)) return lockScanout(h, usage, addr);
    int err=gralloc_lock(m, h, usage, x, y, w, height, addr);
    const private_handle_t *p=static_cast<const private_handle_t *>(h);
    if (!err && (p->flags & TIMELM_DMA)) {
        err=timelm::cpuAccess(p->fd,true);
        if (err) gralloc_unlock(m,h);
    }
    return err;
}
static int unlockBuffer(const gralloc_module_t *m, buffer_handle_t h) {
    if (private_handle_t::validate(h)) return -EINVAL;
    if (isScanout(h)) return unlockScanout(h);
    const private_handle_t *p=static_cast<const private_handle_t *>(h);
    int err=(p->flags & TIMELM_DMA) ? timelm::cpuAccess(p->fd,false) : 0;
    int result=gralloc_unlock(m,h);
    return err ? err : result;
}
static int closeAllocator(hw_device_t *dev) { free(dev); return 0; }
static int openDevice(const hw_module_t *m, const char *name, hw_device_t **out) {
    if (!out || !name) return -EINVAL;
    if (!strcmp(name, GRALLOC_HARDWARE_FB0)) return openFramebuffer(m, out);
    if (strcmp(name, GRALLOC_HARDWARE_GPU0)) return -EINVAL;
    alloc_device_t *dev = static_cast<alloc_device_t *>(calloc(1, sizeof(*dev)));
    if (!dev) return -ENOMEM;
    dev->common.tag = HARDWARE_DEVICE_TAG;
    dev->common.module = const_cast<hw_module_t *>(m);
    dev->common.close = closeAllocator;
    dev->alloc = allocate;
    dev->free = release;
    *out = &dev->common;
    return 0;
}

static hw_module_methods_t methods = { open: openDevice };
gralloc_module_t HAL_MODULE_INFO_SYM = {
    common: {
        tag: HARDWARE_MODULE_TAG,
        version_major: 1,
        version_minor: 0,
        id: GRALLOC_HARDWARE_MODULE_ID,
        name: "Timelm graphics allocator",
        author: "Timelm",
        methods: &methods
    },
    registerBuffer: attach,
    unregisterBuffer: detach,
    lock: lockBuffer,
    unlock: unlockBuffer,
    perform: timelm::control,
};
