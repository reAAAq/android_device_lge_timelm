/* SPDX-License-Identifier: Apache-2.0 */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sched.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"threads %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static EGLDisplay d;
static EGLSurface win[2];
static EGLContext ctx[2];
static GLuint tex;
static void exercise(int id)
{
    for (int i=0;i<100;i++) {
        unsigned char p[4]={0};
        CHECK(eglGetCurrentContext()==ctx[id]);
        CHECK(eglGetCurrentSurface(EGL_DRAW)==win[id]);
        glClearColor(id,1-id,i%2,1);
        sched_yield();
        glClear(GL_COLOR_BUFFER_BIT);
        glReadPixels(1,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
        CHECK(p[0]==id*255 && p[1]==(1-id)*255 && p[2]==(i%2)*255);
        CHECK(glGetError()==GL_NO_ERROR && eglGetError()==EGL_SUCCESS);
    }
}
static void *run(void *arg)
{
    (void)arg;
    CHECK(!eglMakeCurrent(d,win[0],win[0],ctx[0]));
    CHECK(eglGetError()==EGL_BAD_ACCESS);
    CHECK(eglMakeCurrent(d,win[1],win[1],ctx[1]));
    CHECK(glIsTexture(tex));
    exercise(1);
    return NULL; /* implicit release at thread exit */
}
int main(void)
{
    d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(eglInitialize(d,NULL,NULL));
    EGLConfig cfg;
    EGLint n,attrs[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,
                      EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};
    CHECK(eglChooseConfig(d,attrs,&cfg,1,&n) && n==1);
    for (int i=0;i<2;i++) {
        EGLint api[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
        EGLint dims[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};
        ctx[i]=eglCreateContext(d,cfg,ctx[0],api);
        win[i]=eglCreatePbufferSurface(d,cfg,dims);
        CHECK(ctx[i] && win[i]);
    }
    CHECK(eglMakeCurrent(d,win[0],win[0],ctx[0]));
    glGenTextures(1,&tex);
    glBindTexture(GL_TEXTURE_2D,tex);
    glFinish();
    pthread_t thread;
    CHECK(!pthread_create(&thread,NULL,run,NULL));
    exercise(0);
    CHECK(!pthread_join(thread,NULL));
    CHECK(eglMakeCurrent(d,win[1],win[1],ctx[1]));
    CHECK(eglDestroyContext(d,ctx[1]) && eglDestroySurface(d,win[1]));
    CHECK(glIsTexture(tex));
    CHECK(eglReleaseThread());
    CHECK(eglDestroyContext(d,ctx[0]) && eglDestroySurface(d,win[0]));
    CHECK(eglTerminate(d));
    puts("PASS two EGL threads, shared texture, 200 pixels, ownership, migration and deferred destroy");
    return 0;
}
