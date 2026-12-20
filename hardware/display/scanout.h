// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_SCANOUT_H
#define TIMELM_SCANOUT_H
#include <hardware/gralloc.h>
#include "display.h"

// Only FramebufferNativeWindow allocates HW_FB buffers. The DRM file
// stays local to SurfaceFlinger, including when a layer crosses Binder.
int openScreen();
int closeScreen(hw_device_t *);
int acquireScanout(buffer_handle_t *, int *);
int releaseScanout(buffer_handle_t);
int lockScanout(buffer_handle_t, int usage, void **);
int unlockScanout(buffer_handle_t);
int postScanout(framebuffer_device_t *, buffer_handle_t);
#endif
