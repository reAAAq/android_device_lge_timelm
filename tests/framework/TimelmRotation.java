// SPDX-License-Identifier: Apache-2.0
import android.os.ServiceManager;
import android.os.SystemClock;
import android.view.IWindowManager;

/** Measure WindowManager rotation acknowledgement. Measure scanout separately. */
public final class TimelmRotation {
    public static void main(String[] args) throws Exception {
        if (args.length != 2 || (!"0".equals(args[0]) && !"1".equals(args[0])))
            throw new IllegalArgumentException("Pass accelerometer_rotation and user_rotation");
        boolean auto = "1".equals(args[0]);
        int original = Integer.parseInt(args[1]);
        if (original < 0 || original > 3) throw new IllegalArgumentException("rotation");
        IWindowManager wm = IWindowManager.Stub.asInterface(ServiceManager.getService("window"));
        int target = wm.getRotation() == 0 ? 1 : 0;
        try {
            for (int i = 0; i < 12; i++) {
                long t = SystemClock.uptimeMillis();
                wm.freezeRotation(target);
                while (wm.getRotation() != target && SystemClock.uptimeMillis() - t < 2500)
                    SystemClock.sleep(20);
                if (wm.getRotation() != target) throw new Exception("Rotation timed out");
                System.out.println("rotation=" + target + " ack_ms=" + (SystemClock.uptimeMillis()-t));
                SystemClock.sleep(900);
                target = 1 - target;
            }
        } finally {
            wm.freezeRotation(original);
            if (auto) wm.thawRotation();
        }
        System.exit(0);
    }
}
