// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_KMS_H
#define TIMELM_KMS_H
#include <stdint.h>


namespace timelm {
enum { MAX_LAYERS=2, PLANE_FIELDS=13 };
struct Plane {
    uint32_t id, property[PLANE_FIELDS];
};
struct Placement {
    uint32_t fb;
    int x, y, width, height;
    int sourceY, sourceWidth, sourceHeight;
};
struct Mixer {
    int fd;
    uint32_t crtc;
    Plane planes[MAX_LAYERS];
    int count;

    bool discover(int card, uint32_t controller);
    int submit(const Placement *stack, int n, int previous, bool test,
               uint32_t flipCookie=0) const;
};
}
#endif
