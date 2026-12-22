// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_LAYERS_H
#define TIMELM_LAYERS_H
#include <hardware/hwcomposer.h>
#include "display.h"

namespace timelm {
// Wallpaper, workspace, animated app, floating assistant and both bars.
// Discovery and the atomic test gate the extra plane on each device.
enum { MAX_LAYERS = 6 };

inline bool panoramic(int w, int h) {
    return w<=4096 && h<=4096 &&
        ((w>WIDTH && h>=HEIGHT) || (h>WIDTH && w>=HEIGHT));
}

struct Source {
    const void *pixels;
    int width, height, stride, format;
    uint64_t generation;
    int dma; // borrowed from the registered handle, -1 for ashmem
};

// The CM9 private handle carries no format, dimensions or pitch. Keep this
// data in the allocating process without extending the Binder handle ABI.
void rememberLayer(buffer_handle_t h, const Source &source);
void forgetLayer(buffer_handle_t h);
bool lookupLayer(buffer_handle_t h, Source *out);

struct Slice {
    Source src;
    hwc_rect_t crop, frame;
    int rotation, blend, bytes, alpha;
    int bufferWidth() const { return rotation ? width() : crop.right-crop.left; }
    int bufferHeight() const { return rotation ? height() : crop.bottom-crop.top; }
    bool scaled() const { return bufferWidth()!=width() || bufferHeight()!=height(); }
    int width() const { return frame.right-frame.left; }
    int height() const { return frame.bottom-frame.top; }
    // Keep the source rectangle in image coordinates while the consumer
    // holds this buffer. SDE can then pan by changing SRC_X/Y alone.
    bool panorama() const {
        return !rotation && src.format==HAL_PIXEL_FORMAT_RGBX_8888 &&
               panoramic(src.width,src.height);
    }
};
bool describe(const hwc_layer_t &layer, Slice *out);
bool planStack(Slice *slices, int n);
bool covered(const Slice *slices, int n);
bool canFillPanel(const hwc_layer_t &layer, const Slice *above, int count);
void copySlice(const Slice &s, void *dst, unsigned pitch);
}
#endif
