// SPDX-License-Identifier: Apache-2.0
package org.cyanogenmod.timelm.check;

import android.app.AlarmManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.database.Cursor;
import android.media.MediaScannerConnection;
import android.net.Uri;
import android.os.Environment;
import android.os.IBinder;
import android.provider.MediaStore;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;

public final class Probe extends Service {
    public IBinder onBind(Intent i) { return null; }

    private synchronized void result(String msg) {
        try {
            FileOutputStream log = openFileOutput("report", MODE_APPEND);
            log.write((msg + "\n").getBytes("UTF-8"));
            log.close();
        } catch (Exception e) { throw new IllegalStateException(e); }
    }

    private void checkMedia(boolean cleanup) throws Exception {
        String state = Environment.getExternalStorageState();
        result("Storage " + state);
        if (!Environment.MEDIA_MOUNTED.equals(state)) throw new Exception("unmounted");
        File dir = new File(Environment.getExternalStorageDirectory(), "Music");
        if (!dir.isDirectory() && !dir.mkdirs()) throw new Exception("directory");
        final File wav = new File(dir, "Timelm-CM11-storage-check.wav");
        ByteBuffer buf = ByteBuffer.allocate(16044).order(ByteOrder.LITTLE_ENDIAN);
        buf.putInt(0x46464952).putInt(16036).putInt(0x45564157).putInt(0x20746d66);
        buf.putInt(16).putShort((short)1).putShort((short)1).putInt(8000);
        buf.putInt(16000).putShort((short)2).putShort((short)16);
        buf.putInt(0x61746164).putInt(16000);
        if (cleanup && !wav.isFile()) throw new Exception("fixture missing");
        boolean fresh = !cleanup && wav.createNewFile();
        if (fresh) {
            FileOutputStream file = new FileOutputStream(wav);
            try { file.write(buf.array()); file.getFD().sync(); } finally { file.close(); }
        }
        byte[] copy = new byte[buf.capacity()];
        FileInputStream in = new FileInputStream(wav);
        try {
            new java.io.DataInputStream(in).readFully(copy);
            if (in.read() != -1 || !Arrays.equals(copy, buf.array())) throw new Exception("contents");
        } finally { in.close(); }
        if (cleanup) {
            // Only remove the byte-for-byte verified silent test file and its row.
            int count = getContentResolver().delete(MediaStore.Audio.Media.EXTERNAL_CONTENT_URI,
                    "_data=?", new String[]{wav.getAbsolutePath()});
            if (wav.exists() && !wav.delete()) throw new Exception("cleanup");
            result("Removed silent test fixture rows=" + count);
            stopSelf();
            return;
        }
        result("PASS app " + (fresh ? "write and read" : "read retained file"));
        MediaScannerConnection.scanFile(this, new String[]{wav.getAbsolutePath()},
                new String[]{"audio/x-wav"}, new MediaScannerConnection.OnScanCompletedListener() {
            public void onScanCompleted(String path, Uri uri) {
                Cursor c = uri == null ? null : getContentResolver().query(uri,
                        new String[]{"_size"}, null, null, null);
                boolean ok = c != null && c.moveToFirst() && c.getLong(0) == 16044;
                if (c != null) c.close();
                result(ok ? "PASS MediaStore WAV indexed" : "FAIL MediaStore");
                stopSelf();
            }
        });
    }

    public int onStartCommand(Intent intent, int flags, int startId) {
        try {
            String action = intent.getAction();
            if ("alarm".equals(action)) {
                long due = System.currentTimeMillis() + 10000;
                Intent callback = new Intent(this, Probe.class).setAction("fired").putExtra("due", due);
                ((AlarmManager)getSystemService(ALARM_SERVICE)).setExact(AlarmManager.RTC_WAKEUP, due,
                        PendingIntent.getService(this, 1, callback, PendingIntent.FLAG_UPDATE_CURRENT));
                result("RTC_WAKEUP armed");
                stopSelf();
            } else if ("fired".equals(action)) {
                result("RTC_WAKEUP received offset_ms=" +
                        (System.currentTimeMillis()-intent.getLongExtra("due",0)));
                stopSelf();
            } else if ("media".equals(action)) {
                for (String key : new String[]{"touchscreen", "sensor.accelerometer", "sensor.gyroscope",
                        "sensor.compass", "sensor.light", "sensor.proximity", "wifi", "microphone"})
                    result(key + "=" + getPackageManager().hasSystemFeature("android.hardware." + key));
                checkMedia(false);
            } else if ("cleanup".equals(action)) {
                checkMedia(true);
            } else stopSelf();
        } catch (Exception e) { result("FAIL " + e.getClass().getName()); stopSelf(); }
        return START_NOT_STICKY;
    }
}
