// The Mod Maker on Android: the user's own songs, read with Android's own decoders (the NDK's AMediaExtractor and
// AMediaCodec) - every format the phone plays (MP3, M4A / AAC, OGG, FLAC, WAV ...), no library of ours. The
// Android side of audio_out.cpp (a song played from any point: here through SDL's audio) and of loudness.cpp
// (a song's integrated loudness, the same measuring as there, so a theme's gain comes out as on a PC).
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <SDL3/SDL.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>

#include "../app.h"
#include "../audio_out.h"

namespace mm::android {

// A song's first audio track decoded to 16-bit samples, handed out in pieces (frames x channels, interleaved) on the
// calling thread - a worker. `channels` and `rate` are set before the first piece (and again, should the decoder
// change its mind mid-stream, which the callers treat as the song's format). False with why when it can't be read.
bool DecodeAudio(const std::string& path, int& channels, int& rate, const std::function<void(const int16_t*, size_t)>& sink, std::string& err) {
  const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return err = "the song didn't open", false;
  struct stat st = {};
  fstat(fd, &st);
  AMediaExtractor* ex = AMediaExtractor_new();
  AMediaCodec* codec = nullptr;
  bool ok = false;
  channels = rate = 0;
  do {
    if (AMediaExtractor_setDataSourceFd(ex, fd, 0, st.st_size) != AMEDIA_OK) {
      err = "the song didn't open (a format this phone can't read?)";
      break;
    }
    AMediaFormat* track = nullptr;
    const char* mime = nullptr;
    const size_t tracks = AMediaExtractor_getTrackCount(ex);
    for (size_t i = 0; i < tracks && !track; ++i) {
      AMediaFormat* f = AMediaExtractor_getTrackFormat(ex, i);
      const char* m = nullptr;
      if (f && AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &m) && m && !std::strncmp(m, "audio/", 6)) {
        track = f, mime = m;
        AMediaExtractor_selectTrack(ex, i);
      } else if (f) {
        AMediaFormat_delete(f);
      }
    }
    if (!track) {
      err = "the song has no audio this phone can decode";
      break;
    }
    int32_t v = 0;
    if (AMediaFormat_getInt32(track, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &v)) channels = v;
    if (AMediaFormat_getInt32(track, AMEDIAFORMAT_KEY_SAMPLE_RATE, &v)) rate = v;
    codec = AMediaCodec_createDecoderByType(mime);
    const bool started = codec && AMediaCodec_configure(codec, track, nullptr, nullptr, 0) == AMEDIA_OK && AMediaCodec_start(codec) == AMEDIA_OK;
    AMediaFormat_delete(track);
    if (!started) {
      err = "this phone has no decoder for the song's format";
      break;
    }
    bool in_done = false, out_done = false, is_float = false;
    std::vector<int16_t> conv;
    int idle = 0;
    size_t total = 0;
    while (!out_done && idle < 1000) {  // (1000 turns of 10 ms with nothing moving: a decoder that hangs)
      if (!in_done) {
        const ssize_t i = AMediaCodec_dequeueInputBuffer(codec, 5000);
        if (i >= 0) {
          size_t cap = 0;
          uint8_t* p = AMediaCodec_getInputBuffer(codec, size_t(i), &cap);
          const ssize_t n = p ? AMediaExtractor_readSampleData(ex, p, cap) : -1;
          if (n < 0) {
            AMediaCodec_queueInputBuffer(codec, size_t(i), 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
            in_done = true;
          } else {
            AMediaCodec_queueInputBuffer(codec, size_t(i), 0, size_t(n), uint64_t(AMediaExtractor_getSampleTime(ex)), 0);
            AMediaExtractor_advance(ex);
          }
        }
      }
      AMediaCodecBufferInfo info;
      const ssize_t o = AMediaCodec_dequeueOutputBuffer(codec, &info, 5000);
      if (o >= 0) {
        idle = 0;
        size_t cap = 0;
        const uint8_t* p = AMediaCodec_getOutputBuffer(codec, size_t(o), &cap);
        if (p && info.size > 0 && channels > 0) {
          if (is_float) {
            const float* f = reinterpret_cast<const float*>(p + info.offset);
            const size_t n = size_t(info.size) / sizeof(float);
            conv.resize(n);
            for (size_t k = 0; k < n; ++k) {
              const float x = f[k] * 32768.0f;
              conv[k] = int16_t(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : std::lrintf(x));
            }
            sink(conv.data(), n / size_t(channels));
            total += n;
          } else {
            const size_t n = size_t(info.size) / sizeof(int16_t);
            conv.resize(n);
            std::memcpy(conv.data(), p + info.offset, n * sizeof(int16_t));  // (the buffer need not be aligned)
            sink(conv.data(), n / size_t(channels));
            total += n;
          }
        }
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) out_done = true;
        AMediaCodec_releaseOutputBuffer(codec, size_t(o), false);
      } else if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        // (what the decoder really gives: a mono AAC "HE" song comes out stereo at twice the rate, for one)
        AMediaFormat* out = AMediaCodec_getOutputFormat(codec);
        if (out) {
          if (AMediaFormat_getInt32(out, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &v) && v > 0) channels = v;
          if (AMediaFormat_getInt32(out, AMEDIAFORMAT_KEY_SAMPLE_RATE, &v) && v > 0) rate = v;
          is_float = AMediaFormat_getInt32(out, "pcm-encoding", &v) && v == 4;  // (ENCODING_PCM_FLOAT; 2 = 16 bit)
          AMediaFormat_delete(out);
        }
      } else {
        ++idle;
        // (some decoders never flag the end - the game's own player met them, src/music.cpp: once every packet is
        // in and nothing has come out for a second, the song is over)
        if (in_done && idle > 100) out_done = true;
      }
    }
    ok = out_done && total > 0 && channels > 0 && rate > 0;
    if (!ok) err = out_done ? "the song decoded to nothing" : "the phone's decoder stopped answering";
  } while (false);
  if (codec) AMediaCodec_stop(codec), AMediaCodec_delete(codec);
  AMediaExtractor_delete(ex);
  close(fd);
  return ok;
}

}  // namespace mm::android

