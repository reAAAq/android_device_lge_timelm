/* SPDX-License-Identifier: Apache-2.0 */
/* Build twice: fixed-function ES 1.1 and programmable ES 2.0. */
#include <EGL/egl.h>
#if ES == 1
#include <GLES/gl.h>
#include <GLES/glext.h>
#elif ES == 2
#include <GLES2/gl2.h>
#else
#error Select ES=1 or ES=2
#endif
#ifdef BRIDGE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#else
#include "../kgsl.h"
#endif
#include "pattern.h"

#define EGL_OK(call) do { if (!(call)) { \
    fprintf(stderr, "%s failed: EGL %#x\n", #call, eglGetError()); exit(1); } } while (0)

static void check_gl(const char *step)
{
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        fprintf(stderr, "%s failed: GL %#x\n", step, err);
        exit(1);
    }
}

static const GLfloat xy[] = {-1,-1, 1,-1, -1,1};
static const GLubyte rgb[] = {255,0,0,255, 0,255,0,255, 0,0,255,255};

#if ES == 1
/* Exercise Gingerbread's sprite path and a common CM7 texture format. */
static int draw_tex(void)
{
    const char *ext = (const char *)glGetString(GL_EXTENSIONS);
    PFNGLDRAWTEXIOESPROC draw_tex_i =
        (PFNGLDRAWTEXIOESPROC)eglGetProcAddress("glDrawTexiOES");
    if (!ext || !strstr(ext, "GL_OES_draw_texture") || !draw_tex_i) {
        fprintf(stderr, "No GL_OES_draw_texture\n");
        return 1;
    }
    const GLushort texels[] = {0xf800, 0x07e0, 0x001f, 0xffff};
    const GLint crop[] = {0, 0, 2, 2};
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_CROP_RECT_OES, crop);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 2, 2, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, texels);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_tex_i(0, 0, 0, SIDE, SIDE);
    check_gl("glDrawTexiOES");
    uint8_t pixels[FRAME] = {0};
    glReadPixels(0, 0, SIDE, SIDE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    check_gl("read RGB565 quadrants");
    glDisable(GL_TEXTURE_2D);
    glDeleteTextures(1, &tex);
    const uint8_t colors[][4] = {
        {255,0,0,255}, {0,255,0,255}, {0,0,255,255}, {255,255,255,255},
    };
    unsigned bad = 0;
    for (int y = 0; y < SIDE; ++y) {
        for (int x = 0; x < SIDE; ++x) {
            int q = 2 * (y >= SIDE/2) + (x >= SIDE/2);
            bad += memcmp(pixels + 4 * (y*SIDE + x), colors[q], 4) != 0;
        }
    }
    printf("GL_OES_draw_texture RGB565 pixels=%d bad_pixels=%u\n", SIDE*SIDE, bad);
    return bad != 0;
}

static void draw(void)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, xy);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, rgb);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}
#else
#ifdef BRIDGE
static void extensions(GLuint program)
{
    const char *ext=(const char *)glGetString(GL_EXTENSIONS);
    EGL_OK(ext);
    GLint count=0;
    glGetIntegerv(GL_NUM_COMPRESSED_TEXTURE_FORMATS,&count);
    EGL_OK(count>=0 && count<4096);
    GLint *formats=calloc(count+1,sizeof(*formats));
    EGL_OK(formats);
    formats[count]=123456;
    glGetIntegerv(GL_COMPRESSED_TEXTURE_FORMATS,formats);
    EGL_OK(formats[count]==123456);
    free(formats);
    printf("ES2 compressed formats=%d extensions=%s\n",count,ext);
    if (strstr(ext,"GL_OES_vertex_array_object")) {
        void (*gen)(GLsizei,GLuint *)=(void *)eglGetProcAddress("glGenVertexArraysOES");
        void (*bind)(GLuint)=(void *)eglGetProcAddress("glBindVertexArrayOES");
        GLboolean (*valid)(GLuint)=(void *)eglGetProcAddress("glIsVertexArrayOES");
        void (*del)(GLsizei,const GLuint *)=(void *)eglGetProcAddress("glDeleteVertexArraysOES");
        EGL_OK(gen && bind && valid && del);
        GLuint vao;
        gen(1,&vao);
        bind(vao);
        EGL_OK(valid(vao));
        del(1,&vao);
        EGL_OK(!valid(vao));
        check_gl("OES vertex array");
    }
    if (strstr(ext,"GL_EXT_map_buffer_range")) {
        void *(*map)(GLenum,GLintptr,GLsizeiptr,GLbitfield)=(void *)eglGetProcAddress("glMapBufferRangeEXT");
        void (*flush)(GLenum,GLintptr,GLsizeiptr)=(void *)eglGetProcAddress("glFlushMappedBufferRangeEXT");
        GLboolean (*unmap)(GLenum)=(void *)eglGetProcAddress("glUnmapBufferOES");
        EGL_OK(map && flush && unmap);
        GLuint buf;
        glGenBuffers(1,&buf);
        glBindBuffer(GL_ARRAY_BUFFER,buf);
        glBufferData(GL_ARRAY_BUFFER,16,NULL,GL_DYNAMIC_DRAW);
        unsigned *m=map(GL_ARRAY_BUFFER,4,8,0x12); /* write + explicit flush */
        EGL_OK(m);
        m[1]=0x87654321;
        flush(GL_ARRAY_BUFFER,4,4);
        EGL_OK(unmap(GL_ARRAY_BUFFER));
        m=map(GL_ARRAY_BUFFER,8,4,1);
        EGL_OK(m && m[0]==0x87654321);
        glDeleteBuffers(1,&buf);
        check_gl("EXT mapped range");
    }
    if (strstr(ext,"GL_OES_get_program_binary")) {
        void (*get)(GLuint,GLsizei,GLsizei *,GLenum *,void *)=(void *)eglGetProcAddress("glGetProgramBinaryOES");
        void (*load)(GLuint,GLenum,const void *,GLint)=(void *)eglGetProcAddress("glProgramBinaryOES");
        EGL_OK(get && load);
        GLint bytes=0;
        glGetProgramiv(program,0x8741,&bytes);
        EGL_OK(bytes>=0 && bytes<=8388608);
        if (bytes) {
            GLuint cloned=glCreateProgram();
            GLsizei size=0;
            GLenum type=0;
            void *binary=malloc(bytes);
            EGL_OK(binary);
            get(program,bytes,&size,&type,binary);
            EGL_OK(size>0 && size<=bytes);
            load(cloned,type,binary,size);
            GLint linked=0;
            glGetProgramiv(cloned,GL_LINK_STATUS,&linked);
            EGL_OK(linked);
            glDeleteProgram(cloned);
            free(binary);
        }
        check_gl("OES program binary");
        printf("ES2 program binary bytes=%d\n",bytes);
    }
    if (strstr(ext,"GL_EXT_discard_framebuffer")) {
        void (*discard)(GLenum,GLsizei,const GLenum *)=(void *)eglGetProcAddress("glDiscardFramebufferEXT");
        GLenum color=0x1800;
        EGL_OK(discard);
        discard(GL_FRAMEBUFFER,1,&color);
        check_gl("EXT discard framebuffer");
    }
    check_gl("ES2 capabilities");
}
#endif

