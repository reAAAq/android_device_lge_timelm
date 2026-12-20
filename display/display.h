// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_E84_DISPLAY_H
#define TIMELM_E84_DISPLAY_H
enum { PANEL_WIDTH = 1080, PANEL_HEIGHT = 2460,
       WIDTH = 720, HEIGHT = 1640, FRAME_BYTES = WIDTH * HEIGHT * 2 };
typedef char ExactScale[(WIDTH * 3 == PANEL_WIDTH * 2 &&
                         HEIGHT * 3 == PANEL_HEIGHT * 2) ? 1 : -1];
#define FRONT_PATH "/data/e84/front.rgb565"
#define PROBE_DIR "/data/e84/probe/"
#endif