// ---------------------------------------------------------------- audio_out.h
namespace audio_out {
namespace {

struct Song {
  std::vector<int16_t> pcm;
  int channels = 0, rate = 0;
};
std::mutex g_mu;
std::shared_ptr<Song> g_song;      // ready to play
std::atomic<int> g_state{0};       // 0 none / decoding, 1 ready, -1 failed
std::atomic<int> g_generation{0};  // (a newer Load wins over an older decode still running)
std::string g_error;
bool g_muted = false;
SDL_AudioStream* g_stream = nullptr;
float g_test_gain = 1;
int g_stream_channels = 0, g_stream_rate = 0;
bool g_playing = false;

void DropStream() {
  if (g_stream) SDL_DestroyAudioStream(g_stream), g_stream = nullptr;
  g_playing = false;
}

}  // namespace

void Load(const std::wstring& file) {
  Unload();
  const int gen = ++g_generation;
  if (file.empty()) return;
  g_state = 0;
  std::thread([path = mm::Utf8(file), gen] {
    auto s = std::make_shared<Song>();
    std::string err;
    const bool ok = mm::android::DecodeAudio(path, s->channels, s->rate, [&](const int16_t* p, size_t frames) {
      s->pcm.insert(s->pcm.end(), p, p + frames * size_t(s->channels));
    }, err);
    std::lock_guard lock(g_mu);
    if (gen != g_generation) return;  // (another song was asked for meanwhile)
    if (ok) g_song = std::move(s), g_state = 1;
    else g_error = err, g_state = -1;
  }).detach();
}

int State() { return g_state; }

std::string Error() {
  std::lock_guard lock(g_mu);
  return g_error;
}

double Length() {
  std::lock_guard lock(g_mu);
  return g_song && g_song->rate && g_song->channels ? double(g_song->pcm.size()) / g_song->channels / g_song->rate : 0;
}

void Play(double at) {
  std::shared_ptr<Song> s;
  {
    std::lock_guard lock(g_mu);
    s = g_song;
  }
  if (!s || g_muted) return;
  if (g_stream && (g_stream_channels != s->channels || g_stream_rate != s->rate)) DropStream();
  if (!g_stream) {
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
    const SDL_AudioSpec spec = {SDL_AUDIO_S16, s->channels, s->rate};
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!g_stream) return;
    g_stream_channels = s->channels, g_stream_rate = s->rate;
  }
  SDL_PauseAudioStreamDevice(g_stream);
  SDL_ClearAudioStream(g_stream);
  g_playing = false;
  const size_t frames = s->pcm.size() / size_t(s->channels);
  const double begin = at * s->rate;
  if (begin < 0 || begin >= double(frames)) return;  // (past the end: silence)
  const size_t first = size_t(begin) * size_t(s->channels);
  SDL_SetAudioStreamGain(g_stream, g_test_gain);
  // (SDL keeps its own copy of what is still to play)
  if (SDL_PutAudioStreamData(g_stream, s->pcm.data() + first, int((s->pcm.size() - first) * sizeof(int16_t))) && SDL_ResumeAudioStreamDevice(g_stream))
    g_playing = true;
}

void Pause() {
  if (g_stream) SDL_PauseAudioStreamDevice(g_stream), SDL_ClearAudioStream(g_stream);
  g_playing = false;
}

bool Playing() { return g_playing; }

void Unload() {
  DropStream();
  ++g_generation;
  std::lock_guard lock(g_mu);
  g_song.reset();
  g_state = 0;
  g_error.clear();
}

void SetMuted(bool muted) {
  g_muted = muted;
  if (muted) Pause();
}

