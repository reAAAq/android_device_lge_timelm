// SPDX-License-Identifier: Apache-2.0
// In-process ARM32 KMS sink for timelm.
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#ifndef __user
#define __user
#endif
#include <drm.h>
#include <drm_fourcc.h>
#include "scanout.h"
#include "expand.h"
#include "dpu.h"
#include <stdarg.h>
#include "ion.h"
#include <cutils/ashmem.h>
#include <pthread.h>
#include <cutils/log.h>
#include "gralloc_priv.h"
#include "gr.h"

namespace {
enum { W=WIDTH, H=HEIGHT, MAX_IDS=64, SLOTS=3 };
struct Buffer {
    uint32_t id, pitch, bytes;
    uint8_t *base;
    int fd;
    private_handle_t *owner;
    bool locked;
};
struct Screen {
    int fd, current;
    bool simulated, syncOnly;
    unsigned frames;
    uint32_t connector, crtc, pipe;
    drm_mode_modeinfo mode;
    Buffer b[SLOTS];
    Buffer native[SLOTS];
    unsigned expanded;
};
static Screen screen;
static unsigned screenUsers;
static Locker screenLock;
static bool started,failed;
static FILE *logfile;
#define NOTE(...) do { if (logfile) { fprintf(logfile, __VA_ARGS__); fputc('\n', logfile); fflush(logfile); } } while(0)
static int call(int fd, unsigned op, void *p, const char *name) {
    int r;
    do { r=ioctl(fd,op,p); } while (r<0 && errno==EINTR);
    if (r<0) NOTE("ioctl %s errno=%d",name,errno);
    return r;
}
#define KMS(op,arg) call(screen.fd,DRM_IOCTL_MODE_##op,&(arg),#op)
static bool selectPanel() {
    drm_mode_card_res r = {};
    uint32_t con[MAX_IDS], crt[MAX_IDS];
    r.connector_id_ptr=(uintptr_t)con; r.count_connectors=MAX_IDS;
    r.crtc_id_ptr=(uintptr_t)crt; r.count_crtcs=MAX_IDS;
    if (KMS(GETRESOURCES,r)<0 || r.count_connectors>MAX_IDS || r.count_crtcs>32) return false;
    NOTE("connectors=%u crtcs=%u", r.count_connectors,r.count_crtcs);
    for (unsigned i=0; i<r.count_connectors; i++) {
        drm_mode_get_connector c={};
        drm_mode_modeinfo modes[MAX_IDS];
        uint32_t enc[MAX_IDS];
        c.connector_id=con[i];
        if (KMS(GETCONNECTOR,c)<0 || c.connector_type!=DRM_MODE_CONNECTOR_DSI) continue;
        c.count_props=0; c.modes_ptr=(uintptr_t)modes; c.count_modes=MAX_IDS;
        c.encoders_ptr=(uintptr_t)enc; c.count_encoders=MAX_IDS;
        if (KMS(GETCONNECTOR,c)<0 || c.connector_type!=DRM_MODE_CONNECTOR_DSI ||
            c.connector_type_id!=1 || c.connection!=1 || c.count_encoders>MAX_IDS ||
            !c.count_modes || c.count_modes>MAX_IDS) continue;
        for (unsigned j=0;j<c.count_modes;j++) {
            drm_mode_modeinfo &m=modes[j];
            NOTE("DSI-1 %ux%u refresh=%u clock=%u", m.hdisplay,m.vdisplay,m.vrefresh,m.clock);
            if (m.hdisplay==PANEL_W && m.vdisplay==PANEL_H && m.vrefresh==60) screen.mode=m;
        }
        if (!screen.mode.clock) continue;
        for (unsigned j=0; j<c.count_encoders; j++) {
            drm_mode_get_encoder e={};
            e.encoder_id=enc[j];
            if (KMS(GETENCODER,e)<0) continue;
            for (unsigned k=0;k<r.count_crtcs;k++) {
                if (!(e.possible_crtcs & (1u<<k))) continue;
                screen.pipe=k; screen.crtc=crt[k]; screen.connector=c.connector_id;
                NOTE("DSI-1 connector=%u encoder=%u crtc=%u",screen.connector,e.encoder_id,screen.crtc);
                return true;
            }
        }
    }
    return false;
}
static bool allocate(Buffer &b, int width=W, int height=H) {
    b.pitch=((width+31)&~31)*4;
    b.bytes=b.pitch*height;
    b.fd=screen.simulated ? ashmem_create_region("virtual-scanout",b.bytes)
                          : timelm::allocateCached(b.bytes);
    if (b.fd<0) { NOTE("allocation failed fd=%d",b.fd); return false; }
    b.base=(uint8_t *)mmap(NULL,b.bytes,PROT_READ|PROT_WRITE,MAP_SHARED,b.fd,0);
    if (b.base==MAP_FAILED) { NOTE("mmap errno=%d",errno); return false; }
    if (screen.simulated) {
        // Padding is outside the viewport and must survive normal rendering.
        memset(b.base,0xa5,b.bytes);
        return true;
    }
    drm_prime_handle prime={};
    prime.fd=b.fd;
    if (call(screen.fd,DRM_IOCTL_PRIME_FD_TO_HANDLE,&prime,"PRIME import")<0) return false;
    // RGBX bytes in memory are XBGR when addressed as little-endian words.
    drm_mode_fb_cmd2 f={};
    f.width=width; f.height=height; f.pixel_format=DRM_FORMAT_XBGR8888;
    f.handles[0]=prime.handle; f.pitches[0]=b.pitch;
    if (KMS(ADDFB2,f)<0) return false;
    b.id=f.fb_id;
    NOTE("XBGR8888 fb=%u gem=%u pitch=%u",b.id,prime.handle,b.pitch);
    return true;
}
static bool modeset(Buffer &b) {
    drm_mode_crtc c={};
    c.set_connectors_ptr=(uintptr_t)&screen.connector; c.count_connectors=1;
    c.crtc_id=screen.crtc; c.fb_id=b.id; c.mode_valid=1; c.mode=screen.mode;
    if (KMS(SETCRTC,c)<0) return false;
    if (screen.current<0) NOTE("SETCRTC ok fb=%u",b.id);
    return true;
}
static bool present(Buffer &b, bool nativeBuffer=false) {
    int restored=timelm::restorePrimary(b.id,nativeBuffer);
    if (restored) return restored>0;
    if (screen.current<0 || screen.syncOnly) return modeset(b);
    drm_mode_crtc_page_flip f={};
    f.crtc_id=screen.crtc; f.fb_id=b.id; f.flags=DRM_MODE_PAGE_FLIP_EVENT; f.user_data=b.id;
    if (KMS(PAGE_FLIP,f)<0) {
        screen.syncOnly=true;
        return modeset(b);
    }
    pollfd p={screen.fd,POLLIN,0};
    int rc;
    do { rc=poll(&p,1,700); } while (rc<0 && errno==EINTR);
    if (rc!=1 || !(p.revents&POLLIN)) { NOTE("flip timeout rc=%d",rc); return false; }
    drm_event_vblank event={};
    if (read(screen.fd,&event,sizeof(event))!=sizeof(event) || event.base.type!=DRM_EVENT_FLIP_COMPLETE ||
        event.user_data!=b.id) { NOTE("unexpected flip event"); return false; }
    if (screen.frames==1)
        NOTE("FLIP completed frame=%u fb=%u sequence=%u",screen.frames+1,b.id,event.sequence);
    return true;
}
static bool presentLogical(Buffer &src, int index, unsigned *shown) {
    *shown=src.id;
    if (!SCALED) return present(src);
    if (screen.frames && timelm::presentScaled(screen.fd,screen.crtc,src.id)) {
        if (screen.frames==1) NOTE("SDE primary %dx%d -> %dx%d",W,H,PANEL_W,PANEL_H);
        return true;
    }
    // SETCRTC needs a full mode-sized FB. The first frame is also the
    // fallback when atomic scaling is unavailable. Never write the front.
    Buffer &dst=screen.native[index];
    if (!dst.id && !allocate(dst,PANEL_W,PANEL_H)) return false;
    if (timelm::cpuAccess(src.fd,true)) return false;
    int err=timelm::cpuAccess(dst.fd,true);
    if (!err) {
        timelm::expandFrame((const uint32_t *)src.base,src.pitch/4,
                            (uint32_t *)dst.base,dst.pitch/4);
        err=timelm::cpuAccess(dst.fd,false);
    }
    if (timelm::cpuAccess(src.fd,false) || err) return false;
    *shown=dst.id;
    // A failed switch from a scaled atomic primary needs a fresh modeset.
    if (screen.expanded++==1) screen.syncOnly=true;
    return present(dst,true);
}

static bool initScreen() {
    logfile=fopen("/data/e84/kms.log","w");
    screen.simulated=access("/data/e84/virtual",F_OK)==0;
    if (!screen.simulated) {
        screen.fd=open("/dev/dri/card0",O_RDWR|O_CLOEXEC);
        if (screen.fd<0 && errno==ENOENT) screen.fd=open("/dev/card0",O_RDWR|O_CLOEXEC);
        if (screen.fd<0) { NOTE("open card0 errno=%d",errno); return false; }
        if (!selectPanel()) return false;
    }
    for (int i=0;i<SLOTS;++i) if (!allocate(screen.b[i])) return false;
    return true;
}

static void resetScreen() {
    timelm::shutdownDpu();
    for (int i=0;i<2*SLOTS;++i) {
        Buffer &b=i<SLOTS ? screen.b[i] : screen.native[i-SLOTS];
        if (b.base && b.base!=MAP_FAILED) munmap(b.base,b.bytes);
        if (b.fd>=0) close(b.fd);
    }
    // Closing the DRM file releases its remaining FB IDs and GEM references.
    if (screen.fd>=0) close(screen.fd);
    if (logfile) fclose(logfile);
    logfile=NULL;
    started=false;
}

static Buffer *findBuffer(buffer_handle_t h) {
    if (started && h)
        for (int i=0;i<SLOTS;++i)
            if (screen.b[i].owner==h) return &screen.b[i];
    return NULL;
}
}

