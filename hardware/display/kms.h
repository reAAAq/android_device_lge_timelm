// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_KMS_H
#define TIMELM_KMS_H
#include <stdint.h>
#include "layers.h"

namespace timelm {
enum { PLANE_FIELDS=13 };
struct Plane {
    uint32_t id, property[PLANE_FIELDS], inputFence;
};
struct Placement {
    uint32_t fb;
    int x, y, width, height, blend, alpha;
    int srcW, srcH, srcX, srcY;
};
struct Mixer {
    int fd;
    uint32_t crtc;
    Plane planes[MAX_LAYERS];
    int count;

    bool discover(int card, uint32_t controller);
    bool acceptsFences(int n) const;
    int submit(const Placement *stack, int n, int previous, bool test, uint64_t cookie=0,
               const int *acquire=0) const;
};
}
#endif
