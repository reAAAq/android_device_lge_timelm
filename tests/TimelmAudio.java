// SPDX-License-Identifier: Apache-2.0
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import android.os.SystemClock;

/** Send only zero samples. Confirm hardware progress separately in procfs. */
public final class TimelmAudio {
    private static void play(int rate) {
        int format = AudioFormat.ENCODING_PCM_16BIT;
        int channels = AudioFormat.CHANNEL_OUT_STEREO;
        int min = AudioTrack.getMinBufferSize(rate, channels, format);
        if (min <= 0) throw new IllegalStateException("Bad buffer size " + min);
        AudioTrack track = new AudioTrack(AudioManager.STREAM_MUSIC, rate, channels,
                format, min * 2, AudioTrack.MODE_STREAM);
        try {
            if (track.getState() != AudioTrack.STATE_INITIALIZED)
                throw new IllegalStateException("AudioTrack initialization failed");
            byte[] silence = new byte[rate / 50 * 4];
            track.play();
            for (int i = 0; i < 100; ++i) {
                int pos = 0;
                while (pos < silence.length) {
                    int n = track.write(silence, pos, silence.length - pos);
                    if (n <= 0) throw new IllegalStateException("AudioTrack write " + n);
                    pos += n;
                }
            }
            long deadline = SystemClock.uptimeMillis() + 1500;
            while (track.getPlaybackHeadPosition() < rate * 2 - rate / 50 &&
                    SystemClock.uptimeMillis() < deadline)
                SystemClock.sleep(20);
            int played = track.getPlaybackHeadPosition();
            System.out.println("AudioTrack rate=" + rate + " frames=" + played);
            if (played < rate * 2 - rate / 50 || played > rate * 2)
                throw new IllegalStateException("Playback head stalled");
            track.stop();
        } finally {
            track.release();
        }
    }

    public static void main(String[] args) {
        int nativeRate = AudioTrack.getNativeOutputSampleRate(AudioManager.STREAM_MUSIC);
        if (nativeRate != 48000) throw new IllegalStateException("Mixer rate " + nativeRate);
        play(48000);
        SystemClock.sleep(4500);
        play(44100);
        System.out.println("PASS CM7 AudioTrack streaming");
        System.exit(0);
    }
}
