/* SPDX-License-Identifier: Apache-2.0 */
#include "guard.h"
#include <EGL/egl.h>
#include <stdlib.h>
#include <unistd.h>
#include "../app-uid.h"
#include "transport.h"
#ifdef TIMELM_WINDOW
#include "../window/window.h"
#include <hardware/hardware.h>
#include <android/log.h>
#endif
#define DISPLAY ((EGLDisplay)1)
#define ID(x) ((uint32_t)(uintptr_t)(x))
static EGLint error = EGL_SUCCESS;
static EGLContext current;
static EGLSurface draw, read_surface;
static char *strings[4];
extern void select_state(unsigned id);
extern void drop_state(unsigned id);
extern void (*lookup(const char *name))(void);

static uint32_t request(EGLDisplay d, uint32_t op, const uint32_t *args, const EGLint *attr)
{
    if (d != DISPLAY) { error = EGL_BAD_DISPLAY; return 0; }
    int n = 0;
    if (attr) {
        while (n < 128 && attr[n] != EGL_NONE) n += 2;
        if (n == 128) { error = EGL_BAD_ATTRIBUTE; return 0; }
        n++;
    }
    uint32_t v = call(op, args, attr, n*4);
    if (answer.error) error = answer.error;
    return v;
}

#include "thread-client.h"
#ifdef TIMELM_APPS
#include "fence-client.h"
#endif

EGLint eglGetError(void) { CLIENT_GUARD; EGLint e = error; error = EGL_SUCCESS; return e; }
EGLDisplay eglGetDisplay(EGLNativeDisplayType id)
{
    CLIENT_GUARD;
#if defined(TIMELM_APPS) && !defined(TIMELM_PRIVATE_TEST)
    uid_t uid = getuid();
    if (!timelm_render_uid(uid) || access(ENDPOINT, W_OK)) return EGL_NO_DISPLAY;
#endif
    return id == EGL_DEFAULT_DISPLAY ? DISPLAY : EGL_NO_DISPLAY;
}
EGLBoolean eglInitialize(EGLDisplay d, EGLint *major, EGLint *minor)
{
    CLIENT_GUARD;
    if (d!=DISPLAY) { error=EGL_BAD_DISPLAY; return EGL_FALSE; }
    if (!open_channel()) { error = EGL_NOT_INITIALIZED; return EGL_FALSE; }
    unsigned v = request(d, INIT, ARGS(0), NULL);
    if (!v) { close_channel(); return EGL_FALSE; }
    initialized=1;
    if (major) *major = v >> 16;
    if (minor) *minor = v & 0xffff;
    return EGL_TRUE;
}
EGLBoolean eglBindAPI(EGLenum api)
{
    CLIENT_GUARD;
    if (api != EGL_OPENGL_ES_API) { error = EGL_BAD_PARAMETER; return EGL_FALSE; }
    return request(DISPLAY, BIND_API, ARGS(api), NULL);
}
EGLenum eglQueryAPI(void) { CLIENT_GUARD; return EGL_OPENGL_ES_API; }
const char *eglQueryString(EGLDisplay d, EGLint name)
{
    CLIENT_GUARD;
#ifdef TIMELM_WINDOW
    /* Do not advertise Mesa's surfaceless EGL extensions as Android APIs. */
    if (name==EGL_EXTENSIONS) {
#ifdef TIMELM_APPS
        return "EGL_KHR_image_base EGL_ANDROID_image_native_buffer "
               "EGL_KHR_fence_sync EGL_KHR_wait_sync EGL_ANDROID_native_fence_sync";
#endif
        return "";
    }
#endif
    if ((name < EGL_VENDOR || name > EGL_EXTENSIONS) && name != EGL_CLIENT_APIS) { error = EGL_BAD_PARAMETER; return NULL; }
    unsigned i = name == EGL_CLIENT_APIS ? 3 : name-EGL_VENDOR;
    if (!strings[i] && request(d, QUERY_STRING, ARGS(name), NULL))
        strings[i] = strdup((char *)output);
    return strings[i];
}
static const EGLint none[] = { EGL_NONE };
EGLBoolean eglChooseConfig(EGLDisplay d, const EGLint *attrs, EGLConfig *cfg, EGLint n, EGLint *num)
{
    CLIENT_GUARD;
    if (n < 0 || !num) { error = EGL_BAD_PARAMETER; return EGL_FALSE; }
    if (cfg && !n) { *num=0; return EGL_TRUE; }
#ifdef TIMELM_WINDOW
    /* Each advertised window is backed by an equal-size Mesa pbuffer. */
    EGLint translated[129];
    unsigned i=0;
    int surface=0;
    while (attrs && i<126 && attrs[i]!=EGL_NONE) {
        EGLint k=attrs[i], v=attrs[i+1];
        if (k==EGL_SURFACE_TYPE) {
            surface=1;
            if (v!=EGL_DONT_CARE && (v&EGL_WINDOW_BIT)) v=(v&~EGL_WINDOW_BIT)|EGL_PBUFFER_BIT;
        }
        translated[i++]=k;
        translated[i++]=v;
    }
    if (attrs && attrs[i]!=EGL_NONE) { error=EGL_BAD_ATTRIBUTE; return EGL_FALSE; }
    if (!surface) { translated[i++]=EGL_SURFACE_TYPE; translated[i++]=EGL_PBUFFER_BIT; }
    translated[i]=EGL_NONE;
    attrs=translated;
#endif
    if (!cfg) n = 0;
    if (n >= SLOTS) n = SLOTS-1;
    unsigned windows = 0;
#ifdef TIMELM_WINDOW
    windows = 1;
#endif
    unsigned result = request(d, CONFIGS, ARGS(n,windows), attrs ? attrs : none);
    if (!result) return EGL_FALSE;
    *num = result-1;
    if (cfg && n && answer.bytes <= n*4u) memcpy(cfg, output, answer.bytes);
    return EGL_TRUE;
}
EGLBoolean eglGetConfigs(EGLDisplay d, EGLConfig *cfg, EGLint n, EGLint *num)
{
    CLIENT_GUARD;
    const EGLint all[] = {EGL_RENDERABLE_TYPE, EGL_DONT_CARE, EGL_SURFACE_TYPE, EGL_DONT_CARE, EGL_NONE};
    return eglChooseConfig(d, all, cfg, n, num);
}
#define QUERY(func, type, op) \
EGLBoolean func(EGLDisplay d, type obj, EGLint k, EGLint *v) { \
    CLIENT_GUARD; if (!v || !request(d, op, ARGS(ID(obj), k), NULL)) return EGL_FALSE; \
    memcpy(v, output, 4); return EGL_TRUE; }
