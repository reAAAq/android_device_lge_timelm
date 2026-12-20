// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_DPU_H
#define TIMELM_DPU_H
#include <hardware/hwcomposer.h>

namespace timelm {
// Private gralloc operations share the original DRM master with hwcomposer.
enum Operation { PLAN = 0x544d01, PRESENT, REPORT, MIX, ARM_MIX, DISARM_MIX };
struct Request {
    hwc_layer_list_t *list;
    char *text;
    int size;
};
int control(const gralloc_module_t *, int op, ...);

// All access below is serialized by the display lock in drm.cpp.
bool prepareDpu(int fd, unsigned crtc, hwc_layer_list_t *, unsigned base=0);
int commitDpu(unsigned base=0);
bool mixedPending();
int getRelease(buffer_handle_t handle,int *out);
bool presentScaled(int fd,unsigned crtc,unsigned fb);
int restorePrimary(unsigned fb,bool nativeBuffer);
void reportDpu(char *out, int size);
void shutdownDpu();
}
#endif
