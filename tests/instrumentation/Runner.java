// SPDX-License-Identifier: Apache-2.0
package org.cyanogenmod.timelm.probes;

import android.app.Activity;
import android.app.Instrumentation;
import android.os.Bundle;
import java.io.ByteArrayOutputStream;
import java.io.PrintStream;
import java.lang.reflect.InvocationTargetException;

/** Run as an installed app so KitKat can check the caller's package in AppOps. */
public final class Runner extends Instrumentation {
    private String probe;
    public void onCreate(Bundle args) {
        super.onCreate(args);
        probe = args.getString("probe");
        start();
    }
    public void onStart() {
        Bundle result = new Bundle();
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        PrintStream output = new PrintStream(data);
        PrintStream saved = System.out;
        int code = Activity.RESULT_CANCELED;
        try {
            System.setOut(output);
            String[] args = new String[0];
            String name = probe;
            if ("RecordWithMic".equals(probe)) {
                name = "Record";
                args = new String[]{"--camera-and-mic", getTargetContext().getCacheDir().getPath()};
            } else if ("Loopback".equals(probe)) {
                args = new String[]{"acoustic"};
            } else if ("SuspendBtOff".equals(probe) || "RestoreBtOn".equals(probe)) {
                name = "Bluetooth";
                args = new String[]{"SuspendBtOff".equals(probe) ? "suspend-off" : "restore-on"};
            } else if ("Bluetooth".equals(probe)) {
                args = new String[]{"inquiry"};
            } else if ("Wifi".equals(probe)) {
                args = new String[]{getTargetContext().getPackageName()};
            } else if (!"Camera".equals(probe) && !"Reopen".equals(probe)) {
                throw new IllegalArgumentException("Unknown probe");
            }
            Class.forName("Timelm" + name).getMethod("main", String[].class)
                    .invoke(null, (Object) args);
            code = Activity.RESULT_OK;
        } catch (Throwable e) {
            if (e instanceof InvocationTargetException) e = e.getCause();
            e.printStackTrace(output);
        } finally {
            System.setOut(saved);
            result.putString(REPORT_KEY_STREAMRESULT, data.toString());
            finish(code, result);
        }
    }
}
