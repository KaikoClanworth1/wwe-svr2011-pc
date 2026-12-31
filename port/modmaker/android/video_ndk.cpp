// The Mod Maker on Android: video_mf.h (a video's pictures at any time, for the titantron previews) with Android's
// own decoders - AMediaExtractor and AMediaCodec, pictures taken as bytes. What the game's own Android code learnt
// is kept (src/hd_movies.cpp): no surface into an image reader (a Galaxy Z Fold7 gave no picture at all that way),
// semi-planar asked for first, then planar, then "flexible"; the codec's own stride, slice height and crop; a codec
// deleted and made anew after a refused configure. Phone videos are often stored turned: the turn is applied here.
#include "../video_mf.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>

#include "../app.h"

namespace mm {
namespace video_mf {

namespace {
const int kSemiPlanar = 21, kPlanar = 19, kFlexible = 0x7F420888;
bool IsSemiPlanar(int c) { return c == 21 || c == 39 || c == 0x7FA30C04; }  // (the last: Qualcomm's NV12)
bool IsPlanar(int c) { return c == 19 || c == 20; }
}  // namespace

struct Reader::Impl {
  int fd = -1;
  AMediaExtractor* ex = nullptr;
  AMediaCodec* codec = nullptr;
  int asked = 0;                      // the colour layout asked for
  int color = 0, stride = 0, slice = 0;
  int crop_x = 0, crop_y = 0, pw = 0, ph = 0;  // the picture inside the buffer (before turning)
  int turn = 0;                       // 0 / 90 / 180 / 270, clockwise, to show it upright
  bool bt709 = false, full_range = false;
  bool layout_read = false;
  int64_t first = -1;                 // the first frame's time (a fragmented .mp4 starts later than 0)
  int64_t frame = 33333;              // a frame's duration, microseconds
  int64_t shown = -1, next = 0;       // the time of the frame handed out; where reading stands
  bool in_done = false, out_done = false;

  ~Impl() {
    if (codec) AMediaCodec_stop(codec), AMediaCodec_delete(codec);
    if (ex) AMediaExtractor_delete(ex);
    if (fd >= 0) close(fd);
  }

  void ReadLayout(AMediaFormat* f) {
    int32_t v = 0, l = 0, t = 0, r = 0, b = 0;
    if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, &v)) color = v == kFlexible ? asked : v;
    stride = AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_STRIDE, &v) && v > 0 ? v : 0;
    slice = AMediaFormat_getInt32(f, "slice-height", &v) && v > 0 ? v : 0;
    int w = 0, h = 0;
    if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_WIDTH, &v)) w = v;
    if (AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_HEIGHT, &v)) h = v;
    stride = std::max(stride, w), slice = std::max(slice, h);
    crop_x = crop_y = 0, pw = w, ph = h;
    // (the crop's right and bottom are the last pixel, not one past it)
    if (AMediaFormat_getRect(f, AMEDIAFORMAT_KEY_DISPLAY_CROP, &l, &t, &r, &b) && r >= l && b >= t && r < stride && b < slice)
      crop_x = l & ~1, crop_y = t & ~1, pw = r - l + 1, ph = b - t + 1;
    if (AMediaFormat_getInt32(f, "color-standard", &v)) bt709 = v == 1;
    else bt709 = std::min(pw, ph) >= 720;
    full_range = AMediaFormat_getInt32(f, "color-range", &v) && v == 1;
    layout_read = pw > 0 && ph > 0;
  }

  // The decoder's picture as BGRA rows, upright (w x h after the turn). False for a picture too short or of a
  // layout this file doesn't know.
  bool Convert(const uint8_t* p, size_t size, int out_w, int out_h, std::vector<uint8_t>& bgra) const {
    const bool semi = IsSemiPlanar(color), planar = IsPlanar(color);
    if ((!semi && !planar) || pw <= 0 || ph <= 0) return false;
    const size_t y_size = size_t(stride) * size_t(slice);
    const int cs = semi ? stride : stride / 2;
    const size_t last = semi ? y_size + size_t(crop_y / 2 + (ph + 1) / 2 - 1) * size_t(cs) + size_t(crop_x) + size_t(((pw + 1) / 2) * 2) - 1
                             : y_size + size_t(cs) * size_t(slice / 2) + size_t(crop_y / 2 + (ph + 1) / 2 - 1) * size_t(cs) + size_t(crop_x / 2 + (pw + 1) / 2) - 1;
    if (last >= size) return false;
    const uint8_t* u_plane = p + y_size;
    const uint8_t* v_plane = planar ? u_plane + size_t(cs) * size_t(slice / 2) : nullptr;
    bgra.resize(size_t(out_w) * size_t(out_h) * 4);
    // (BT.601 or BT.709, limited or full range)
    const float ys = full_range ? 1.0f : 255.0f / 219.0f, yo = full_range ? 0.0f : 16.0f, cscale = full_range ? 1.0f : 255.0f / 224.0f;
    const float rv = (bt709 ? 1.5748f : 1.402f) * cscale, gu = (bt709 ? 0.1873f : 0.344136f) * cscale, gv = (bt709 ? 0.4681f : 0.714136f) * cscale,
                bu = (bt709 ? 1.8556f : 1.772f) * cscale;
    for (int y = 0; y < ph; ++y) {
      const uint8_t* yr = p + size_t(crop_y + y) * size_t(stride) + size_t(crop_x);
      const size_t crow = size_t(crop_y / 2 + y / 2) * size_t(cs);
      for (int x = 0; x < pw; ++x) {
        int U, V;
        if (semi) {
          const uint8_t* c = u_plane + crow + size_t(crop_x) + size_t((x / 2) * 2);
          U = c[0], V = c[1];
        } else {
          U = u_plane[crow + size_t(crop_x / 2 + x / 2)], V = v_plane[crow + size_t(crop_x / 2 + x / 2)];
        }
        const float Y = (float(yr[x]) - yo) * ys, cu = float(U) - 128.0f, cv = float(V) - 128.0f;
        const auto clip = [](float f) { return uint8_t(f < 0 ? 0 : f > 255 ? 255 : f + 0.5f); };
        int ox = x, oy = y;  // (where this pixel lands after the turn)
        if (turn == 90) ox = ph - 1 - y, oy = x;
        else if (turn == 180) ox = pw - 1 - x, oy = ph - 1 - y;
        else if (turn == 270) ox = y, oy = pw - 1 - x;
        uint8_t* o = &bgra[(size_t(oy) * size_t(out_w) + size_t(ox)) * 4];
        o[0] = clip(Y + bu * cu), o[1] = clip(Y - gu * cu - gv * cv), o[2] = clip(Y + rv * cv), o[3] = 255;
      }
    }
    return true;
  }
};

