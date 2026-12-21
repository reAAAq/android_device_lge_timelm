/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <EGL/egl.h>
int window_geometry(EGLNativeWindowType window, int *width, int *height, int *format);
int attach_window(unsigned id, EGLNativeWindowType window, int width, int height, int format);
int begin_window(unsigned id);
int wait_window_batch(void);
int direct_window(unsigned id);
int present_window(unsigned id);
void release_window(unsigned id);
int bind_window(unsigned id, int active);
int has_window(unsigned id);
int post_window(unsigned id, const unsigned char *rgba, unsigned bytes);
