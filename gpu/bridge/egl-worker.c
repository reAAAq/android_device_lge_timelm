/* SPDX-License-Identifier: Apache-2.0 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "worker.h"
#include "../window/native.h"
#include "../kgsl.h"

static EGLDisplay display;
static EGLContext contexts[SLOTS];
static int es3, native_read;
int native_read_surface(void) { return native_read; }
int es3_context(void) { return es3; }
static EGLSurface surfaces[SLOTS];
static EGLConfig configs[SLOTS];
static EGLConfig formats[SLOTS];
static struct native_frame frames[SLOTS][FRAME_SLOTS];
static unsigned imports, presented, readbacks;
extern int graphics(const struct command *, const uint8_t *, uint8_t *, struct answer *);

static uint32_t handle(void **slots, void *value)
{
    if (!value) return 0;
    for (unsigned i = 1; i < SLOTS; i++) if (slots[i] == value) return i;
    for (unsigned i = 1; i < SLOTS; i++) if (!slots[i]) { slots[i] = value; return i; }
    return 0;
}

static void release_frames(unsigned id)
{
    for (unsigned i=0;i<FRAME_SLOTS;i++) free_frame(&frames[id][i],display);
    formats[id]=NULL;
}

int register_buffer(const uint32_t *a, int fd)
{
    unsigned id=a[0], slot=a[1];
    EGLint w=0,h=0;
    if (id>=SLOTS || slot>=FRAME_SLOTS || !formats[id] ||
        !eglQuerySurface(display,surfaces[id],EGL_WIDTH,&w) ||
        !eglQuerySurface(display,surfaces[id],EGL_HEIGHT,&h)) return 0;
    if (!a[3] || !a[4] || a[3]>4096 || a[4]>4096 || a[5]>1) return 0;
    if (a[5]) {
        // Keep Android's EGLSurface token stable across a queue resize.
        // Switch off the old render target before releasing any mappings.
        EGLContext ctx=eglGetCurrentContext();
        EGLConfig config=formats[id];
        if (!ctx || slot || (uint64_t)a[3]*a[4]*2>MAX_IMPORT) return 0;
        struct native_frame fresh={0};
        if (!import_frame(&fresh,display,config,fd,a[3],a[4],a[2])) return 0;
        EGLint size[]={EGL_WIDTH,a[3],EGL_HEIGHT,a[4],EGL_NONE};
        EGLSurface base=eglCreatePbufferSurface(display,config,size);
        glFinish();
        if (!base || !eglMakeCurrent(display,base,base,ctx)) {
            if (base) eglDestroySurface(display,base);
            free_frame(&fresh,display);
            return 0;
        }
        release_frames(id);
        eglDestroySurface(display,surfaces[id]);
        surfaces[id]=base;
        formats[id]=config;
        frames[id][0]=fresh;
    } else if (a[3]!=(unsigned)w || a[4]!=(unsigned)h ||
               !import_frame(&frames[id][slot],display,formats[id],fd,w,h,(int)a[2])) return 0;
    imports++;
    return 1;
}

/* Trusted APK trials only. Use the same time base as /proc/uptime.
 * Count completed renders, including time spent waiting for the prior slot. */
static void record_native(EGLContext ctx, unsigned id, unsigned slot)
{
    static int enabled=-1;
    if (enabled<0) enabled=getenv("TIMELM_METRICS")!=NULL;
    if (!enabled) return;
    struct timespec t;
    if (clock_gettime(CLOCK_BOOTTIME,&t)) return;
    if (presented==1) {
        EGLint api=0,red=0,green=0,blue=0,alpha=0;
        eglQueryContext(display,ctx,EGL_CONTEXT_CLIENT_VERSION,&api);
        eglGetConfigAttrib(display,formats[id],EGL_RED_SIZE,&red);
        eglGetConfigAttrib(display,formats[id],EGL_GREEN_SIZE,&green);
        eglGetConfigAttrib(display,formats[id],EGL_BLUE_SIZE,&blue);
        eglGetConfigAttrib(display,formats[id],EGL_ALPHA_SIZE,&alpha);
        printf("renderer pid=%d ES%d rgba=%d%d%d%d %s\n",getpid(),api,red,green,blue,alpha,
               (const char *)glGetString(GL_RENDERER));
    }
    printf("frame %d %u %u %u %lld\n",getpid(),id,slot,presented,
           (long long)t.tv_sec*1000000+t.tv_nsec/1000);
}

static int native_command(const struct command *cmd, struct answer *r)
{
    unsigned id=cmd->a[0], slot=cmd->a[1];
    if (cmd->bytes || id>=SLOTS || slot>=FRAME_SLOTS || !formats[id]) return 0;
    struct native_frame *f=&frames[id][slot];
    EGLContext context=eglGetCurrentContext();
    if (!f->surface || !context) return 0;
    if (cmd->op==FRAME_SELECT) {
        r->value=eglMakeCurrent(display,f->surface,f->surface,context);
        if (!r->value) r->error=eglGetError();
        else native_read=1;
        // A batched selection can be followed by draw commands. Stop
        // before any of them could write to the previous front buffer.
        if (!r->value && cmd->a[2]) return 0;
    } else {
        if (f->dma) reply_fence=export_render_fence(eglGetCurrentDisplay());
        r->value=reply_fence>=0 ? 3 : finish_frame(f);
        if (r->value) {
            presented++;
            record_native(context,id,slot);
        }
    }
    return 1;
}

