// SPDX-License-Identifier: Apache-2.0
import android.bluetooth.BluetoothProfile;
import android.bluetooth.IBluetooth;
import android.bluetooth.IBluetoothA2dp;
import android.os.ServiceManager;
import android.os.SystemClock;

/** Short inquiry only. Don't pair, log identities, or interrupt a connected sink. */
public final class TimelmDiscovery {
    private static boolean await(IBluetooth bt, boolean target) throws Exception {
        long end = SystemClock.elapsedRealtime() + 5500;
        do {
            if (bt.isDiscovering() == target) return true;
            SystemClock.sleep(100);
        } while (SystemClock.elapsedRealtime() < end);
        return false;
    }
    static void run() throws Exception {
        IBluetooth bt = IBluetooth.Stub.asInterface(ServiceManager.getService("bluetooth"));
        IBluetoothA2dp audio = IBluetoothA2dp.Stub.asInterface(
                ServiceManager.getService("bluetooth_a2dp"));
        if (bt == null || !bt.isEnabled() || bt.isDiscovering() || audio == null)
            throw new IllegalStateException("Expected enabled idle adapter and A2DP service");
        int[] busy = { BluetoothProfile.STATE_CONNECTING, BluetoothProfile.STATE_CONNECTED,
                       BluetoothProfile.STATE_DISCONNECTING };
        int count = audio.getDevicesMatchingConnectionStates(busy).size();
        System.out.println("A2DP active sinks=" + count);
        if (count != 0 || !bt.startDiscovery())
            throw new IllegalStateException("Inquiry unavailable");
        boolean started;
        try {
            started = await(bt, true);
            if (started) SystemClock.sleep(2000);
        } finally {
            bt.cancelDiscovery();
        }
        boolean stopped = await(bt, false);
        System.out.println("Discovery started=" + started + " stopped=" + stopped);
        if (!started || !stopped || !bt.isEnabled())
            throw new IllegalStateException("Inquiry state mismatch");
    }

    public static void main(String[] args) throws Exception {
        run();
        System.exit(0);
    }
}
