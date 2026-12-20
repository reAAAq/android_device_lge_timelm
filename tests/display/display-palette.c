/* SPDX-License-Identifier: Apache-2.0 */
/* Compare only the marked swatches of tests/display/palette on the portrait primary. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#define __user
#include <drm.h>

#define GET(cmd,arg) do { if (ioctl(fd,DRM_IOCTL_##cmd,&arg)<0) { perror(#cmd);return 1; } } while (0)

static int check(const uint8_t *base, const struct drm_mode_fb_cmd *fb,
                 unsigned x, unsigned y, unsigned rgb, int tolerance)
{
    const uint8_t *p=base+y*fb->pitch+x*(fb->bpp/8);
    unsigned r=p[0],g=p[1],b;
    if (fb->bpp==16) {
        unsigned v=r+(g<<8);
        r=(v>>11)*255/31;
        g=((v>>5)&63)*255/63;
        b=(v&31)*255/31;
    } else b=p[2];
    int actual[]={r,g,b};
    for (int i=0;i<3;i++) {
        int delta=actual[i]-(int)((rgb>>(16-8*i))&255);
        if (delta < -tolerance || delta > tolerance) return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int client=argc==3 && !strcmp(argv[2],"client");
    if ((!client && argc!=2) || (strcmp(argv[1],"16") && strcmp(argv[1],"32"))) return 1;
    unsigned source=argv[1][0]=='1' ? 16 : 32;
    unsigned bits=client ? 32 : source;
    int fd=open("/dev/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0) fd=open("/dev/dri/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0) return 1;
    uint32_t ids[32];
    struct drm_mode_card_res res={.crtc_id_ptr=(uintptr_t)ids,.count_crtcs=32};
    GET(MODE_GETRESOURCES,res);
    if (res.count_crtcs>32) return 1;
    struct drm_mode_crtc c={0};
    for (unsigned i=0;i<res.count_crtcs;i++) {
        c.crtc_id=ids[i];
        GET(MODE_GETCRTC,c);
        if (c.mode_valid && c.mode.hdisplay==1080 && c.mode.vdisplay==2460) break;
        c.crtc_id=0;
    }
    if (!c.crtc_id || !c.fb_id) return 1;
    struct drm_mode_fb_cmd fb={.fb_id=c.fb_id};
    GET(MODE_GETFB,fb);
    if (fb.width!=540 && fb.width!=720 && fb.width!=1080) return 1;
    unsigned content=fb.width*772/360;
    if (!fb.handle || fb.height!=(client ? fb.width*820/360 : content) || fb.bpp!=bits ||
        fb.pitch<fb.width*bits/8 || fb.pitch>8192) return 1;
    struct drm_prime_handle buf={.handle=fb.handle,.flags=DRM_CLOEXEC};
    GET(PRIME_HANDLE_TO_FD,buf);
    size_t bytes=fb.pitch*fb.height;
    const uint8_t *base=mmap(NULL,bytes,PROT_READ,MAP_SHARED,buf.fd,0);
    if (base==MAP_FAILED) return 1;
    uint64_t access=1; /* DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ */
    if (ioctl(buf.fd,_IOW('b',0,uint64_t),&access)) return 1;
    static const unsigned rgb[]={0xff0000,0x00ff00,0x0000ff,0xffff00,0x00ffff,0xff00ff,0xffffff};
    unsigned colors=0,grays=0;
    for (unsigned i=0;i<7;i++)
        colors+=check(base,&fb,fb.width*7/10,(2*i+1)*content/16,rgb[i],0);
    /* Allow one quantization step for dithered 565 gray. */
    for (unsigned i=0;i<16;i++)
        grays+=check(base,&fb,(2*i+1)*fb.width/32,15*content/16,0x111111*i,source==16 ? 9 : 0);
    access=5; /* DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ */
    if (ioctl(buf.fd,_IOW('b',0,uint64_t),&access)) return 1;
    munmap((void *)base,bytes);
    close(buf.fd);
    GET(MODE_GETCRTC,c);
    if (c.fb_id!=fb.fb_id) return 1;
    printf("bpp=%u colors=%u/7 grayscale=%u/16\n",bits,7-colors,16-grays);
    return colors || grays ? 2 : 0;
}
