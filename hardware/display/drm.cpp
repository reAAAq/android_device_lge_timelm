// SPDX-License-Identifier: Apache-2.0
// In-process ARM32 KMS sink for timelm. Keep the original software front for diagnostics.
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
#include "kms.h"
#include "../navigation/bar.h"
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>

extern "C" void *__mmap2(void *, size_t, int, int, int, size_t);
namespace {
struct Screen {
    int fd, current;
    bool simulated, syncOnly;
    unsigned frames;
    uint32_t connector, crtc;
    drm_mode_modeinfo mode;
    Buffer b[2];
};
static Screen screen;
static timelm::Mixer mixer;
static Buffer content[2];
static bool prepared, accelerated, active;
static uint32_t pendingFlip;
static bool blocking;
static nav::Bar bar;
static int painted[2]={-1,-1};
static int pressed=nav::Hidden;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static bool started,failed;
static const uint16_t *latest;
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
            if (m.hdisplay==W && m.vdisplay==H && m.vrefresh==60) screen.mode=m;
        }
        if (!screen.mode.clock) continue;
        for (unsigned j=0; j<c.count_encoders; j++) {
            drm_mode_get_encoder e={};
            e.encoder_id=enc[j];
            if (KMS(GETENCODER,e)<0) continue;
            for (unsigned k=0;k<r.count_crtcs;k++) {
                if (!(e.possible_crtcs & (1u<<k))) continue;
                screen.crtc=crt[k]; screen.connector=c.connector_id;
                NOTE("DSI-1 connector=%u encoder=%u crtc=%u",screen.connector,e.encoder_id,screen.crtc);
                return true;
            }
        }
    }
    return false;
}
static bool allocate(Buffer &b, bool rgb565=false) {
    if (screen.simulated) {
        b.pitch=(W+8)*4;
        b.base=(uint8_t *)calloc(H,b.pitch);
        return b.base!=NULL;
    }
    drm_mode_create_dumb d={};
    d.width=rgb565 ? int(WIDTH) : int(W);
    d.height=rgb565 ? int(HEIGHT) : int(H);
    d.bpp=rgb565 ? 16 : 32;
    if (KMS(CREATE_DUMB,d)<0 || d.pitch<d.width*(d.bpp/8) || d.pitch>16384 ||
        d.size<d.pitch*d.height || d.size>64u*1024*1024) return false;
    drm_mode_map_dumb m={}; m.handle=d.handle;
    if (KMS(MAP_DUMB,m)<0 || m.offset%4096 || (m.offset>>12)>0xffffffffu) return false;
    // Bionic mmap takes signed off_t. DRM GEM offsets can start at 4 GiB.
    b.base=(uint8_t *)__mmap2(NULL,(size_t)d.size,PROT_READ|PROT_WRITE,MAP_SHARED,
                             screen.fd,(size_t)(m.offset>>12));
    if (b.base==MAP_FAILED) { NOTE("mmap2 errno=%d",errno); return false; }
    b.pitch=d.pitch;
    drm_mode_fb_cmd2 f={};
    f.width=d.width; f.height=d.height;
    // SM8250 SDE unpacks the low five bits of RG16 as red. Android
    // stores blue there, so use the same BG16 mapping as the QCOM HAL.
    f.pixel_format=rgb565 ? DRM_FORMAT_BGR565 : DRM_FORMAT_XRGB8888;
    f.handles[0]=d.handle; f.pitches[0]=d.pitch;
    if (KMS(ADDFB2,f)<0) return false;
    b.id=f.fb_id;
    NOTE("%s fb=%u pitch=%u size=%lu",rgb565 ? "RGB565/SDE-BG16" : "XRGB8888",
         b.id,b.pitch,(unsigned long)d.size);
    return true;
}
static bool modeset(Buffer &b) {
    drm_mode_crtc c={};
    c.set_connectors_ptr=(uintptr_t)&screen.connector; c.count_connectors=1;
    c.crtc_id=screen.crtc; c.fb_id=b.id; c.mode_valid=1; c.mode=screen.mode;
    if (KMS(SETCRTC,c)<0) return false;
    NOTE("SETCRTC ok fb=%u",b.id);
    return true;
}
static bool present(Buffer &b) {
    if (screen.frames==0 || screen.syncOnly) return modeset(b);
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
    if (screen.frames<10)
        NOTE("FLIP completed frame=%u fb=%u sequence=%u",screen.frames+1,b.id,event.sequence);
    return true;
}
static bool initScreen() {
    logfile=fopen("/data/e84/kms.log","w");
    initializeColors();
    bar.init();
    screen.simulated=access("/data/e84/virtual",F_OK)==0;
    if (!screen.simulated) {
        screen.fd=open("/dev/dri/card0",O_RDWR|O_CLOEXEC);
        if (screen.fd<0) { NOTE("open card0 errno=%d",errno); return false; }
        if (!selectPanel()) return false;
    }
    if (!allocate(screen.b[0]) || !allocate(screen.b[1])) return false;
    if (screen.simulated) {
        // Early SurfaceFlinger frames may be black or consist only of vertical bars.
        // Require a two-dimensional pattern before accepting any virtual frames.
        uint16_t *src=(uint16_t *)malloc(FRAME_BYTES);
        if (!src) return false;
        for (int y=0;y<HEIGHT;y++) for (int x=0;x<WIDTH;x++)
            src[y*WIDTH+x]=(uint16_t)(y*977+x*13);
        scale(src,screen.b[0]);
        bool ok=checkScale(src,screen.b[0]);
        free(src);
        if (!ok) return false;
        NOTE("PASS E8.6 coordinate grid 1080x2460");
    }
    return true;
}
// Gingerbread has no HWC callbacks. Keep its complete RGB565 scene on
// the VIG primary and crop the navigation strip from the XRGB back buffer.
// The single-plane boot path stays available for unsupported hardware.
static int compose(int bank, bool test, uint32_t cookie=0) {
    timelm::Placement stack[2]={
        {content[bank].id,0,0,W,nav::Content,0,WIDTH,HEIGHT},
        {screen.b[bank].id,0,nav::Content,W,nav::BarHeight,
         nav::Content,W,nav::BarHeight}
    };
    return mixer.submit(stack,2,active ? 2 : 1,test,cookie);
}

