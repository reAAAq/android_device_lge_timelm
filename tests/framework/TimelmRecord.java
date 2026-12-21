// SPDX-License-Identifier: Apache-2.0
import android.media.CamcorderProfile;
import android.media.MediaExtractor;
import android.media.MediaFormat;
import android.media.MediaRecorder;
import android.os.SystemClock;
import java.io.File;

/** Three second recording test. Unlink the recording before the first frame. */
public final class TimelmRecord {
    public static void main(String[] args) throws Exception {
        if (args.length != 1 || !"--camera-and-mic".equals(args[0]))
            throw new IllegalArgumentException("Requires explicit camera and microphone selection");
        File clip = File.createTempFile("timelm-", ".mp4", new File("/data/local/tmp"));
        java.io.RandomAccessFile file = new java.io.RandomAccessFile(clip, "rw");
        try {
            if (!clip.delete()) throw new Exception("Unable to unlink recording");
            MediaRecorder recorder = new MediaRecorder();
            try {
                recorder.setAudioSource(MediaRecorder.AudioSource.MIC);
                recorder.setVideoSource(MediaRecorder.VideoSource.CAMERA);
                recorder.setProfile(CamcorderProfile.get(0, CamcorderProfile.QUALITY_VGA));
                recorder.setOutputFile(file.getFD());
                recorder.prepare();
                recorder.start();
                SystemClock.sleep(3000);
                recorder.stop();
            } finally {
                recorder.release();
            }
            MediaExtractor reader = new MediaExtractor();
            try {
                file.seek(0);
                reader.setDataSource(file.getFD(), 0, file.length());
                boolean video = false, audio = false;
                for (int i=0; i<reader.getTrackCount(); ++i) {
                    MediaFormat format = reader.getTrackFormat(i);
                    String mime = format.getString(MediaFormat.KEY_MIME);
                    long duration = format.getLong(MediaFormat.KEY_DURATION);
                    int samples = 0;
                    reader.selectTrack(i);
                    reader.seekTo(0, MediaExtractor.SEEK_TO_CLOSEST_SYNC);
                    while (reader.getSampleTrackIndex() >= 0) {
                        samples++;
                        if (!reader.advance()) break;
                    }
                    reader.unselectTrack(i);
                    System.out.println(mime + " durationUs=" + duration + " samples=" + samples);
                    if (duration<2000000 || duration>5500000) throw new Exception("Duration");
                    if ("video/avc".equals(mime) && samples>=45 &&
                        format.getInteger(MediaFormat.KEY_WIDTH)==640 &&
                        format.getInteger(MediaFormat.KEY_HEIGHT)==480) video=true;
                    if ("audio/mp4a-latm".equals(mime) && samples>=60) audio=true;
                }
                if (!video || !audio) throw new Exception("Incomplete capture");
                System.out.println("PASS MediaRecorder AVC and AAC");
            } finally {
                reader.release();
            }
        } finally {
            file.close();
            if (clip.exists()) clip.delete();
        }
    }
}