void finish_session(void)
{
    if (display) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        for (unsigned i=1;i<SLOTS;i++) if (formats[i]) release_frames(i);
        if (imports || readbacks)
            printf("frames imported=%u direct=%u readback=%u\n",imports,presented,readbacks);
        extern void reset_imports(EGLDisplay);
        reset_imports(display);
        extern void reset_syncs(void);
        reset_syncs();
        eglTerminate(display);
        eglReleaseThread();
        display = EGL_NO_DISPLAY;
    }
}

static int present(uint32_t id, uint8_t *out, struct answer *r)
{
    EGLint w=0, h=0;
    if (id>=SLOTS || !surfaces[id] || eglGetCurrentSurface(EGL_DRAW)!=surfaces[id] ||
        eglGetCurrentSurface(EGL_READ)!=surfaces[id]) return 0;
    if (!eglQuerySurface(display,surfaces[id],EGL_WIDTH,&w) ||
        !eglQuerySurface(display,surfaces[id],EGL_HEIGHT,&h) ||
        w<1 || h<1 || (uint64_t)w*h*4>REGION) return 0;

    /* Read the window's default framebuffer even when a GLES2 app has
     * left an FBO bound. Keep the caller's pack alignment intact. */
    GLint pack=4, fbo=0;
    EGLint version=1;
    eglQueryContext(display,eglGetCurrentContext(),EGL_CONTEXT_CLIENT_VERSION,&version);
    if (version>=2) glGetIntegerv(GL_FRAMEBUFFER_BINDING,&fbo);
    if (fbo) glBindFramebuffer(GL_FRAMEBUFFER,0);
    glGetIntegerv(GL_PACK_ALIGNMENT,&pack);
    if (pack!=4) glPixelStorei(GL_PACK_ALIGNMENT,4);
    readbacks++;
    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,out);
    if (pack!=4) glPixelStorei(GL_PACK_ALIGNMENT,pack);
    if (fbo) glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    r->bytes=w*h*4;
    r->value=eglSwapBuffers(display,surfaces[id]);
    if (!r->value) r->error=eglGetError();
    return 1;
}

/* CM7 cannot describe 10-bit or floating-point buffers. The imported
 * image is single-sampled, with no separate multisample resolve target. */
static int window_format(EGLConfig config)
{
    EGLint r, g, b, a, samples;
    if (!eglGetConfigAttrib(display,config,EGL_RED_SIZE,&r) ||
        !eglGetConfigAttrib(display,config,EGL_GREEN_SIZE,&g) ||
        !eglGetConfigAttrib(display,config,EGL_BLUE_SIZE,&b) ||
        !eglGetConfigAttrib(display,config,EGL_ALPHA_SIZE,&a) ||
        !eglGetConfigAttrib(display,config,EGL_SAMPLE_BUFFERS,&samples)) return 0;
    return !samples && ((r==5 && g==6 && b==5 && a==0) ||
                        (r==8 && g==8 && b==8 && (a==0 || a==8)));
}

/* Import a duplicate. The ticket decoder owns its copy on every path. */
int wait_render_fence(int fd)
{
    if (!eglGetCurrentContext()) return 0;
    PFNEGLCREATESYNCKHRPROC create=(void *)eglGetProcAddress("eglCreateSyncKHR");
    PFNEGLDESTROYSYNCKHRPROC destroy=(void *)eglGetProcAddress("eglDestroySyncKHR");
    PFNEGLWAITSYNCKHRPROC wait=(void *)eglGetProcAddress("eglWaitSyncKHR");
    if (!create || !destroy || !wait) return 0;
    int copy=dup(fd);
    if (copy<0) return 0;
    EGLint attrs[]={EGL_SYNC_NATIVE_FENCE_FD_ANDROID,copy,EGL_NONE};
    EGLSyncKHR s=create(display,EGL_SYNC_NATIVE_FENCE_ANDROID,attrs);
    if (s==EGL_NO_SYNC_KHR) { close(copy); eglGetError(); return 0; }
    EGLint ok=wait(display,s,0);
    destroy(display,s);
    if (!ok) eglGetError();
    return ok==EGL_TRUE;
}

