// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sync/sync.h>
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
        bool whole=direct || s.panorama();
        int w=whole ? s.src.width : s.bufferWidth();
        int h=whole ? s.src.height : s.bufferHeight();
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
    bool asyncAllowed, asyncPlan, fenceClient, allPlanes;
    unsigned queued, syncFallback, clientFences, mixedQueued;
    unsigned planeWaits, cpuWaits;
    bool disableInput;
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
    unsigned reused, copied, scaled, scaleRejected, pans, directPans;
    unsigned fivePlane, fiveRejected;
    unsigned sixPlane, sixFull, sixQueued, sixRejected;
    bool resizing;
    bool probed, ready, fault;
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

bool prepareDpu(int fd, unsigned crtc, hwc_layer_list_t *list, unsigned base, const hwc_layer_1_t *outputs) {
    bool fences=outputs!=NULL;
    State &d=state;
    d.pending=0;
    if (!drain(d)) return false;
    if (!list || !list->numHwLayers || list->numHwLayers>MAX_LAYERS || d.fault) return false;
    if (!d.probed) {
        d.probed=true;
        d.ready=d.mixer.discover(fd,crtc);
        if (d.ready && fences && d.release.start())
            d.asyncAllowed=d.completion.start(fd,&d.release);
        ALOGI("SDE crtc=%u planes=%d enabled=%d",crtc,d.mixer.count,d.ready);
    }
    const int first=base ? 1 : 0;
    int n=list->numHwLayers+first;
    if (!d.ready || n>d.mixer.count) return false;
    char mode[PROPERTY_VALUE_MAX];
    property_get("debug.timelm.compose",mode,"");
    // Only an outgoing stack with protected buffers can retire after set().
    // Drain one flip before prepare touches either bank. Software posts,
    // unfenced rotation snapshots and legacy callers keep blocking handoffs.
    d.fenceClient=d.asyncAllowed && fences && strcmp(mode,"stage") && strcmp(mode,"sync");
    d.asyncPlan=d.fenceClient && d.active && (d.allPlanes || d.live[0]);
    const bool direct=fences && d.release.source.id && strcmp(mode,"stage");
    Slice *layers=d.source;
    d.first=first;
    if (first) {
        Placement primary={base,0,0,WIDTH,HEIGHT,1,255};
        d.plan[0]=primary;
    }
    bool rotated=false;
    // Validate from top to bottom so any filled gap has a proven
    // occluder in this exact atomic request, before blend optimization.
    for (int i=n-1;i>=first;--i) {
        hwc_layer_t l=list->hwLayers[i-first];
        if (canFillPanel(l,layers+i+1,n-i-1)) {
            l.visibleRegionScreen.rects=&l.displayFrame;
            l.visibleRegionScreen.numRects=1;
        }
        if (!describe(l,layers+i)) {
            ++d.rejected;
            if (!l.handle || l.flags) ++d.skip;
            else if (l.visibleRegionScreen.numRects!=1) ++d.region;
            else ++d.geometry;
            d.layer=i; d.count=n; d.crop=l.sourceCrop; d.frame=l.displayFrame;
            d.flags=l.flags; d.rects=l.visibleRegionScreen.numRects;
            return false;
        }
        // HWC 1.2 plane alpha uses the same 0..255 range as the SDE mixer.
        if (outputs) layers[i].alpha=outputs[i-first].planeAlpha;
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
            (d.live[i] || s.panorama() || !memcmp(&last.crop,&s.crop,sizeof(s.crop))) &&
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
        bool whole=slot.generation || s.panorama();
        p.srcX=whole ? s.crop.left : 0;
        p.srcY=whole ? s.crop.top : 0;
        p.srcW=s.bufferWidth(); p.srcH=s.bufferHeight();
        p.alpha=s.alpha;
        p.blend=s.blend==HWC_BLENDING_NONE ? 1 : 2;
    }
    ++d.tests;
    int err=d.mixer.submit(d.plan,n,d.active,true);
    // Some mixer configurations cannot route every advertised pipe at
    // once. Reject only this plan and retry a smaller overlay suffix.
    if (err && n==6) { ++d.sixRejected; return false; }
    if (err && n==5) { ++d.fiveRejected; return false; }
    if (err && d.resizing) { ++d.scaleRejected; return false; }
    if (err) return problem("test",err);
    if (rotated) ++d.rotated;
    d.pending=n;
    return true;
}

