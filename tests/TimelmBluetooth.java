// SPDX-License-Identifier: Apache-2.0
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.IBluetooth;
import android.os.ServiceManager;
import android.os.SystemClock;

/** Exercise the system adapter without recording addresses or starting discovery. */
public final class TimelmBluetooth {
    private static boolean await(IBluetooth bt, int expected, long duration) throws Exception {
        long end = SystemClock.elapsedRealtime() + duration;
        int last = -1;
        do {
            int state = bt.getBluetoothState();
            if (state != last) {
                System.out.println("Bluetooth state=" + state);
                last = state;
            }
            if (state == expected) return true;
            SystemClock.sleep(200);
        } while (SystemClock.elapsedRealtime() < end);
        return false;
    }

    public static void main(String[] args) throws Exception {
        IBluetooth bt = IBluetooth.Stub.asInterface(ServiceManager.getService("bluetooth"));
        if (bt == null || bt.getBluetoothState() != BluetoothAdapter.STATE_OFF) {
            throw new IllegalStateException("Expected a registered, disabled adapter");
        }
        boolean started = bt.enable();
        if (!started) throw new IllegalStateException("Enable request failed");
        boolean on;
        try {
            on = await(bt, BluetoothAdapter.STATE_ON, 22000) && bt.isEnabled();
            if (on) {
                System.out.println("Bluetooth mode=" + bt.getScanMode());
                SystemClock.sleep(1200);
                on = bt.isEnabled();
            }
        } finally {
            if (bt.getBluetoothState() != BluetoothAdapter.STATE_OFF) bt.disable(true);
        }
        boolean off = await(bt, BluetoothAdapter.STATE_OFF, 12000);
        if (!on || !off) throw new IllegalStateException("Incomplete adapter cycle");
        System.out.println("PASS CM7 Bluetooth adapter cycle");
        System.exit(0);
    }
}
