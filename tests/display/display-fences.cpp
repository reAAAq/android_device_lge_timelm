// SPDX-License-Identifier: Apache-2.0
// Inspect the real 32-bit atomic request without writing to a live display.
#include <sys/ioctl.h>
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
static int inspect(int,unsigned long,void *);
#define ioctl inspect
#include "../../hardware/display/kms.cpp"
#undef ioctl

using namespace timelm;
static int calls, zoom, active;
static int inspect(int fd,unsigned long op,void *arg)
{
    assert(fd==17 && op==DRM_IOCTL_MODE_ATOMIC);
    drm_mode_atomic &r=*static_cast<drm_mode_atomic *>(arg);
    assert(r.count_objs==MAX_LAYERS);
    uint32_t *counts=(uint32_t *)(uintptr_t)r.count_props_ptr;
    uint32_t *props=(uint32_t *)(uintptr_t)r.props_ptr;
    uint64_t *values=(uint64_t *)(uintptr_t)r.prop_values_ptr;
    bool test=r.flags==DRM_MODE_ATOMIC_TEST_ONLY;
    if (!test) assert(r.user_data==123 && (r.flags&DRM_MODE_ATOMIC_NONBLOCK));
    int off=0;
    for (int i=0;i<MAX_LAYERS;i++) {
        if (i>=active) {
            assert(counts[i]==2 && !values[off] && !values[off+1]);
        } else {
            int z=i==0 ? zoom : i==zoom ? 0 : i;
            assert(values[off]==(unsigned)(100+z));
            assert(values[off+10]==(unsigned)z);
            unsigned expected=PLANE_FIELDS+(!test && z!=1);
            assert(counts[i]==expected);
            if (expected>PLANE_FIELDS) {
                assert(props[off+PLANE_FIELDS]==(unsigned)(200+i));
                assert(values[off+PLANE_FIELDS]==(unsigned)(30+z));
            }
        }
        off+=counts[i];
    }
    ++calls;
    return 0;
}

int main()
{
    Mixer m={};
    m.fd=17;
    m.count=MAX_LAYERS;
    Placement stack[MAX_LAYERS]={};
    int acquire[MAX_LAYERS];
    assert(!m.acceptsFences(MAX_LAYERS));
    for (int i=0;i<MAX_LAYERS;i++) {
        m.planes[i].inputFence=200+i;
        stack[i].fb=100+i;
        stack[i].width=stack[i].height=128;
        acquire[i]=i==1 ? 0 : 30+i;
    }
    assert(m.acceptsFences(MAX_LAYERS));
    for (active=1;active<=MAX_LAYERS;active++) {
        for (zoom=0;zoom<active;zoom++) {
            stack[zoom].srcW=stack[zoom].srcH=256;
            assert(!m.submit(stack,active,MAX_LAYERS,true,0,acquire));
            assert(!m.submit(stack,active,MAX_LAYERS,false,123,acquire));
            stack[zoom].srcW=stack[zoom].srcH=0;
        }
    }
    assert(calls==42);
    m.planes[0].inputFence=0;
    assert(m.submit(stack,1,1,false,123,acquire)==-EINVAL);
    puts("PASS 42 atomic requests with scaler swaps, inactive planes and acquire fences");
    return 0;
}
