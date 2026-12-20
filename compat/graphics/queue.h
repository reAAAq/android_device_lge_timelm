// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <hardware/gralloc.h>
#include <poll.h>
#include <errno.h>
#include <unistd.h>

// SurfaceTexture and the HWC share the gralloc module in SurfaceFlinger.
// The producer sees the slot only after the outgoing DPU read completes.
enum { TIMELM_GET_RELEASE = 0x544d10 };
static inline int timelmWaitForScanout(buffer_handle_t h) {
    if (!h || h->numFds!=1 || h->numInts!=6 || h->data[1]!=0x3141592 ||
        h->data[2]!=2) return 0;
    const hw_module_t *module=NULL;
    if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID,&module)) return -ENODEV;
    const gralloc_module_t *m=reinterpret_cast<const gralloc_module_t *>(module);
    int fd=-1;
    int err=m->perform(m,TIMELM_GET_RELEASE,h,&fd);
    if (err || fd<0) return err;
    pollfd p={fd,POLLIN,0};
    int rc;
    do { rc=poll(&p,1,2000); } while (rc<0 && errno==EINTR);
    close(fd);
    return rc==1 && p.revents==POLLIN ? 0 : -ETIMEDOUT;
}