int openScreen() {
    Locker::Autolock guard(screenLock);
    if (started) { ++screenUsers; return 0; }
    memset(&screen,0,sizeof(screen));
    screen.fd=screen.current=-1;
    for (int i=0;i<SLOTS;++i) screen.b[i].fd=screen.native[i].fd=-1;
    if (!initScreen()) {
        NOTE("FAIL display initialization");
        resetScreen();
        return -ENODEV;
    }
    screenUsers=1;
    started=true;
    failed=false;
    return 0;
}

int closeScreen(hw_device_t *dev) {
    Locker::Autolock guard(screenLock);
    if (screenUsers>1) { --screenUsers; free(dev); return 0; }
    for (int i=0;i<SLOTS;++i) if (screen.b[i].owner) return -EBUSY;
    screenUsers=0;
    resetScreen();
    free(dev);
    return 0;
}

int acquireScanout(buffer_handle_t *out, int *stride) {
    Locker::Autolock guard(screenLock);
    if (!started || failed) return -ENODEV;
    for (int i=0;i<SLOTS;++i) {
        Buffer &b=screen.b[i];
        if (b.owner || i==screen.current) continue;
        int fd=dup(b.fd);
        if (fd<0) return -errno;
        b.owner=new private_handle_t(fd,FRAME_BYTES,private_handle_t::PRIV_FLAGS_FRAMEBUFFER);
        b.owner->base=intptr_t(b.base);
        *out=b.owner;
        *stride=b.pitch/4;
        NOTE("HW_FB slot=%d fb=%u stride=%d",i,b.id,*stride);
        return 0;
    }
    return -ENOMEM;
}

