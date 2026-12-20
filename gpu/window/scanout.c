/* SPDX-License-Identifier: Apache-2.0 */
/* Read one XRGB8888 timelm primary plane. Never program a CRTC or a plane. */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#define __user
#include <drm.h>

#define KMS(op, data) do { if (ioctl(fd,DRM_IOCTL_MODE_##op,&data)<0) { perror(#op); return 1; } } while (0)

int main(void)
{
    int fd=open("/dev/dri/card0",O_RDONLY|O_CLOEXEC);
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
        struct drm_mode_fb_cmd fb={.fb_id=crtc.fb_id};
        KMS(GETFB,fb);
        fprintf(stderr,"fb=%u %ux%u pitch=%u bpp=%u\n",fb.fb_id,fb.width,fb.height,fb.pitch,fb.bpp);
        if (!fb.handle || fb.width!=1080 || fb.height!=2460 || fb.bpp!=32 ||
            fb.pitch<fb.width*4 || fb.pitch>16384) return 1;
        struct drm_mode_map_dumb map={.handle=fb.handle};
        KMS(MAP_DUMB,map);
        const uint8_t *ptr=mmap(NULL,fb.pitch*fb.height,PROT_READ,MAP_SHARED,fd,map.offset);
        if (ptr==MAP_FAILED) { perror("mmap"); return 1; }
        for (unsigned y=0; y<fb.height; ++y) {
            if (fwrite(ptr+y*fb.pitch,4,fb.width,stdout)!=fb.width) return 1;
        }
        return fflush(stdout)!=0;
    }
    fprintf(stderr,"No active timelm CRTC\n");
    return 1;
}
