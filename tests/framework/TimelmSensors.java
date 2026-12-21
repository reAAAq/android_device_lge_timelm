// SPDX-License-Identifier: Apache-2.0
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener2;
import android.hardware.SensorManager;
import android.os.Handler;
import android.os.Looper;

/** Verify live API-19 callbacks and per-sensor flush completion without writing individual measurements. */
public final class TimelmSensors implements SensorEventListener2 {
    private static final int[] TYPES = {1, 4, 2, 9, 5, 8};
    private final int[] flushed = new int[32];
    private final int[] initialFlushes = new int[32];
    private final int[] counts = new int[32];
    private final long[] previous = new long[32];
    private final SensorManager manager = new android.hardware.SystemSensorManager(android.app.ActivityThread.systemMain().getSystemContext(), Looper.myLooper());
    private boolean failed;
    private int gyroOutliers, firstOutlier;
    private float gyroPeak;
    private final double[][] mean = new double[32][3];
    private final double[] scatter = new double[32];

    private double magnitude(int type) {
        double sum = 0;
        for (double axis : mean[type]) sum += axis * axis;
        return Math.sqrt(sum);
    }

    private double noise(int type) {
        return Math.sqrt(scatter[type] / counts[type]);
    }

    public void onFlushCompleted(Sensor sensor) {
        ++flushed[sensor.getType()];
    }

    public void onAccuracyChanged(Sensor sensor, int accuracy) {}

    public void onSensorChanged(SensorEvent event) {
        int t = event.sensor.getType();
        if (event.timestamp <= previous[t]) failed = true;
        previous[t] = event.timestamp;
        for (float v : event.values) {
            if (Float.isNaN(v) || Float.isInfinite(v)) failed = true;
        }
        if (t == Sensor.TYPE_GYROSCOPE) {
            for (float v : event.values) gyroPeak = Math.max(gyroPeak, Math.abs(v));
            for (float v : event.values) {
                if (Math.abs(v) > event.sensor.getMaximumRange()) {
                    if (gyroOutliers++ == 0) firstOutlier = counts[t] + 1;
                    break;
                }
            }
        }
        ++counts[t];
        int axes = t == 5 || t == 8 ? 1 : 3;
        for (int i = 0; i < axes; ++i) {
            double delta = event.values[i] - mean[t][i];
            mean[t][i] += delta / counts[t];
            scatter[t] += delta * (event.values[i] - mean[t][i]);
        }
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
                // KitKat can flush a shared sensor when this client registers.
                // Count only completions after this probe's own flush request.
                System.arraycopy(flushed, 0, initialFlushes, 0, flushed.length);
                if (!manager.flush(TimelmSensors.this)) failed = true;
            }
        }, 2000);
        new Handler().postDelayed(new Runnable() {
            public void run() {
                manager.unregisterListener(TimelmSensors.this);
                for (int type : TYPES) {
                    int requested = flushed[type] - initialFlushes[type];
                    System.out.println("SensorManager type=" + type + " events=" + counts[type]
                            + " initialFlush=" + initialFlushes[type] + " flush=" + requested);
                    int minimum = type == 5 || type == 8 ? 1 : 5;
                    if (counts[type] < minimum || requested != 1) failed = true;
                    else System.out.println("Summary type=" + type + " magnitude=" +
                            magnitude(type) + " rmsDeviation=" + noise(type));
                }
                System.out.println("Gyro peak=" + gyroPeak + " outsideRange=" + gyroOutliers
                        + " firstOutside=" + firstOutlier);
                if (gyroOutliers != 0) failed = true;
                if (!failed) {
                    // Screening thresholds only, never persist a bias from one pose.
                    boolean quiet = noise(1) < 0.15 && noise(4) < 0.02;
                    boolean plausible = Math.abs(magnitude(1) - 9.80665) < 0.4
                            && Math.abs(magnitude(9) - 9.80665) < 0.4 && magnitude(4) < 0.05;
                    System.out.println("Stationary=" + quiet + " inertialRange=" + plausible);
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