int releaseScanout(buffer_handle_t h) {
    Locker::Autolock guard(screenLock);
    Buffer *b=findBuffer(h);
    if (!b) return -EINVAL;
    if (b->locked) return -EBUSY;
    close(b->owner->fd);
    delete b->owner;
    b->owner=NULL;
    return 0;
}

int lockScanout(buffer_handle_t h, int usage, void **addr) {
    Locker::Autolock guard(screenLock);
    Buffer *b=findBuffer(h);
    if (!b || failed) return -EINVAL;
    if (b->locked || ((usage & GRALLOC_USAGE_SW_WRITE_MASK) &&
        screen.current>=0 && &screen.b[screen.current]==b)) return -EBUSY;
    int err=screen.simulated ? 0 : timelm::cpuAccess(b->fd,true);
    if (err) { NOTE("CPU begin=%d",err); return err; }
    b->locked=true;
    *addr=b->base;
    return 0;
}

int unlockScanout(buffer_handle_t h) {
    Locker::Autolock guard(screenLock);
    Buffer *b=findBuffer(h);
    if (!b || !b->locked) return -EINVAL;
    int err=screen.simulated ? 0 : timelm::cpuAccess(b->fd,false);
    if (err) { NOTE("CPU end=%d",err); return err; }
    b->locked=false;
    return 0;
}

