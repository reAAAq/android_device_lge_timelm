/* SPDX-License-Identifier: Apache-2.0 */
#ifndef TIMELM_PLANE_H
#define TIMELM_PLANE_H
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#define __user
#include <drm.h>

/* Test-only mapping of a timelm XBGR8888 framebuffer. An imported ION
 * allocation has to be mapped through the original dma-buf, not MAP_DUMB. */
struct plane {
    unsigned id, pitch;
    const uint8_t *base;
    int dma;
};

static int open_card(void)
{
    int fd=open("/dev/dri/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0 && errno==ENOENT) fd=open("/dev/card0",O_RDONLY|O_CLOEXEC);
    return fd;
}

static const struct plane *lookup(int fd, unsigned id)
{
    /* Three software buffers plus the full-screen rotation planes. */
    static struct plane cache[8];
    for (unsigned i=0; i<sizeof(cache)/sizeof(cache[0]); i++) {
        if (cache[i].id==id) return &cache[i];
        if (cache[i].id) continue;
        struct drm_mode_fb_cmd fb={.fb_id=id};
        if (ioctl(fd,DRM_IOCTL_MODE_GETFB,&fb)<0 || !fb.handle ||
            fb.width!=1080 || fb.height!=2460 || fb.bpp!=32 ||
            fb.pitch!=4352) return NULL;
        struct drm_prime_handle p={.handle=fb.handle,.flags=DRM_CLOEXEC};
        if (ioctl(fd,DRM_IOCTL_PRIME_HANDLE_TO_FD,&p)<0) return NULL;
        void *ptr=mmap(NULL,fb.pitch*fb.height,PROT_READ,MAP_SHARED,p.fd,0);
        if (ptr==MAP_FAILED) return NULL;
        cache[i]=(struct plane){id,fb.pitch,ptr,p.fd};
        return &cache[i];
    }
    return NULL;
}

static int read_access(const struct plane *p, int start)
{
    uint64_t flags=start ? 1 : 5; /* DMA_BUF_SYNC_READ, START or END */
    return ioctl(p->dma,_IOW('b',0,uint64_t),&flags);
}
#endif