static QUERY(config_request, EGLConfig, CONFIG_ATTR)
static struct config_item { EGLint key, value; } config_cache[SLOTS][24];
static EGLBoolean config_value(EGLDisplay d,EGLConfig c,EGLint key,EGLint *value)
{
    if (d!=DISPLAY || !ID(c) || ID(c)>=SLOTS || !key || !value)
        return config_request(d,c,key,value);
    struct config_item *items=config_cache[ID(c)];
    unsigned i=0;
    while (i<24 && items[i].key) {
        if (items[i].key==key) { *value=items[i].value; return EGL_TRUE; }
        i++;
    }
    if (!config_request(d,c,key,value)) return EGL_FALSE;
    if (i<24) items[i]=(struct config_item){key,*value};
    return EGL_TRUE;
}
EGLBoolean eglGetConfigAttrib(EGLDisplay d, EGLConfig c, EGLint key, EGLint *value)
{
    CLIENT_GUARD;
    if (!config_value(d,c,key,value)) return EGL_FALSE;
#ifdef TIMELM_WINDOW
    if (key==EGL_SURFACE_TYPE && (*value&EGL_PBUFFER_BIT)) *value|=EGL_WINDOW_BIT;
    if (key==EGL_NATIVE_VISUAL_ID) {
        EGLint r=0, a=0;
        if (!config_value(d,c,EGL_RED_SIZE,&r) || !config_value(d,c,EGL_ALPHA_SIZE,&a))
            return EGL_FALSE;
        *value=r==5 ? HAL_PIXEL_FORMAT_RGB_565 :
            (a ? HAL_PIXEL_FORMAT_RGBA_8888 : HAL_PIXEL_FORMAT_RGBX_8888);
    }
#endif
    return EGL_TRUE;
}
QUERY(eglQueryContext, EGLContext, CTX_ATTR)
QUERY(eglQuerySurface, EGLSurface, SURFACE_ATTR)
static unsigned char es2[SLOTS];
int timelm_es2(void) { return es2[ID(current)]>=2; }
int timelm_es3(void) { return es2[ID(current)]>=3; }

