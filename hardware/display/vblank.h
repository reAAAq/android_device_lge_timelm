// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#ifndef __user
#define __user
#endif
#include <drm.h>

namespace timelm {
// Never drain page-flip completions from the KMS master's descriptor.
class VBlank {
    int fd;
    unsigned pipe;
public:
    VBlank() : fd(-1), pipe(0) {}
    ~VBlank() { reset(); }
    void reset() { if (fd>=0) close(fd); fd=-1; }
    bool openPipe(unsigned index) {
        reset();
        if (index>=32) return false;
        pipe=index;
        fd=open("/dev/dri/card0",O_RDWR|O_CLOEXEC);
        if (fd<0) fd=open("/dev/card0",O_RDWR|O_CLOEXEC);
        return fd>=0;
    }
    int64_t wait() {
        if (fd<0) return -ENODEV;
        drm_wait_vblank v={};
        v.request.type=(drm_vblank_seq_type)(_DRM_VBLANK_RELATIVE |
            _DRM_VBLANK_EVENT | (pipe<<_DRM_VBLANK_HIGH_CRTC_SHIFT));
        v.request.sequence=1;
        if (ioctl(fd,DRM_IOCTL_WAIT_VBLANK,&v)) return -errno;
        pollfd p={fd,POLLIN,0};
        int n=poll(&p,1,48);
        if (n<0) return -errno;
        if (!n) return -ETIMEDOUT;
        drm_event_vblank e={};
        if (read(fd,&e,sizeof(e))!=sizeof(e) || e.base.type!=DRM_EVENT_VBLANK)
            return -EIO;
        return int64_t(e.tv_sec)*1000000000+(int64_t)e.tv_usec*1000;
    }
};
}
