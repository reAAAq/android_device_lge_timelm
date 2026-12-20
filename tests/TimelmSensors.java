// SPDX-License-Identifier: Apache-2.0
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Handler;
import android.os.Looper;

/** Verify live API-10 callbacks without writing individual measurements. */
public final class TimelmSensors implements SensorEventListener {
    private static final int[] TYPES = {1, 4, 2, 9, 5, 8};
    private final int[] counts = new int[32];
    private final long[] previous = new long[32];
    private final SensorManager manager = new SensorManager(Looper.myLooper());
    private boolean failed;

    public void onAccuracyChanged(Sensor sensor, int accuracy) {}

    public void onSensorChanged(SensorEvent event) {
        int t = event.sensor.getType();
        if (event.timestamp <= previous[t]) failed = true;
        previous[t] = event.timestamp;
        for (float v : event.values) {
            if (Float.isNaN(v) || Float.isInfinite(v)) failed = true;
        }
        counts[t]++;
    }

    private void run() {
        for (int type : TYPES) {
            Sensor sensor = manager.getDefaultSensor(type);
            if (sensor == null || !manager.registerListener(
                    this, sensor, SensorManager.SENSOR_DELAY_UI)) {
                System.out.println("Registration failed type=" + type);
                failed = true;
            }
        }
        new Handler().postDelayed(new Runnable() {
            public void run() {
                manager.unregisterListener(TimelmSensors.this);
                for (int type : TYPES) {
                    System.out.println("SensorManager type=" + type + " events=" + counts[type]);
                    int minimum = type == 5 || type == 8 ? 1 : 5;
                    if (counts[type] < minimum) failed = true;
                }
                System.out.println(failed ? "FAIL sensor callbacks" : "PASS sensor callbacks");
                System.exit(failed ? 1 : 0);
            }
        }, 5500);
    }

    public static void main(String[] args) {
        Looper.prepare();
        new TimelmSensors().run();
        Looper.loop();
    }
}
