// SPDX-License-Identifier: Apache-2.0
import android.os.Binder;
import android.os.IPowerManager;
import android.os.IVibratorService;
import android.os.ServiceManager;
import java.io.BufferedReader;
import java.io.FileReader;

/** A short on-device Binder smoke test. Pass the current Android brightness. */
public final class TimelmPower {
    static int readPanel() throws Exception {
        BufferedReader reader = new BufferedReader(new FileReader(
                "/sys/class/backlight/panel0-backlight/brightness"));
        try {
            return Integer.parseInt(reader.readLine());
        } finally {
            reader.close();
        }
    }

    public static void main(String[] args) throws Exception {
        IPowerManager power = IPowerManager.Stub.asInterface(
                ServiceManager.getService("power"));
        int previous = Integer.parseInt(args[0]);
        if (previous < 1 || previous > 255 || !power.isScreenOn()) {
            throw new IllegalArgumentException("Need an awake panel and a valid level");
        }
        int before = readPanel();
        int target = (previous >= 90) ? 70 : 110;
        int during;
        try {
            power.setTemporaryScreenBrightnessSettingOverride(target);
            Thread.sleep(350);
            during = readPanel();
        } finally {
            power.setTemporaryScreenBrightnessSettingOverride(-1);
        }
        Thread.sleep(350);
        int after = readPanel();
        System.out.println("Panel " + before + " -> " + during + " -> " + after);
        if (before == during || before != after || during <= 0) {
            throw new IllegalStateException("Brightness transition failed");
        }
        IVibratorService vib = IVibratorService.Stub.asInterface(
                ServiceManager.getService("vibrator"));
        Binder token = new Binder();
        vib.vibrate(android.os.Process.myUid(), "root", 180, token);
        Thread.sleep(300);
        System.out.println("Requested 180 ms through VibratorService");
    }
}
