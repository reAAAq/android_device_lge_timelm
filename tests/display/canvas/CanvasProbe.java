// SPDX-License-Identifier: Apache-2.0
package org.cyanogenmod.timelm.canvas;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import android.view.View;
import android.view.WindowManager;
import android.opengl.EGL14;
import javax.microedition.khronos.egl.EGL10;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.egl.EGLContext;
import javax.microedition.khronos.egl.EGLDisplay;

/** Keep navigation visible and vary only the status bar on an opaque window. */
public final class CanvasProbe extends Activity {
    // Mirror HardwareRenderer.Gl20Renderer without changing the View renderer.
    private static void probeConfigs() {
        EGL10 egl = (EGL10) EGLContext.getEGL();
        EGLDisplay display = egl.eglGetDisplay(EGL10.EGL_DEFAULT_DISPLAY);
        if (display == EGL10.EGL_NO_DISPLAY || !egl.eglInitialize(display, new int[2])) {
            Log.e("TimelmCanvas", "EGL init error=" + egl.eglGetError());
            return;
        }
        try {
            for (int extra : new int[] { EGL14.EGL_SWAP_BEHAVIOR_PRESERVED_BIT, 0 }) {
                int[] spec = {
                    EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT,
                    EGL10.EGL_RED_SIZE, 8, EGL10.EGL_GREEN_SIZE, 8,
                    EGL10.EGL_BLUE_SIZE, 8, EGL10.EGL_ALPHA_SIZE, 8,
                    EGL10.EGL_DEPTH_SIZE, 0, EGL10.EGL_STENCIL_SIZE, 0,
                    EGL10.EGL_SURFACE_TYPE, EGL10.EGL_WINDOW_BIT | extra, EGL10.EGL_NONE
                };
                int[] count = new int[1];
                EGLConfig[] config = new EGLConfig[1];
                boolean ok = egl.eglChooseConfig(display, spec, config, 1, count);
                Log.i("TimelmCanvas", "ES2 preserved=" + (extra != 0) +
                        " ok=" + ok + " matched=" + (ok && count[0] > 0 && config[0] != null) +
                        " error=" + Integer.toHexString(egl.eglGetError()));
            }
        } finally {
            egl.eglTerminate(display);
        }
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (getIntent().getBooleanExtra("egl", false)) probeConfigs();
        final boolean fullscreen = getIntent().getBooleanExtra("fullscreen", false);
        if (fullscreen) getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setFormat(PixelFormat.RGBX_8888);
        setContentView(new View(this) {
            private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            private final long start = SystemClock.uptimeMillis();
            private int frames;

            @Override protected void onDraw(Canvas canvas) {
                long elapsed = SystemClock.uptimeMillis() - start;
                if (frames++ == 0 || frames % 120 == 0) {
                    Log.i("TimelmCanvas", "fullscreen=" + fullscreen +
                            " accelerated=" + canvas.isHardwareAccelerated() +
                            " frames=" + frames + " elapsedMs=" + elapsed);
                }
                canvas.drawColor(0xff142434);
                // Anchor the same workload to the bottom in both modes.
                int offset = (int) (elapsed % 240) / 2;
                paint.setTextSize(42);
                for (int i = 0; i < 20; i++) {
                    int y = getHeight() - 120*i + offset;
                    paint.setColor(0xff295171);
                    canvas.drawRect(24, y-112, getWidth()-24, y-8, paint);
                    paint.setColor(0xffffffff);
                    canvas.drawText("Timelm Canvas / API 17", 60, y-42, paint);
                }
                if (elapsed < 15000) postInvalidateOnAnimation();
                else finish();
            }
        });
    }
}
