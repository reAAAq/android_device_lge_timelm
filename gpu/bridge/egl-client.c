/* SPDX-License-Identifier: Apache-2.0 */
/* One rendering thread and one local display per client process. */
#include <EGL/egl.h>
#include <stdlib.h>
#include "transport.h"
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

EGLint eglGetError(void) { EGLint e = error; error = EGL_SUCCESS; return e; }
EGLDisplay eglGetDisplay(EGLNativeDisplayType id)
{
    return id == EGL_DEFAULT_DISPLAY ? DISPLAY : EGL_NO_DISPLAY;
}
EGLBoolean eglInitialize(EGLDisplay d, EGLint *major, EGLint *minor)
{
    if (!open_channel()) { error = EGL_NOT_INITIALIZED; return EGL_FALSE; }
    unsigned v = request(d, INIT, ARGS(0), NULL);
    if (!v) { close_channel(); return EGL_FALSE; }
    if (major) *major = v >> 16;
    if (minor) *minor = v & 0xffff;
    return EGL_TRUE;
}
EGLBoolean eglBindAPI(EGLenum api)
{
    if (api != EGL_OPENGL_ES_API) { error = EGL_BAD_PARAMETER; return EGL_FALSE; }
    return request(DISPLAY, BIND_API, ARGS(api), NULL);
}
EGLenum eglQueryAPI(void) { return EGL_OPENGL_ES_API; }
const char *eglQueryString(EGLDisplay d, EGLint name)
{
    if ((name < EGL_VENDOR || name > EGL_EXTENSIONS) && name != EGL_CLIENT_APIS) { error = EGL_BAD_PARAMETER; return NULL; }
    unsigned i = name == EGL_CLIENT_APIS ? 3 : name-EGL_VENDOR;
    if (!strings[i] && request(d, QUERY_STRING, ARGS(name), NULL))
        strings[i] = strdup((char *)output);
    return strings[i];
}
static const EGLint none[] = { EGL_NONE };
EGLBoolean eglChooseConfig(EGLDisplay d, const EGLint *attrs, EGLConfig *cfg, EGLint n, EGLint *num)
{
    if (n < 0 || !num) { error = EGL_BAD_PARAMETER; return EGL_FALSE; }
    if (!cfg) n = 0;
    if (n >= SLOTS) n = SLOTS-1;
    unsigned result = request(d, CONFIGS, ARGS(n), attrs ? attrs : none);
    if (!result) return EGL_FALSE;
    *num = result-1;
    if (cfg && n && answer.bytes <= n*4u) memcpy(cfg, output, answer.bytes);
    return EGL_TRUE;
}
EGLBoolean eglGetConfigs(EGLDisplay d, EGLConfig *cfg, EGLint n, EGLint *num)
{
    const EGLint all[] = {EGL_RENDERABLE_TYPE, EGL_DONT_CARE, EGL_SURFACE_TYPE, EGL_DONT_CARE, EGL_NONE};
    return eglChooseConfig(d, all, cfg, n, num);
}
#define QUERY(func, type, op) \
EGLBoolean func(EGLDisplay d, type obj, EGLint k, EGLint *v) { \
    if (!v || !request(d, op, ARGS(ID(obj), k), NULL)) return EGL_FALSE; \
    memcpy(v, output, 4); return EGL_TRUE; }
QUERY(eglGetConfigAttrib, EGLConfig, CONFIG_ATTR)
QUERY(eglQueryContext, EGLContext, CTX_ATTR)
QUERY(eglQuerySurface, EGLSurface, SURFACE_ATTR)
EGLContext eglCreateContext(EGLDisplay d, EGLConfig c, EGLContext share, const EGLint *attrs)
{
    return (EGLContext)request(d, CONTEXT, ARGS(ID(c), ID(share)), attrs ? attrs : none);
}
EGLSurface eglCreatePbufferSurface(EGLDisplay d, EGLConfig c, const EGLint *attrs)
{
    return (EGLSurface)request(d, PBUFFER, ARGS(ID(c)), attrs ? attrs : none);
}
EGLBoolean eglMakeCurrent(EGLDisplay d, EGLSurface w, EGLSurface r, EGLContext ctx)
{
    if (!request(d, CURRENT, ARGS(ID(w), ID(r), ID(ctx)), NULL)) return EGL_FALSE;
    draw = w; read_surface = r; current = ctx;
    select_state(ID(ctx));
    return EGL_TRUE;
}
EGLContext eglGetCurrentContext(void) { return current; }
EGLDisplay eglGetCurrentDisplay(void) { return current ? DISPLAY : EGL_NO_DISPLAY; }
EGLSurface eglGetCurrentSurface(EGLint which) { return which == EGL_READ ? read_surface : draw; }
EGLBoolean eglDestroyContext(EGLDisplay d, EGLContext c)
{
    if (!request(d, DESTROY_CTX, ARGS(ID(c)), NULL)) return EGL_FALSE;
    drop_state(ID(c));
    return EGL_TRUE;
}
EGLBoolean eglDestroySurface(EGLDisplay d, EGLSurface s)
{
    return request(d, DESTROY_SURF, ARGS(ID(s)), NULL);
}
EGLBoolean eglSwapBuffers(EGLDisplay d, EGLSurface s)
{
    return request(d, SWAP, ARGS(ID(s)), NULL);
}
EGLBoolean eglWaitClient(void) { return request(DISPLAY, WAIT_CLIENT, ARGS(0), NULL); }
EGLBoolean eglWaitGL(void) { return eglWaitClient(); }
__eglMustCastToProperFunctionPointerType eglGetProcAddress(const char *name) { return lookup(name); }
EGLBoolean eglTerminate(EGLDisplay d)
{
    if (d != DISPLAY) { error = EGL_BAD_DISPLAY; return EGL_FALSE; }
    int ok = request(d, TERM, ARGS(0), NULL);
    for (unsigned i=0; i<4; ++i) { free(strings[i]); strings[i]=NULL; }
    for (unsigned i=0; i<SLOTS; ++i) drop_state(i);
    select_state(0);
    draw = read_surface = current = NULL;
    close_channel();
    return ok;
}
