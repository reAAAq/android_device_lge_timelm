// SPDX-License-Identifier: Apache-2.0
import android.hardware.Camera;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.media.MediaFormat;
import android.os.SystemClock;
import java.io.DataInputStream;
import java.io.FileInputStream;
import java.nio.ByteBuffer;
import java.util.zip.CRC32;

/** Distinguish the app-visible AVC decoder from direct Venus access. */
public final class TimelmMedia {
    private static int word(DataInputStream in) throws Exception {
        return Integer.reverseBytes(in.readInt());
    }
    private static void decode(String name, DataInputStream in) throws Exception {
        if (in.readInt() != 0x56363059) throw new IllegalArgumentException("V60Y");
        int w = word(in), h = word(in), frames = word(in);
        if (!((w == 1280 && h == 720) || (w == 1920 && h == 1080)) || frames != 120)
            throw new IllegalArgumentException("Use the 720p or 1080p fixture");
        int[] sums = new int[frames];
        byte[] payload = new byte[1024*1024], row = new byte[w];
        MediaCodec codec = MediaCodec.createByCodecName(name);
        try {
            codec.configure(MediaFormat.createVideoFormat("video/avc", w, h), null, null, 0);
            codec.start();
            ByteBuffer[] inputs = codec.getInputBuffers(), outputs = codec.getOutputBuffers();
            MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
            int sent = 0, done = 0;
            long start = SystemClock.elapsedRealtime();
            while (SystemClock.elapsedRealtime() - start < 45000 && done < frames) {
                int i = sent <= frames ? codec.dequeueInputBuffer(10000) : -1;
                if (i >= 0) {
                    int size = 0;
                    if (sent < frames) {
                        size = word(in);
                        sums[sent] = word(in);
                        word(in); // The V4L2 probe separately verifies interleaved chroma.
                        if (size <= 0 || size > payload.length) throw new IllegalArgumentException();
                        in.readFully(payload, 0, size);
                        inputs[i].clear();
                        inputs[i].put(payload, 0, size);
                    }
                    codec.queueInputBuffer(i, 0, size, sent * 1000000L / 30,
                            sent == frames ? MediaCodec.BUFFER_FLAG_END_OF_STREAM : 0);
                    sent++;
                }
                int o = codec.dequeueOutputBuffer(info, 10000);
                if (o == MediaCodec.INFO_OUTPUT_BUFFERS_CHANGED) outputs = codec.getOutputBuffers();
                if (o >= 0) {
                    try {
                        if (info.size > 0) {
                            if (info.size < w*h || done >= sent) throw new Exception("Short output");
                            CRC32 crc = new CRC32();
                            ByteBuffer data = outputs[o].duplicate();
                            data.position(info.offset);
                            for (int y = 0; y < h; y++) {
                                data.get(row);
                                crc.update(row);
                            }
                            if ((int)crc.getValue() != sums[done])
                                throw new Exception("Luma mismatch at " + done);
                            done++;
                        }
                    } finally {
                        codec.releaseOutputBuffer(o, false);
                    }
                    if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) break;
                }
            }
            if (done != frames) throw new Exception("Received " + done);
            System.out.println("PASS " + name + " " + h + "p frames=" + done +
                               " elapsed_ms=" + (SystemClock.elapsedRealtime() - start));
        } finally {
            codec.release();
        }
    }

    public static void main(String[] args) throws Exception {
        System.out.println("Camera API count=" + Camera.getNumberOfCameras());
        String first = null;
        for (int i = 0; i < MediaCodecList.getCodecCount(); i++) {
            MediaCodecInfo info = MediaCodecList.getCodecInfoAt(i);
            if (info.isEncoder()) continue;
            for (String type : info.getSupportedTypes()) {
                if ("video/avc".equals(type)) {
                    System.out.println("AVC decoder=" + info.getName());
                    if (first == null) first = info.getName();
                }
            }
        }
        if (first == null) throw new Exception("No AVC decoder registered");
        if (args.length >= 1) {
            DataInputStream in = new DataInputStream(new FileInputStream(args[0]));
            try { decode(args.length > 1 ? args[1] : first, in); } finally { in.close(); }
        }
        System.exit(0);
    }
}
