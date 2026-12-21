// SPDX-License-Identifier: Apache-2.0
// API 17. Request one frame per session without storing images or using a surface.
import android.hardware.Camera;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import java.util.Arrays;

public final class TimelmReopen implements Camera.PreviewCallback, Camera.ErrorCallback {
    private final Handler handler = new Handler();
    private final long[] latency = new long[12];
    private Camera camera;
    private int completed;
    private long start;

    private final Runnable timeout = new Runnable() {
        public void run() { throw new AssertionError("preview timed out"); }
    };

    private void open() {
        start = SystemClock.elapsedRealtime();
        camera = Camera.open(0);
        camera.setErrorCallback(this);
        camera.setOneShotPreviewCallback(this);
        camera.startPreview();
        handler.postDelayed(timeout, 12000);
    }

    public void onError(int code, Camera c) {
        throw new AssertionError("camera error " + code);
    }

    public void onPreviewFrame(byte[] frame, Camera c) {
        long elapsed = SystemClock.elapsedRealtime() - start;
        handler.removeCallbacks(timeout);
        if (c != camera || frame == null || frame.length != 640 * 480 * 3 / 2)
            throw new AssertionError("unexpected camera or NV21 frame");
        latency[completed++] = elapsed;
        System.out.println("open " + completed + " first preview ms=" + elapsed);
        c.stopPreview();
        c.release();
        camera = null;
        if (completed == latency.length) {
            Looper.myLooper().quit();
        } else {
            handler.post(new Runnable() {
                public void run() { open(); }
            });
        }
    }

    public static void main(String[] args) {
        Looper.prepare();
        TimelmReopen test = new TimelmReopen();
        try {
            test.open();
            Looper.loop();
            if (test.completed != test.latency.length) throw new AssertionError("incomplete");
            Arrays.sort(test.latency);
            int mid = test.completed / 2;
            System.out.println("PASS reopen median ms=" +
                    (test.latency[mid-1] + test.latency[mid]) / 2.0);
        } finally {
            if (test.camera != null) test.camera.release();
        }
    }
}
