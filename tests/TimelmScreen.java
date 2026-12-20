// SPDX-License-Identifier: Apache-2.0
import android.os.IPowerManager;
import android.os.ServiceManager;
import android.os.SystemClock;

/** The USB-connected trial tests the screen separately from SoC suspend. */
public final class TimelmScreen {
    public static void main(String[] args) throws Exception {
        IPowerManager pm = IPowerManager.Stub.asInterface(ServiceManager.getService("power"));
        if (!pm.isScreenOn()) throw new IllegalStateException("Already off");
        boolean off;
        try {
            pm.goToSleep(SystemClock.uptimeMillis());
            SystemClock.sleep(1600);
            off = !pm.isScreenOn();
            System.out.println("Screen off=" + off);
        } finally {
            pm.userActivityWithForce(SystemClock.uptimeMillis(), false, true);
        }
        SystemClock.sleep(1200);
        boolean awake = pm.isScreenOn();
        System.out.println("Screen awake=" + awake);
        System.exit(off && awake ? 0 : 1);
    }
}
