// The Mod Maker on Android: launcher/movie_maker.h - an entrance movie made from the user's own video or picture
// (the game's titantron layout: the top W x 220/320 is the big screen, the rest the stage strip), written as the
// game's own Bink 1 file by launcher/bink_encode.c, which is the same code on every platform.
//
// launcher/movie_maker.c does this with Media Foundation and WIC. Here the pictures come from the Mod Maker's own
// readers (video_ndk.cpp: Android's decoders; the page's picture reader; launcher/bink_decode.c), and the rules of
// the layout - which part of a picture is its content, how it is fitted, the strip - are movie_maker.c's own,
// carried over function by function (content_box, content_find, pic_draw, draw_top, draw_bottom, compose) so that
// a movie made on a phone is laid out as one made on a PC. An .mp4 is not written here: the .bik is, which the
// game plays everywhere (the Windows code's own way out where it has no H.264 encoder: wrote_bik is set).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../app.h"
#include "../video_mf.h"

extern "C" {
#include "../../launcher/bink_decode.h"
#include "../../launcher/bink_encode.h"
#include "../../launcher/movie_maker.h"
}

namespace {

const int kFps = 30, kTopH = 220;
int TopH(int W) { return W * kTopH / MOVIE_W; }
enum { kPartTop = 0, kPartBottom = 1 };

void SetErr(wchar_t* err, size_t n, const std::string& text) {
  if (!err || !n) return;
  const std::wstring w = mm::Wide(text);
  const size_t k = std::min(w.size(), n - 1);
  std::wmemcpy(err, w.c_str(), k);
  err[k] = 0;
}

struct Pic {
  int kind = 0;  // 0 black, 1 image, 2 video, 3 Bink movie (a part of it)
  int w = 0, h = 0;
  double par = 1.0;
  std::vector<uint8_t> bgra;  // current picture
  std::unique_ptr<mm::video_mf::Reader> video;
  double duration = 0;  // seconds
  int cx = 0, cy = 0, cw = 0, ch = 0;  // the picture without black borders
  BinkReader* bink = nullptr;
  int by = 0;
  std::vector<uint8_t> bink_frame;
  ~Pic() {
    if (bink) bink_close(bink);
  }
};

bool HasExt(const std::wstring& path, std::initializer_list<const char*> exts) {
  const std::string e = mm::Lower(mm::PathStr(std::filesystem::path(path).extension()));
  for (const char* x : exts)
    if (e == x) return true;
  return false;
}

bool BinkNext(Pic& p) {
  if (!bink_next(p.bink)) return false;
  bink_bgra(p.bink, p.bink_frame.data());
  std::memcpy(p.bgra.data(), p.bink_frame.data() + size_t(p.by) * size_t(p.w) * 4, size_t(p.w) * size_t(p.h) * 4);
  return true;
}

// The video at time t (seconds): a video that has ended keeps its last frame, or starts again if `loop`.
void VideoAt(Pic& p, double t, bool loop) {
  if (p.duration > 0 && !loop && t > p.duration - 1.0 / kFps) t = std::max(0.0, p.duration - 1.0 / kFps);
  p.video->FrameAt(t, p.bgra);  // (false = the same frame as before: the picture stays)
}

void Seek(Pic& p, double t, bool loop) {
  if (p.kind == 3) {
    const double ft = double(bink_frame_time(p.bink)) / 1e7;
    const int n = bink_frames(p.bink);
    long long want = ft > 0 ? (long long)(t / ft) : 0;
    if (loop) want %= n;
    else if (want >= n) want = n - 1;
    if (want < bink_position(p.bink) - 1) bink_rewind(p.bink);
    while (bink_position(p.bink) <= want)
      if (!BinkNext(p)) break;
    return;
  }
  if (p.kind == 2) VideoAt(p, t, loop);
}

// (movie_maker.c content_box) The parts of the current picture that are not black. False if it is all dark.
bool ContentBox(const Pic& p, int& x0, int& y0, int& x1, int& y1) {
  const int step = 2;
  x0 = p.w, y0 = p.h, x1 = 0, y1 = 0;
  for (int y = 0; y < p.h; y += step) {
    int n = 0;
    for (int x = 0; x < p.w; x += step) {
      const uint8_t* s = &p.bgra[(size_t(y) * size_t(p.w) + size_t(x)) * 4];
      if (s[0] + s[1] + s[2] > 3 * 32) n++;
    }
    if (n * step * 50 > p.w) {
      if (y < y0) y0 = y;
      if (y + step > y1) y1 = y + step;
    }
  }
  for (int x = 0; x < p.w; x += step) {
    int n = 0;
    for (int y = 0; y < p.h; y += step) {
      const uint8_t* s = &p.bgra[(size_t(y) * size_t(p.w) + size_t(x)) * 4];
      if (s[0] + s[1] + s[2] > 3 * 32) n++;
    }
    if (n * step * 50 > p.h) {
      if (x < x0) x0 = x;
      if (x + step > x1) x1 = x + step;
    }
  }
  return x1 > x0 && y1 > y0;
}

// (movie_maker.c content_find) Black borders that are part of the picture, measured on frames across the video - a
// quartile of each side - and cut off.
void ContentFind(Pic& p) {
  const int kSamples = 24;
  std::vector<int> bx0, by0, bx1, by1;
  const auto take = [&] {
    int a, b, c, d;
    if (ContentBox(p, a, b, c, d)) bx0.push_back(a), by0.push_back(b), bx1.push_back(c), by1.push_back(d);
  };
  p.cx = 0, p.cy = 0, p.cw = p.w, p.ch = p.h;
  if (p.kind == 1) {
    take();
  } else if (p.kind == 2 && p.duration > 0) {
    for (int k = 1; k <= kSamples; k++) {
      std::vector<uint8_t> frame;
      if (p.video->FrameAt(p.duration * k / (kSamples + 2), frame)) p.bgra.swap(frame), take();
    }
    std::fill(p.bgra.begin(), p.bgra.end(), uint8_t(0));  // (back to the start: the first Seek reads from 0)
  } else if (p.kind == 3) {
    const int frames = std::min(bink_frames(p.bink), 600);
    const int every = frames / kSamples > 0 ? frames / kSamples : 1;
    for (int k = 0; k < frames && int(bx0.size()) < kSamples; k++) {
      if (!BinkNext(p)) break;
      if (k % every == every / 2) take();
    }
    bink_rewind(p.bink);
    std::fill(p.bgra.begin(), p.bgra.end(), uint8_t(0));
  }
  const int n = int(bx0.size());
  if (!n) return;
  std::sort(bx0.begin(), bx0.end()), std::sort(by0.begin(), by0.end()), std::sort(bx1.begin(), bx1.end()), std::sort(by1.begin(), by1.end());
  int x0 = bx0[size_t(n / 4)], y0 = by0[size_t(n / 4)], x1 = bx1[size_t(n - 1 - n / 4)], y1 = by1[size_t(n - 1 - n / 4)];
  if (x1 > p.w) x1 = p.w;
  if (y1 > p.h) y1 = p.h;
  // Only clear borders: 1.5% or more of a side, and a real picture left.
  if (x1 - x0 < p.w / 4 || y1 - y0 < p.h / 4) return;
  if (x0 * 1000 < p.w * 15) x0 = 0;
  if ((p.w - x1) * 1000 < p.w * 15) x1 = p.w;
  if (y0 * 1000 < p.h * 15) y0 = 0;
  if ((p.h - y1) * 1000 < p.h * 15) y1 = p.h;
  p.cx = x0, p.cy = y0, p.cw = x1 - x0, p.ch = y1 - y0;
}

bool Open(Pic& p, const wchar_t* path_w, int part, wchar_t* err, size_t errn) {
  if (!path_w || !path_w[0]) return true;  // black
  const std::wstring path = path_w;
  if (HasExt(path, {".bik"})) {
    p.bink = bink_open(path_w, err, errn);
    if (!p.bink) return false;
    const int bw = bink_width(p.bink), bh = bink_height(p.bink);
    p.bink_frame.resize(size_t(bw) * size_t(bh) * 4);
    p.w = bw, p.h = bh, p.par = 1.0, p.by = 0;
    if (bw == bh && (bw == 320 || bw == 640 || bw == 1024)) {  // a titantron movie at any of the sizes: its two parts
      p.by = part == kPartBottom ? TopH(bw) : 0;
      p.h = part == kPartBottom ? bw - TopH(bw) : TopH(bw);
      if (part == kPartTop) p.par = (16.0 / 9.0) * TopH(bw) / bw;
    }
    p.bgra.assign(size_t(p.w) * size_t(p.h) * 4, 0);
    p.duration = double(bink_frame_time(p.bink)) * bink_frames(p.bink) / 1e7;
    p.kind = 3;
  } else if (HasExt(path, {".png", ".jpg", ".jpeg", ".bmp", ".gif", ".tga", ".webp", ".heic", ".heif"})) {
    mm::Image img;
    if (!mm::LoadPicture(path, img) || img.w <= 0 || img.h <= 0) return SetErr(err, errn, "Could not read " + mm::Utf8(path) + " as an image."), false;
    p.w = img.w, p.h = img.h, p.par = 1.0;
    p.bgra.resize(img.rgba.size());
    for (size_t i = 0; i + 3 < img.rgba.size(); i += 4)  // (the page's pictures are RGBA)
      p.bgra[i] = img.rgba[i + 2], p.bgra[i + 1] = img.rgba[i + 1], p.bgra[i + 2] = img.rgba[i], p.bgra[i + 3] = 255;
    p.kind = 1;
  } else {
    std::string why;
    p.video = std::make_unique<mm::video_mf::Reader>();
    if (!p.video->Open(path, why)) return SetErr(err, errn, "Can't read the video " + mm::FileName(path) + ": " + why + "."), false;
    p.w = p.video->Width(), p.h = p.video->Height(), p.par = 1.0;
    p.duration = p.video->Seconds();
    p.bgra.assign(size_t(p.w) * size_t(p.h) * 4, 0);
    p.kind = 2;
  }
  // A superstar's strip is used as it is; anything else loses its black bars.
  if (p.kind == 3 && part == kPartBottom) p.cx = 0, p.cy = 0, p.cw = p.w, p.ch = p.h;
  else ContentFind(p);
  return true;
}

// (movie_maker.c pic_draw) Box-filtered copy of a source rectangle of `p` into a destination rectangle of `dst`.
void Draw(const Pic& p, double sx, double sy, double sw, double sh, uint8_t* dst, int dst_w, int dx, int dy, int dw, int dh) {
  if (p.bgra.empty() || dw <= 0 || dh <= 0) return;
  for (int y = 0; y < dh; y++) {
    const double fy0 = sy + sh * y / dh, fy1 = sy + sh * (y + 1) / dh;
    int iy0 = int(fy0), iy1 = int(fy1 + 0.999);
    if (iy0 < 0) iy0 = 0;
    if (iy1 > p.h) iy1 = p.h;
    if (iy1 <= iy0) iy1 = iy0 + 1;
    for (int x = 0; x < dw; x++) {
      const double fx0 = sx + sw * x / dw, fx1 = sx + sw * (x + 1) / dw;
      int ix0 = int(fx0), ix1 = int(fx1 + 0.999), n = 0;
      unsigned acc[3] = {0, 0, 0};
      uint8_t* o = dst + (size_t(dy + y) * size_t(dst_w) + size_t(dx + x)) * 4;
      if (ix0 < 0) ix0 = 0;
      if (ix1 > p.w) ix1 = p.w;
      if (ix1 <= ix0) ix1 = ix0 + 1;
      for (int j = iy0; j < iy1 && j < p.h; j++)
        for (int i = ix0; i < ix1 && i < p.w; i++) {
          const uint8_t* s = &p.bgra[(size_t(j) * size_t(p.w) + size_t(i)) * 4];
          acc[0] += s[0], acc[1] += s[1], acc[2] += s[2];
          n++;
        }
      if (n) o[0] = uint8_t(acc[0] / unsigned(n)), o[1] = uint8_t(acc[1] / unsigned(n)), o[2] = uint8_t(acc[2] / unsigned(n));
      o[3] = 255;
    }
  }
}

// (movie_maker.c draw_top) The top picture: the big screen, shown at 16:9, stored as W x 220/320.
void DrawTop(const Pic& p, int fit, uint8_t* frame, int W) {
  const double screen = 16.0 / 9.0;
  const int TH = TopH(W);
  int dx = 0, dy = 0, dw = W, dh = TH;
  if (p.bgra.empty()) return;
  double sx = p.cx, sy = p.cy, sw = p.cw, sh = p.ch;
  const double aspect = sw * p.par / sh;
  if (fit == MOVIE_FILL) {
    if (aspect > screen) sw = sh * screen / p.par, sx = p.cx + (p.cw - sw) / 2;
    else sh = sw * p.par / screen, sy = p.cy + (p.ch - sh) / 2;
  } else if (fit == MOVIE_FIT) {
    if (aspect > screen) dh = int(TH * screen / aspect + 0.5), dy = (TH - dh) / 2;
    else dw = int(W * aspect / screen + 0.5), dx = (W - dw) / 2;
  }
  Draw(p, sx, sy, sw, sh, frame, W, dx, dy, dw, dh);
}

// (movie_maker.c draw_bottom) The bottom strip, filled (cropped to its shape).
void DrawBottom(const Pic& p, uint8_t* frame, int W) {
  const int TH = TopH(W), BH = W - TH;
  const double strip = double(W) / BH;
  if (p.bgra.empty()) return;
  double sx = p.cx, sy = p.cy, sw = p.cw, sh = p.ch;
  const double aspect = sw * p.par / sh;
  if (aspect > strip) sw = sh * strip / p.par, sx = p.cx + (p.cw - sw) / 2;
  else sh = sw * p.par / strip, sy = p.cy + (p.ch - sh) / 2;
  Draw(p, sx, sy, sw, sh, frame, W, 0, TH, W, BH);
}

void Compose(Pic& top, Pic& bottom, int fit, double t, uint8_t* frame, int W) {
  for (size_t i = 0; i < size_t(W) * size_t(W); i++) frame[i * 4] = frame[i * 4 + 1] = frame[i * 4 + 2] = 0, frame[i * 4 + 3] = 255;
  Seek(top, t, false);
  Seek(bottom, t, true);
  DrawTop(top, fit, frame, W);
  DrawBottom(bottom, frame, W);
}

}  // namespace

