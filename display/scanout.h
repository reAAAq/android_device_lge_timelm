// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_SCANOUT_H
#define TIMELM_SCANOUT_H
#include <stdint.h>
#include <string.h>
#include "display.h"

enum { W=WIDTH, H=HEIGHT, MAX_IDS=64 };
struct Buffer {
    uint32_t id, pitch;
    uint8_t *base;
};
static void blit(const uint32_t *src, Buffer &b) {
    for (int y=0; y<H; ++y)
        memcpy(b.base+y*b.pitch,src+y*W,W*4);
    __asm__ __volatile__("dmb ishst" ::: "memory");
}
static bool checkRows(const uint32_t *src, const Buffer &b) {
    for (int y=0; y<H; ++y)
        if (memcmp(b.base+y*b.pitch,src+y*W,W*4)) return false;
    return true;
}
#endif
