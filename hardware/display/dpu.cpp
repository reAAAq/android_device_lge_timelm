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
#include "release.h"
#include "completion.h"
#include <cutils/properties.h>

#ifndef F_DUPFD_CLOEXEC
#define F_DUPFD_CLOEXEC 1030
#endif

namespace timelm {
namespace {
// Each plane has a live and an idle FB. Only the idle bank can be
// reconfigured. A PRIME slot owns a dup, never the producer's descriptor.
struct Slot {
    unsigned fb, format, pitch, bytes;
    int width, height, dma;
    void *base;
    uint64_t generation;
    void drop(int fd) {
        if (!fb) return;
        ioctl(fd,DRM_IOCTL_MODE_RMFB,&fb);
        if (base) munmap(base,bytes);
        close(dma);
        fb=0;
        generation=0;
        base=NULL;
    }
    int configure(int fd, const Slice &s, bool direct=false) {
        // Android RGB565 has blue in the low five bits. The SM8250
        // SDE format table selects that ordering with BG16.
        unsigned fmt=s.bytes==2 ? DRM_FORMAT_BGR565 :
            s.blend==HWC_BLENDING_NONE ? DRM_FORMAT_XBGR8888 : DRM_FORMAT_ABGR8888;
        uint64_t wanted=direct ? s.src.generation : 0;
        int w=direct ? s.src.width : s.bufferWidth();
        int h=direct ? s.src.height : s.bufferHeight();
        if (fb && generation==wanted && width==w && height==h && fmt==format) return 0;
        drop(fd);
        width=w;
        height=h;
        format=fmt;
        generation=wanted;
        if (direct) {
            pitch=s.src.stride*s.bytes;
            bytes=0;
            base=NULL;
            dma=fcntl(s.src.dma,F_DUPFD_CLOEXEC,0);
            if (dma<0) return -errno;
        } else {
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
        if (err) { if (base) munmap(base,bytes); close(dma); }
        return err;
    }
};

struct State {
    Mixer mixer;
    ReleaseSource release;
    Completion completion;
    bool asyncAllowed, asyncPlan, allPlanes;
    unsigned queued, syncFallback;
    // Stored as fd+1 so a zero-initialized state has no pending fences.
    int live[MAX_LAYERS];
    unsigned direct, demoted, released;
    Slot slots[2][MAX_LAYERS];
    Placement plan[MAX_LAYERS], visible[MAX_LAYERS];
    Slice source[MAX_LAYERS];
    int first;
    int active, pending;
    int bank[MAX_LAYERS], next[MAX_LAYERS];
    // A buffer remains acquired by SurfaceTexture across consecutive
    // presentations until a different buffer is latched. Never key by
    // pointer alone or reuse after an intervening client-composed frame.
    struct Snapshot {
        uint64_t generation;
        hwc_rect_t crop;
        int rotation, blend;
    } shown[MAX_LAYERS];
    unsigned reused, copied, scaled, scaleRejected;
    bool resizing;
    bool probed, ready, fault, scaleFailed, scaleValidated;
    unsigned scaledFrames;
    unsigned frames, rotated, tests, rejected, restores, errors;
    unsigned skip, region, geometry, coverage;
    int lastError, layer, count;
    hwc_rect_t crop, frame;
    unsigned flags, rects;
};
static State state;

static void retire(State &d, int i) {
    if (!d.live[i]) return;
    int fd=d.live[i]-1;
    if (!d.release.signal(fd)) ALOGE("DPU release signal failed: %d",errno);
    else ++d.released;
    close(fd);
    d.live[i]=0;
}

static bool problem(const char *where,int err) {
    if (state.errors++<4) ALOGW("DPU %s failed: %d",where,err);
    state.lastError=err;
    return false;
}

static bool drain(State &d) {
    if (d.completion.drain()) return true;
    // On a missing event keep both banks pinned. A blocking reassertion
    // must finish before any outgoing release descriptor can be signalled.
    d.asyncAllowed=false;
    ++d.syncFallback;
    int err=d.mixer.submit(d.visible,d.active,d.active,false);
    if (err) return problem("barrier",err);
    d.completion.finish();
    d.completion.failed=false;
    return true;
}
}

static bool discover(int fd,unsigned crtc) {
    State &d=state;
    if (!d.probed) {
        d.probed=true;
        d.ready=d.mixer.discover(fd,crtc);
        if (d.ready && d.release.start())
            d.asyncAllowed=d.completion.start(fd,&d.release);
        ALOGI("SDE crtc=%u planes=%d enabled=%d",crtc,d.mixer.count,d.ready);
    }
    return d.ready;
}

bool prepareDpu(int fd, unsigned crtc, hwc_layer_list_t *list, unsigned base, bool fences) {
    State &d=state;
    d.pending=0;
    if (!drain(d)) return false;
    if (!list || !list->numHwLayers || list->numHwLayers>MAX_LAYERS || d.fault) return false;
    if (!discover(fd,crtc)) return false;
    const int first=base ? 1 : 0;
    int n=list->numHwLayers+first;
    if (!d.ready || n>d.mixer.count) return false;
    char mode[PROPERTY_VALUE_MAX];
    property_get("debug.timelm.compose",mode,"");
    // Never queue across a client target lifetime or a legacy HAL call.
    d.asyncPlan=d.asyncAllowed && d.allPlanes && !first && fences &&
        strcmp(mode,"stage") && strcmp(mode,"sync");
    const bool direct=fences && d.release.source.id && strcmp(mode,"stage");
    Slice *layers=d.source;
    d.first=first;
    if (first) {
        Placement primary={base,0,0,WIDTH,HEIGHT,1};
        d.plan[0]=primary;
    }
    bool rotated=false;
    for (int i=first;i<n;++i) {
        const hwc_layer_t &l = list->hwLayers[i-first];
        if (!describe(l,layers+i)) {
            ++d.rejected;
            if (!l.handle || l.flags) ++d.skip;
            else if (l.visibleRegionScreen.numRects!=1) ++d.region;
            else ++d.geometry;
            d.layer=i; d.count=n; d.crop=l.sourceCrop; d.frame=l.displayFrame;
            d.flags=l.flags; d.rects=l.visibleRegionScreen.numRects;
            return false;
        }
        if (layers[i].rotation) rotated=true;
    }
    d.resizing=false;
    for (int i=first;i<n;++i) if (layers[i].scaled()) {
        if (d.resizing) { ++d.scaleRejected; return false; }
        d.resizing=true;
    }
    if (!first && !planStack(layers,n)) { ++d.rejected; ++d.coverage; return false; }

    // A smaller stack no longer needs the old higher-z surfaces. Only
    // release slots in the idle bank, after a completed blocking flip.
    for (int i=n;i<MAX_LAYERS;++i) d.slots[1-d.bank[i]][i].drop(fd);
    for (int i=first;i<n;++i) {
        const Slice &s=layers[i];
        const State::Snapshot &last=d.shown[i];
        bool same=i<d.active && last.generation && last.generation==s.src.generation &&
            (d.live[i] || !memcmp(&last.crop,&s.crop,sizeof(s.crop))) &&
            last.rotation==s.rotation && last.blend==s.blend;
        bool prime=direct && s.src.dma>=0 && s.src.generation && !s.rotation &&
            !(s.src.stride*s.bytes%64);
        if (same && !!d.live[i]!=prime) same=false;
        d.next[i]=same ? d.bank[i] : 1-d.bank[i];
        Slot &slot=d.slots[d.next[i]][i];
        int err=slot.configure(fd,s,prime);
        if (err && prime && !same) {
            ++d.demoted;
            err=slot.configure(fd,s);
        }
        if (err) return problem("allocate",err);
        Placement &p=d.plan[i];
        p.fb=slot.fb;
        p.x=s.frame.left; p.y=s.frame.top;
        p.width=s.width(); p.height=s.height();
        // HWC crops exclude the status/navigation bars even for a full
        // size producer. Import the real FB and program its visible region.
        p.srcX=slot.generation ? s.crop.left : 0;
        p.srcY=slot.generation ? s.crop.top : 0;
        p.srcW=s.bufferWidth(); p.srcH=s.bufferHeight();
        p.blend=s.blend==HWC_BLENDING_NONE ? 1 : 2;
    }
    ++d.tests;
    int err=d.mixer.submit(d.plan,n,d.active,true);
    if (err && d.resizing) { ++d.scaleRejected; return false; }
    if (err) return problem("test",err);
    if (rotated) ++d.rotated;
    d.pending=n;
    return true;
}

int commitDpu(unsigned base, hwc_layer_1_t *outputs) {
    State &d=state;
    if (!d.pending) return -EINVAL;
    int count=d.pending;
    d.pending=0;
    if (!!base!=!!d.first) return -EINVAL;
    if (base) d.plan[0].fb=base;
    // HWC 1.1 supplies acquire fences at set(), after prepare().
    // Dereference the registered buffers only after waiting on them.
    int err=0;
    int created[MAX_LAYERS]={};
    for (int i=d.first;i<count;++i) {
        if (d.next[i]==d.bank[i]) { ++d.reused; continue; }
        Slot &slot=d.slots[d.next[i]][i];
        if (slot.generation) {
            if (!outputs) { err=-EINVAL; break; }
            int fence=d.release.create();
            if (fence<0) { err=-EIO; break; }
            created[i]=fence+1;
            int copy=fcntl(fence,F_DUPFD_CLOEXEC,0);
            if (copy<0) { err=-errno; break; }
            outputs[i-d.first].releaseFenceFd=copy;
            continue;
        }
        ++d.copied;
        if ((err=cpuAccess(slot.dma,true))) break;
        int dma=d.source[i].src.dma;
        if (dma>=0) err=cpuAccess(dma,true);
        if (!err) {
            copySlice(d.source[i],slot.base,slot.pitch);
            if (dma>=0) err=cpuAccess(dma,false);
        }
        int end=cpuAccess(slot.dma,false);
        if (!err) err=end;
        if (err) break;
    }

    uint64_t cookie=0;
    if (!err && d.asyncPlan) {
        cookie=0x54494d4500000000ULL | d.frames;
        err=d.mixer.submit(d.plan,count,d.active,false,cookie);
        if (err) {
            cookie=0;
            ++d.syncFallback;
            if (err!=-EBUSY) d.asyncAllowed=false;
            err=d.mixer.submit(d.plan,count,d.active,false);
        }
    } else if (!err) err=d.mixer.submit(d.plan,count,d.active,false);
    if (err) {
        for (int i=d.first;i<count;++i) if (created[i]) {
            int &copy=outputs[i-d.first].releaseFenceFd;
            if (copy>=0) close(copy);
            copy=-1;
            d.release.signal(created[i]-1);
            close(created[i]-1);
        }
        d.fault=true;
        problem("commit",err);
        return err;
    }
    for (int i=0;i<MAX_LAYERS;++i) {
        if (i>=d.first && i<count && d.next[i]==d.bank[i]) continue;
        if (cookie) d.completion.outgoing[i]=d.live[i];
        else retire(d,i);
        d.live[i]=created[i];
        if (created[i]) ++d.direct;
    }
    memset(d.shown,0,sizeof(d.shown));
    for (int i=d.first;i<count;++i) {
        d.bank[i]=d.next[i];
        const Slice &s=d.source[i];
        d.shown[i].generation=s.src.generation;
        d.shown[i].crop=s.crop;
        d.shown[i].rotation=s.rotation;
        d.shown[i].blend=s.blend;
    }
    memset(d.source,0,sizeof(d.source));
    memcpy(d.visible,d.plan,count*sizeof(Placement));
    d.active=count;
    d.allPlanes=!base;
    if (cookie) {
        ++d.queued;
        d.completion.enqueue(cookie);
    }
    if (d.resizing) ++d.scaled;
    ++d.frames;
    return 0;
}

// During rotation the queue releases the previous target even if HWC
// keeps the same picture. Rebind a copy below the existing overlays.
// prepareDpu may already have overwritten the pending plan.
int replaceDpuBase(unsigned fb) {
    State &d=state;
    if (!drain(d)) return -EIO;
    if (!d.active || !fb) return -EINVAL;
    Placement next[MAX_LAYERS];
    memcpy(next,d.visible,d.active*sizeof(Placement));
    next[0].fb=fb;
    int err=d.mixer.submit(next,d.active,d.active,false);
    if (err) { problem("rebind",err); return err; }
    d.visible[0].fb=fb;
    return 0;
}

// A software-composed frame still needs scaling. Legacy PAGE_FLIP
// cannot specify the destination rectangle and would lose the mapping.
bool presentScaled(int fd,unsigned crtc,unsigned fb) {
    State &d=state;
    if (!drain(d) || d.scaleFailed || !discover(fd,crtc)) return false;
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
    for (int i=0;i<MAX_LAYERS;++i) retire(d,i);
    d.active=0;
    d.allPlanes=false;
    ++d.scaledFrames;
    return true;
}

int restorePrimary(unsigned fb,bool nativeBuffer) {
    State &d=state;
    if (!drain(d)) return -EIO;
    if (!d.active) return 0;
    Placement p={fb,0,0,nativeBuffer ? PANEL_W : WIDTH,nativeBuffer ? PANEL_H : HEIGHT,1};
    int err=d.mixer.submit(&p,1,d.active,false,0,nativeBuffer);
    if (err) { problem("restore",err); return err; }
    for (int i=0;i<MAX_LAYERS;++i) retire(d,i);
    d.active=0;
    d.allPlanes=false;
    ++d.restores;
    return 1;
}

void reportDpu(char *out,int size) {
    drain(state);
    const State &d=state;
    unsigned bytes=0;
    for (int i=0;i<2;++i) for (int j=0;j<MAX_LAYERS;++j)
        if (d.slots[i][j].fb) bytes+=d.slots[i][j].bytes;
    snprintf(out,size,"  timelm SDE ready=%d planes=%d active=%d commits=%u tests=%u "
        "rotated=%u rejected=%u restores=%u errors=%u last=%d stagingKiB=%u copied=%u reused=%u scaled=%u scaleRejected=%u fences=%d direct=%u released=%u demoted=%u async=%u syncFallback=%u\n"
        "  timelm render=%dx%d dpi=%d panel=%dx%d scaledPrimary=%u scaleFailed=%d\n"
        "  timelm fallback skip=%u region=%u geometry=%u stack=%u lastLayer=%d/%d "
        "flags=%x rects=%u crop=%d,%d,%d,%d frame=%d,%d,%d,%d\n",
        d.ready,d.mixer.count,d.active,d.frames,d.tests,d.rotated,d.rejected,
        d.restores,d.errors,d.lastError,bytes/1024,d.copied,d.reused,d.scaled,d.scaleRejected,d.release.source.id!=0,d.direct,d.released+d.completion.released,d.demoted,d.queued,d.syncFallback,
        WIDTH,HEIGHT,DENSITY,PANEL_W,PANEL_H,d.scaledFrames,d.scaleFailed,
        d.skip,d.region,d.geometry,d.coverage,d.layer,d.count,d.flags,d.rects,
        d.crop.left,d.crop.top,d.crop.right,d.crop.bottom,
        d.frame.left,d.frame.top,d.frame.right,d.frame.bottom);
}

bool dpuActive() { return state.active!=0; }

void shutdownDpu() {
    drain(state);
    state.completion.stop();
    for (int i=0;i<2;++i) for (int j=0;j<MAX_LAYERS;++j)
        state.slots[i][j].drop(state.mixer.fd);
    for (int i=0;i<MAX_LAYERS;++i) retire(state,i);
    state.completion.finish();
    state.release.stop();
    memset(&state,0,sizeof(state));
}
}
