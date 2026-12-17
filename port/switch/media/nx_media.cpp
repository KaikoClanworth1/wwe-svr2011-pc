// See nx_media.h.
#include "nx_media.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/log.h>
#include <libavutil/mem.h>
#include <libavutil/pixdesc.h>
#include <libavutil/samplefmt.h>
}

namespace svr2011::nx {

namespace {

constexpr int kIoBuffer = 64 * 1024;

std::string ErrorText(const char* what, int code) {
  char text[96] = {};
  av_strerror(code, text, sizeof text);
  return std::string(what) + " (" + text + ")";
}

// A file, its demuxer and one stream's decoder.
struct Source {
  FILE* file = nullptr;
  AVIOContext* io = nullptr;
  AVFormatContext* format = nullptr;
  AVCodecContext* codec = nullptr;
  AVPacket* packet = nullptr;
  AVFrame* frame = nullptr;
  int stream = -1;
  bool draining = false;

  ~Source() {
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&codec);
    avformat_close_input(&format);
    if (io) {
      av_freep(&io->buffer);
      avio_context_free(&io);
    }
    if (file) std::fclose(file);
  }

  static int ReadIo(void* self, uint8_t* out, int size) {
    const size_t n = std::fread(out, 1, size_t(size), static_cast<FILE*>(self));
    return n ? int(n) : AVERROR_EOF;
  }
  static int64_t SeekIo(void* self, int64_t offset, int whence) {
    FILE* f = static_cast<FILE*>(self);
    if (whence & AVSEEK_SIZE) {
      const auto at = ftello(f);
      if (fseeko(f, 0, SEEK_END)) return -1;
      const auto size = ftello(f);
      fseeko(f, at, SEEK_SET);
      return size;
    }
    if (fseeko(f, offset, whence & ~AVSEEK_FORCE)) return -1;
    return ftello(f);
  }

  bool Open(const std::filesystem::path& path, AVMediaType type, std::string* error) {
    av_log_set_level(AV_LOG_QUIET);  // (what matters comes back as `error`)
#if defined(_WIN32)  // (the PC test)
    file = _wfopen(path.c_str(), L"rb");
#else
    file = std::fopen(path.c_str(), "rb");
#endif
    if (!file) return *error = "can't open the file", false;
    std::setvbuf(file, nullptr, _IONBF, 0);  // (FFmpeg's own buffer is enough)
    auto* buffer = static_cast<uint8_t*>(av_malloc(kIoBuffer));
    if (!buffer) return *error = "no memory", false;
    io = avio_alloc_context(buffer, kIoBuffer, 0, file, ReadIo, nullptr, SeekIo);
    if (!io) {
      av_free(buffer);
      return *error = "no memory", false;
    }
    format = avformat_alloc_context();
    packet = av_packet_alloc();
    frame = av_frame_alloc();
    if (!format || !packet || !frame) return *error = "no memory", false;
    format->pb = io;
    int rc = avformat_open_input(&format, nullptr, nullptr, nullptr);
    if (rc < 0) return *error = ErrorText("not a format it reads", rc), false;
    rc = avformat_find_stream_info(format, nullptr);
    if (rc < 0) return *error = ErrorText("nothing readable in it", rc), false;
    for (unsigned i = 0; i < format->nb_streams; ++i) {
      const AVStream* s = format->streams[i];
      // (a song's cover is a video stream too)
      if (stream < 0 && s->codecpar->codec_type == type && !(s->disposition & AV_DISPOSITION_ATTACHED_PIC)) stream = int(i);
    }
    if (stream < 0) return *error = type == AVMEDIA_TYPE_AUDIO ? "no sound in it" : "no picture in it", false;
    for (unsigned i = 0; i < format->nb_streams; ++i)
      if (int(i) != stream) format->streams[i]->discard = AVDISCARD_ALL;
    const AVCodecParameters* p = format->streams[stream]->codecpar;
    const AVCodec* decoder = avcodec_find_decoder(p->codec_id);
    if (!decoder) return *error = std::string("no decoder for ") + avcodec_get_name(p->codec_id), false;
    codec = avcodec_alloc_context3(decoder);
    if (!codec || avcodec_parameters_to_context(codec, p) < 0) return *error = "no memory", false;
    codec->pkt_timebase = format->streams[stream]->time_base;
    codec->thread_count = 1;  // (the reader's own thread: the game needs the other cores)
    rc = avcodec_open2(codec, decoder, nullptr);
    if (rc < 0) return *error = ErrorText("its decoder doesn't start", rc), false;
    return true;
  }

