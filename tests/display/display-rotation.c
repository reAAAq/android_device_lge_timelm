/* SPDX-License-Identifier: Apache-2.0 */
/* Check for a blank software primary between two multi-plane scenes.
 * Supply the HW_FB object IDs from the current boot's kms.log.
 * Do not interpret partial DPU planes as a complete screen. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../../gpu/window/plane.h"

static long long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000LL+t.tv_nsec/1000000;
}

int main(int argc, char **argv)
{
    if (argc!=4 && argc!=5) return 1;
    unsigned a=atoi(argv[1]),b=atoi(argv[2]),seconds=atoi(argv[argc-1]);
    unsigned third=argc==5 ? atoi(argv[3]) : 0;
    if (!a || !b || a==b || !seconds || seconds>120) return 1;
    int fd=open_card();
    if (fd<0) return 1;
    uint32_t ids[32];
    struct drm_mode_card_res res={.crtc_id_ptr=(uintptr_t)ids,.count_crtcs=32};
    if (ioctl(fd,DRM_IOCTL_MODE_GETRESOURCES,&res)<0 || res.count_crtcs>32) return 1;
    struct drm_mode_crtc c={0};
    for (unsigned i=0;i<res.count_crtcs;i++) {
        c.crtc_id=ids[i];
        if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&c)<0) return 1;
        if (c.mode_valid && c.mode.hdisplay==1080 && c.mode.vdisplay==2460) break;
        c.crtc_id=0;
    }
    if (!c.crtc_id || !lookup(fd,a) || !lookup(fd,b)) return 1;
    unsigned last=0, flips=0, software=0, blank=0;
    long long start=now_ms();
    while (now_ms()-start<seconds*1000LL) {
        if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&c)<0 || !c.mode_valid || !c.fb_id) return 1;
        if (c.fb_id==last) { usleep(2000); continue; }
        last=c.fb_id;
        ++flips;
        int dark=-1;
        if (last==a || last==b || last==third) {
            const struct plane *fb=lookup(fd,last);
            if (!fb || read_access(fb,1)) return 1;
            ++software;
            dark=0;
            for (int y=180;y<2280;y+=60) {
                const uint32_t *row=(const uint32_t *)(fb->base+y*fb->pitch);
                for (int x=30;x<1080;x+=60) dark+=!(row[x]&0x00f8f8f8);
            }
            if (read_access(fb,0)) return 1;
            if (dark>=624) ++blank;
        }
        printf("%lld %u %d\n",now_ms(),last,dark);
    }
    printf("states=%u software=%u near_black=%u\n",flips,software,blank);
    return flips>1 && !blank ? 0 : 2;
}
