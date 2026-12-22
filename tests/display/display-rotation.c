/* SPDX-License-Identifier: Apache-2.0 */
/* Check for a visible blank frame during rotation on a software primary.
 * Supply the HW_FB object IDs from the current boot's kms.log.
 * Do not interpret partial DPU planes as a complete screen. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../../gpu/window/plane.h"
#include "plane-state.h"

static struct plane_reader readers[64];
static unsigned nr;

static int init_planes(int fd)
{
    struct drm_set_client_cap cap={.capability=DRM_CLIENT_CAP_ATOMIC,.value=1};
    uint32_t ids[64];
    struct drm_mode_get_plane_res res={.plane_id_ptr=(uintptr_t)ids,.count_planes=64};
    if (ioctl(fd,DRM_IOCTL_SET_CLIENT_CAP,&cap) ||
        ioctl(fd,DRM_IOCTL_MODE_GETPLANERESOURCES,&res) || res.count_planes>64) return 0;
    nr=res.count_planes;
    for (unsigned i=0;i<nr;i++) readers[i].id=ids[i];
    return nr>0;
}

/* Only replace the primary sample when the highest plane really covers it.
 * MIUI can leave a black primary behind an opaque rotation screenshot. */
static int cover(int fd, uint32_t crtc, unsigned primary, uint64_t *top)
{
    int primary_z=-1;
    for (unsigned i=0;i<nr;i++) {
        struct drm_mode_get_plane p={.plane_id=readers[i].id};
        uint64_t v[FIELDS];
        if (ioctl(fd,DRM_IOCTL_MODE_GETPLANE,&p)) return 0;
        if (p.crtc_id!=crtc || !p.fb_id) continue;
        if (!read_plane(fd,&readers[i],v) || v[FB]!=p.fb_id || v[CRTC]!=crtc) return 0;
        if (v[FB]==primary) primary_z=v[ZPOS];
        if (!top[FB] || v[ZPOS]>top[ZPOS]) memcpy(top,v,sizeof(v));
    }
    return primary_z>=0 && top[ZPOS]>(unsigned)primary_z && top[ALPHA]==255 &&
        (top[BLEND]==1 || top[BLEND]==2) && !top[DST_X] && !top[DST_Y] &&
        top[DST_W]==1080 && top[DST_H]==2460 && !top[SRC_X] && !top[SRC_Y] &&
        top[SRC_W]==(1080<<16) && top[SRC_H]==(2460<<16);
}

static int sample(int fd, unsigned id, int require_alpha)
{
    const struct plane *fb=lookup(fd,id);
    if (!fb || read_access(fb,1)) return -1;
    int dark=0,opaque=1;
    for (int y=180;y<2280;y+=60) {
        const uint32_t *row=(const uint32_t *)(fb->base+y*fb->pitch);
        for (int x=30;x<1080;x+=60) {
            dark+=!(row[x]&0x00f8f8f8);
            if (require_alpha && (row[x]>>24)!=255) opaque=0;
        }
    }
    if (read_access(fb,0) || !opaque) return -1;
    return dark;
}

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
    if (fd<0 || !init_planes(fd)) return 1;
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
    unsigned primary_black=0, covered=0;
    unsigned last=0, flips=0, software=0, blank=0;
    long long start=now_ms();
    while (now_ms()-start<seconds*1000LL) {
        if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&c)<0 || !c.mode_valid || !c.fb_id) return 1;
        if (c.fb_id==last) { usleep(2000); continue; }
        last=c.fb_id;
        ++flips;
        int dark=-1;
        if (last==a || last==b || last==third) {
            ++software;
            dark=sample(fd,last,0);
            if (dark<0) return 1;
            if (dark>=624) ++primary_black;
            uint64_t top[FIELDS]={0},check[FIELDS]={0};
            if (cover(fd,c.crtc_id,last,top)) {
                int upper=sample(fd,top[FB],top[BLEND]==2);
                if (upper>=0 && cover(fd,c.crtc_id,last,check) &&
                    !memcmp(top,check,sizeof(top))) {
                    printf("primary=%u dark=%d cover=%u dark=%d\n",
                           last,dark,(unsigned)top[FB],upper);
                    if (dark>=624 && upper<624) ++covered;
                    dark=upper;
                }
            }
            if (dark>=624) ++blank;
        }
        printf("%lld %u %d\n",now_ms(),last,dark);
    }
    printf("states=%u software=%u primary_black=%u covered=%u near_black=%u\n",
           flips,software,primary_black,covered,blank);
    return flips>1 && !blank ? 0 : 2;
}