  // The next decoded frame in `frame`. False: the end. Damaged packets are passed over.
  bool Next() {
    for (int errors = 0; errors < 1000;) {
      const int rc = avcodec_receive_frame(codec, frame);
      if (rc >= 0) return true;
      if (rc == AVERROR_EOF) return false;
      if (rc != AVERROR(EAGAIN)) {
        ++errors;
        continue;
      }
      if (draining) return false;
      int got;
      while ((got = av_read_frame(format, packet)) >= 0 && packet->stream_index != stream) av_packet_unref(packet);
      if (got < 0) {
        draining = true;  // (the decoder's last frames follow)
        avcodec_send_packet(codec, nullptr);
        continue;
      }
      if (avcodec_send_packet(codec, packet) < 0) ++errors;
      av_packet_unref(packet);
    }
    return false;
  }
};

double Seconds(const Source& s) {
  const AVStream* st = s.format->streams[s.stream];
  if (s.format->duration > 0) return double(s.format->duration) / AV_TIME_BASE;
  if (st->duration > 0) return double(st->duration) * av_q2d(st->time_base);
  return 0;
}

int16_t ToS16(float v) { return int16_t(std::lrintf(std::clamp(v, -1.0f, 1.0f) * 32767.0f)); }

// Sample `i` of channel `c` of a decoded frame, -1..1.
float Sample(const AVFrame* f, int channels, int c, int i) {
  const auto fmt = AVSampleFormat(f->format);
  const bool planar = av_sample_fmt_is_planar(fmt);
  const uint8_t* p = planar ? f->extended_data[c] : f->extended_data[0];
  const size_t at = planar ? size_t(i) : size_t(i) * channels + c;
  switch (av_get_packed_sample_fmt(fmt)) {
    case AV_SAMPLE_FMT_U8: return (float(p[at]) - 128.0f) / 128.0f;
    case AV_SAMPLE_FMT_S16: return float(reinterpret_cast<const int16_t*>(p)[at]) / 32768.0f;
    case AV_SAMPLE_FMT_S32: return float(double(reinterpret_cast<const int32_t*>(p)[at]) / 2147483648.0);
    case AV_SAMPLE_FMT_FLT: return reinterpret_cast<const float*>(p)[at];
    case AV_SAMPLE_FMT_DBL: return float(reinterpret_cast<const double*>(p)[at]);
    default: return 0.0f;
  }
}

}  // namespace

// ---- songs ----

struct AudioReader::Impl : Source {};

AudioReader::AudioReader() = default;
AudioReader::~AudioReader() = default;

bool AudioReader::Open(const std::filesystem::path& file, std::string* error) {
  impl_ = std::make_unique<Impl>();
  if (!impl_->Open(file, AVMEDIA_TYPE_AUDIO, error)) {
    impl_.reset();
    return false;
  }
  rate_ = impl_->codec->sample_rate;
  channels_ = std::clamp(impl_->codec->channels, 1, 2);
  seconds_ = Seconds(*impl_);
  return true;
}

bool AudioReader::Read(std::vector<int16_t>* out) {
  out->clear();
  if (!impl_) return false;
  while (impl_->Next()) {
    const AVFrame* f = impl_->frame;
    const int in = f->channels, n = f->nb_samples;
    if (in <= 0 || n <= 0 || f->sample_rate <= 0) continue;
    rate_ = f->sample_rate;
    channels_ = in == 1 ? 1 : 2;
    out->resize(size_t(n) * channels_);
    // (front left / right, then the centre and the surrounds quieter, when there are more than two)
    const uint64_t layout = in > 2 ? (f->channel_layout ? f->channel_layout : uint64_t(av_get_default_channel_layout(in))) : 0;
    for (int c = 0; c < channels_; ++c)
      for (int i = 0; i < n; ++i) {
        float v = Sample(f, in, c, i);
        for (int k = 2; k < in; ++k) {
          const uint64_t where = layout ? av_channel_layout_extract_channel(layout, k) : 0;
          if (where == AV_CH_LOW_FREQUENCY) continue;
          const bool left = where & (AV_CH_BACK_LEFT | AV_CH_SIDE_LEFT), right = where & (AV_CH_BACK_RIGHT | AV_CH_SIDE_RIGHT);
          if ((left && c == 1) || (right && c == 0)) continue;
          v += Sample(f, in, k, i) * 0.707f;
        }
        (*out)[size_t(i) * channels_ + c] = ToS16(v);
      }
    return true;
  }
  return false;
}