Reader::Reader() = default;
Reader::~Reader() = default;

bool Reader::Open(const std::wstring& file, std::string& err) {
  p_ = std::make_unique<Impl>();
  Impl& s = *p_;
  s.fd = open(Utf8(file).c_str(), O_RDONLY | O_CLOEXEC);
  if (s.fd < 0) return err = "the video didn't open", false;
  struct stat st = {};
  fstat(s.fd, &st);
  s.ex = AMediaExtractor_new();
  if (AMediaExtractor_setDataSourceFd(s.ex, s.fd, 0, st.st_size) != AMEDIA_OK) return err = "the video didn't open (a format this phone can't read?)", false;
  AMediaFormat* track = nullptr;
  const char* mime = nullptr;
  for (size_t i = 0; i < AMediaExtractor_getTrackCount(s.ex) && !track; ++i) {
    AMediaFormat* f = AMediaExtractor_getTrackFormat(s.ex, i);
    const char* m = nullptr;
    if (f && AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &m) && m && !std::strncmp(m, "video/", 6)) {
      track = f, mime = m;
      AMediaExtractor_selectTrack(s.ex, i);
    } else if (f) {
      AMediaFormat_delete(f);
    }
  }
  if (!track) return err = "the file has no video", false;
  int32_t v = 0, w = 0, h = 0;
  int64_t d = 0;
  AMediaFormat_getInt32(track, AMEDIAFORMAT_KEY_WIDTH, &w);
  AMediaFormat_getInt32(track, AMEDIAFORMAT_KEY_HEIGHT, &h);
  if (AMediaFormat_getInt64(track, AMEDIAFORMAT_KEY_DURATION, &d) && d > 0) seconds_ = double(d) / 1e6;
  if (AMediaFormat_getInt32(track, AMEDIAFORMAT_KEY_FRAME_RATE, &v) && v > 0) s.frame = 1000000 / v;
  if (AMediaFormat_getInt32(track, "rotation-degrees", &v)) s.turn = ((v % 360) + 360) % 360;
  AMediaFormat_setInt32(track, "rotation-degrees", 0);  // (the turn is done here, on the bytes)
  if (w <= 0 || h <= 0) {
    AMediaFormat_delete(track);
    return err = "the video has no picture size", false;
  }
  // (a refused configure can leave a codec unusable: a new one for each layout asked)
  for (const int want : {kSemiPlanar, kPlanar, kFlexible}) {
    s.codec = AMediaCodec_createDecoderByType(mime);
    if (!s.codec) break;
    AMediaFormat_setInt32(track, AMEDIAFORMAT_KEY_COLOR_FORMAT, want);
    if (AMediaCodec_configure(s.codec, track, nullptr, nullptr, 0) == AMEDIA_OK && AMediaCodec_start(s.codec) == AMEDIA_OK) {
      s.asked = want == kFlexible ? kSemiPlanar : want;
      break;
    }
    AMediaCodec_delete(s.codec);
    s.codec = nullptr;
  }
  AMediaFormat_delete(track);
  if (!s.codec) return err = "this phone has no decoder for the video's format", false;
  s.pw = w, s.ph = h;
  const bool sideways = s.turn == 90 || s.turn == 270;
  w_ = sideways ? h : w, h_ = sideways ? w : h;
  return true;
}

