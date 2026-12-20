// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_GEOMETRY_H
#define TIMELM_GEOMETRY_H

// One coordinate system for the KMS plane and the raw touch controller.
// Physical bottom edge stays fixed like a row of capacitive buttons.
namespace nav {
enum {
    PanelWidth = 1080, PanelHeight = 2460,
    BarHeight = 144, Content = PanelHeight - BarHeight,
    ButtonWidth = PanelWidth / 3,
    Back = 0, Home = 1, Menu = 2, None = 3
};
static inline int hit(int x, int y) {
    if (y < Content || y > PanelHeight || x < 0 || x > PanelWidth) return None;
    return x == PanelWidth ? Menu : x / ButtonWidth;
}
static const char Channel[] = "/data/e84/nav.sock";
}
#endif
