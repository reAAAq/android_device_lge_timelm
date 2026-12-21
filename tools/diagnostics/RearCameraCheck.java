// SPDX-License-Identifier: Apache-2.0
// Run with app_process on the test phone. No frames are written to disk.
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.hardware.Camera;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;

public final class RearCameraCheck implements Camera.PreviewCallback,
        Camera.PictureCallback, Camera.ErrorCallback {
    private final Handler handler = new Handler();
    private Camera camera;
    private int frames, shots;
    private long opened, first;
    private boolean pending, ok;

    private static void check(boolean pass, String label) {
        if (!pass) throw new IllegalStateException(label);
    }

    public void onError(int code, Camera c) {
        System.out.println("FAIL camera error " + code);
        Looper.myLooper().quit();
    }

    public void onPreviewFrame(byte[] frame, Camera c) {
        check(frame != null && frame.length == 640 * 480 * 3 / 2, "NV21");
        if (pending) return;
        long now = SystemClock.elapsedRealtime();
        if (++frames == 1) {
            first = now;
            System.out.println("first preview ms=" + (first - opened));
        }
        if (frames < 31) return;
        System.out.println("NV21 frames=" + frames +
                " elapsed ms=" + (now - first));
        if (shots == 1) {
            ok = true;
            Looper.myLooper().quit();
            return;
        }
        pending = true;
        c.setPreviewCallback(null);
        c.takePicture(null, null, this);
    }

    public void onPictureTaken(byte[] data, Camera c) {
        check(data != null && data.length > 4 && (data[0] & 255) == 255 &&
                (data[1] & 255) == 216 && (data[data.length - 2] & 255) == 255 &&
                (data[data.length - 1] & 255) == 217, "JPEG markers");
        Bitmap b = BitmapFactory.decodeByteArray(data, 0, data.length);
        check(b != null && b.getWidth() == 1920 && b.getHeight() == 1440, "JPEG decode");
        System.out.println("JPEG decoded 1920x1440 bytes=" + data.length);
        b.recycle();
        shots++;
        frames = 0;
        pending = false;
        opened = SystemClock.elapsedRealtime();
        c.setPreviewCallback(this);
        c.startPreview();
    }

    private void execute() throws Exception {
        Camera.CameraInfo info = new Camera.CameraInfo();
        check(Camera.getNumberOfCameras() == 1, "camera count");
        Camera.getCameraInfo(0, info);
        check(info.facing == Camera.CameraInfo.CAMERA_FACING_BACK && info.orientation == 90, "rear");
        try {
            opened = SystemClock.elapsedRealtime();
            camera = Camera.open(0);
            camera.setErrorCallback(this);
            Camera.Parameters p = camera.getParameters();
            p.setPreviewSize(640, 480);
            p.setPictureSize(1920, 1440);
            p.setRotation(90);
            camera.setParameters(p);
            camera.setPreviewCallback(this);
            camera.startPreview();
            handler.postDelayed(new Runnable() {
                public void run() {
                    System.out.println("FAIL timeout frames=" + frames);
                    Looper.myLooper().quit();
                }
            }, 40000);
            Looper.loop();
            check(ok, "capture and resume");
        } finally {
            if (camera != null) {
                camera.stopPreview();
                camera.release();
            }
        }
        System.out.println("PASS rear camera");
    }

    public static void main(String[] args) throws Exception {
        Looper.prepare();
        try {
            new RearCameraCheck().execute();
        } catch (Throwable failure) {
            failure.printStackTrace(System.out);
            System.exit(1);
        }
    }
}
