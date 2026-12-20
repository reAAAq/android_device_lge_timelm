/* SPDX-License-Identifier: Apache-2.0 */
/* Sample the RAM front and the active KMS plane without saving screen contents. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#define __user
#include <drm.h>

struct plane {
    unsigned id, pitch, bpp;
    const volatile uint8_t *base;
};

static const struct plane *lookup(int fd, unsigned id)
{
    static struct plane cache[4];
    for (unsigned i=0; i<4; i++) {
        if (cache[i].id==id) return &cache[i];
        if (cache[i].id) continue;
        struct drm_mode_fb_cmd fb={.fb_id=id};
        if (ioctl(fd,DRM_IOCTL_MODE_GETFB,&fb)<0 || !fb.handle ||
            !((fb.width==1080 && fb.height==2460 && fb.bpp==32) ||
              (fb.width==720 && fb.height==1544 && fb.bpp==16)) ||
            fb.pitch<fb.width*(fb.bpp/8) || fb.pitch>16384) return NULL;
        struct drm_mode_map_dumb map={.handle=fb.handle};
        if (ioctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&map)<0) return NULL;
        void *p=mmap(NULL,fb.pitch*fb.height,PROT_READ,MAP_SHARED,fd,map.offset);
        if (p==MAP_FAILED) return NULL;
        cache[i]=(struct plane){id,fb.pitch,fb.bpp,p};
        return &cache[i];
    }
    return NULL;
}

// Sample only the seven marked swatches in tests/display/palette/Palette.java.
// Both values here precede the DPU's format unpacker.
static int palette(int fd, unsigned id, const volatile uint16_t *src)
{
    const struct plane *fb=lookup(fd,id);
    if (!fb || fb->bpp!=16) return 1;
    const uint16_t colors[]={0xf800,0x07e0,0x001f,0xffe0,0x07ff,0xf81f,0xffff};
    int status=0;
    for (int i=0;i<7;i++) {
        int x=498,y=96+193*i;
        uint16_t a=src[y*720+x];
        uint16_t b=((const volatile uint16_t *)(fb->base+y*fb->pitch))[x];
        printf("%d expected=%04x front=%04x primary=%04x\n",i+1,colors[i],a,b);
        if (a!=colors[i] || b!=a) status=2;
    }
    return status;
}

int main(int argc, char **argv)
{
    int fd=open("/dev/dri/card0",O_RDONLY|O_CLOEXEC);
    int ram=open("/data/e84/front.rgb565",O_RDONLY|O_CLOEXEC);
    if (fd<0 || ram<0) return 1;
    const volatile uint16_t *src=mmap(NULL,720*1544*2,PROT_READ,MAP_SHARED,ram,0);
    if (src==MAP_FAILED) return 1;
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
    if (argc==2 && !strcmp(argv[1],"--palette")) return palette(fd,crtc.fb_id,src);
    if (argc!=1) return 1;
    unsigned maxram=0,maxkms=0,flashes=0,flips=0,last=crtc.fb_id;
    for (unsigned n=0;n<750;n++) {
        if (ioctl(fd,DRM_IOCTL_MODE_GETCRTC,&crtc)<0 || !crtc.fb_id) return 1;
        const struct plane *fb=lookup(fd,crtc.fb_id);
        if (!fb) return 1;
        if (last!=fb->id) flips++;
        last=fb->id;
        unsigned a=0,b=0;
        /* 18 x 38 sample points inside the application area. */
        for (int y=20;y<1520;y+=40) {
            const volatile uint8_t *row=fb->base+(fb->bpp==16 ? y : y*3/2)*fb->pitch;
            for (int x=20;x<720;x+=40) {
                uint16_t c=src[y*720+x];
                a+=((c&0xf81f)==0 && (c&0x07e0)>=0x0600);
                if (fb->bpp==16) {
                    uint16_t d=((const volatile uint16_t *)row)[x];
                    b+=((d&0xf81f)==0 && (d&0x07e0)>=0x0600);
                } else {
                    uint32_t d=((const volatile uint32_t *)row)[x*3/2];
                    b+=((d&0xff00ff)==0 && (d&0xff00)>=0xc000);
                }
            }
        }
        if (a>maxram) maxram=a;
        if (b>maxkms) maxkms=b;
        if (b>342) flashes++;
        usleep(4000);
    }
    printf("samples=750 flips=%u max_green_ram=%u/684 max_green_kms=%u/684 majority_green=%u\n",
           flips,maxram,maxkms,flashes);
    return flips ? 0 : 2;
}
