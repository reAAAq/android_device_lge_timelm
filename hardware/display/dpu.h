// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_DPU_H
#define TIMELM_DPU_H
#include <hardware/hwcomposer.h>

namespace timelm {
// Private gralloc operations share the original DRM master with hwcomposer.
enum Operation { PLAN = 0x544d01, PRESENT, REPORT, MIX, HOLD, PIPE };
struct Request {
    hwc_layer_list_t *list;
    char *text;
    int size;
    buffer_handle_t target;
    hwc_layer_1_t *outputs;
    hwc_layer_1_t *client;
    int *retire;
};
int control(const gralloc_module_t *, int op, ...);

// All access below is serialized by the display lock in drm.cpp.
bool prepareDpu(int fd, unsigned crtc, hwc_layer_list_t *, unsigned base, const hwc_layer_1_t *outputs);
int commitDpu(unsigned base, hwc_layer_1_t *outputs, hwc_layer_1_t *client, int *retireFd);
int restorePrimary(unsigned fb);
void reportDpu(char *out, int size);
bool dpuActive();
int replaceDpuBase(unsigned fb);
void shutdownDpu();
int openComposer1(const hw_module_t *, const gralloc_module_t *, hw_device_t **);
}
#endif