int execute(const struct command *cmd, const uint8_t *data, uint8_t *out, struct answer *r)
{
    const uint32_t *a = cmd->a;
    const EGLint *attrs = (const void *)data;
    EGLint value = 0, count = 0;
    r->value = r->bytes = r->error = 0;
    if (cmd->op==FENCE_EXPORT) {
        if (!eglGetCurrentContext()) return 0;
        reply_fence=export_render_fence(display);
        r->value=reply_fence>=0 ? 3 : 0;
        return 1;
    }
    if (cmd->op==FRAME_IMPORT) return 0; /* requires a descriptor */
    if (cmd->op==FRAME_SELECT || cmd->op==FRAME_DONE) return native_command(cmd,r);
    if (cmd->op == PRESENT) return present(a[0],out,r);
    if (cmd->op >= ARRAY)
        return eglGetCurrentContext() && graphics(cmd, data, out, r);
    if (cmd->op != INIT && !display) return 0;
    if (cmd->op == CONFIGS || cmd->op == PBUFFER || cmd->op == CONTEXT) {
        if (!cmd->bytes || cmd->bytes > 516 || cmd->bytes%8 != 4 ||
            attrs[cmd->bytes/4-1] != EGL_NONE) return 0;
    }
    switch (cmd->op) {
    case INIT: {
        EGLint major, minor;
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display && eglInitialize(display, &major, &minor)) {
            r->value = (major<<16) | minor;
            require_kgsl();
        }
        break;
    }
    case BIND_API:
        r->value = eglBindAPI(a[0]);
        break;
    case CONFIGS: {
        EGLConfig found[SLOTS-1];
        if (a[0] >= SLOTS) return 0;
        /* Filter before truncating, including the count-only pass. */
        unsigned limit = a[1] ? SLOTS-1 : a[0];
        if (!eglChooseConfig(display, attrs, limit ? found : NULL, limit, &count)) break;
        if (count >= SLOTS) count = SLOTS-1;
        if (a[1]) {
            int n=0;
            for (int i=0; i<count; ++i)
                if (window_format(found[i])) found[n++]=found[i];
            count = a[0] && a[0]<(unsigned)n ? (int)a[0] : n;
        }
        for (int i = 0; a[0] && i < count; ++i) {
            uint32_t id = handle(configs, found[i]);
            if (!id) return 0;
            memcpy(out + i*4, &id, 4);
            r->bytes += 4;
        }
        r->value = count+1;
        break;
    }
    case CONFIG_ATTR:
    case CTX_ATTR:
    case SURFACE_ATTR:
        if (a[0] >= SLOTS) return 0;
        if (cmd->op == CONFIG_ATTR) r->value = eglGetConfigAttrib(display, configs[a[0]], a[1], &value);
        if (cmd->op == CTX_ATTR) r->value = eglQueryContext(display, contexts[a[0]], a[1], &value);
        if (cmd->op == SURFACE_ATTR) r->value = eglQuerySurface(display, surfaces[a[0]], a[1], &value);
        memcpy(out, &value, 4);
        r->bytes = 4;
        break;
    case CONTEXT:
        if (a[0] >= SLOTS || a[1] >= SLOTS || (a[1] && !contexts[a[1]])) return 0;
        r->value = handle(contexts, eglCreateContext(display, configs[a[0]], contexts[a[1]], attrs));
        break;
    case PBUFFER:
        if (a[0] >= SLOTS) return 0;
        r->value = handle(surfaces, eglCreatePbufferSurface(display, configs[a[0]], attrs));
        if (r->value) formats[r->value]=configs[a[0]];
        break;
    case CURRENT:
        if (a[0] >= SLOTS || a[1] >= SLOTS || a[2] >= SLOTS ||
            (a[0] && !surfaces[a[0]]) || (a[1] && !surfaces[a[1]]) ||
            (a[2] && !contexts[a[2]])) return 0;
        r->value = eglMakeCurrent(display, surfaces[a[0]], surfaces[a[1]], contexts[a[2]]);
        if (r->value) {
            EGLint version=0;
            if (a[2]) eglQueryContext(display,contexts[a[2]],EGL_CONTEXT_CLIENT_VERSION,&version);
            es3=version>=3;
            native_read=0;
        }
        break;
    case DESTROY_CTX:
        if (a[0] >= SLOTS) return 0;
        if ((r->value = eglDestroyContext(display, contexts[a[0]]))) contexts[a[0]] = NULL;
        break;
    case DESTROY_SURF:
        if (a[0] >= SLOTS) return 0;
        if ((r->value = eglDestroySurface(display, surfaces[a[0]]))) {
            release_frames(a[0]);
            surfaces[a[0]]=NULL;
        }
        break;
    case SWAP:
        if (a[0] >= SLOTS) return 0;
        r->value = eglSwapBuffers(display, surfaces[a[0]]);
        break;
    case QUERY_STRING: {
        const char *s = eglQueryString(display, a[0]);
        if (s && strlen(s) < REGION) {
            r->bytes = strlen(s)+1;
            memcpy(out, s, r->bytes);
            r->value = 1;
        }
        break;
    }
    case WAIT_CLIENT: r->value = eglWaitClient(); break;
    case TERM:
        finish_session();
        r->value = 1;
        break;
    default: return 0;
    }
    if (!r->value) r->error = eglGetError();
    return 1;
}
