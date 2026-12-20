// SPDX-License-Identifier: Apache-2.0
import android.bluetooth.BluetoothAdapter;
import android.os.SystemClock;

/** Exercise the Android 4.2 adapter manager without logging nearby identities. */
public final class TimelmBluetooth {
    private static void await(BluetoothAdapter bt, int target) {
        long end = SystemClock.elapsedRealtime() + 25000;
        int last = -1;
        do {
            int state = bt.getState();
            if (state != last) System.out.println("Bluetooth state=" + state);
            if (state == target) return;
            last = state;
            SystemClock.sleep(250);
        } while (SystemClock.elapsedRealtime() < end);
        throw new IllegalStateException("Bluetooth timeout waiting for " + target);
    }

    public static void main(String[] args) {
        BluetoothAdapter bt = BluetoothAdapter.getDefaultAdapter();
        if (bt == null) throw new IllegalStateException("No adapter");
        System.out.println("Bluetooth state=" + bt.getState());
        if (args.length == 1 && "inquiry".equals(args[0])) {
            boolean restore = bt.getState() == BluetoothAdapter.STATE_OFF;
            try {
                if (restore && !bt.enable()) throw new IllegalStateException("Enable rejected");
                await(bt, BluetoothAdapter.STATE_ON);
                TimelmDiscovery.run(bt);
            } finally {
                if (restore) {
                    bt.disable();
                    await(bt, BluetoothAdapter.STATE_OFF);
                }
            }
        }
        System.exit(0);
    }
}