int commitDpu(unsigned base, hwc_layer_1_t *outputs, hwc_layer_1_t *client, int *retireFd) {
    State &d=state;
    if (!d.pending) return -EINVAL;
    int count=d.pending;
    d.pending=0;
    if (!!base!=!!d.first || !!base!=!!client) return -EINVAL;
    if (base) d.plan[0].fb=base;
    // The HWC adapter owns all descriptors through set(). Only direct
    // scanout can delegate a wait to SDE. Stage copies always wait first.
    int acquire[MAX_LAYERS]={};
    unsigned delegated=0;
    const bool native=d.asyncPlan && !d.disableInput && d.mixer.acceptsFences(count);
    for (int i=0;i<count;i++) {
        const bool target=base && !i;
        const hwc_layer_1_t *layer=target ? client : outputs ? &outputs[i-d.first] : NULL;
        if (!layer || layer->acquireFenceFd<0) continue;
        int fd=layer->acquireFenceFd;
        if (native && fd>0 && (target || d.slots[d.next[i]][i].generation)) {
            acquire[i]=fd;
            ++delegated;
        } else {
            ++d.cpuWaits;
            if (sync_wait(fd,1000)<0) return -errno;
        }
    }
    int err=0;
    int created[MAX_LAYERS]={};
    // KitKat attaches the FB target's release fence to FramebufferSurface
    // in onFrameCommitted(). A retained base keeps its existing fence.
    const bool retained=base && d.active && !d.allPlanes && d.visible[0].fb==base;
    for (int i=0;i<count;++i) {
        const bool target=base && !i;
        if (target && (retained || !d.fenceClient)) continue;
        if (!target && d.next[i]==d.bank[i]) { ++d.reused; continue; }
        Slot &slot=d.slots[d.next[i]][i];
        if (target || slot.generation) {
            if (!outputs) { err=-EINVAL; break; }
            int fence=d.release.create();
            if (fence<0) { err=-EIO; break; }
            created[i]=fence+1;
            int copy=fcntl(fence,F_DUPFD_CLOEXEC,0);
            if (copy<0) { err=-errno; break; }
            (target ? *client : outputs[i-d.first]).releaseFenceFd=copy;
            continue;
        }
        ++d.copied;
        if ((err=cpuAccess(slot.dma,true))) break;
        int dma=d.source[i].src.dma;
        if (dma>=0) err=cpuAccess(dma,true);
        if (!err) {
            // When PRIME import is unavailable, stage the complete
            // panorama once. A new buffer or intervening client frame
            // invalidates the snapshot even if the address is reused.
            Slice copy=d.source[i];
            if (copy.panorama()) {
                copy.crop.left=copy.crop.top=0;
                copy.crop.right=copy.src.width;
                copy.crop.bottom=copy.src.height;
            }
            copySlice(copy,slot.base,slot.pitch);
            if (dma>=0) err=cpuAccess(dma,false);
        }
        int end=cpuAccess(slot.dma,false);
        if (!err) err=end;
        if (err) break;
    }

    uint64_t cookie=0;
    // Duplicate before submitting. A blocking fallback is already
    // complete on return and must not publish a pending descriptor.
    int present=-1, duplicate=-1;
    if (!err && d.asyncPlan && retireFd) {
        present=d.release.create();
        if (present>=0) duplicate=fcntl(present,F_DUPFD_CLOEXEC,0);
    }
    if (!err && d.asyncPlan && (!retireFd || duplicate>=0)) {
        cookie=0x54494d4500000000ULL | d.frames;
        err=d.mixer.submit(d.plan,count,d.active,false,cookie,acquire);
        if (err) {
            cookie=0;
            ++d.syncFallback;
            if (err!=-EBUSY) {
                if (delegated) d.disableInput=true;
                else d.asyncAllowed=false;
            }
            err=0;
        } else d.planeWaits+=delegated;
    }
    if (!err && !cookie) {
        // Nonblocking rejection and retire-fd allocation failure both
        // retry without the property, after waiting on every producer.
        for (int i=0;i<count;i++) if (acquire[i]) {
            ++d.cpuWaits;
            if (sync_wait(acquire[i],1000)<0) { err=-errno; break; }
        }
        if (!err) err=d.mixer.submit(d.plan,count,d.active,false);
    }
    if (present>=0) {
        if (cookie) {
            *retireFd=duplicate;
            d.completion.presented=present+1;
        } else {
            d.release.signal(present);
            if (duplicate>=0) close(duplicate);
            close(present);
        }
    }
    if (err) {
        for (int i=0;i<count;++i) if (created[i]) {
            int &copy=(base && !i ? *client : outputs[i-d.first]).releaseFenceFd;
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
        if (retained && !i) continue;
        if (i>=d.first && i<count && d.next[i]==d.bank[i]) {
            const Slice &s=d.source[i];
            if (s.panorama() && (d.shown[i].crop.left!=s.crop.left ||
                                 d.shown[i].crop.top!=s.crop.top)) {
                ++d.pans;
                if (d.live[i]) ++d.directPans;
            }
            continue;
        }
        if (cookie) d.completion.outgoing[i]=d.live[i];
        else retire(d,i);
        d.live[i]=created[i];
        if (created[i]) {
            if (base && !i) ++d.clientFences;
            else ++d.direct;
        }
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
        if (base) ++d.mixedQueued;
        d.completion.enqueue(cookie);
    }
    if (d.resizing) ++d.scaled;
    if (count==5) ++d.fivePlane;
    if (count==6) {
        ++d.sixPlane;
        if (!base) ++d.sixFull;
        if (cookie) ++d.sixQueued;
    }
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
    retire(d,0);
    d.visible[0].fb=fb;
    return 0;
}

int restorePrimary(unsigned fb) {
    State &d=state;
    if (!drain(d)) return -EIO;
    if (!d.active) return 0;
    Placement p={fb,0,0,WIDTH,HEIGHT,1,255};
    int err=d.mixer.submit(&p,1,d.active,false);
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
        "  timelm pan moves=%u directPans=%u clientFences=%u mixedQueued=%u planeWaits=%u cpuWaits=%u\n"
        "  timelm pipes fifth=%u fivePlane=%u fiveRejected=%u "
        "sixth=%u sixPlane=%u sixFull=%u sixQueued=%u sixRejected=%u\n"
        "  timelm fallback skip=%u region=%u geometry=%u stack=%u lastLayer=%d/%d "
        "flags=%x rects=%u crop=%d,%d,%d,%d frame=%d,%d,%d,%d\n",
        d.ready,d.mixer.count,d.active,d.frames,d.tests,d.rotated,d.rejected,
        d.restores,d.errors,d.lastError,bytes/1024,d.copied,d.reused,d.scaled,d.scaleRejected,d.release.source.id!=0,d.direct,d.released+d.completion.released,d.demoted,d.queued,d.syncFallback,
        d.pans,d.directPans,d.clientFences,d.mixedQueued,d.planeWaits,d.cpuWaits,
        d.mixer.count>=5 ? d.mixer.planes[4].id : 0,d.fivePlane,d.fiveRejected,
        d.mixer.count>=6 ? d.mixer.planes[5].id : 0,d.sixPlane,d.sixFull,d.sixQueued,d.sixRejected,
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
