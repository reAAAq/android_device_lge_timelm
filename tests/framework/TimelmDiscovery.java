// SPDX-License-Identifier: Apache-2.0
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothProfile;
import android.os.SystemClock;

/** No pairing, identity logging or interruption of an existing discovery. */
public final class TimelmDiscovery {
    private static void await(BluetoothAdapter bt, boolean target) {
        long end = SystemClock.elapsedRealtime() + 6500;
        do {
            if (bt.isEnabled() && bt.isDiscovering() == target) return;
            SystemClock.sleep(100);
        } while (SystemClock.elapsedRealtime() < end);
        throw new IllegalStateException("Discovery timeout");
    }
    static void run(BluetoothAdapter bt) {
        if (bt == null || !bt.isEnabled() || bt.isDiscovering() ||
            bt.getProfileConnectionState(BluetoothProfile.A2DP) != BluetoothProfile.STATE_DISCONNECTED)
            throw new IllegalStateException("Adapter unavailable or busy");
        if (!bt.startDiscovery()) throw new IllegalStateException("Inquiry rejected");
        try {
            await(bt, true);
            SystemClock.sleep(2500);
        } finally {
            bt.cancelDiscovery();
            await(bt, false);
        }
        System.out.println("PASS inquiry start and cancel");
    }
    public static void main(String[] args) {
        run(BluetoothAdapter.getDefaultAdapter());
        System.exit(0);
    }
}
