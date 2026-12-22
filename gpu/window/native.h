/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <EGL/egl.h>
#include <stdint.h>
#include <stddef.h>
struct native_frame {
    EGLSurface surface;
    int fd, w, h, pitch, gpu, dma;
    uint32_t id;
    size_t bytes;
    void *map;
};
int import_frame(struct native_frame *, EGLDisplay, EGLConfig, int, int, int, int);
int finish_frame(struct native_frame *);
void free_frame(struct native_frame *, EGLDisplay);
/* Caller owns the returned sync_file. A negative result requires finish_frame. */
int export_render_fence(EGLDisplay);
