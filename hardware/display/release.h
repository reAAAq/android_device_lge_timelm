// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_RELEASE_H
#define TIMELM_RELEASE_H
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <stdint.h>

namespace timelm {
// KGSL syncsource has independent, explicitly signalled sync_file fences.
// Neither a completed GPU render nor the first flip retires a live plane.
struct ReleaseSource {
    struct SourceId { unsigned id, pad[3]; };
    struct Fence { unsigned id; int fd; unsigned pad[4]; };
    // API 15 has no libsync. Use the same pollable sync_file objects
    // as the queue and exercise the kernel merge operation at startup.
    static int sync_wait(int fd,int timeout) {
        pollfd p={fd,POLLIN,0};
        return poll(&p,1,timeout)==1 && p.revents==POLLIN ? 0 : -1;
    }
    static int merge(int a,int b) {
        struct Merge { char name[32]; int32_t fd2, fence; uint32_t flags, pad; };
        Merge m={"timelm-test",b,-1,0,0};
        return ioctl(a,_IOWR('>',3,Merge),&m) ? -1 : m.fence;
    }
    int gpu;
    SourceId source;

    int create() const {
        Fence f={source.id,-1};
        if (!source.id || ioctl(gpu,_IOWR(9,0x42,Fence),&f)) return -1;
        return f.fd;
    }
    bool signal(int fd) const {
        Fence f={source.id,fd};
        return ioctl(gpu,_IOWR(9,0x43,Fence),&f)==0;
    }
    void stop() {
        if (!source.id) return;
        ioctl(gpu,_IOWR(9,0x41,SourceId),&source);
        close(gpu);
        source.id=0;
    }
    bool start() {
        gpu=open("/dev/kgsl-3d0",O_RDWR|O_CLOEXEC);
        if (gpu<0) return false;
        if (ioctl(gpu,_IOWR(9,0x40,SourceId),&source) || !source.id) {
            source.id=0;
            close(gpu);
            return false;
        }
        // Exercise the same wait and merge ABI as an API 17 producer.
        int a=create(), b=create();
        int both=a<0 || b<0 ? -1 : merge(a,b);
        bool ok=both>=0 && sync_wait(both,0)<0 && signal(a) && sync_wait(both,0)<0 &&
            signal(b) && !sync_wait(both,100);
        if (a>=0) close(a);
        if (b>=0) close(b);
        if (both>=0) close(both);
        if (!ok) stop();
        return ok;
    }
};
}
#endif
