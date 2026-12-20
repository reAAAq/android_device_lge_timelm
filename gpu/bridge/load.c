/* SPDX-License-Identifier: Apache-2.0 */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "Failed %s at %d\n", #x,__LINE__); exit(1); } } while (0)
enum { W=720, H=1544, FPS=60 };
static long long now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec*1000000LL + t.tv_nsec/1000;
}
static GLuint compile(GLenum type, const char *text)
{
    GLuint s = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(s,1,&text,NULL);
    glCompileShader(s);
    glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    REQUIRE(ok);
    return s;
}
int main(int argc, char **argv)
{
    REQUIRE(argc == 3);
    int seconds = atoi(argv[2]);
    int full = !strcmp(argv[1],"copy");
    int hold = !strcmp(argv[1],"hold");
    REQUIRE((full || hold || !strcmp(argv[1],"draw")) && seconds > 0 && seconds <= 300);
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    REQUIRE(eglInitialize(d,NULL,NULL));
    EGLint attrs[] = {EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg;
    EGLint n;
    REQUIRE(eglChooseConfig(d,attrs,&cfg,1,&n) && n==1);
    EGLint dim[] = {EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE};
    EGLint api[] = {EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLContext ctx = eglCreateContext(d,cfg,EGL_NO_CONTEXT,api);
    EGLSurface s = eglCreatePbufferSurface(d,cfg,dim);
    REQUIRE(ctx && s && eglMakeCurrent(d,s,s,ctx));
    GLint width=0, height=0;
    REQUIRE(eglQuerySurface(d,s,EGL_WIDTH,&width) && width==W);
    REQUIRE(eglQuerySurface(d,s,EGL_HEIGHT,&height) && height==H);
    REQUIRE(eglGetCurrentContext()==ctx && eglGetCurrentSurface(EGL_DRAW)==s);
    const char *renderer=(const char *)glGetString(GL_RENDERER);
    REQUIRE(renderer && strstr(renderer,"Turnip") && strstr(renderer,"650"));
    GLuint p=glCreateProgram();
    GLuint vs=compile(GL_VERTEX_SHADER,"attribute vec2 a;void main(){gl_Position=vec4(a,0.,1.);}");
    GLuint fs=compile(GL_FRAGMENT_SHADER,"precision mediump float; uniform float phase;"
        "void main(){gl_FragColor=vec4(phase,gl_FragCoord.x/720.,gl_FragCoord.y/1544.,1.);}");
    glAttachShader(p,vs); glAttachShader(p,fs);
    glBindAttribLocation(p,0,"a");
    glLinkProgram(p);
    GLint ok=0;
    glGetProgramiv(p,GL_LINK_STATUS,&ok);
    REQUIRE(ok);
    glUseProgram(p);
    GLint u=glGetUniformLocation(p,"phase");
    REQUIRE(u>=0 && glGetAttribLocation(p,"a")==0);
    GLsizei count=0;
    GLuint attached[2]={0,0};
    glGetAttachedShaders(p,2,&count,attached);
    REQUIRE(count==2 && attached[0] && attached[1]);
    GLenum type=0;
    GLchar name[16];
    GLint size=0;
    glGetActiveUniform(p,0,sizeof(name),&count,&size,&type,name);
    REQUIRE(count==5 && !strcmp(name,"phase") && type==GL_FLOAT && size==1);
    GLfloat phase=0;
    glUniform1f(u,0.5f);
    glGetUniformfv(p,u,&phase);
    REQUIRE(phase==0.5f);
    const GLfloat vertex[]={-1,-1, 1,-1, -1,1, 1,1};
    const GLushort index[]={0,1,2,2,1,3};
    /* libGDX-style glyph draw: client vertices, an element-buffer offset,
     * then deleting the bound EBO must restore application indices. */
    GLuint ebo=0;
    GLushort padded[7]={0};
    glGenBuffers(1,&ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(padded),padded,GL_STATIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,sizeof(GLushort),sizeof(index),index);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,vertex);
    glEnableVertexAttribArray(0);
    glViewport(0,0,W,H);
    glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,(const void *)sizeof(GLushort));
    GLubyte corner[4]={0};
    glReadPixels(W-1,H-1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,corner);
    REQUIRE(glGetError()==GL_NO_ERROR && corner[0]>=126 && corner[0]<=129 &&
            corner[1]>=254 && corner[2]>=254);
    glDeleteBuffers(1,&ebo);
    puts("PASS client attributes with updated EBO and byte offset");
    GLuint vbo=0;
    glGenBuffers(1,&vbo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER,sizeof(vertex),vertex,GL_STATIC_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);
    glEnableVertexAttribArray(0);
    glViewport(0,0,W,H);
    unsigned char *pixels=malloc(full ? W*H*4 : 4);
    REQUIRE(pixels);
    int frames=0, late=0;
    long long start=now(), deadline=start;
    if (hold) {
        glFinish();
        REQUIRE(glGetError()==GL_NO_ERROR);
        sleep(seconds);
    } else {
        do {
            int red=frames&1;
            glUniform1f(u,(GLfloat)red);
            glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,index);
            glReadPixels(0,0,full ? W : 1,full ? H : 1,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
            REQUIRE(pixels[0]==255*red && pixels[3]==255);
            if (full) REQUIRE(pixels[W*H*4-4]==255*red && pixels[W*H*4-2]>=254);
            ++frames;
            deadline += 1000000/FPS;
            long long remaining=deadline-now();
            if (remaining>0) usleep((unsigned)remaining);
            else { ++late; deadline=now(); }
        } while (now()-start < seconds*1000000LL);
    }
    long long elapsed=now()-start;
    REQUIRE(glGetError()==GL_NO_ERROR);
    printf("load=%s frames=%d elapsed_us=%lld late=%d\n",argv[1],frames,elapsed,late);
    free(pixels);
    glDeleteBuffers(1,&vbo); glDeleteProgram(p); glDeleteShader(vs); glDeleteShader(fs);
    REQUIRE(eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT));
    REQUIRE(eglDestroySurface(d,s) && eglDestroyContext(d,ctx) && eglTerminate(d));
    return 0;
}
