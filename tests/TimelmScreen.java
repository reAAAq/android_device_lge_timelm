// SPDX-License-Identifier: Apache-2.0
import android.os.IPowerManager;
import android.os.ServiceManager;
import android.os.SystemClock;

/** The normal USB trial checks only the screen. Standby needs an RTC alarm. */
public final class TimelmScreen {
    public static void main(String[] args) throws Exception {
        IPowerManager pm = IPowerManager.Stub.asInterface(ServiceManager.getService("power"));
        if (args.length == 1 && "standby".equals(args[0])) {
            pm.userActivityWithForce(SystemClock.uptimeMillis(), false, true);
            SystemClock.sleep(500);
            long wall = SystemClock.elapsedRealtime();
            long awake = SystemClock.uptimeMillis();
            try {
                pm.goToSleep(awake);
                while (SystemClock.elapsedRealtime() - wall < 14000) SystemClock.sleep(300);
                System.out.println("Screen off=" + !pm.isScreenOn());
            } finally {
                pm.userActivityWithForce(SystemClock.uptimeMillis(), false, true);
            }
            long slept = SystemClock.elapsedRealtime() - wall - (SystemClock.uptimeMillis() - awake);
            SystemClock.sleep(1500);
            System.out.println("Standby suspended_ms=" + slept + " screen_on=" + pm.isScreenOn());
            System.exit(pm.isScreenOn() && slept > 3000 ? 0 : 1);
        }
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
