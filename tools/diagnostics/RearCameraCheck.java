// SPDX-License-Identifier: Apache-2.0
// Run with app_process on the test phone. No frames are written to disk.
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.SurfaceTexture;
import android.hardware.Camera;
import android.opengl.GLES20;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import javax.microedition.khronos.egl.*;

public final class RearCameraCheck implements Camera.PreviewCallback,
        Camera.PictureCallback, Camera.ErrorCallback, SurfaceTexture.OnFrameAvailableListener {
    private final Handler handler = new Handler();
    private final EGL10 egl = (EGL10) EGLContext.getEGL();
    private final EGLDisplay display = egl.eglGetDisplay(EGL10.EGL_DEFAULT_DISPLAY);
    private EGLContext context;
    private EGLSurface surface;
    private Camera camera;
    private SurfaceTexture texture;
    private int frames, displayed, shots;
    private long opened, first;
    private boolean pending, ok;

    private void prepare() {
        check(egl.eglInitialize(display, new int[2]), "eglInitialize");
        EGLConfig[] list = new EGLConfig[1];
        int[] attrs = {EGL10.EGL_SURFACE_TYPE, EGL10.EGL_PBUFFER_BIT,
                0x3040, 4, EGL10.EGL_NONE};
        check(egl.eglChooseConfig(display, attrs, list, 1, new int[1]) && list[0] != null, "EGL config");
        context = egl.eglCreateContext(display, list[0], EGL10.EGL_NO_CONTEXT,
                new int[] {0x3098, 2, EGL10.EGL_NONE});
        surface = egl.eglCreatePbufferSurface(display, list[0],
                new int[] {EGL10.EGL_WIDTH, 8, EGL10.EGL_HEIGHT, 8, EGL10.EGL_NONE});
        check(egl.eglMakeCurrent(display, surface, surface, context), "eglMakeCurrent");
        int[] name = new int[1];
        GLES20.glGenTextures(1, name, 0);
        texture = new SurfaceTexture(name[0]);
        texture.setOnFrameAvailableListener(this);
    }

    private static void check(boolean pass, String label) {
        if (!pass) throw new IllegalStateException(label);
    }

    public void onFrameAvailable(SurfaceTexture t) {
        t.updateTexImage();
        if (t.getTimestamp() > 0) displayed++;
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
        if (frames < 31 || displayed < 5) return;
        System.out.println("NV21 frames=" + frames + " texture frames=" + displayed +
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
        frames = displayed = 0;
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
        prepare();
        try {
            opened = SystemClock.elapsedRealtime();
            camera = Camera.open(0);
            camera.setErrorCallback(this);
            Camera.Parameters p = camera.getParameters();
            p.setPreviewSize(640, 480);
            p.setPictureSize(1920, 1440);
            p.setRotation(90);
            camera.setParameters(p);
            camera.setPreviewTexture(texture);
            camera.setPreviewCallback(this);
            camera.startPreview();
            handler.postDelayed(new Runnable() {
                public void run() {
                    System.out.println("FAIL timeout frames=" + frames + " displayed=" + displayed);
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
            texture.release();
            egl.eglMakeCurrent(display, EGL10.EGL_NO_SURFACE, EGL10.EGL_NO_SURFACE, EGL10.EGL_NO_CONTEXT);
            egl.eglDestroySurface(display, surface);
            egl.eglDestroyContext(display, context);
            egl.eglTerminate(display);
        }
        System.out.println("PASS rear camera");
    }

    public static void main(String[] args) throws Exception {
        Looper.prepare();
        new RearCameraCheck().execute();
    }
}
