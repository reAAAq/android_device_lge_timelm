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

/** Keep navigation visible and vary only the status bar on an opaque window. */
public final class CanvasProbe extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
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
