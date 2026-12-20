// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <cutils/log.h>
#define __user
#include <drm.h>
#include <drm_fourcc.h>
#include "dpu.h"
#include "kms.h"
#include "ion.h"

namespace timelm {
namespace {
// HWC 0.1 has no release fences. Give each plane an independent pair of
// DMA buffers so a producer can reuse its input as soon as set returns.
struct Slot {
    unsigned fb, format, pitch, bytes;
    int width, height, dma;
    void *base;
    void drop(int fd) {
        if (!fb) return;
        ioctl(fd,DRM_IOCTL_MODE_RMFB,&fb);
        munmap(base,bytes);
        close(dma);
        fb=0;
    }
    int configure(int fd, const Slice &s) {
        // Android RGB565 has blue in the low five bits. The SM8250
        // SDE format table selects that ordering with BG16.
        unsigned fmt=s.bytes==2 ? DRM_FORMAT_BGR565 :
            s.blend==HWC_BLENDING_NONE ? DRM_FORMAT_XBGR8888 : DRM_FORMAT_ABGR8888;
        if (fb && width==s.width() && height==s.height() && fmt==format) return 0;
        drop(fd);
        width=s.width();
        height=s.height();
        format=fmt;
        pitch=(width*s.bytes+63)&~63;
        bytes=pitch*height;
        dma=allocateCached(bytes);
        if (dma<0) return dma;
        base=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,dma,0);
        if (base==MAP_FAILED) {
            int err=-errno;
            close(dma);
            return err;
        }
        drm_prime_handle p={};
        p.fd=dma;
        int err=0;
        if (ioctl(fd,DRM_IOCTL_PRIME_FD_TO_HANDLE,&p)<0) err=-errno;
        else {
            drm_mode_fb_cmd2 cmd={};
            cmd.width=width; cmd.height=height; cmd.pixel_format=format;
            cmd.handles[0]=p.handle;
            cmd.pitches[0]=pitch;
            if (ioctl(fd,DRM_IOCTL_MODE_ADDFB2,&cmd)<0) err=-errno;
            else fb=cmd.fb_id;
            drm_gem_close release={};
            release.handle=p.handle;
            ioctl(fd,DRM_IOCTL_GEM_CLOSE,&release);
        }
        if (err) { munmap(base,bytes); close(dma); }
        return err;
    }
};

struct State {
    Mixer mixer;
    Slot slots[2][MAX_LAYERS];
    Placement plan[MAX_LAYERS];
    int active, bank, pending;
    bool probed, ready, fault;
    bool scaleValidated, scaleFailed;
    unsigned scaledFrames;
    unsigned frames, rotated, tests, rejected, restores, errors;
    int lastError;
};
static State state;

static bool problem(const char *where,int err) {
    if (state.errors++<4) LOGW("DPU %s failed: %d",where,err);
    state.lastError=err;
    return false;
}
}

static bool discover(int fd, unsigned crtc) {
    State &d=state;
    if (!d.probed) {
        d.probed=true;
        d.ready=d.mixer.discover(fd,crtc);
        LOGI("SDE crtc=%u planes=%d enabled=%d",crtc,d.mixer.count,d.ready);
    }
    return d.ready;
}

