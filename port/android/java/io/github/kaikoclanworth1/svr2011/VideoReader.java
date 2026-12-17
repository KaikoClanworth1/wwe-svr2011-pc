// WWE SmackDown vs. Raw 2011 - a video's pictures in order for the Movie Maker (MovieMaker.java): MediaExtractor +
// MediaCodec, each picture by its own time. MediaMetadataRetriever's getFrameAtTime gives only the key frames of a
// .webm / .mkv without an index (2.2.8: a new picture every 4 s), and getFrameAtIndex knows no times (a recording
// whose frames aren't evenly spaced ran too fast and too slow).

package io.github.kaikoclanworth1.svr2011;

import android.graphics.ImageFormat;
import android.graphics.Rect;
import android.media.Image;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaExtractor;
import android.media.MediaFormat;

import java.nio.ByteBuffer;

final class VideoReader {
    private static final long kWaitUs = 10000;
    private static final long kRounding = 4000;  // (.webm / .mkv times are whole milliseconds: 67 for 66.667)
    private static final int kMaxWaits = 500;  // (5 s without an answer: given up)

    final int w, h;       // the pictures' size (the retriever's: turned upright, scaled down)
    final byte[] bgra;    // the picture at the last at() (B, G, R, A)
    private final String path_;
    private final boolean content_;
    private int turn_;
    private MediaExtractor extractor_;
    private MediaCodec codec_;
    private MediaFormat format_;
    private boolean inputDone_, outputDone_;
    private final MediaCodec.BufferInfo info_ = new MediaCodec.BufferInfo();
    // Two decoded pictures held: the one to show, and the one after it (its time says how long the first stays).
    private int held_ = -1, next_ = -1;
    private long heldTime_, nextTime_, first_;  // (times from the first picture's: a fragmented .mp4 starts later than 0)
    private boolean drawn_;  // (held_ is in bgra)
    private byte[] y_ = new byte[0], u_ = new byte[0], v_ = new byte[0];

    VideoReader(String path, boolean content, int w, int h) throws Exception {
        path_ = path;
        content_ = content;
        this.w = w;
        this.h = h;
        bgra = new byte[w * h * 4];
        start();
    }

