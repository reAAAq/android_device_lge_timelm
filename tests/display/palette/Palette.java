// SPDX-License-Identifier: Apache-2.0
package org.cyanogenmod.timelm.palette;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.view.View;
import android.view.WindowManager;
import android.util.Log;

public final class Palette extends Activity {
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        final boolean rgb565 = getIntent().getIntExtra("bits", 16) == 16;
        if (getIntent().getBooleanExtra("hwui", false))
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED);
        getWindow().setFormat(rgb565 ? PixelFormat.RGB_565 : PixelFormat.RGBX_8888);
        getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setContentView(new View(this) {
            private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
            private final int[] rgb = {0xff0000,0x00ff00,0x0000ff,0xffff00,0x00ffff,0xff00ff,0xffffff};
            private final String[] label = {"1   红   RED", "2   绿   GREEN", "3   蓝   BLUE", "4   黄   YELLOW", "5   青   CYAN", "6   紫   MAGENTA", "7   白   WHITE"};

            protected void onDraw(Canvas c) {
                Log.i("TimelmPalette", "palette hardware=" + c.isHardwareAccelerated());
                final float w = getWidth(), h = getHeight()/8f;
                c.drawColor(0xff101010);
                p.setTextSize(w/21);
                for (int i=0; i<rgb.length; i++) {
                    p.setColor(0xffffffff);
                    c.drawText(label[i], w*0.04f, h*(i+0.57f), p);
                    p.setColor(0xff000000 | rgb[i]);
                    c.drawRect(w*0.48f, h*(i+0.08f), w*0.95f, h*(i+0.92f), p);
                }
                p.setColor(0xffffffff);
                p.setTextSize(w/32);
                c.drawText(rgb565 ? "RGB565" : "RGBX8888", w*0.04f, h*6.87f, p);
                for (int i=0;i<16;i++) {
                    p.setColor(0xff000000 | (i*0x111111));
                    c.drawRect(w*i/16, h*7.15f, w*(i+1)/16, h*7.85f, p);
                }
            }
        });
    }
}
