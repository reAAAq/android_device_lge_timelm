// SPDX-License-Identifier: Apache-2.0
package org.cyanogenmod.timelm.gpu;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.os.Bundle;
import android.os.Handler;
import android.os.SystemClock;
import android.util.Log;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.TextView;
import java.util.Arrays;

public final class Vista extends Activity implements SurfaceHolder.Callback, Runnable {
    static { System.loadLibrary("vista"); }
    private static native boolean open(Surface surface, int version);
    private static native boolean render(float seconds);
    private static native void release();
    private final Handler handler = new Handler();
    private SurfaceHolder holder;
    private TextView info, title;
    private boolean resumed, ready, active, landscape, still;
    private int width, height, frames, version = 2;
    private long start, last, previous;
    private boolean fast;
    private int samples;
    private final long[] intervals = new long[4096];

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON |
                             WindowManager.LayoutParams.FLAG_TURN_SCREEN_ON);
        FrameLayout root = new FrameLayout(this);
        SurfaceView scene = new SurfaceView(this);
        holder = scene.getHolder();
        holder.setType(SurfaceHolder.SURFACE_TYPE_GPU);
        holder.setFormat(PixelFormat.RGBA_8888);
        holder.addCallback(this);
        root.addView(scene);
        title = label(29, 0xfff7f4eb, false);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        info = label(13, 0xffb9f6f0, true);
        info.setTypeface(Typeface.MONOSPACE);
        root.addView(title);
        root.addView(info);
        scene.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) { orient(!landscape); }
        });
        setContentView(root);
        options(getIntent());
    }

    private TextView label(int sp, int color, boolean bottom) {
        TextView v = new TextView(this);
        v.setTextColor(color);
        v.setTextSize(sp);
        v.setShadowLayer(3,0,2,Color.BLACK);
        int pad = (int)(22*getResources().getDisplayMetrics().density);
        v.setPadding(pad,pad,pad,pad);
        v.setGravity(Gravity.LEFT | (bottom ? Gravity.BOTTOM : Gravity.TOP));
        v.setLayoutParams(new FrameLayout.LayoutParams(-1,-1));
        return v;
    }
    private void orient(boolean horizontal) {
        landscape = horizontal;
        setRequestedOrientation(horizontal ? ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE :
                                             ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
    }
    private void options(Intent i) {
        int next = i.getIntExtra("es", version) == 1 ? 1 : 2;
        boolean freeze = i.getIntExtra("still", 0) == 1;
        boolean unlimited = i.getIntExtra("fast", 0) == 1;
        if (next != version || freeze != still || unlimited != fast) stopDrawing();
        fast = unlimited;
        still = freeze;
        version = next;
        if (i.hasExtra("wide")) orient(i.getIntExtra("wide",0) != 0);
        startDrawing();
    }
    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        options(intent);
    }
    @Override protected void onResume() {
        super.onResume();
        resumed=true;
        Log.i("TimelmVista", "resume");
        startDrawing();
    }
    @Override protected void onPause() {
        resumed=false;
        stopDrawing();
        Log.i("TimelmVista", "pause");
        super.onPause();
    }
    public void surfaceCreated(SurfaceHolder h) {}
    public void surfaceChanged(SurfaceHolder h,int f,int w,int hgt) {
        stopDrawing();
        width=w;
        height=hgt;
        ready=true;
        Log.i("TimelmVista", "surface "+w+"x"+hgt);
        startDrawing();
    }
    public void surfaceDestroyed(SurfaceHolder h) {
        ready=false;
        stopDrawing();
    }
    private void startDrawing() {
        if (!ready || !resumed || active) return;
        title.setText("Timelm");
        info.setText("Connecting to EGL");
        if (!open(holder.getSurface(),version)) { failure(); return; }
        active=true;
        title.setText("Adreno 650");
        info.setText("OpenGL ES "+version+"   /   Zink + Turnip");
        start=last=SystemClock.uptimeMillis();
        frames=samples=0;
        previous=0;
        handler.post(this);
    }
    private void failure() {
        stopDrawing();
        title.setText("Renderer unavailable");
        info.setText("Check the Timelm GPU service and EGL configuration.");
    }
    private void stopDrawing() {
        handler.removeCallbacks(this);
        if (active) {
            release();
            if (samples>0) {
                Arrays.sort(intervals,0,samples);
                long total=0;
                for (int i=0;i<samples;i++) total+=intervals[i];
                Log.i("TimelmVista","bench es="+version+" fast="+(fast?1:0)+
                    " intervals="+samples+" total_us="+(total/1000)+
                    " p95_us="+(intervals[(samples*95-1)/100]/1000));
            }
        }
        active=false;
    }
    public void run() {
        if (!active) return;
        long tick=SystemClock.uptimeMillis();
        if (!render(still ? 0f : (tick-start)*0.001f)) { failure(); return; }
        if (still) {
            String stats="ES "+(version==1?"1.1":"2.0")+"   /   "+width+" × "+height+"   /   still";
            info.setText("Zink + Turnip\n"+stats);
            Log.i("TimelmVista",stats);
            return;
        }
        ++frames;
        long now=SystemClock.uptimeMillis();
        if (now-start>=2500) {
            long done=System.nanoTime();
            if (previous!=0 && samples<intervals.length) intervals[samples++]=done-previous;
            previous=done;
        }
        if (now-last>=1000) {
            String stats="ES "+(version==1?"1.1":"2.0")+"   /   "+width+" × "+height+
                         "   /   "+Math.round(frames*1000f/(now-last))+" fps";
            info.setText("Zink + Turnip\n"+stats);
            Log.i("TimelmVista",stats);
            last=now;
            frames=0;
        }
        if (fast) handler.post(this);
        else handler.postAtTime(this,Math.max(now+1,tick+33));
    }
}
