/* SPDX-License-Identifier: Apache-2.0 */
#include "native.h"
#include <GLES2/gl2.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#define CHECK(op) do { if (!(op)) { fprintf(stderr,"line %d: %s EGL=%x\n",__LINE__,#op,eglGetError()); return 1; } } while (0)

int main(void)
{
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(d && eglInitialize(d,NULL,NULL));
    const EGLint attrs[]={EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,
        EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_NONE};
    EGLConfig cfg;
    EGLint count=0;
    CHECK(eglChooseConfig(d,attrs,&cfg,1,&count) && count==1);
    const EGLint api[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,api);
    CHECK(ctx);
    int sizes[][2]={{720,1544},{1544,720}};
    for (int n=0;n<2;n++) {
        int w=sizes[n][0], h=sizes[n][1], stride=(w+15)&~15;
        int bytes=(stride*h*4+4095)&~4095;
        int fd=open("/dev/ashmem",O_RDWR|O_CLOEXEC);
        CHECK(fd>=0 && !ioctl(fd,_IOW(0x77,3,size_t),(size_t)bytes));
        uint32_t *p=mmap(NULL,bytes,PROT_READ,MAP_SHARED,fd,0);
        CHECK(p!=MAP_FAILED);
        struct native_frame f={0};
        CHECK(!import_frame(&f,d,cfg,fd,w,h,w-1));
        CHECK(import_frame(&f,d,cfg,fd,w,h,stride));
        close(fd);
        CHECK(eglMakeCurrent(d,f.surface,f.surface,ctx));
        glViewport(0,0,w,h);
        glEnable(GL_SCISSOR_TEST);
        for (int i=0;i<8;i++) {
            glScissor(0,0,w,h);
            glClearColor(i&1,0,1,1);
            glClear(GL_COLOR_BUFFER_BIT);
            glScissor(0,h/2,w,h/2);
            glClearColor(1,1,i&1,1);
            glClear(GL_COLOR_BUFFER_BIT);
            CHECK(finish_frame(&f) && glGetError()==GL_NO_ERROR);
            for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
                uint32_t expected=y<h/2 ? (0xff00ffffu|((i&1)*0xff0000)) : (0xffff0000u|((i&1)*255));
                if (p[y*stride+x]!=expected) {
                    fprintf(stderr,"pixel %d,%d: %08x expected %08x last %08x\n",
                            x,y,p[y*stride+x],expected,p[(h-1)*stride]);
                    return 1;
                }
            }
        }
        CHECK(eglMakeCurrent(d,NULL,NULL,NULL));
        free_frame(&f,d);
        munmap(p,bytes);
        printf("PASS %dx%d direct ashmem pixels x8\n",w,h);
    }
    eglDestroyContext(d,ctx);
    eglTerminate(d);
    return 0;
}
