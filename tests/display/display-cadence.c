/* SPDX-License-Identifier: Apache-2.0 */
/* Observe CRTC framebuffer transitions without reading any pixel data. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#define __user
#include <drm.h>

static int64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000000LL+t.tv_nsec/1000;
}

int main(int argc, char **argv)
{
    int seconds=argc>=2 ? atoi(argv[1]) : 10;
    struct drm_mode_get_plane plane={0};
    if (argc==3) plane.plane_id=strtoul(argv[2],NULL,0);
    if (seconds<1 || seconds>120) return 1;
    int fd=open("/dev/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0) fd=open("/dev/dri/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0) { perror("open card"); return 1; }
    uint32_t ids[32];
    struct drm_mode_card_res res={.crtc_id_ptr=(uintptr_t)ids,.count_crtcs=32};
    if (ioctl(fd,DRM_IOCTL_MODE_GETRESOURCES,&res)<0 || res.count_crtcs>32) return 1;
    struct drm_mode_crtc c={0};
    for (unsigned i=0;i<res.count_crtcs;i++) {
        c.crtc_id=ids[i];
        if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&c)<0) return 1;
        if (c.mode_valid && c.fb_id && c.mode.hdisplay==1080 && c.mode.vdisplay==2460) break;
        c.crtc_id=0;
    }
    if (!c.crtc_id) return 1;
    printf("MODE %u %u %u\n",c.mode.hdisplay,c.mode.vdisplay,c.mode.vrefresh);
    if (plane.plane_id) {
        struct drm_set_client_cap cap={.capability=DRM_CLIENT_CAP_ATOMIC,.value=1};
        if (ioctl(fd,DRM_IOCTL_SET_CLIENT_CAP,&cap)) return 2;
        printf("PLANE %u\n",plane.plane_id);
    }
    uint32_t last=0;
    long long start=now_us(), previous=0, flip=0, worst=0;
    unsigned polls=0, observations=0;
    while (now_us()-start<seconds*1000000LL) {
        long long before=now_us();
        if (plane.plane_id) {
            plane.count_format_types=0;
            if (ioctl(fd,DRM_IOCTL_MODE_GETPLANE,&plane)) { perror("GETPLANE"); return 2; }
            c.fb_id=plane.crtc_id==c.crtc_id ? plane.fb_id : 0;
        } else if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&c)<0 || !c.mode_valid || !c.fb_id) return 2;
        long long t=now_us();
        ++polls;
        if (previous && t-previous>worst) worst=t-previous;
        if (c.fb_id!=last) {
            printf("F %lld %lld %u %lld %lld\n",t-start,flip ? t-flip : 0,c.fb_id,worst,t-before);
            last=c.fb_id;
            flip=t;
            worst=0;
            ++observations;
        }
        previous=t;
        usleep(1700);
    }
    printf("END %u %u\n",polls,observations);
    return 0;
}