EGLContext eglCreateContext(EGLDisplay d, EGLConfig c, EGLContext share, const EGLint *attrs)
{
    CLIENT_GUARD;
    uint32_t id = request(d, CONTEXT, ARGS(ID(c), ID(share)), attrs ? attrs : none);
    if (!id || id>=SLOTS) {
#ifdef TIMELM_WINDOW
        __android_log_print(ANDROID_LOG_WARN,"TimelmEGL","context cfg=%u share=%u error=%x",
                            ID(c),ID(share),error);
#endif
        return EGL_NO_CONTEXT;
    }
    es2[id] = 0;
    for (unsigned i=0; attrs && i<128 && attrs[i]!=EGL_NONE; i+=2)
        if (attrs[i]==EGL_CONTEXT_CLIENT_VERSION) es2[id] = attrs[i+1];
    return (EGLContext)id;
}
EGLSurface eglCreatePbufferSurface(EGLDisplay d, EGLConfig c, const EGLint *attrs)
{
    CLIENT_GUARD;
    return (EGLSurface)request(d, PBUFFER, ARGS(ID(c)), attrs ? attrs : none);
}
#ifdef TIMELM_WINDOW
EGLSurface eglCreateWindowSurface(EGLDisplay d, EGLConfig c, EGLNativeWindowType win, const EGLint *attrs)
{
    CLIENT_GUARD;
    if (attrs && *attrs!=EGL_NONE) { error=EGL_BAD_ATTRIBUTE; return EGL_NO_SURFACE; }
    int w, h, format;
    if (!window_geometry(win,&w,&h,&format)) { error=EGL_BAD_NATIVE_WINDOW; return EGL_NO_SURFACE; }
    if (w<1 || h<1 || w>4096 || h>4096 || (uint64_t)w*h*4>MAX_IMPORT) {
        error=EGL_BAD_ALLOC;
        return EGL_NO_SURFACE;
    }
    const EGLint size[]={EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE};
    EGLSurface p=eglCreatePbufferSurface(d,c,size);
    if (p && !attach_window(ID(p),win,w,h,format)) {
        request(d,DESTROY_SURF,ARGS(ID(p)),NULL);
        error=EGL_BAD_NATIVE_WINDOW;
        return EGL_NO_SURFACE;
    }
    return p;
}
EGLBoolean eglSwapInterval(EGLDisplay d, EGLint interval)
{
    CLIENT_GUARD;
    /* SurfaceFlinger and its finite buffer queue control presentation. */
    if (d!=DISPLAY || !draw) { error=EGL_BAD_SURFACE; return EGL_FALSE; }
    (void)interval;
    return EGL_TRUE;
}
#endif
EGLBoolean eglMakeCurrent(EGLDisplay d, EGLSurface w, EGLSurface r, EGLContext ctx)
{
    CLIENT_GUARD;
    if (ID(ctx)>=SLOTS || (ctx && delete_ctx[ID(ctx)])) {
        error=EGL_BAD_CONTEXT; return EGL_FALSE;
    }
    if (ID(w)>=SLOTS || ID(r)>=SLOTS || delete_surface[ID(w)] || delete_surface[ID(r)]) {
        error=EGL_BAD_SURFACE; return EGL_FALSE;
    }
    if ((owner[ID(ctx)] && owner[ID(ctx)]!=active) ||
        (surface_owner[ID(w)] && surface_owner[ID(w)]!=active) ||
        (surface_owner[ID(r)] && surface_owner[ID(r)]!=active)) {
        error=EGL_BAD_ACCESS; return EGL_FALSE;
    }
#ifdef TIMELM_WINDOW
    if (draw!=w && !bind_window(ID(w),1)) { error=EGL_BAD_NATIVE_WINDOW; return EGL_FALSE; }
#endif
    if (!request(d, CURRENT, ARGS(ID(w), ID(r), ID(ctx)), NULL)) {
#ifdef TIMELM_WINDOW
        if (draw!=w) bind_window(ID(w),0);
#endif
        return EGL_FALSE;
    }
#ifdef TIMELM_WINDOW
    if (!begin_window(ID(w))) {
        request(d,CURRENT,ARGS(ID(draw),ID(read_surface),ID(current)),NULL);
        if (draw!=w) bind_window(ID(w),0);
        error=EGL_BAD_NATIVE_WINDOW;
        return EGL_FALSE;
    }
    if (draw!=w) bind_window(ID(draw),0);
#endif
    EGLContext prev=current;
    EGLSurface old_w=draw, old_r=read_surface;
    unclaim(active);
    draw = w; read_surface = r; current = ctx;
    select_state(ID(ctx));
    claim(active);
    reap_current(prev,old_w,old_r);
    return EGL_TRUE;
}
EGLContext eglGetCurrentContext(void) { CLIENT_GUARD; return current; }
EGLDisplay eglGetCurrentDisplay(void) { CLIENT_GUARD; return current ? DISPLAY : EGL_NO_DISPLAY; }
EGLSurface eglGetCurrentSurface(EGLint which) { CLIENT_GUARD; return which == EGL_READ ? read_surface : draw; }
EGLBoolean eglDestroyContext(EGLDisplay d, EGLContext c)
{
    CLIENT_GUARD;
    if (d!=DISPLAY) { error=EGL_BAD_DISPLAY; return EGL_FALSE; }
    if (!c || ID(c)>=SLOTS) { error=EGL_BAD_CONTEXT; return EGL_FALSE; }
    if (owner[ID(c)]) { delete_ctx[ID(c)]=1; return EGL_TRUE; }
    delete_ctx[ID(c)]=0;
    if (!request(d, DESTROY_CTX, ARGS(ID(c)), NULL)) return EGL_FALSE;
    drop_state(ID(c));
    return EGL_TRUE;
}
EGLBoolean eglDestroySurface(EGLDisplay d, EGLSurface s)
{
    CLIENT_GUARD;
    if (d!=DISPLAY) { error=EGL_BAD_DISPLAY; return EGL_FALSE; }
    if (!s || ID(s)>=SLOTS) { error=EGL_BAD_SURFACE; return EGL_FALSE; }
    if (surface_owner[ID(s)]) { delete_surface[ID(s)]=1; return EGL_TRUE; }
    delete_surface[ID(s)]=0;
    if (!request(d, DESTROY_SURF, ARGS(ID(s)), NULL)) return EGL_FALSE;
#ifdef TIMELM_WINDOW
    release_window(ID(s));
#endif
    return EGL_TRUE;
}
EGLBoolean eglSurfaceAttrib(EGLDisplay d, EGLSurface s, EGLint attr, EGLint value)
{
    CLIENT_GUARD;
    if (d != DISPLAY) { error=EGL_BAD_DISPLAY; return EGL_FALSE; }
    if (!s) { error=EGL_BAD_SURFACE; return EGL_FALSE; }
    if (attr == EGL_SWAP_BEHAVIOR && value == EGL_BUFFER_DESTROYED) return EGL_TRUE;
    error = attr == EGL_SWAP_BEHAVIOR ? EGL_BAD_MATCH : EGL_BAD_ATTRIBUTE;
    return EGL_FALSE;
}
EGLBoolean eglReleaseThread(void)
{
    CLIENT_GUARD;
    if (current && !eglMakeCurrent(DISPLAY,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT))
        return EGL_FALSE;
    error=EGL_SUCCESS;
    return EGL_TRUE;
}
EGLBoolean eglSwapBuffers(EGLDisplay d, EGLSurface s)
{
    CLIENT_GUARD;
#ifdef TIMELM_WINDOW
    if (has_window(ID(s))) {
        if (draw!=s || read_surface!=s) { error=EGL_BAD_CURRENT_SURFACE; return EGL_FALSE; }
        if (direct_window(ID(s))) {
            if (present_window(ID(s))) return EGL_TRUE;
            error=EGL_BAD_SURFACE;
            return EGL_FALSE;
        }
        if (!request(d,PRESENT,ARGS(ID(s)),NULL) || !post_window(ID(s),output,answer.bytes)) {
            error=EGL_BAD_SURFACE;
            return EGL_FALSE;
        }
        return EGL_TRUE;
    }
#endif
    return request(d, SWAP, ARGS(ID(s)), NULL);
}
EGLBoolean eglWaitClient(void) { CLIENT_GUARD; return request(DISPLAY, WAIT_CLIENT, ARGS(0), NULL); }
EGLBoolean eglWaitGL(void) { CLIENT_GUARD; return eglWaitClient(); }
__eglMustCastToProperFunctionPointerType eglGetProcAddress(const char *name)
{
#ifdef TIMELM_APPS
#define SYNC_PROC(func) if (name && !strcmp(name,#func)) return (__eglMustCastToProperFunctionPointerType)func
    SYNC_PROC(eglCreateSyncKHR);
    SYNC_PROC(eglDestroySyncKHR);
    SYNC_PROC(eglClientWaitSyncKHR);
    SYNC_PROC(eglGetSyncAttribKHR);
    SYNC_PROC(eglDupNativeFenceFDANDROID);
    SYNC_PROC(eglWaitSyncKHR);
#undef SYNC_PROC
#endif
    return lookup(name);
}
EGLBoolean eglTerminate(EGLDisplay d)
{
    CLIENT_GUARD;
    if (d != DISPLAY) { error = EGL_BAD_DISPLAY; return EGL_FALSE; }
    if (!initialized) return EGL_TRUE;
    int ok = request(d, TERM, ARGS(0), NULL);
    for (unsigned i=0; i<4; ++i) { free(strings[i]); strings[i]=NULL; }
    for (unsigned i=0; i<SLOTS; ++i) {
#ifdef TIMELM_WINDOW
        release_window(i);
#endif
        drop_state(i);
    }
    select_state(0);
    draw = read_surface = current = NULL;
#ifdef TIMELM_APPS
    extern void reset_images(void);
    reset_fences();
    reset_images();
#endif
    initialized=0;
    memset(owner,0,sizeof(owner));
    memset(surface_owner,0,sizeof(surface_owner));
    memset(delete_ctx,0,sizeof(delete_ctx));
    memset(delete_surface,0,sizeof(delete_surface));
    ++epoch;
    active=NULL;
    memset(config_cache,0,sizeof(config_cache));
    close_channel();
    return ok;
}
