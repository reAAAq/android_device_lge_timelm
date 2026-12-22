/* SPDX-License-Identifier: Apache-2.0 */
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wire.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"ES3 %d: %s GL=%x EGL=%x\n",__LINE__,#x,glGetError(),eglGetError()); exit(1); } } while (0)
static GLuint shader(GLenum t,const char *source)
{
    GLuint s=glCreateShader(t);
    glShaderSource(s,1,&source,NULL);
    glCompileShader(s);
    GLint ok=0;
    glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if (!ok) {
        char log[256]={0};
        glGetShaderInfoLog(s,sizeof(log),NULL,log);
        fprintf(stderr,"%s\n",log);
    }
    CHECK(ok);
    return s;
}
int main(void)
{
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint cfgattrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg=NULL;
    EGLint n=0;
    CHECK(d && eglInitialize(d,NULL,NULL));
    CHECK(eglChooseConfig(d,cfgattrs,&cfg,1,&n) && n==1);
    EGLint api[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    EGLint dims[]={EGL_WIDTH,64,EGL_HEIGHT,64,EGL_NONE};
    EGLContext c=eglCreateContext(d,cfg,NULL,api);
    EGLSurface s=eglCreatePbufferSurface(d,cfg,dims);
    CHECK(s && c && eglMakeCurrent(d,s,s,c));
    printf("%s / %s\n",glGetString(GL_VERSION),glGetString(GL_RENDERER));
    GLint major=0,minor=-1;
    glGetIntegerv(GL_MAJOR_VERSION,&major);
    glGetIntegerv(GL_MINOR_VERSION,&minor);
    CHECK(major==3 && minor==0);
    glGetIntegerv(GL_NUM_EXTENSIONS,&n);
    CHECK(n>0);
    for (int i=0;i<n;i++) CHECK(glGetStringi(GL_EXTENSIONS,i));
    GLuint vao,buf,tex;
    glGenVertexArrays(1,&vao);
    glBindVertexArray(vao);
    CHECK(glIsVertexArray(vao));
    glGenBuffers(1,&buf);
    glBindBuffer(GL_ARRAY_BUFFER,buf);
    GLfloat v[]={-1,-1,3,-1,-1,3};
    glBufferData(GL_ARRAY_BUFFER,sizeof(v),NULL,GL_DYNAMIC_DRAW);
    void *m=glMapBufferRange(GL_ARRAY_BUFFER,0,sizeof(v),GL_MAP_WRITE_BIT|GL_MAP_INVALIDATE_BUFFER_BIT);
    CHECK(m);
    memcpy(m,v,sizeof(v));
    CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);
    glEnableVertexAttribArray(0);
    GLuint p=glCreateProgram();
    glAttachShader(p,shader(GL_VERTEX_SHADER,
        "#version 300 es\nlayout(location=0) in vec2 pos; void main(){gl_Position=vec4(pos,0.,1.);}"));
    glAttachShader(p,shader(GL_FRAGMENT_SHADER,
        "#version 300 es\nprecision highp float; uniform highp sampler3D vol; out vec4 frag;"
        "void main(){frag=texelFetch(vol,ivec3(1,0,1),0);}"));
    glProgramParameteri(p,GL_PROGRAM_BINARY_RETRIEVABLE_HINT,1);
    glLinkProgram(p);
    GLint ok=0;
    glGetProgramiv(p,GL_LINK_STATUS,&ok);
    CHECK(ok && glGetFragDataLocation(p,"frag")==0);
    glUseProgram(p);
    glGenTextures(1,&tex);
    glBindTexture(GL_TEXTURE_3D,tex);
    glTexStorage3D(GL_TEXTURE_3D,1,GL_RGBA8,2,2,2);
    unsigned int pixels[8]={0};
    pixels[5]=0xffcc6633;
    glTexSubImage3D(GL_TEXTURE_3D,0,0,0,0,2,2,2,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    glViewport(0,0,64,64);
    glDrawArraysInstanced(GL_TRIANGLES,0,3,2);
    CHECK(!glGetError());
    GLsync fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
    CHECK(fence && glIsSync(fence));
    GLenum status=glClientWaitSync(fence,GL_SYNC_FLUSH_COMMANDS_BIT,1000000000ULL);
    CHECK(status==GL_CONDITION_SATISFIED || status==GL_ALREADY_SIGNALED);
    glDeleteSync(fence);
    GLuint pack;
    glGenBuffers(1,&pack);
    glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
    glBufferData(GL_PIXEL_PACK_BUFFER,16,NULL,GL_STREAM_READ);
    glReadPixels(32,32,1,1,GL_RGBA,GL_UNSIGNED_BYTE,(void *)4);
    unsigned *result=glMapBufferRange(GL_PIXEL_PACK_BUFFER,4,4,GL_MAP_READ_BIT);
    CHECK(result && *result==pixels[5]);
    CHECK(glUnmapBuffer(GL_PIXEL_PACK_BUFFER));
    glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
    GLuint block,unpack;
    glGenTextures(1,&block);
    glBindTexture(GL_TEXTURE_2D,block);
    glGenBuffers(1,&unpack);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
    GLubyte etc2[16]={0};
    glBufferData(GL_PIXEL_UNPACK_BUFFER,sizeof(etc2),etc2,GL_STATIC_DRAW);
    glCompressedTexImage2D(GL_TEXTURE_2D,0,GL_COMPRESSED_RGB8_ETC2,4,4,0,8,NULL);
    CHECK(!glGetError());
    glCompressedTexSubImage2D(GL_TEXTURE_2D,0,0,0,4,4,GL_COMPRESSED_RGB8_ETC2,8,(const void *)8);
    CHECK(!glGetError());
    glDeleteBuffers(1,&unpack);
    glDeleteTextures(1,&block);
    puts("PASS ETC2 compressed texture with zero and nonzero PBO offsets");
    glDeleteVertexArrays(1,&vao);
    enum { LARGE=12*1024*1024, EDGE=REGION-sizeof(struct command) };
    GLubyte *mesh=malloc(LARGE);
    CHECK(mesh);
    for (int i=0;i<LARGE;i++) mesh[i]=(i*17+11)&255;
    glBindBuffer(GL_ARRAY_BUFFER,buf);
    glBufferData(GL_ARRAY_BUFFER,LARGE,mesh,GL_STATIC_DRAW);
    GLubyte *slice=glMapBufferRange(GL_ARRAY_BUFFER,EDGE-64,128,GL_MAP_READ_BIT);
    CHECK(slice && !memcmp(slice,mesh+EDGE-64,128));
    CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));
    glBufferSubData(GL_ARRAY_BUFFER,4,LARGE-4,mesh);
    slice=glMapBufferRange(GL_ARRAY_BUFFER,LARGE-64,64,GL_MAP_READ_BIT);
    CHECK(slice && !memcmp(slice,mesh+LARGE-68,64));
    CHECK(glUnmapBuffer(GL_ARRAY_BUFFER));
    glDeleteBuffers(1,&buf);
    free(mesh);
    puts("PASS 12 MiB vertex store, split subdata and mapped boundary checks");
    CHECK(!glGetError());
    CHECK(eglReleaseThread() && eglDestroyContext(d,c) && eglDestroySurface(d,s) && eglTerminate(d));
    puts("PASS ES3 GLSL300, VAO, map, instancing, sync, 3D texture and PBO pixel");
    return 0;
}