bool prepareDpu(int fd, unsigned crtc, hwc_layer_list_t *list) {
    State &d=state;
    d.pending=0;
    if (!list || !list->numHwLayers || list->numHwLayers>MAX_LAYERS || d.fault) return false;
    if (!discover(fd,crtc) || (int)list->numHwLayers>d.mixer.count) return false;
    int n=list->numHwLayers;
    Slice layers[MAX_LAYERS];
    bool rotated=false;
    for (int i=0;i<n;++i) {
        if (!describe(list->hwLayers[i],layers+i)) { ++d.rejected; return false; }
        if (layers[i].rotation) rotated=true;
    }
    if (!planStack(layers,n)) { ++d.rejected; return false; }
    Slot *back=d.slots[1-d.bank];
    // A smaller stack no longer needs the old higher-z surfaces. Only
    // release slots in the idle bank, after a completed blocking flip.
    for (int i=n;i<MAX_LAYERS;++i) back[i].drop(fd);
    for (int i=0;i<n;++i) {
        const Slice &s=layers[i];
        int err=back[i].configure(fd,s);
        if (err) return problem("allocate",err);
        Placement &p=d.plan[i];
        p.fb=back[i].fb;
        p.x=s.frame.left; p.y=s.frame.top;
        p.width=s.width(); p.height=s.height();
        p.blend=s.blend==HWC_BLENDING_NONE ? 1 : 2;
    }
    ++d.tests;
    int err=d.mixer.submit(d.plan,n,d.active,true);
    if (err) return problem("test",err);
    // Finish every fallible import and CPU copy before claiming overlays.
    // A rejected list is drawn in full by SurfaceFlinger on this frame.
    for (int i=0;i<n;++i) {
        Slot &slot=back[i];
        err=cpuAccess(slot.dma,true);
        if (err) return problem("begin",err);
        copySlice(layers[i],slot.base,slot.pitch);
        err=cpuAccess(slot.dma,false);
        if (err) return problem("end",err);
    }
    if (rotated) ++d.rotated;
    d.pending=n;
    return true;
}

int commitDpu() {
    State &d=state;
    if (!d.pending) return -EINVAL;
    int count=d.pending;
    d.pending=0;
    int err=d.mixer.submit(d.plan,count,d.active,false);
    if (err) {
        d.fault=true;
        problem("commit",err);
        return err;
    }
    d.bank=1-d.bank;
    d.active=count;
    ++d.frames;
    return 0;
}

// A software-composed frame still needs scaling. Legacy PAGE_FLIP
// cannot specify the destination rectangle and would lose the mapping.
bool presentScaled(int fd,unsigned crtc,unsigned fb) {
    State &d=state;
    if (d.scaleFailed || !discover(fd,crtc)) return false;
    Placement p={fb,0,0,WIDTH,HEIGHT,1};
    int err=0;
    if (!d.scaleValidated || d.active)
        err=d.mixer.submit(&p,1,d.active,true);
    if (!err) err=d.mixer.submit(&p,1,d.active,false);
    if (err) {
        d.scaleFailed=d.fault=true;
        return problem("primary scale",err);
    }
    d.scaleValidated=true;
    if (d.active) ++d.restores;
    d.active=0;
    ++d.scaledFrames;
    return true;
}

int restorePrimary(unsigned fb, bool nativeBuffer) {
    State &d=state;
    if (!d.active) return 0;
    Placement p={fb,0,0,nativeBuffer ? PANEL_W : WIDTH,nativeBuffer ? PANEL_H : HEIGHT,1};
    int err=d.mixer.submit(&p,1,d.active,false,nativeBuffer);
    if (err) { problem("restore",err); return err; }
    d.active=0;
    ++d.restores;
    return 1;
}

void reportDpu(char *out,int size) {
    const State &d=state;
    unsigned bytes=0;
    for (int i=0;i<2;++i) for (int j=0;j<MAX_LAYERS;++j)
        if (d.slots[i][j].fb) bytes+=d.slots[i][j].bytes;
    snprintf(out,size,"  timelm SDE ready=%d planes=%d active=%d commits=%u tests=%u "
        "rotated=%u rejected=%u restores=%u errors=%u last=%d stagingKiB=%u\n"
        "  timelm render=%dx%d dpi=%d panel=%dx%d scaledPrimary=%u scaleFailed=%d\n",
        d.ready,d.mixer.count,d.active,d.frames,d.tests,d.rotated,d.rejected,
        d.restores,d.errors,d.lastError,bytes/1024,
        WIDTH,HEIGHT,DENSITY,PANEL_W,PANEL_H,d.scaledFrames,d.scaleFailed);
}

void shutdownDpu() {
    for (int i=0;i<2;++i) for (int j=0;j<MAX_LAYERS;++j)
        state.slots[i][j].drop(state.mixer.fd);
    memset(&state,0,sizeof(state));
}
}
