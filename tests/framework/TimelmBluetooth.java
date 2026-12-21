// SPDX-License-Identifier: Apache-2.0
import android.bluetooth.BluetoothAdapter;
import android.os.SystemClock;
import java.io.FileInputStream;
import java.io.IOException;

/** Exercise the Android 4.4 adapter manager without logging nearby identities. */
public final class TimelmBluetooth {
    private static void checkPower(int target) throws IOException {
        int expected = target == BluetoothAdapter.STATE_ON ? '1' : '0';
        long end = SystemClock.elapsedRealtime() + 4000;
        do {
            FileInputStream state = new FileInputStream("/dev/timelm-bt/state");
            try {
                if (state.read() == expected) {
                    System.out.println("Bluetooth rfkill=" + (char) expected);
                    return;
                }
            } finally {
                state.close();
            }
            SystemClock.sleep(100);
        } while (SystemClock.elapsedRealtime() < end);
        throw new IllegalStateException("Controller power disagrees with Android");
    }

    private static void await(BluetoothAdapter bt, int target) throws IOException {
        long end = SystemClock.elapsedRealtime() + 25000;
        int last = -1;
        do {
            int state = bt.getState();
            if (state != last) System.out.println("Bluetooth state=" + state);
            if (state == target) {
                checkPower(target);
                return;
            }
            last = state;
            SystemClock.sleep(250);
        } while (SystemClock.elapsedRealtime() < end);
        throw new IllegalStateException("Bluetooth timeout waiting for " + target);
    }

    public static void main(String[] args) throws IOException {
        BluetoothAdapter bt = BluetoothAdapter.getDefaultAdapter();
        if (bt == null) throw new IllegalStateException("No adapter");
        System.out.println("Bluetooth state=" + bt.getState());
        if (args.length == 1 && "suspend-off".equals(args[0])) {
            if (!bt.isEnabled() || bt.isDiscovering() ||
                    bt.getConnectionState() != BluetoothAdapter.STATE_DISCONNECTED)
                throw new IllegalStateException("Bluetooth adapter unavailable or busy");
            // Preserve the user's preference across a reboot.
            if (!bt.disable(false)) throw new IllegalStateException("Disable rejected");
            await(bt, BluetoothAdapter.STATE_OFF);
        } else if (args.length == 1 && "restore-on".equals(args[0])) {
            if (!bt.isEnabled() && !bt.enable()) throw new IllegalStateException("Enable rejected");
            await(bt, BluetoothAdapter.STATE_ON);
        } else if (args.length == 1 && "inquiry".equals(args[0])) {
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
    }
}
