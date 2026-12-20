/* SPDX-License-Identifier: Apache-2.0 */
#include <stdint.h>
#include <jni.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <math.h>
#include <string.h>
#include "scene.h"

/* These ES 1.1 exports live in the system's libGLESv1_CM. */
extern void glVertexPointer(GLint,GLenum,GLsizei,const void *);
extern void glColorPointer(GLint,GLenum,GLsizei,const void *);
extern void glEnableClientState(GLenum);
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"TimelmVista",__VA_ARGS__)
#define JNI(f) Java_org_cyanogenmod_timelm_gpu_Vista_##f
#define CHECK(expr) do { if (!(expr)) { LOG("failed %s line=%d EGL=%x",#expr,__LINE__,eglGetError()); goto fail; } } while (0)
static EGLDisplay display;
static EGLSurface window;
static EGLContext context;
static ANativeWindow *native;
static GLuint program;
static GLint phase;
static int es, width, height, posted;
static GLuint shader(GLenum type, const char *text)
{
    GLuint id=glCreateShader(type);
    glShaderSource(id,1,&text,NULL);
    glCompileShader(id);
    GLint ok=0;
    glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if (!ok) {
        char msg[512]={0};
        glGetShaderInfoLog(id,sizeof(msg),NULL,msg);
        LOG("shader %s",msg);
        return 0;
    }
    return id;
}
static void shutdown_egl(void)
{
    if (display) {
        if (program) glDeleteProgram(program);
        eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        if (context) eglDestroyContext(display,context);
        if (window) eglDestroySurface(display,window);
        eglTerminate(display);
    }
    if (native) ANativeWindow_release(native);
    display=NULL; window=NULL; context=NULL; native=NULL; program=0;
}
JNIEXPORT void JNICALL JNI(release)(JNIEnv *env,jclass clazz)
{
    LOG("release after %d swaps",posted);
    shutdown_egl();
}
JNIEXPORT jboolean JNICALL JNI(open)(JNIEnv *env,jclass clazz,jobject surface,jint version)
{
    posted=0;
    es=version;
    native=ANativeWindow_fromSurface(env,surface);
    CHECK(native);
    display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    CHECK(display);
    CHECK(eglInitialize(display,NULL,NULL));
    EGLint attrs[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,
        es==1?EGL_OPENGL_ES_BIT:EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg;
    EGLint n=0;
    CHECK(eglChooseConfig(display,attrs,&cfg,1,&n) && n==1);
    EGLint api[]={EGL_CONTEXT_CLIENT_VERSION,es,EGL_NONE};
    context=eglCreateContext(display,cfg,EGL_NO_CONTEXT,api);
    CHECK(context);
    window=eglCreateWindowSurface(display,cfg,native,NULL);
    CHECK(window);
    CHECK(eglMakeCurrent(display,window,window,context));
    CHECK(eglQuerySurface(display,window,EGL_WIDTH,&width));
    CHECK(eglQuerySurface(display,window,EGL_HEIGHT,&height));
    const char *name=(const char *)glGetString(GL_RENDERER);
    LOG("ES%d %dx%d renderer=%s",es,width,height,name ? name : "none");
    CHECK(name && strstr(name,"Turnip") && strstr(name,"650"));
    glViewport(0,0,width,height);
    if (es==2) {
        GLuint v=shader(GL_VERTEX_SHADER,"attribute vec2 pos;void main(){gl_Position=vec4(pos,0.,1.);}");
        GLuint f=shader(GL_FRAGMENT_SHADER,scene);
        CHECK(v && f);
        program=glCreateProgram();
        glAttachShader(program,v);
        glAttachShader(program,f);
        glBindAttribLocation(program,0,"pos");
        glLinkProgram(program);
        GLint ok=0;
        glGetProgramiv(program,GL_LINK_STATUS,&ok);
        CHECK(ok);
        glUseProgram(program);
        glDeleteShader(v); glDeleteShader(f);
        glUniform2f(glGetUniformLocation(program,"viewport"),width,height);
        phase=glGetUniformLocation(program,"time");
        CHECK(phase>=0);
        glEnableVertexAttribArray(0);
    } else {
        glEnableClientState(0x8074);
        glEnableClientState(0x8076);
    }
    CHECK(glGetError()==GL_NO_ERROR);
    return JNI_TRUE;
fail:
    shutdown_egl();
    return JNI_FALSE;
}
JNIEXPORT jboolean JNICALL JNI(render)(JNIEnv *env,jclass clazz,jfloat seconds)
{
    if (es==2) {
        static const float quad[]={-1,-1, 1,-1, -1,1, 1,1};
        glUniform1f(phase,seconds);
        glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,quad);
        glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    } else {
        float xy[6];
        const GLubyte rgb[]={255,99,68,255, 70,238,215,255, 155,103,255,255};
        float r=(width<height?width:height)*0.76f;
        for (int i=0;i<3;i++) {
            float a=seconds+2.0943951f*i;
            xy[2*i]=r*cosf(a)/width;
            xy[2*i+1]=r*sinf(a)/height;
        }
        glClearColor(0.02f,0.03f,0.1f,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glVertexPointer(2,GL_FLOAT,0,xy);
        glColorPointer(4,GL_UNSIGNED_BYTE,0,rgb);
        glDrawArrays(GL_TRIANGLES,0,3);
    }
    CHECK(glGetError()==GL_NO_ERROR);
    CHECK(eglSwapBuffers(display,window));
    posted++;
    return JNI_TRUE;
fail:
    return JNI_FALSE;
}
