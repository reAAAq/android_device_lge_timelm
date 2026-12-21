// SPDX-License-Identifier: Apache-2.0
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.AudioTrack;
import android.media.MediaRecorder;
import java.util.Arrays;

/** Opt-in, one short stereo chirp via AudioFlinger. Never store microphone PCM. */
public final class TimelmLoopback {
    private static final int RATE = 48000, FRAME = RATE / 50;
    private static final int FORMAT = AudioFormat.ENCODING_PCM_16BIT;

    private static short[] stimulus() {
        short[] data = new short[RATE * 2];
        for (int c = 0; c < 2; c++) {
            int length = 16 * FRAME;
            for (int i = 0; i < length; i++) {
                double window = Math.min(480, Math.min(i, length - 1 - i)) / 480.0;
                double x = 2 * Math.PI * (c == 0 ? 1000 : 1500) * i / RATE;
                data[(i + (4 + 20 * c) * FRAME) * 2 + c] = (short)(1500 * window * Math.sin(x));
            }
        }
        return data;
    }

    private static double amplitude(short[] samples, int period) {
        double a = 0, b = 0;
        for (int i = 0; i < period; i++) {
            int sum = 0;
            for (int j = i; j < samples.length; j += period) sum += samples[j];
            double x = 2 * Math.PI * i / period;
            a += sum * Math.cos(x);
            b += sum * Math.sin(x);
        }
        return Math.sqrt(a*a + b*b) * 2 / samples.length;
    }

    public static void main(String[] args) {
        if (args.length != 1 || !"acoustic".equals(args[0]))
            throw new IllegalArgumentException("Specify acoustic to play and sample briefly");
        int input = AudioFormat.CHANNEL_IN_MONO;
        int min = AudioRecord.getMinBufferSize(RATE, input, FORMAT);
        if (min <= 0) throw new IllegalStateException("Input buffer " + min);
        AudioRecord mic = new AudioRecord(MediaRecorder.AudioSource.MIC, RATE, input,
                FORMAT, Math.max(12 * FRAME, min * 3));
        AudioTrack speaker = null;
        short[] samples = new short[FRAME];
        int played = 0, peak = 0;
        double[] base = new double[2], level = new double[2];
        int[] hits = new int[2], first = {-1,-1};
        try {
            short[] wave = stimulus();
            speaker = new AudioTrack(AudioManager.STREAM_MUSIC, RATE,
                    AudioFormat.CHANNEL_OUT_STEREO, FORMAT, wave.length * 2, AudioTrack.MODE_STATIC);
            if (speaker.write(wave, 0, wave.length) != wave.length)
                throw new IllegalStateException("Short tone write");
            mic.startRecording();
            for (int frame = 0; frame < 100; frame++) {
                if (frame == 20) speaker.play();
                for (int i = 0; i < FRAME;) {
                    int n = mic.read(samples, i, FRAME - i);
                    if (n <= 0) throw new IllegalStateException("Input read " + n);
                    i += n;
                }
                for (short s : samples) peak = Math.max(peak, Math.abs((int)s));
                for (int c = 0; c < 2; c++) {
                    double a = amplitude(samples, c == 0 ? 48 : 32);
                    if (frame < 20) base[c] = Math.max(base[c], a);
                    else {
                        level[c] = Math.max(level[c], a);
                        if (a > Math.max(3, 4 * base[c])) {
                            if (hits[c]++ == 0) first[c] = frame;
                        }
                    }
                }
                Arrays.fill(samples, (short)0);
            }
            played = speaker.getPlaybackHeadPosition();
        } finally {
            Arrays.fill(samples, (short)0);
            mic.release();
            if (speaker != null) speaker.release();
        }
        System.out.println("Loopback minBytes=" + min + " recorded=96000 peak=" + peak
                + " played=" + played);
        for (int i = 0; i < 2; i++)
            System.out.println("Channel=" + i + " base=" + base[i] + " level=" + level[i]
                    + " hits=" + hits[i] + " first=" + first[i]);
        boolean ok = played == RATE && hits[0] >= 6 && hits[1] >= 6
                && first[1] - first[0] >= 13 && first[1] - first[0] <= 27;
        System.out.println(ok ? "PASS acoustic loopback" : "INCONCLUSIVE acoustic loopback");
        if (!ok) throw new IllegalStateException("Insufficient acoustic separation");
    }
}
