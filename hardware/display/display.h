// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_DISPLAY_H
#define TIMELM_DISPLAY_H
enum { WIDTH = 1080, HEIGHT = 2460, DENSITY = 480,
       STRIDE = (WIDTH + 31) & ~31, FRAME_BYTES = STRIDE * HEIGHT * 4 };
#endif
