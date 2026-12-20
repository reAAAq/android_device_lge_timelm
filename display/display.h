// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_E84_DISPLAY_H
#define TIMELM_E84_DISPLAY_H
// Two thirds of the V60's native mode. One RGB565 frame in a tmpfs file.
enum { WIDTH = 720, HEIGHT = 1640, FRAME_BYTES = WIDTH * HEIGHT * 2 };
#define FRONT_PATH "/data/e84/front.rgb565"
#define PROBE_DIR "/data/e84/probe/"
#endif
