// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_EXPAND_H
#define TIMELM_EXPAND_H
#include <stdint.h>
#include <string.h>
#include "display.h"

namespace timelm {
// First modeset and devices without a usable scaler. Only expand visible
// pixels. Use the same edge rounding as the atomic plane destinations.
inline void expandFrame(const uint32_t *src, int sourceStride,
                        uint32_t *dst, int destinationStride) {
    for (int y=0;y<HEIGHT;++y) {
        uint32_t *line=dst+panelEdge(y)*destinationStride;
        for (int x=0;x<WIDTH;++x) {
            int first=panelEdge(x);
            line[first]=src[x];
            if (panelEdge(x+1)-first==2) line[first+1]=src[x];
        }
        if (panelEdge(y+1)-panelEdge(y)==2)
            memcpy(line+destinationStride,line,PANEL_W*sizeof(uint32_t));
        src+=sourceStride;
    }
}
}
#endif
