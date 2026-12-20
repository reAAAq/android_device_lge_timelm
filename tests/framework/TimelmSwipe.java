// SPDX-License-Identifier: Apache-2.0
import android.hardware.input.InputManager;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.MotionEvent;

/** API 17 input swipe reports ACTION_UP at the start. End this drag at its destination. */
public final class TimelmSwipe {
    public static void main(String[] args) {
        if (args.length != 4) throw new IllegalArgumentException("x1 y1 x2 y2");
        float x = Integer.parseInt(args[0]), y = Integer.parseInt(args[1]);
        float dx = Integer.parseInt(args[2]) - x, dy = Integer.parseInt(args[3]) - y;
        long start = SystemClock.uptimeMillis();
        long last = start;
        long longest = 0;
        for (int i = 0; i <= 16; ++i) {
            long delay = start + i * 16 - SystemClock.uptimeMillis();
            if (delay > 0) SystemClock.sleep(delay);
            long now = SystemClock.uptimeMillis();
            longest = Math.max(longest, now - last);
            last = now;
            int action = i == 0 ? MotionEvent.ACTION_DOWN
                    : i == 16 ? MotionEvent.ACTION_UP : MotionEvent.ACTION_MOVE;
            float fraction = Math.min(1f, i / 15f);
            MotionEvent event = MotionEvent.obtain(start, now, action,
                    x + fraction * dx, y + fraction * dy, i == 16 ? 0f : 1f, 1f, 0, 1f, 1f, 0, 0);
            event.setSource(InputDevice.SOURCE_TOUCHSCREEN);
            try {
                if (!InputManager.getInstance().injectInputEvent(event,
                        i == 16 ? InputManager.INJECT_INPUT_EVENT_MODE_WAIT_FOR_FINISH
                                : InputManager.INJECT_INPUT_EVENT_MODE_WAIT_FOR_RESULT))
                    throw new IllegalStateException("motion rejected");
            } finally {
                event.recycle();
            }
        }
        System.out.println("input duration_ms=" + (last - start) + " max_gap_ms=" + longest);
    }
}
