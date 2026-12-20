// SPDX-License-Identifier: Apache-2.0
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
    public static void main(String[] args) throws Exception {
        IBluetooth bt = IBluetooth.Stub.asInterface(ServiceManager.getService("bluetooth"));
        IBluetoothA2dp audio = IBluetoothA2dp.Stub.asInterface(
                ServiceManager.getService("bluetooth_a2dp"));
        if (bt == null || !bt.isEnabled() || bt.isDiscovering() || audio == null)
            throw new IllegalStateException("Expected enabled idle adapter and A2DP service");
        int count = audio.getNonDisconnectedSinks().length;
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
        System.exit(started && stopped && bt.isEnabled() ? 0 : 1);
    }
}
