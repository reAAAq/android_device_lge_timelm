// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <string.h>
#include "wire.h"

// CameraSource maps video-frame-format=yuv420p to OMX YUV420Planar.
// Leave the NV21 preview callback unchanged.
static inline void video_i420(uint8_t *out, const uint8_t *nv21) {
    const unsigned y = PREVIEW_W * PREVIEW_H;
    memcpy(out, nv21, y);
    for (unsigned i = 0; i < y / 4; ++i) {
        out[y + i] = nv21[y + 2*i + 1];
        out[y + y/4 + i] = nv21[y + 2*i];
    }
}