bool Reader::FrameAt(double t, std::vector<uint8_t>& bgra) {
  if (!p_ || !p_->codec || w_ <= 0) return false;
  Impl& s = *p_;
  if (seconds_ > 0) t = std::fmod(t, seconds_);
  const int64_t want = int64_t(t * 1e6);
  if (s.shown >= 0 && want >= s.shown && want < s.shown + s.frame) return false;  // (the same frame)
  if (want < s.shown || want > s.next + 1000000 || s.out_done) {  // (back, more than a second ahead, or past the end: seek)
    AMediaExtractor_seekTo(s.ex, want + (s.first > 0 ? s.first : 0), AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC);
    AMediaCodec_flush(s.codec);
    s.in_done = s.out_done = false;
    s.next = want;
  }
  bool have = false;
  int64_t have_t = -1;
  std::vector<uint8_t> picture;
  for (int idle = 0; idle < 500;) {  // (5 s without an answer: given up)
    if (!s.in_done) {
      const ssize_t i = AMediaCodec_dequeueInputBuffer(s.codec, 2000);
      if (i >= 0) {
        size_t cap = 0;
        uint8_t* in = AMediaCodec_getInputBuffer(s.codec, size_t(i), &cap);
        const ssize_t n = in ? AMediaExtractor_readSampleData(s.ex, in, cap) : -1;
        if (n < 0) {
          AMediaCodec_queueInputBuffer(s.codec, size_t(i), 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
          s.in_done = true;
        } else {
          AMediaCodec_queueInputBuffer(s.codec, size_t(i), 0, size_t(n), uint64_t(AMediaExtractor_getSampleTime(s.ex)), 0);
          AMediaExtractor_advance(s.ex);
        }
      }
    }
    AMediaCodecBufferInfo info;
    const ssize_t o = AMediaCodec_dequeueOutputBuffer(s.codec, &info, 8000);
    if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
      if (AMediaFormat* f = AMediaCodec_getOutputFormat(s.codec)) s.ReadLayout(f), AMediaFormat_delete(f);
      continue;
    }
    if (o < 0) {
      ++idle;
      continue;
    }
    idle = 0;
    if (!s.layout_read)  // (no change was announced before the first picture)
      if (AMediaFormat* f = AMediaCodec_getOutputFormat(s.codec)) s.ReadLayout(f), AMediaFormat_delete(f);
    bool stop = false;
    if (info.size > 0) {
      if (s.first < 0) s.first = info.presentationTimeUs;
      const int64_t ts = info.presentationTimeUs - s.first;
      size_t cap = 0;
      const uint8_t* out = AMediaCodec_getOutputBuffer(s.codec, size_t(o), &cap);
      s.next = ts + s.frame;
      // (only the frame that is wanted, or the last before the end, is turned into BGRA: the ones on the way are dropped)
      if (ts + s.frame + 4000 > want || (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)) {
        if (out && s.Convert(out + info.offset, std::min(cap - size_t(info.offset), size_t(info.size)), w_, h_, picture)) have = true, have_t = ts;
        stop = true;
      }
    }
    if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) s.out_done = true, stop = true;  // (the end: start over next time)
    AMediaCodec_releaseOutputBuffer(s.codec, size_t(o), false);
    if (stop) break;
  }
  if (!have) return false;
  bgra.swap(picture);
  s.shown = have_t;
  return true;
}

}  // namespace video_mf
}  // namespace mm
