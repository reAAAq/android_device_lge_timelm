// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_E84_DISPLAY_H
#define TIMELM_E84_DISPLAY_H
#include "../navigation/geometry.h"
enum { WIDTH = nav::PanelWidth * 2 / 3, HEIGHT = nav::Content * 2 / 3,
       FRAME_BYTES = WIDTH * HEIGHT * 2 };
typedef char ExactScale[(WIDTH * 3 == nav::PanelWidth * 2 &&
                         HEIGHT * 3 == nav::Content * 2) ? 1 : -1];
#define FRONT_PATH "/data/e84/front.rgb565"
#define PROBE_DIR "/data/e84/probe/"
#endif
