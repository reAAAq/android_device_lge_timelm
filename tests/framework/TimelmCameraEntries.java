// SPDX-License-Identifier: Apache-2.0
// Run with app_process on API 19. No camera is opened by this check.
import android.app.AppGlobals;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.IPackageManager;
import android.content.pm.ResolveInfo;

public final class TimelmCameraEntries {
    private static final String PACKAGE = "com.android.camera2";
    private static void check(Intent intent, String activity) throws Exception {
        IPackageManager pm = AppGlobals.getPackageManager();
        int count = 0;
        for (ResolveInfo item : pm.queryIntentActivities(intent, null, 0, 0)) {
            ActivityInfo info = item.activityInfo;
            if ("com.android.gallery3d".equals(info.packageName)
                    && info.name.startsWith("com.android.camera.")) {
                throw new AssertionError("Duplicate Gallery2 entry " + info.name);
            }
            if (!PACKAGE.equals(info.packageName)) continue;
            if (!info.exported || !info.name.equals("com.android.camera." + activity)
                    || !"/system/app/Camera2.apk".equals(info.applicationInfo.sourceDir)) {
                throw new AssertionError("Unexpected camera component " + info.name);
            }
            ++count;
        }
        if (count != 1) throw new AssertionError(intent + " entries=" + count);
        System.out.println("PASS " + intent.getAction() + " -> " + activity);
    }

    public static void main(String[] args) {
        try {
            verify();
        } catch (Throwable failure) {
            failure.printStackTrace(System.out);
            System.exit(1);
        }
    }

    private static void verify() throws Exception {
        check(new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER), "CameraLauncher");
        check(new Intent("android.media.action.STILL_IMAGE_CAMERA"), "CameraActivity");
        check(new Intent("android.media.action.IMAGE_CAPTURE"), "CameraActivity");
        check(new Intent("android.media.action.VIDEO_CAMERA"), "VideoCamera");
        check(new Intent("android.media.action.VIDEO_CAPTURE"), "VideoCamera");
        check(new Intent("android.media.action.STILL_IMAGE_CAMERA_SECURE"), "SecureCameraActivity");
        check(new Intent("android.media.action.IMAGE_CAPTURE_SECURE"), "SecureCameraActivity");
    }
}
