// SPDX-License-Identifier: Apache-2.0
import android.net.ConnectivityManager;
import android.net.IConnectivityManager;
import android.net.NetworkInfo;
import android.net.wifi.IWifiManager;
import android.os.ServiceManager;
import android.os.SystemClock;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;

/** Verify a user-selected network without printing SSIDs, addresses or keys. */
public final class TimelmNetwork {
    private static void waitLink(boolean up) throws Exception {
        IConnectivityManager cm = IConnectivityManager.Stub.asInterface(
                ServiceManager.getService("connectivity"));
        long deadline = SystemClock.elapsedRealtime() + 32000;
        while (SystemClock.elapsedRealtime() < deadline) {
            NetworkInfo w = cm.getNetworkInfo(ConnectivityManager.TYPE_WIFI);
            if (w != null && w.isConnected() == up) {
                System.out.println("Framework Wi-Fi connected=" + up);
                return;
            }
            Thread.sleep(250);
        }
        throw new IllegalStateException("Network state timeout");
    }

    static void run(boolean cycle) throws Exception {
        waitLink(true);
        if (cycle) {
            IWifiManager wifi = IWifiManager.Stub.asInterface(
                    ServiceManager.getService("wifi"));
            try {
                if (!wifi.disconnect()) throw new Exception("disconnect");
                waitLink(false);
            } finally {
                if (!wifi.reconnect()) throw new Exception("reconnect");
            }
            waitLink(true);
        }
        InetAddress[] peers = InetAddress.getAllByName("example.com");
        System.out.println("DNS results=" + peers.length);
        for (InetAddress peer : peers) {
            Socket socket = new Socket();
            try {
                socket.connect(new InetSocketAddress(peer, 443), 5000);
                System.out.println("PASS CM7 DNS and TCP connect");
                return;
            } catch (java.io.IOException retry) {
                // The network may only support one address family.
            } finally { socket.close(); }
        }
        throw new Exception("No reachable address");
    }
    public static void main(String[] args) {
        try {
            run(args.length == 1 && "cycle".equals(args[0]));
            System.exit(0);
        } catch (Exception failure) {
            System.out.println("FAIL " + failure.getClass().getName());
            System.exit(1);
        }
    }
}
