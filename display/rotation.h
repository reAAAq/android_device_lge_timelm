// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_ROTATION_H
#define TIMELM_ROTATION_H
#include <hardware/hwcomposer.h>
#include "display.h"

namespace timelm {
inline bool panelRect(const hwc_rect_t &r) {
    return !r.left && !r.top && r.right==WIDTH && r.bottom==HEIGHT;
}

// CM9 sends a synthetic FreezeSurface above the windows during relayout.
// PixelFlinger lacks GL_OES_framebuffer_object, so the surface has no
// snapshot. A dialog dim below a window or a partial mask must still draw.
inline bool snapshotLayer(const hwc_layer_t &l) {
    return !l.handle && l.flags==HWC_SKIP_LAYER &&
        l.blending==HWC_BLENDING_PREMULT &&
        (l.transform==0 || l.transform==HWC_TRANSFORM_ROT_90 ||
         l.transform==HWC_TRANSFORM_ROT_180 || l.transform==HWC_TRANSFORM_ROT_270) &&
        panelRect(l.displayFrame) && panelRect(l.sourceCrop) &&
        l.visibleRegionScreen.numRects==1 && l.visibleRegionScreen.rects &&
        panelRect(l.visibleRegionScreen.rects[0]);
}

inline bool snapshotOnTop(const hwc_layer_t *layers, size_t n) {
    if (n<2 || !snapshotLayer(layers[n-1])) return false;
    for (size_t i=0;i+1<n;++i)
        if (layers[i].handle) return true;
    return false;
}
}
#endif
