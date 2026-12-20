/* SPDX-License-Identifier: Apache-2.0 */
/* Read one XBGR8888 timelm primary plane. Never program a CRTC or a plane. */
#include <stdio.h>
#include <string.h>
#include "plane.h"

#define KMS(op, data) do { if (ioctl(fd,DRM_IOCTL_MODE_##op,&data)<0) { perror(#op); return 1; } } while (0)

int main(void)
{
    int fd=open_card();
    if (fd<0) { perror("card0"); return 1; }
    uint32_t ids[32];
    struct drm_mode_card_res res={.crtc_id_ptr=(uintptr_t)ids, .count_crtcs=32};
    KMS(GETRESOURCES,res);
    if (res.count_crtcs>32) return 1;
    for (unsigned i=0; i<res.count_crtcs; ++i) {
        struct drm_mode_crtc crtc={.crtc_id=ids[i]};
        KMS(GETCRTC,crtc);
        if (!crtc.mode_valid || !crtc.fb_id ||
            crtc.mode.hdisplay!=1080 || crtc.mode.vdisplay!=2460) continue;
        const struct plane *fb=lookup(fd,crtc.fb_id);
        if (!fb || read_access(fb,1)) { perror("map active plane"); return 1; }
        fprintf(stderr,"fb=%u 1080x2460 pitch=%u RGBX\n",fb->id,fb->pitch);
        static uint8_t image[2460][1080*4];
        for (unsigned y=0;y<2460;y++)
            memcpy(image[y],fb->base+y*fb->pitch,sizeof(image[y]));
        if (read_access(fb,0)) return 1;
        return fwrite(image,1,sizeof(image),stdout)!=sizeof(image) || fflush(stdout)!=0;
    }
    fprintf(stderr,"No active timelm CRTC\n");
    return 1;
}