// ---- movies ----

struct VideoReader::Impl : Source {
  double start = 0, step = 1.0 / 30, last = -1;
};

VideoReader::VideoReader() = default;
VideoReader::~VideoReader() = default;

bool VideoReader::Open(const std::filesystem::path& file, std::string* error) {
  impl_ = std::make_unique<Impl>();
  if (!impl_->Open(file, AVMEDIA_TYPE_VIDEO, error)) {
    impl_.reset();
    return false;
  }
  const AVStream* s = impl_->format->streams[impl_->stream];
  width_ = impl_->codec->width, height_ = impl_->codec->height;
  seconds_ = Seconds(*impl_);
  if (s->start_time != AV_NOPTS_VALUE) impl_->start = double(s->start_time) * av_q2d(s->time_base);
  if (s->avg_frame_rate.num > 0 && s->avg_frame_rate.den > 0) impl_->step = av_q2d(av_inv_q(s->avg_frame_rate));
  // (a big picture is shown at a fraction of its size: its block edges don't show)
  if (width_ > 640 || height_ > 640) impl_->codec->skip_loop_filter = AVDISCARD_ALL;
  return width_ > 0 && height_ > 0;
}

bool VideoReader::Restart() {
  if (!impl_) return false;
  impl_->draining = false;
  impl_->last = -1;
  avcodec_flush_buffers(impl_->codec);
  const AVStream* s = impl_->format->streams[impl_->stream];
  return av_seek_frame(impl_->format, impl_->stream, s->start_time != AV_NOPTS_VALUE ? s->start_time : 0,
                       AVSEEK_FLAG_BACKWARD) >= 0;
}

bool VideoReader::Read(uint32_t w, uint32_t h, bool late, uint8_t* nv12, double* time) {
  if (!impl_) return false;
  impl_->codec->skip_frame = late ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
  if (!impl_->Next()) return false;
  const AVFrame* f = impl_->frame;
  if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) return false;
  const AVStream* s = impl_->format->streams[impl_->stream];
  *time = f->best_effort_timestamp != AV_NOPTS_VALUE
              ? double(f->best_effort_timestamp) * av_q2d(s->time_base) - impl_->start
              : impl_->last + impl_->step;
  impl_->last = *time;
  // Two source pixels by two where the picture shrinks, else the nearest one.
  const auto plane = [](const uint8_t* src, int stride, int sw, int sh, uint8_t* dst, size_t pitch, size_t gap, uint32_t dw,
                        uint32_t dh) {
    const int dx = sw > int(dw) ? 1 : 0, dy = sh > int(dh) ? 1 : 0;
    for (uint32_t y = 0; y < dh; ++y) {
      const int sy = int(int64_t(y) * sh / dh);
      const uint8_t* a = src + ptrdiff_t(sy) * stride;
      const uint8_t* b = src + ptrdiff_t(std::min(sy + dy, sh - 1)) * stride;
      uint8_t* d = dst + y * pitch;
      for (uint32_t x = 0; x < dw; ++x) {
        const int p = int(int64_t(x) * sw / dw), q = std::min(p + dx, sw - 1);
        d[x * gap] = uint8_t((a[p] + a[q] + b[p] + b[q] + 2) >> 2);
      }
    }
  };
  const int cw = (f->width + 1) / 2, ch = (f->height + 1) / 2;
  plane(f->data[0], f->linesize[0], f->width, f->height, nv12, w, 1, w, h);
  plane(f->data[1], f->linesize[1], cw, ch, nv12 + size_t(w) * h, w, 2, w / 2, h / 2);
  plane(f->data[2], f->linesize[2], cw, ch, nv12 + size_t(w) * h + 1, w, 2, w / 2, h / 2);
  return true;
}

bool ProbeVideo(const std::filesystem::path& file, double* seconds, uint32_t* w, uint32_t* h, std::string* error) {
  VideoReader r;
  if (!r.Open(file, error)) return false;
  uint8_t small[16 * 16 * 3 / 2];
  double t;
  if (!r.Read(16, 16, false, small, &t)) return *error = "no picture decodes", false;
  *seconds = r.seconds(), *w = uint32_t(r.width()), *h = uint32_t(r.height());
  return *seconds > 0 || (*error = "no length in it", false);
}

}  // namespace svr2011::nx
