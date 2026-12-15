// WWE SmackDown vs. Raw 2011 - the Movie Maker's .mp4 writer on the phone: H.264 through MediaCodec + MediaMuxer, at
// the PC launcher's bitrate (movie_maker.c mp4_open). The game plays it as an HD movie (src/hd_movies.cpp); the .bik
// the maker wrote before keeps pictures nearly raw: 2 - 3 MB a second, hundreds of MB for a 3 minute movie (report
// b38631), where this is about 11 MB a minute.

package io.github.kaikoclanworth1.svr2011;

import android.graphics.Bitmap;
import android.media.Image;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaFormat;
import android.media.MediaMetadataRetriever;
import android.media.MediaMuxer;

import java.io.File;
import java.nio.ByteBuffer;

final class Mp4Writer {
    // The phone can't make the file (no encoder, or it failed): the maker writes the .bik then.
    static final class Failed extends Exception {
        Failed(String m, Throwable cause) { super(m, cause); }
    }

    static final int BITRATE = 1500000;  // (320 x 320: the PC launcher's)
    private static final long kWaitUs = 10000;
    private static final int kMaxWaits = 1000;  // (10 s without an answer: given up)

    private final int w_, h_, fps_;
    private MediaCodec codec_;
    private MediaMuxer muxer_;
    private int track_ = -1;
    private final MediaCodec.BufferInfo info_ = new MediaCodec.BufferInfo();

    Mp4Writer(File file, int w, int h, int fps) throws Failed {
        w_ = w;
        h_ = h;
        fps_ = fps;
        try {
            MediaFormat f = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, w, h);
            f.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible);
            f.setInteger(MediaFormat.KEY_BIT_RATE, BITRATE);
            f.setInteger(MediaFormat.KEY_FRAME_RATE, fps);
            f.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1);
            codec_ = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC);
            codec_.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE);
            codec_.start();
            muxer_ = new MediaMuxer(file.getPath(), MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4);
        } catch (Exception e) {
            close();
            throw new Failed("no H.264 encoder", e);
        }
    }

    private long time(int i) { return i * 1000000L / fps_; }

    // Frame i (B, G, R, A; w x h).
    void frame(byte[] bgra, int i) throws Failed {
        try {
            int in = input();
            int size = codec_.getInputBuffer(in).capacity();
            Image im = codec_.getInputImage(in);  // (the planes wherever this encoder has them)
            if (im == null) throw new IllegalStateException("no input picture");
            Image.Plane[] p = im.getPlanes();
            toYuv(bgra, w_, h_, p[0].getBuffer(), p[0].getRowStride(), p[0].getPixelStride(),
                p[1].getBuffer(), p[1].getRowStride(), p[1].getPixelStride(),
                p[2].getBuffer(), p[2].getRowStride(), p[2].getPixelStride());
            codec_.queueInputBuffer(in, 0, size, time(i), 0);
            drain(false);
        } catch (Exception e) {
            throw new Failed("the encoder failed at frame " + i, e);
        }
    }

    // The rest of the file; `frames` were written.
    void finish(int frames) throws Failed {
        try {
            codec_.queueInputBuffer(input(), 0, 0, time(frames), MediaCodec.BUFFER_FLAG_END_OF_STREAM);
            drain(true);
            if (track_ < 0) throw new IllegalStateException("no video came out");
            muxer_.stop();
        } catch (Exception e) {
            throw new Failed("the encoder didn't finish", e);
        }
    }

    void close() {
        if (codec_ != null) codec_.release();
        codec_ = null;
        if (muxer_ != null) {
            try {
                muxer_.release();
            } catch (Exception ignored) {  // (stopped half way: the file is dropped)
            }
        }
        muxer_ = null;
    }

    private int input() {
        for (int waits = 0; waits < kMaxWaits; waits++) {
            int in = codec_.dequeueInputBuffer(kWaitUs);
            if (in >= 0) return in;
            drain(false);
        }
        throw new IllegalStateException("the encoder takes no more pictures");
    }

    // What the encoder has ready, into the file; `end`: until its last picture.
    private void drain(boolean end) {
        int waits = 0;
        while (true) {
            int out = codec_.dequeueOutputBuffer(info_, end ? kWaitUs : 0);
            if (out == MediaCodec.INFO_TRY_AGAIN_LATER) {
                if (!end) return;
                if (++waits > kMaxWaits) throw new IllegalStateException("no end from the encoder");
                continue;
            }
            waits = 0;
            if (out == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                track_ = muxer_.addTrack(codec_.getOutputFormat());
                muxer_.start();
                continue;
            }
            if (out < 0) continue;
            if (info_.size > 0 && track_ >= 0 && (info_.flags & MediaCodec.BUFFER_FLAG_CODEC_CONFIG) == 0) {
                muxer_.writeSampleData(track_, codec_.getOutputBuffer(out), info_);
            }
            codec_.releaseOutputBuffer(out, false);
            if ((info_.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) return;
        }
    }

    // The file reads back at its size and length (within 0.3 s or 2 %, as the PC's movie_shrink) and a picture decodes.
    static boolean check(File file, int w, int h, int frames, int fps) {
        MediaMetadataRetriever m = new MediaMetadataRetriever();
        try {
            m.setDataSource(file.getPath());
            String d = m.extractMetadata(MediaMetadataRetriever.METADATA_KEY_DURATION);
            long want = frames * 1000L / fps;
            if (d == null || Math.abs(Long.parseLong(d) - want) > Math.max(300, want / 50)) return false;
            Bitmap b = m.getFrameAtTime(0, MediaMetadataRetriever.OPTION_CLOSEST);
            boolean ok = b != null && b.getWidth() == w && b.getHeight() == h;
            if (b != null) b.recycle();
            return ok;
        } catch (Exception e) {
            return false;
        } finally {
            try {
                m.release();
            } catch (Exception ignored) {
            }
        }
    }

    // BGRA -> Y, U, V planes (U and V at half size), BT.601 studio range, as movie_maker.c mp4_frame. Plain Java: the
    // PC JVM tests it.
    static void toYuv(byte[] bgra, int w, int h, ByteBuffer y, int yRow, int yPix, ByteBuffer u, int uRow, int uPix,
                      ByteBuffer v, int vRow, int vPix) {
        for (int j = 0; j < h; j++) {
            for (int i = 0; i < w; i++) {
                int s = (j * w + i) * 4;
                int b = bgra[s] & 0xFF, g = bgra[s + 1] & 0xFF, r = bgra[s + 2] & 0xFF;
                y.put(j * yRow + i * yPix, (byte) (((66 * r + 129 * g + 25 * b + 128) >> 8) + 16));
            }
        }
        for (int j = 0; j + 1 < h; j += 2) {
            for (int i = 0; i + 1 < w; i += 2) {
                int b = 0, g = 0, r = 0;
                for (int k = 0; k < 4; k++) {
                    int s = ((j + k / 2) * w + i + k % 2) * 4;
                    b += bgra[s] & 0xFF;
                    g += bgra[s + 1] & 0xFF;
                    r += bgra[s + 2] & 0xFF;
                }
                b /= 4;
                g /= 4;
                r /= 4;
                u.put(j / 2 * uRow + i / 2 * uPix, (byte) (((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128));
                v.put(j / 2 * vRow + i / 2 * vPix, (byte) (((112 * r - 94 * g - 18 * b + 128) >> 8) + 128));
            }
        }
    }
}
