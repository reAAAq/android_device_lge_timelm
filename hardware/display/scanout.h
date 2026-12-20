// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_SCANOUT_H
#define TIMELM_SCANOUT_H
#include <stdint.h>
#include "display.h"

enum { W=nav::PanelWidth, H=nav::PanelHeight, MAX_IDS=64 };
struct Buffer {
    uint32_t id, pitch;
    uint8_t *base;
};
static uint32_t color[65536];
static void initializeColors() {
    for (int i=0;i<65536;i++) {
        unsigned r=i>>11,g=(i>>5)&63,b=i&31;
        color[i]=0xff000000 | (((r<<3)|(r>>2))<<16) | (((g<<2)|(g>>4))<<8) | (b<<3) | (b>>2);
    }
}
static void scale(const uint16_t *src, Buffer &b) {
    // Each pair of input rows generates three output rows. Index both input
    // lines from y so horizontal iteration never advances the row origin.
    for (int y=0; y<HEIGHT; y+=2) {
        const uint16_t *top=src+y*WIDTH;
        const uint16_t *bottom=top+WIDTH;
        uint32_t *a=(uint32_t *)(b.base+(y/2*3)*b.pitch);
        uint32_t *m=(uint32_t *)((uint8_t *)a+b.pitch);
        uint32_t *z=(uint32_t *)((uint8_t *)m+b.pitch);
        for (int x=0; x<WIDTH; x+=2) {
            a[0]=m[0]=a[1]=m[1]=color[top[x]];
            a[2]=m[2]=color[top[x+1]];
            z[0]=z[1]=color[bottom[x]];
            z[2]=color[bottom[x+1]];
            a+=3; m+=3; z+=3;
        }
    }
#if defined(__arm__) || defined(__aarch64__)
    __asm__ __volatile__("dmb ishst" ::: "memory");
#endif
}

static bool checkScale(const uint16_t *src, const Buffer &b) {
    for (int y=0; y<nav::Content; ++y) {
        const uint32_t *p=(const uint32_t *)(b.base+y*b.pitch);
        for (int x=0; x<W; ++x)
            if (p[x]!=color[src[(y*HEIGHT/nav::Content)*WIDTH+x*WIDTH/W]]) return false;
    }
    return true;
}
#endif