int postScanout(framebuffer_device_t *, buffer_handle_t h) {
    Locker::Autolock guard(screenLock);
    Buffer *b=findBuffer(h);
    if (!b || b->locked || failed) return -EINVAL;
    int index=b-screen.b;
    if (screen.simulated) {
        if (screen.frames<3) {
            if (index==screen.current) { NOTE("FAIL repeated slot"); return -EINVAL; }
            for (int y=0;y<H;y++) {
                const uint32_t *row=(const uint32_t *)(b->base+y*b->pitch);
                for (int x=W;x<STRIDE;x++) if (row[x]!=0xa5a5a5a5u) {
                    NOTE("FAIL row padding y=%d x=%d",y,x);
                    failed=true;
                    return -EINVAL;
                }
            }
            if (screen.frames==2) NOTE("PASS virtual RGBX8888 %dx%d stride=%d alternating",W,H,STRIDE);
        }
    } else {
        unsigned shown;
        if (!presentLogical(*b,index,&shown)) {
            NOTE("FAIL present fb=%u",b->id);
            failed=true;
            return -EIO;
        }
        if (!screen.frames) {
            drm_mode_crtc c={}; c.crtc_id=screen.crtc;
            if (KMS(GETCRTC,c)<0 || c.fb_id!=shown || !c.mode_valid ||
                c.mode.hdisplay!=PANEL_W || c.mode.vdisplay!=PANEL_H) {
                NOTE("FAIL initial CRTC fb=%u",c.fb_id);
                failed=true;
                return -EIO;
            }
            NOTE("GETCRTC fb=%u active=%dx%d render=%dx%d",c.fb_id,PANEL_W,PANEL_H,W,H);
        }
    }
    screen.current=index;
    ++screen.frames;
    return 0;
}

int timelm::control(const gralloc_module_t *, int op, ...) {
    if (op!=PLAN && op!=PRESENT && op!=REPORT && op!=MIX && op!=HOLD && op!=PIPE) return -EINVAL;
    va_list args;
    va_start(args,op);
    Request *r=va_arg(args,Request *);
    va_end(args);
    if (!r) return -EINVAL;
    Locker::Autolock guard(screenLock);
    if (op==PIPE) return started && !screen.simulated ? (int)screen.pipe : -ENODEV;
    if (op==REPORT) {
        if (!r->text || r->size<=0) return -EINVAL;
        reportDpu(r->text,r->size);
        return 0;
    }
    // Keep the D3 bootstrap and VM independent of physical KMS plane support.
    if (!started || failed || screen.simulated || !screen.frames) return -ENODEV;
    if (op==HOLD) {
        // The framebuffer queue can immediately recycle the former front.
        // Keep a staged overlay on screen or preserve the current FB pixels.
        if (screen.current<0) return 0;
        Buffer *next=findBuffer(r->target);
        if (!next || next->locked) return -EINVAL;
        Buffer &old=screen.b[screen.current];
        if (&old==next) return 0;
        if (cpuAccess(old.fd,true)) return -EIO;
        int err=cpuAccess(next->fd,true);
        if (!err) {
            memcpy(next->base,old.base,FRAME_BYTES);
            err=cpuAccess(next->fd,false);
        }
        if (cpuAccess(old.fd,false) || err) return -EIO;
        if (dpuActive()) {
            if (replaceDpuBase(next->id)) return -EIO;
        } else {
            unsigned shown;
            if (!presentLogical(*next,next-screen.b,&shown)) return -EIO;
        }
        screen.current=next-screen.b;
        return 0;
    }
    if (op==PLAN || op==MIX)
        return prepareDpu(screen.fd,screen.crtc,r->list,op==MIX ? screen.b[0].id : 0,r->outputs!=NULL) ? 0 : -EINVAL;
    Buffer *target=findBuffer(r->target);
    if (r->target && (!target || target->locked)) return -EINVAL;
    int err=commitDpu(target ? target->id : 0,r->outputs);
    // A successful all-overlay commit takes every framebuffer slot off
    // screen. FramebufferSurface may dequeue the former primary immediately
    // when client composition resumes. Protect only the actual scanout.
    if (!err) screen.current=target ? target-screen.b : -1;
    return err;
}
