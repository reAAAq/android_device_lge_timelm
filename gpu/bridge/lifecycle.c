/* SPDX-License-Identifier: Apache-2.0 */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void pixel(int red, int green)
{
    unsigned char p[4];
    glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
    CHECK(glGetError()==GL_NO_ERROR && p[0]==red && p[1]==green && p[3]==255);
}
int main(void)
{
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(eglInitialize(d,NULL,NULL));
    EGLConfig cfg;
    EGLint n;
    EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
                    EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    CHECK(eglChooseConfig(d,attrs,&cfg,1,&n) && n==1);
    CHECK(eglGetConfigAttrib(d,cfg,EGL_RED_SIZE,&n) && n>=8);
    EGLint api[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLint dims[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};
    EGLContext a=eglCreateContext(d,cfg,EGL_NO_CONTEXT,api);
    EGLContext b=eglCreateContext(d,cfg,a,api);
    EGLSurface x=eglCreatePbufferSurface(d,cfg,dims);
    EGLSurface y=eglCreatePbufferSurface(d,cfg,dims);
    CHECK(a && b && x && y && a!=b && x!=y);
    CHECK(eglMakeCurrent(d,x,x,a));
    CHECK(eglGetCurrentDisplay()==d && eglGetCurrentSurface(EGL_READ)==x);
    CHECK(eglQueryContext(d,a,EGL_CONTEXT_CLIENT_VERSION,&n) && n>=2);
    glClearColor(1,0,0,1); glClear(GL_COLOR_BUFFER_BIT);
    GLuint tex=0;
    glGenTextures(1,&tex);
    glBindTexture(GL_TEXTURE_2D,tex);
    CHECK(glIsTexture(tex));
    CHECK(eglMakeCurrent(d,y,y,b));
    CHECK(glIsTexture(tex));
    glClearColor(0,1,0,1); glClear(GL_COLOR_BUFFER_BIT);
    pixel(0,255);
    CHECK(eglSwapBuffers(d,y));
    CHECK(eglMakeCurrent(d,x,x,a));
    pixel(255,0);
    glDeleteTextures(1,&tex);
    CHECK(!glIsTexture(tex));
    GLuint shader=glCreateShader(GL_VERTEX_SHADER);
    const GLchar *src[]={"void main(", "invalid syntax"};
    const GLint len[]={10,-1};
    glShaderSource(shader,2,src,len);
    glCompileShader(shader);
    GLint compiled=1;
    glGetShaderiv(shader,GL_COMPILE_STATUS,&compiled);
    CHECK(!compiled);
    char log[128]={0};
    GLsizei size=0;
    glGetShaderInfoLog(shader,sizeof(log),&size,log);
    CHECK(size>0 && size<sizeof(log) && log[size]==0);
    glDeleteShader(shader);
    CHECK(eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT));
    CHECK(eglGetCurrentDisplay()==EGL_NO_DISPLAY);
    CHECK(eglDestroyContext(d,b) && eglDestroyContext(d,a));
    CHECK(eglDestroySurface(d,y) && eglDestroySurface(d,x));
    CHECK(eglTerminate(d));
    puts("PASS context sharing, pbuffer switching, shader error and teardown");
    return 0;
}
