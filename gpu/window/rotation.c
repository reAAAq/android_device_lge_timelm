/* SPDX-License-Identifier: Apache-2.0 */
/* Sample the active KMS plane without saving screen contents. */
#include <stdio.h>
#include "plane.h"

int main(void)
{
    int fd=open_card();
    if (fd<0) return 1;
    uint32_t ids[32];
    struct drm_mode_card_res res={.crtc_id_ptr=(uintptr_t)ids,.count_crtcs=32};
    if (ioctl(fd,DRM_IOCTL_MODE_GETRESOURCES,&res)<0 || res.count_crtcs>32) return 1;
    struct drm_mode_crtc crtc={0};
    for (unsigned i=0; i<res.count_crtcs; i++) {
        crtc.crtc_id=ids[i];
        if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&crtc)<0) return 1;
        if (crtc.mode_valid && crtc.mode.hdisplay==1080 && crtc.mode.vdisplay==2460) break;
        crtc.crtc_id=0;
    }
    if (!crtc.crtc_id) return 1;
    unsigned maxkms=0,flashes=0,flips=0,last=crtc.fb_id;
    for (unsigned n=0;n<750;n++) {
        if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&crtc)<0 || !crtc.fb_id) return 1;
        const struct plane *fb=lookup(fd,crtc.fb_id);
        if (!fb) return 1;
        if (last!=fb->id) flips++;
        last=fb->id;
        if (read_access(fb,1)) return 1;
        unsigned b=0;
        /* 18 x 38 points above the portrait navigation area. */
        for (int y=30;y<2280;y+=60) {
            const uint32_t *row=(const uint32_t *)(fb->base+y*fb->pitch);
            for (int x=30;x<1080;x+=60) {
                uint32_t d=row[x];
                b+=((d&0xff00ff)==0 && (d&0xff00)>=0xc000);
            }
        }
        if (read_access(fb,0)) return 1;
        if (b>maxkms) maxkms=b;
        if (b>342) flashes++;
        usleep(4000);
    }
    printf("samples=750 flips=%u max_green_kms=%u/684 majority_green=%u\n",
           flips,maxkms,flashes);
    return flips && !flashes ? 0 : 2;
}