extern "C" int movie_preview(const WCHAR* video, const WCHAR* bottom, int fit, double seconds, uint8_t* bgra, WCHAR* err, size_t errn) {
  Pic top, bot;
  if (!Open(top, video, kPartTop, err, errn)) return 0;
  if (!Open(bot, bottom, kPartBottom, err, errn)) return 0;
  Compose(top, bot, fit, seconds, bgra, MOVIE_W);
  return 1;
}

extern "C" int movie_make(MovieJob* job) {
  const size_t errn = sizeof job->err / sizeof *job->err;
  const int W = job->size ? job->size : MOVIE_W;
  job->err[0] = 0;
  if (W != 320 && W != 640 && W != 1024) return SetErr(job->err, errn, "Movie size must be 320, 640 or 1024."), 0;
  std::wstring out = job->out;
  job->wrote_bik = 0;
  if (out.size() > 4 && mm::Lower(mm::Utf8(out.substr(out.size() - 4))) == ".mp4") {
    // (as the Windows code where it has no H.264 encoder: the game's own .bik - it plays everywhere)
    out = out.substr(0, out.size() - 4) + L".bik";
    if (out.size() + 1 <= sizeof job->out / sizeof *job->out) std::wmemcpy(job->out, out.c_str(), out.size() + 1);
    job->wrote_bik = 1;
  }
  int n = 0;
  bool ok = false;
  const std::string tmp = mm::Utf8(out) + ".part";
  {
    Pic top, bot;
    if (!Open(top, job->video, kPartTop, job->err, errn)) return 0;
    if (top.kind == 0) return SetErr(job->err, errn, "Choose the video."), 0;
    if (!Open(bot, job->bottom, kPartBottom, job->err, errn)) return 0;
    double length = top.kind == 2 || top.kind == 3 ? top.duration : 0;
    // (a video whose file does not say its length: as long as the limit allows, 180 s without one; its last
    // picture stays once it has ended)
    if (top.kind == 2 && length <= 0) length = job->max_seconds > 0 ? job->max_seconds : 180;
    if (length <= 0) length = 10;  // (a picture)
    if (job->max_seconds > 0 && length > job->max_seconds) length = job->max_seconds;
    n = int(length * kFps + 0.9999999);
    if (n < 1) n = 1;
    std::vector<uint8_t> frame(size_t(W) * size_t(W) * 4);
    FILE* f = std::fopen(tmp.c_str(), "wb");
    BinkWriter* w = f ? bink_writer_open_size(f, n, W, W) : nullptr;
    if (!w) {
      if (f) std::fclose(f), std::remove(tmp.c_str());
      return SetErr(job->err, errn, "Could not create the movie file."), 0;
    }
    ok = true;
    for (int i = 0; i < n && ok; i++) {
      if (job->cancel) {
        SetErr(job->err, errn, "Stopped.");
        ok = false;
        break;
      }
      Compose(top, bot, job->fit, double(i) / kFps, frame.data(), W);
      const int r = bink_writer_frame(w, frame.data());
      if (r == 0) SetErr(job->err, errn, "Out of memory."), ok = false;
      else if (r < 0) SetErr(job->err, errn, "Could not write the movie (storage full?)."), ok = false;
      if (ok && job->notify) PostMessageW(job->notify, job->msg, WPARAM((i + 1) * 100 / n), 0);
    }
    if (ok) bink_writer_close(w), w = nullptr;
    bink_writer_free(w);
    std::fclose(f);
  }  // (the pictures are closed: the video may be the movie being replaced)
  if (!ok) {
    std::remove(tmp.c_str());
    return 0;
  }
  if (std::rename(tmp.c_str(), mm::Utf8(out).c_str()) != 0) {
    std::remove(tmp.c_str());
    return SetErr(job->err, errn, "Could not save the movie file (is the game using it?)."), 0;
  }
  job->frames = n;
  return 1;
}

// A mod's Bink 1 movie as an .mp4: on Android the converters' ffmpeg does that (tools/movie_shrink.py, which
// tool_run.cpp's ShrinkMovie starts); this entry of the launcher's own is not used by the Mod Maker's pages.
extern "C" int movie_shrink(const WCHAR*, const WCHAR*, volatile LONG*, void (*)(void*, int), void*, WCHAR* err, size_t errn) {
  SetErr(err, errn, "Movies are made smaller by the converters here (ffmpeg).");
  return 0;
}
