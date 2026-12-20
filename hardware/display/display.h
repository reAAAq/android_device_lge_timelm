// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_DISPLAY_H
#define TIMELM_DISPLAY_H
#ifndef TIMELM_DPI
#define TIMELM_DPI 320
#endif
#if TIMELM_DPI != 240 && TIMELM_DPI != 320 && TIMELM_DPI != 480
#error Unsupported timelm density
#endif
// All three profiles have an identical 360 x 820 dp viewport.
enum { PANEL_W = 1080, PANEL_H = 2460, DENSITY = TIMELM_DPI,
       WIDTH = 360 * DENSITY / 160, HEIGHT = 820 * DENSITY / 160,
       SCALED = WIDTH != PANEL_W,
       STRIDE = (WIDTH + 31) & ~31, FRAME_BYTES = STRIDE * HEIGHT * 4 };

namespace timelm {
// Map shared edges once. At 3:2, rounding widths independently can
// create a seam between two rectangles starting at odd coordinates.
inline int panelEdge(int value) {
    return (value * PANEL_W + WIDTH / 2) / WIDTH;
}
}
#endif
