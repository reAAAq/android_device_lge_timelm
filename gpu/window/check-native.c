/* SPDX-License-Identifier: Apache-2.0 */
#include "native.h"
#include <GLES2/gl2.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#define CHECK(op) do { if (!(op)) { fprintf(stderr,"line %d: %s EGL=%x\n",__LINE__,#op,eglGetError()); return 1; } } while (0)

static int check_format(EGLDisplay d, int bpp)
{
    const EGLint attrs[]={EGL_RED_SIZE,bpp==2?5:8,EGL_GREEN_SIZE,bpp==2?6:8,
        EGL_BLUE_SIZE,bpp==2?5:8,EGL_ALPHA_SIZE,bpp==2?0:8,
        EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_NONE};
    EGLConfig configs[256], cfg=NULL;
    EGLint count=0;
    CHECK(eglChooseConfig(d,attrs,configs,256,&count));
    for (int i=0;i<count;i++) {
        EGLint bits, samples;
        CHECK(eglGetConfigAttrib(d,configs[i],EGL_BUFFER_SIZE,&bits));
        CHECK(eglGetConfigAttrib(d,configs[i],EGL_SAMPLE_BUFFERS,&samples));
        if (!samples && bits==bpp*8) { cfg=configs[i]; break; }
    }
    CHECK(cfg);
    const EGLint api[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,api);
    CHECK(ctx);
    int sizes[][2]={{720,1544},{1544,720},{720,1435},
                    {1080,2460},{2460,1080},{1080,2316},{2316,1080},{2334,1080},{1080,2241}};
    int mask=64/bpp-1;
    for (size_t n=0;n<sizeof(sizes)/sizeof(sizes[0]);n++) {
        int w=sizes[n][0], h=sizes[n][1], stride=(w+mask)&~mask;
        int bytes=(stride*((h+3)&~3)*bpp+4095)&~4095;
        int fd=open("/dev/ashmem",O_RDWR|O_CLOEXEC);
        CHECK(fd>=0 && !ioctl(fd,_IOW(0x77,3,size_t),(size_t)bytes));
        void *p=mmap(NULL,bytes,PROT_READ,MAP_SHARED,fd,0);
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
            glScissor(0,h-h/2,w,h/2);
            glClearColor(1,1,i&1,1);
            glClear(GL_COLOR_BUFFER_BIT);
            CHECK(finish_frame(&f) && glGetError()==GL_NO_ERROR);
            for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
                uint32_t expected=y<h/2 ? (0xff00ffffu|((i&1)*0xff0000)) : (0xffff0000u|((i&1)*255));
                if (bpp==2)
                    expected=y<h/2 ? (0xffe0u|((i&1)*31)) : (0x001fu|((i&1)*0xf800));
                uint32_t actual=bpp==2 ? ((uint16_t *)p)[y*stride+x] : ((uint32_t *)p)[y*stride+x];
                if (actual!=expected) {
                    fprintf(stderr,"pixel %d,%d: %08x expected %08x\n",x,y,actual,expected);
                    return 1;
                }
            }
        }
        CHECK(eglMakeCurrent(d,NULL,NULL,NULL));
        free_frame(&f,d);
        munmap(p,bytes);
        printf("PASS %dx%d %dbpp direct ashmem pixels x8\n",w,h,8*bpp);
    }
    eglDestroyContext(d,ctx);
    return 0;
}

int main(void)
{
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(d && eglInitialize(d,NULL,NULL));
    CHECK(!check_format(d,4) && !check_format(d,2));
    eglTerminate(d);
    return 0;
}
