/* SPDX-License-Identifier: Apache-2.0 */
/* Observe framebuffer and geometry changes on all active mixer pipes.
 * No pixel access. A state must survive two passes across the planes. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include "plane-state.h"

struct snapshot { uint64_t v[MAX_PLANES][FIELDS]; };

static long long now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return 1000000LL*ts.tv_sec+ts.tv_nsec/1000;
}

int main(int argc,char **argv)
{
    if (argc==2 && !strcmp(argv[1],"--stamp")) {
        printf("INPUT_COMMAND %lld\n",now());
        return 0;
    }
    int n=argc-2;
    if (n<4 || n>MAX_PLANES) return 1;
    int seconds=atoi(argv[1]);
    if (seconds<1 || seconds>60) return 1;
    int fd=open("/dev/card0",O_RDONLY|O_CLOEXEC);
    if (fd<0) fd=open("/dev/dri/card0",O_RDONLY|O_CLOEXEC);
    struct drm_set_client_cap cap={.capability=DRM_CLIENT_CAP_ATOMIC,.value=1};
    if (fd<0 || ioctl(fd,DRM_IOCTL_SET_CLIENT_CAP,&cap)) return 1;
    struct plane_reader planes[MAX_PLANES]={0};
    struct snapshot current={0},previous,visible={0};
    for (int i=0;i<n;i++) {
        planes[i].id=strtoul(argv[i+2],NULL,10);
        for (int k=0;k<i;k++) if (planes[k].id==planes[i].id) return 1;
        if (!read_plane(fd,&planes[i],visible.v[i])) return 2;
    }
    previous=visible;
    long long start=now(),last=0,seen=0,worst=0,prev=0;
    if (getenv("TIMELM_TRACE_CLOCK")) printf("STACK_START %lld\n",start);
    unsigned count=0,polls=0;
    while (now()-start<seconds*1000000LL) {
        for (int i=0;i<n;i++)
            if (!read_plane(fd,&planes[i],current.v[i])) return 2;
        long long t=now()-start;
        if (prev && t-prev>worst) worst=t-prev;
        prev=t;
        ++polls;
        if (memcmp(&current,&previous,sizeof(current))) {
            previous=current;
            seen=t;
        } else if (memcmp(&visible,&current,sizeof(current))) {
            unsigned mask=0;
            for (int i=0;i<n;i++)
                if (memcmp(visible.v[i],current.v[i],sizeof(current.v[i]))) mask|=1u<<i;
            printf("F %lld %lld %u %lld\n",seen,last ? seen-last : 0,mask,worst);
            // Report the active scaler separately. Taps, delayed status
            // bar redraws and an actual zoom can all change the same pipe.
            for (int i=0;i<n;i++) {
                const uint64_t *v=current.v[i];
                if (!(mask & (1u<<i)) || !v[FB] || !v[CRTC]) continue;
                if (v[SRC_W]!=(v[DST_W]<<16) || v[SRC_H]!=(v[DST_H]<<16))
                    printf("Z %lld %u %u %u\n",seen,planes[i].id,
                           (unsigned)v[DST_W],(unsigned)v[DST_H]);
            }
            visible=current;
            last=seen;
            worst=0;
            ++count;
        }
        usleep(1250);
    }
    printf("END %u %u\n",polls,count);
    return 0;
}