// Let SurfaceFlinger build the next scene while the panel scans out.
// Both the RGB565 and navigation buffers must retire before either is written.
static bool retireFlip() {
    if (!pendingFlip) return true;
    pollfd p={screen.fd,POLLIN,0};
    int rc;
    do { rc=poll(&p,1,150); } while (rc<0 && errno==EINTR);
    drm_event_vblank e={};
    bool ok=rc==1 && (p.revents&POLLIN) &&
            read(screen.fd,&e,sizeof(e))==sizeof(e) &&
            e.base.type==DRM_EVENT_FLIP_COMPLETE && e.user_data==pendingFlip;
    pendingFlip=0;
    if (ok) return true;
    // A blocking commit to the same CRTC serializes with any outstanding
    // update. Reassert the submitted bank without touching its pixels.
    blocking=true;
    NOTE("SDE flip event missing, synchronizing");
    return !compose(screen.current^1,false);
}

static bool prepareMixer() {
    if (!mixer.discover(screen.fd,screen.crtc)) return false;
    for (int i=0;i<2;++i) {
        if (!allocate(content[i],true)) return false;
        int err=compose(i,true);
        if (err) { NOTE("SDE test rejected %d",err); return false; }
    }
    return true;
}

static bool showContent(const uint16_t *pixels) {
    Buffer &dst=content[screen.current];
    if (dst.pitch==WIDTH*2) memcpy(dst.base,pixels,FRAME_BYTES);
    else for (int y=0;y<HEIGHT;++y)
        memcpy(dst.base+y*dst.pitch,pixels+y*WIDTH,WIDTH*2);
    __asm__ __volatile__("dmb ishst" ::: "memory");
    uint32_t cookie=active && !blocking ? dst.id : 0;
    int err=compose(screen.current,false,cookie);
    if (err && cookie) {
        NOTE("SDE async rejected %d, retrying blocking",err);
        blocking=true;
        cookie=0;
        err=compose(screen.current,false);
    }
    if (err) {
        NOTE("SDE commit rejected %d",err);
        accelerated=false;
        return false;
    }
    if (!active) NOTE("SDE active primary=%u %dx%d -> %dx%d navigation=%u %dx%d",
        mixer.planes[0].id,WIDTH,HEIGHT,W,nav::Content,mixer.planes[1].id,W,nav::BarHeight);
    pendingFlip=cookie;
    active=true;
    return true;
}

static bool showSoftware(Buffer &b) {
    if (!active) return present(b);
    // Disable the auxiliary plane and restore full resolution together.
    timelm::Placement scene={b.id,0,0,W,H,0,W,H};
    if (mixer.submit(&scene,1,2,false)) return false;
    active=false;
    return true;
}

