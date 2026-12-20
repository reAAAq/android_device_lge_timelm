// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_INPUT_NAVIGATION_H
#define TIMELM_INPUT_NAVIGATION_H
#include "../navigation/geometry.h"

namespace nav {
// Decide ownership on the first full SYN_REPORT, never on individual axes.
// A content drag can reach its bottom edge, but cannot press a key.
enum Route { Pending=-1, App=-2, Canceled=-3 };
static inline int route(int current,int x,int y) {
    if (current==Pending)
        return y<Content ? (int)App : hit(x,y);
    if (current>=0 && current!=hit(x,y)) return Canceled;
    return current;
}
static inline int clipY(int y) {
    return y<0 ? 0 : (y>=Content ? Content-1 : y);
}
}
#endif
