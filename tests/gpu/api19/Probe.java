// SPDX-License-Identifier: Apache-2.0
package org.timelm.glesprobe;

import android.app.Activity;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;
import static android.opengl.GLES30.*;

// Exercise KitKat's Java bindings, libEGL dispatch and real BufferQueue.
// No bridge library or native code is packaged with this application.
public final class Probe extends Activity implements GLSurfaceView.Renderer {
    private GLSurfaceView view;
    private int frames, width, height, program;
    private boolean stopped;
    private String version;
    private String samples = "";

    public void onCreate(Bundle state) {
        super.onCreate(state);
        deleteFile("result");
        view = new GLSurfaceView(this);
        view.setEGLContextClientVersion(3);
        view.setEGLConfigChooser(8, 8, 8, 0, 0, 0);
        view.setRenderer(this);
        setContentView(view);
    }

    protected void onPause() {
        super.onPause();
        view.onPause();
    }

    protected void onResume() {
        super.onResume();
        view.onResume();
    }

    private void result(String message) {
        stopped = true;
        view.setRenderMode(GLSurfaceView.RENDERMODE_WHEN_DIRTY);
        try {
            FileOutputStream out = openFileOutput("result", MODE_PRIVATE);
            try {
                out.write((message + "\n").getBytes("UTF-8"));
            } finally {
                out.close();
            }
        } catch (IOException e) {
            throw new RuntimeException(e);
        }
    }

    private int compile(int type, String src) {
        int shader = glCreateShader(type);
        glShaderSource(shader, "#version 300 es\n" + src);
        glCompileShader(shader);
        int[] ok = new int[1];
        glGetShaderiv(shader, GL_COMPILE_STATUS, ok, 0);
        if (ok[0] == 0) throw new IllegalStateException(glGetShaderInfoLog(shader));
        return shader;
    }

    public void onSurfaceCreated(GL10 unused, EGLConfig config) {
        frames = 0;
        stopped = false;
        try {
            version = glGetString(GL_VERSION) + " / " + glGetString(GL_RENDERER);
            int[] major = new int[1];
            glGetIntegerv(GL_MAJOR_VERSION, major, 0);
            if (major[0] != 3 || glGetStringi(GL_EXTENSIONS, 0) == null)
                throw new IllegalStateException(version);
            program = glCreateProgram();
            glAttachShader(program, compile(GL_VERTEX_SHADER,
                "flat out int side; void main(){ side=gl_InstanceID;" +
                "gl_Position=vec4(float((gl_VertexID & 1)+side)-1.0," +
                "float(gl_VertexID >> 1)*2.0-1.0,0.,1.);}"));
            glAttachShader(program, compile(GL_FRAGMENT_SHADER,
                "precision highp float; flat in int side; out vec4 color;" +
                "void main(){color=side==0?vec4(0.,1.,0.,1.):vec4(0.,0.,1.,1.);}"));
            glLinkProgram(program);
            int[] ok = new int[1];
            glGetProgramiv(program, GL_LINK_STATUS, ok, 0);
            if (ok[0] == 0) throw new IllegalStateException(glGetProgramInfoLog(program));
            glUseProgram(program);
        } catch (RuntimeException e) {
            result("FAIL initialize " + e);
        }
    }

    public void onSurfaceChanged(GL10 unused, int w, int h) {
        width = w;
        height = h;
        glViewport(0, 0, w, h);
    }

    private boolean pixel(int x, int component) {
        ByteBuffer sample = ByteBuffer.allocateDirect(4);
        glReadPixels(x, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, sample);
        samples += " rgba=" + (sample.get(0) & 255) + "," + (sample.get(1) & 255)
                + "," + (sample.get(2) & 255) + "," + (sample.get(3) & 255);
        for (int i = 0; i < 3; i++)
            if ((sample.get(i) & 255) != (i == component ? 255 : 0)) return false;
        return true;
    }

    public void onDrawFrame(GL10 unused) {
        if (stopped) return;
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 2);
        if (++frames < 180) return;
        boolean ok = pixel(width / 4, 1) & pixel(3 * width / 4, 2);
        int error = glGetError();
        result((ok && error == GL_NO_ERROR ? "PASS" : "FAIL") + " frames=" + frames
                + " size=" + width + "x" + height + " GL=" + error + samples + " " + version);
    }
}