static void draw(const uint16_t *pixels) {
    if (failed || !pixels) return;
    if (!retireFlip()) { NOTE("FAIL SDE retire"); failed=true; return; }
    Buffer &b=screen.b[screen.current];
    if (!screen.simulated && !prepared && screen.frames>=10 && pressed!=nav::Hidden) {
        prepared=true;
        accelerated=prepareMixer();
        if (!accelerated) NOTE("SDE unavailable, keeping software scaling");
    }
    if (painted[screen.current]!=pressed) {
        bar.draw(b.base,b.pitch,pressed);
        painted[screen.current]=pressed;
        __asm__ __volatile__("dmb ishst" ::: "memory");
        if (!bar.valid(b.base,b.pitch,pressed)) {
            NOTE("FAIL navigation pixels"); failed=true; return;
        }
        if (pressed!=nav::Hidden && screen.frames<500)
            NOTE("navigation state=%d y=%d height=%d verified",pressed,nav::Content,nav::BarHeight);
    }
    if (accelerated && showContent(pixels)) {
        ++screen.frames;
        screen.current^=1;
        return;
    }
    scale(pixels,b);
    if (screen.simulated) {
        if (screen.frames<3 && !checkScale((const uint16_t *)pixels,b)) {
            NOTE("FAIL E8.6 virtual scale"); failed=true; return;
        }
        if (screen.frames==2) NOTE("PASS E8.6 virtual stride and scaling");
    } else {
        if (!showSoftware(b)) { NOTE("FAIL E8.6 present"); failed=true; return; }
        if (screen.frames<10) {
            if (screen.frames==0) {
                if (!checkScale((const uint16_t *)pixels,b)) {
                    NOTE("FAIL E8.6 scanout pixels frame=%u",screen.frames+1);
                    failed=true;
                    return;
                }
                NOTE("SCANOUT frame=%u verified=2656800",screen.frames+1);
            }
            drm_mode_crtc c={}; c.crtc_id=screen.crtc;
            if (KMS(GETCRTC,c)<0 || c.fb_id!=b.id || !c.mode_valid ||
                c.mode.hdisplay!=W || c.mode.vdisplay!=H) {
                NOTE("FAIL E8.6 crtc fb=%u",c.fb_id); failed=true; return;
            }
            NOTE("GETCRTC frame=%u fb=%u active=1080x2460",screen.frames+1,c.fb_id);
        }
    }
    ++screen.frames;
    screen.current^=1;
}

// Touch can change while Android has no dirty layers. Repaint on transitions
// using the last committed front, serialized with normal SurfaceFlinger posts.
static void feedback(int state) {
    pthread_mutex_lock(&lock);
    if (pressed!=state) {
        pressed=state;
        draw(latest);
    }
    pthread_mutex_unlock(&lock);
}
static void *listenForTouch(void *arg) {
    int server=(intptr_t)arg;
    for (;;) {
        int client=accept(server,NULL,NULL);
        if (client<0) {
            if (errno==EINTR) continue;
            break;
        }
        uint8_t code;
        for (;;) {
            int n=read(client,&code,1);
            if (n<0 && errno==EINTR) continue;
            if (n!=1) break;
            if (code<=nav::None) feedback(code);
        }
        close(client);
        feedback(nav::None);
    }
    close(server);
    return NULL;
}
static void startFeedback() {
    int server=socket(AF_UNIX,SOCK_STREAM,0);
    if (server<0) { NOTE("navigation socket errno=%d",errno); return; }
    sockaddr_un addr={};
    addr.sun_family=AF_UNIX;
    strcpy(addr.sun_path,nav::Channel);
    unlink(addr.sun_path);
    pthread_t thread;
    if (bind(server,(sockaddr *)&addr,sizeof(addr)) ||
        chmod(addr.sun_path,0600) || listen(server,1) ||
        pthread_create(&thread,NULL,listenForTouch,(void *)(intptr_t)server)) {
        NOTE("navigation feedback unavailable");
        close(server);
        return;
    }
    pthread_detach(thread);
}
}
void timelmPost(const void *pixels, void *front) {
    pthread_mutex_lock(&lock);
    if (!started) {
        started=true;
        if (!initScreen()) { NOTE("FAIL E8.6 initialization"); failed=true; }
        else startFeedback();
    }
    memcpy(front,pixels,FRAME_BYTES);
    latest=(const uint16_t *)front;
    if (pressed==nav::Hidden && access("/data/e84/nav.ready",F_OK)==0)
        pressed=nav::None;
    draw(latest);
    pthread_mutex_unlock(&lock);
}