// Test aids (the phones stay silent in tests): the stream's own gain, so the whole output path runs and the
// device takes the samples while nothing is heard; what is still waiting to be played; the song's level.
void TestGain(float gain) {
  g_test_gain = gain;
  if (g_stream) SDL_SetAudioStreamGain(g_stream, gain);
}
int TestQueued() { return g_stream ? SDL_GetAudioStreamQueued(g_stream) : -1; }
std::string TestLevels() {
  std::shared_ptr<Song> s;
  {
    std::lock_guard lock(g_mu);
    s = g_song;
  }
  if (!s || s->pcm.empty()) return "no samples";
  double sum = 0;
  int peak = 0;
  size_t zeros = 0;
  for (const int16_t v : s->pcm) {
    sum += double(v) * v;
    peak = std::max(peak, std::abs(int(v)));
    zeros += v == 0;
  }
  char b[200];
  std::snprintf(b, sizeof b, "%d Hz, %d channel(s), %.2f s, RMS %.1f dBFS, peak %.1f dBFS, %.1f %% zero samples", s->rate, s->channels,
                double(s->pcm.size()) / s->channels / s->rate, 10 * std::log10(sum / double(s->pcm.size()) / (32768.0 * 32768.0) + 1e-12),
                20 * std::log10(peak / 32768.0 + 1e-9), 100.0 * double(zeros) / double(s->pcm.size()));
  return b;
}

}  // namespace audio_out

// ---------------------------------------------------------------- loudness.cpp
namespace mm {
namespace {

// (ITU-R BS.1770-4, exactly as loudness.cpp measures it: the same filters, blocks and gates. That file is the
// Windows one - it decodes with Media Foundation - so the measuring is repeated here on Android's decode.)
struct Biquad {
  double b0, b1, b2, a1, a2;
  double z1 = 0, z2 = 0;
  double Run(double x) {
    const double y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

void KWeighting(double fs, Biquad& shelf, Biquad& pass) {
  const double pi = 3.14159265358979323846;
  {
    const double f0 = 1681.974450955533, g = 3.999843853973347, q = 0.7071752369554196;
    const double k = std::tan(pi * f0 / fs), vh = std::pow(10.0, g / 20.0), vb = std::pow(vh, 0.4996667741545416);
    const double a0 = 1.0 + k / q + k * k;
    shelf = {(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
             2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
  }
  {
    const double f0 = 38.13547087602444, q = 0.5003270373238773;
    const double k = std::tan(pi * f0 / fs);
    const double a0 = 1.0 + k / q + k * k;
    pass = {1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
  }
}

}  // namespace

bool MeasureLufs(const std::wstring& file, double* lufs, std::string* error) {
  auto fail = [&](const std::string& why) {
    if (error) *error = why;
    return false;
  };
  int channels = 0, rate = 0, set_for = 0;
  std::vector<Biquad> shelf, pass;
  std::vector<double> weight;
  size_t step = 0, in_step = 0;
  std::vector<double> steps;  // energy per 100 ms step, summed over channels
  double acc = 0;
  std::string err;
  const bool ok = android::DecodeAudio(Utf8(file), channels, rate, [&](const int16_t* p, size_t frames) {
    if (set_for != channels * 1000003 + rate) {  // (the filters for this format: at the first piece)
      set_for = channels * 1000003 + rate;
      shelf.assign(size_t(channels), {}), pass.assign(size_t(channels), {});
      weight.assign(size_t(channels), 1.0);  // L R C 1, LFE left out, surrounds 1.41 (5.1 order)
      for (int c = 3; c < channels && channels > 3; ++c) weight[size_t(c)] = c == 3 ? 0.0 : 1.41;
      for (int c = 0; c < channels; ++c) KWeighting(double(rate), shelf[size_t(c)], pass[size_t(c)]);
      step = size_t(rate) / 10;
    }
    for (size_t i = 0; i < frames; ++i) {
      for (int c = 0; c < channels; ++c) {
        const double y = pass[size_t(c)].Run(shelf[size_t(c)].Run(double(p[i * size_t(channels) + size_t(c)]) / 32768.0));
        acc += y * y * weight[size_t(c)];
      }
      if (++in_step == step) steps.push_back(acc), acc = 0, in_step = 0;
    }
  }, err);
  if (!ok) return fail(err);
  if (steps.size() < 4) return fail("the song is too short to measure (under half a second)");
  std::vector<double> blocks;
  for (size_t i = 0; i + 4 <= steps.size(); ++i) blocks.push_back((steps[i] + steps[i + 1] + steps[i + 2] + steps[i + 3]) / double(4 * step));
  auto loud = [](double z) { return -0.691 + 10.0 * std::log10(z > 0 ? z : 1e-20); };
  double sum = 0;
  size_t n = 0;
  for (double z : blocks)
    if (loud(z) > -70.0) sum += z, ++n;
  if (!n) return fail("the song is silent");
  const double relative = loud(sum / double(n)) - 10.0;
  sum = 0, n = 0;
  for (double z : blocks)
    if (loud(z) > -70.0 && loud(z) > relative) sum += z, ++n;
  if (!n) return fail("the song is silent");
  *lufs = loud(sum / double(n));
  return true;
}

}  // namespace mm