    private void start() throws Exception {
        try {
            extractor_ = new MediaExtractor();
            if (content_) extractor_.setDataSource(MovieMaker.ctx, android.net.Uri.parse(path_), null);
            else extractor_.setDataSource(path_);
            MediaFormat f = null;
            for (int i = 0; i < extractor_.getTrackCount() && f == null; i++) {
                MediaFormat t = extractor_.getTrackFormat(i);
                String mime = t.getString(MediaFormat.KEY_MIME);
                if (mime == null || !mime.startsWith("video/")) continue;
                extractor_.selectTrack(i);
                f = t;
            }
            if (f == null) throw new IllegalStateException("no video track");
            turn_ = f.containsKey(MediaFormat.KEY_ROTATION) ? f.getInteger(MediaFormat.KEY_ROTATION) : 0;
            f.setInteger(MediaFormat.KEY_ROTATION, 0);  // (turned in draw())
            f.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible);
            codec_ = MediaCodec.createDecoderByType(f.getString(MediaFormat.KEY_MIME));
            codec_.configure(f, null, null, 0);
            codec_.start();
            format_ = null;
            inputDone_ = outputDone_ = drawn_ = false;
            held_ = next_ = -1;
        } catch (Exception e) {
            close();
            throw e;
        }
    }

    void close() {
        if (codec_ != null) codec_.release();
        codec_ = null;
        if (extractor_ != null) extractor_.release();
        extractor_ = null;
    }

    // Brings bgra to the picture shown at time t (microseconds): the last one not after it - before the first picture
    // the first, after the last one that. Throws where the video can't be read this way.
    void at(long t) throws Exception {
        if (held_ >= 0 && t < shown_ && t + kRounding < heldTime_) {  // (back: a strip starting again)
            close();
            start();
        }
        shown_ = t;
        if (held_ < 0) {
            held_ = take();
            first_ = info_.presentationTimeUs;
            heldTime_ = 0;
            drawn_ = false;
            if (held_ < 0) throw new IllegalStateException("no pictures");
        }
        while (true) {
            if (next_ < 0) {
                next_ = take();
                nextTime_ = info_.presentationTimeUs - first_;
            }
            if (next_ < 0 || nextTime_ > t + kRounding) break;
            codec_.releaseOutputBuffer(held_, false);
            held_ = next_;
            heldTime_ = nextTime_;
            next_ = -1;
            drawn_ = false;
        }
        if (drawn_) return;
        Image im = codec_.getOutputImage(held_);
        if (im == null || im.getFormat() != ImageFormat.YUV_420_888) throw new IllegalStateException("no 8-bit picture");
        draw(im);
        im.close();
        drawn_ = true;
    }
    private long shown_;

    // The next decoded picture (its time in info_); -1: the video has ended.
    private int take() {
        for (int waits = 0; !outputDone_; ) {
            boolean fed = false;
            if (!inputDone_) {
                int in = codec_.dequeueInputBuffer(0);
                if (in >= 0) {
                    ByteBuffer b = codec_.getInputBuffer(in);
                    int n = extractor_.readSampleData(b, 0);
                    if (n < 0) {
                        codec_.queueInputBuffer(in, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM);
                        inputDone_ = true;
                    } else {
                        codec_.queueInputBuffer(in, 0, n, extractor_.getSampleTime(), 0);
                        extractor_.advance();
                    }
                    fed = true;
                }
            }
            int out = codec_.dequeueOutputBuffer(info_, fed ? 0 : kWaitUs);
            if (out == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                format_ = codec_.getOutputFormat();
            } else if (out >= 0) {
                if ((info_.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) outputDone_ = true;
                if (info_.size > 0) return out;
                codec_.releaseOutputBuffer(out, false);
            } else if (!fed && ++waits > kMaxWaits) {
                throw new IllegalStateException("the decoder stopped answering");
            }
        }
        return -1;
    }

    private static byte[] plane(Image.Plane p, byte[] into) {
        ByteBuffer b = p.getBuffer().duplicate();
        b.rewind();
        int n = b.remaining();
        if (into.length < n) into = new byte[n];
        b.get(into, 0, n);
        return into;
    }

    private static int key(MediaFormat f, String k) {
        try {
            return f != null && f.containsKey(k) ? f.getInteger(k) : 0;
        } catch (Exception e) {
            return 0;
        }
    }

    private static byte clamp(int v) { return (byte) (v < 0 ? 0 : v > 255 ? 255 : v); }

    // The decoder's picture into bgra: cropped, turned upright, scaled to w x h (the mean of up to 2 x 2 pixels).
    private void draw(Image im) {
        Image.Plane[] p = im.getPlanes();
        y_ = plane(p[0], y_);
        u_ = plane(p[1], u_);
        v_ = plane(p[2], v_);
        int yRow = p[0].getRowStride(), yPix = p[0].getPixelStride();
        int uRow = p[1].getRowStride(), uPix = p[1].getPixelStride(), vRow = p[2].getRowStride(), vPix = p[2].getPixelStride();
        Rect c = im.getCropRect();
        int sw = c.width(), sh = c.height();
        boolean side = turn_ == 90 || turn_ == 270;
        int standard = key(format_, MediaFormat.KEY_COLOR_STANDARD);
        boolean full = key(format_, MediaFormat.KEY_COLOR_RANGE) == MediaFormat.COLOR_RANGE_FULL;
        boolean hd = standard == MediaFormat.COLOR_STANDARD_BT709 || (standard == 0 && Math.min(sw, sh) >= 720);
        double kr = standard == MediaFormat.COLOR_STANDARD_BT2020 ? 0.2627 : hd ? 0.2126 : 0.299;
        double kb = standard == MediaFormat.COLOR_STANDARD_BT2020 ? 0.0593 : hd ? 0.0722 : 0.114;
        double ys = full ? 1 : 255.0 / 219, cs = full ? 1 : 255.0 / 224;
        int ky = (int) Math.round(ys * 65536), off = full ? 0 : 16;
        int rv = (int) Math.round(cs * 2 * (1 - kr) * 65536), bu = (int) Math.round(cs * 2 * (1 - kb) * 65536);
        int gu = (int) Math.round(cs * 2 * (1 - kb) * kb / (1 - kr - kb) * 65536);
        int gv = (int) Math.round(cs * 2 * (1 - kr) * kr / (1 - kr - kb) * 65536);
        int dw = side ? h : w, dh = side ? w : h;  // (the picture before its turn)
        int dx = sw >= dw * 2 ? 1 : 0, dy = sh >= dh * 2 ? 1 : 0;
        for (int j = 0; j < h; j++) {
            for (int i = 0; i < w; i++) {
                int a = turn_ == 90 ? j : turn_ == 180 ? w - 1 - i : turn_ == 270 ? h - 1 - j : i;
                int b = turn_ == 90 ? w - 1 - i : turn_ == 180 ? h - 1 - j : turn_ == 270 ? i : j;
                int x = c.left + (int) ((long) a * sw / dw), y = c.top + (int) ((long) b * sh / dh);
                int o = y * yRow + x * yPix, l = y_[o] & 0xFF;
                if (dx + dy > 0) {
                    int ox = dx * yPix, oy = dy * yRow;
                    l = (l + (y_[o + ox] & 0xFF) + (y_[o + oy] & 0xFF) + (y_[o + ox + oy] & 0xFF) + 2) >> 2;
                }
                int cb = (u_[(y >> 1) * uRow + (x >> 1) * uPix] & 0xFF) - 128;
                int cr = (v_[(y >> 1) * vRow + (x >> 1) * vPix] & 0xFF) - 128;
                int lum = (l - off) * ky + 32768, d = (j * w + i) * 4;
                bgra[d] = clamp((lum + bu * cb) >> 16);
                bgra[d + 1] = clamp((lum - gu * cb - gv * cr) >> 16);
                bgra[d + 2] = clamp((lum + rv * cr) >> 16);
                bgra[d + 3] = (byte) 255;
            }
        }
    }
}
