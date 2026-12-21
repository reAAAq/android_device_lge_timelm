// SPDX-License-Identifier: Apache-2.0
import android.net.wifi.IWifiManager;
import android.net.wifi.ScanResult;
import android.net.wifi.WifiManager;
import android.os.ServiceManager;
import android.os.SystemClock;
import java.util.List;

/** Exercise the same WifiService state machine used by Settings. No SSID logs. */
public final class TimelmWifi {
    static void waitState(IWifiManager wifi, int expected) throws Exception {
        long end = SystemClock.elapsedRealtime() + 28000;
        int previous = -1;
        while (SystemClock.elapsedRealtime() < end) {
            int state = wifi.getWifiEnabledState();
            if (state != previous) System.out.println("WifiService state=" + state);
            if (state == expected) return;
            previous = state;
            Thread.sleep(250);
        }
        throw new IllegalStateException("Timed out waiting for state " + expected);
    }

    public static void main(String[] args) throws Exception {
        IWifiManager wifi = IWifiManager.Stub.asInterface(
                ServiceManager.getService("wifi"));
        boolean start = wifi.getWifiEnabledState() == WifiManager.WIFI_STATE_DISABLED;
        try {
            if (start && !wifi.setWifiEnabled("root", true)) {
                throw new IllegalStateException("Enable request rejected");
            }
            waitState(wifi, WifiManager.WIFI_STATE_ENABLED);
            Thread.sleep(2500);
            wifi.startScan(null);
            for (int i = 0; i < 15; i++) {
                Thread.sleep(1000);
                List<ScanResult> results = wifi.getScanResults("root");
                if (results != null && !results.isEmpty()) {
                    System.out.println("Framework BSS count=" + results.size());
                    break;
                }
                if (i == 14) throw new IllegalStateException("No scan results");
            }
        } finally {
            if (start) {
                wifi.setWifiEnabled("root", false);
                waitState(wifi, WifiManager.WIFI_STATE_DISABLED);
            }
        }
        System.out.println("PASS Wi-Fi");
        System.exit(0);
    }
}