static GLuint shader(GLenum type, const char *src)
{
    GLuint id = glCreateShader(type);
    glShaderSource(id, 1, &src, NULL);
    glCompileShader(id);
    GLint ok;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetShaderInfoLog(id, sizeof(log), NULL, log);
        fprintf(stderr, "Compile: %s\n", log);
        exit(1);
    }
    return id;
}

static void draw(void)
{
    GLuint vs = shader(GL_VERTEX_SHADER,
        "#version 100\nattribute vec2 pos; attribute vec4 color;"
        "varying mediump vec4 c; void main(){c=color; gl_Position=vec4(pos,0.,1.);}");
    GLuint fs = shader(GL_FRAGMENT_SHADER,
        "#version 100\nvarying mediump vec4 c; void main(){gl_FragColor=c;}");
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glBindAttribLocation(p, 0, "pos");
    glBindAttribLocation(p, 1, "color");
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetProgramInfoLog(p, sizeof(log), NULL, log);
        fprintf(stderr, "Link: %s\n", log);
        exit(1);
    }
#ifdef BRIDGE
    extensions(p);
#endif
    glUseProgram(p);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, xy);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, rgb);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glUseProgram(0);
    glDeleteProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
}
#endif

int main(void)
{
    setbuf(stdout, NULL);
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGL_OK(d != EGL_NO_DISPLAY);
    EGLint major, minor;
    EGL_OK(eglInitialize(d, &major, &minor));
    printf("EGL %d.%d %s\n", major, minor, eglQueryString(d, EGL_VENDOR));
    EGL_OK(eglBindAPI(EGL_OPENGL_ES_API));
    const EGLint attrs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, ES == 1 ? EGL_OPENGL_ES_BIT : EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE,
    };
    EGLConfig config;
    EGLint count;
    EGL_OK(eglChooseConfig(d, attrs, &config, 1, &count));
    EGL_OK(count == 1);
    const EGLint size[] = {EGL_WIDTH, SIDE, EGL_HEIGHT, SIDE, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, config, size);
    EGL_OK(s != EGL_NO_SURFACE);
    const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, ES, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, config, EGL_NO_CONTEXT, version);
    EGL_OK(ctx != EGL_NO_CONTEXT);
    EGL_OK(eglMakeCurrent(d, s, s, ctx));
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    const char *api = (const char *)glGetString(GL_VERSION);
    check_gl("strings");
    if (!renderer || !api) return 1;
    printf("ES%d request: %s\nGL_RENDERER=%s\n", ES, api, renderer);
    if (!strstr(renderer, "zink") || !strstr(renderer, "Turnip") ||
        !strstr(renderer, "650") || (ES == 1 && !strstr(api, "1.1")) ||
        (ES == 2 && !strstr(api, "OpenGL ES 2.") && !strstr(api, "OpenGL ES 3."))) {
        fprintf(stderr, "Unexpected GLES implementation\n");
        return 1;
    }
    if (ES == 2 && getenv("MESA_GLES_VERSION_OVERRIDE") && !strstr(api, "OpenGL ES 2.0")) {
        fprintf(stderr, "Expected a capped OpenGL ES 2.0 context\n");
        return 1;
    }
#ifdef BRIDGE
    if (sizeof(void *) != 4) return 1;
    puts("CM7 ARM32 bridge");
#else
    require_kgsl();
#endif
    glViewport(0, 0, SIDE, SIDE);
    glDisable(GL_DITHER);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    draw();
    check_gl("draw");
    uint8_t pixels[FRAME] = {0};
    glReadPixels(0, 0, SIDE, SIDE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    check_gl("readback");
    int result = verify_pixels(ES == 1 ? "Fixed function" : "GLSL ES 100", pixels);
#if ES == 1
    result |= draw_tex();
#endif
    EGL_OK(eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT));
    EGL_OK(eglDestroyContext(d, ctx));
    EGL_OK(eglDestroySurface(d, s));
    EGL_OK(eglTerminate(d));
#ifdef BRIDGE
    if (!result) printf("PASS E10.4 ARM32 GLES%d offscreen\n", ES);
#else
    if (!result) printf("PASS E10.3 GLES%d offscreen\n", ES);
#endif
    return result;
}
