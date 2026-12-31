// WWE SmackDown vs. Raw 2011 - user music for entrances (see music.h).

#include "music.h"
#include "media_mods.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <objbase.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmreg.h>
#include <wrl/client.h>
#include <xaudio2.h>
#elif defined(__ANDROID__)
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

#include <SDL3/SDL.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#elif defined(__SWITCH__)
#include <memory>

#include <SDL3/SDL.h>
#include "nx_media.h"
#include "nx_media_thread.h"
#endif

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/kernel/xam/apps/xmp_app.h>
#include <rex/logging.h>
#include <rex/thread.h>
#include <fmt/format.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"
#include "jukebox.h"

namespace svr2011 {

namespace {

// Songs' gains (SetSongGain): by lower-case file name, as factors. A mod's theme copy is in here even at 0 dB.
std::mutex g_gain_mutex;
std::map<std::u16string, float> g_gains;
// The player's own songs' levels: <Music>/.levels.txt, "<file name>\t<dB>" lines the launcher writes (its Music
// tab's Level volume: the Mod Maker's -24 LUFS). Read again when the file changes.
std::filesystem::path g_levels_path;
std::filesystem::file_time_type g_levels_time;
std::map<std::u16string, float> g_levels;

std::u16string GainKey(const std::filesystem::path& file) {
  std::u16string k = file.filename().u16string();
  for (char16_t& c : k)
    if (c >= u'A' && c <= u'Z') c = char16_t(c - u'A' + u'a');
  return k;
}

void ReadLevels() {  // (under g_gain_mutex)
  std::error_code ec;
  if (g_levels_path.empty()) return;
  const auto t = std::filesystem::last_write_time(g_levels_path, ec);
  if (ec) {
    g_levels.clear();
    return;
  }
  if (t == g_levels_time && !g_levels.empty()) return;
  g_levels_time = t;
  g_levels.clear();
  std::ifstream in(g_levels_path, std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    const size_t tab = line.find('\t');
    if (tab == std::string::npos || !tab) continue;
    const std::string name = line.substr(0, tab);
    const float db = std::clamp(float(std::atof(line.c_str() + tab + 1)), -20.0f, 6.0f);
    g_levels[GainKey(std::filesystem::path(std::u8string(name.begin(), name.end())))] = std::pow(10.0f, db / 20.0f);
  }
}

float SongGain(const std::filesystem::path& file) {
  std::lock_guard lock(g_gain_mutex);
  const auto key = GainKey(file);
  if (const auto g = g_gains.find(key); g != g_gains.end()) return g->second;
  ReadLevels();
  const auto l = g_levels.find(key);
  return l == g_levels.end() ? 1.0f : l->second;
}

using rex::kernel::xam::apps::XmpApp;

#if defined(_WIN32)
using Microsoft::WRL::ComPtr;
constexpr const wchar_t* kExtensions[] = {L".mp3", L".wma", L".m4a", L".aac", L".wav", L".flac"};
constexpr uint32_t kSlots = 6;   // buffers owned by the player
constexpr uint32_t kQueued = 4;  // at most this many queued on the voice
constexpr double kBufferSeconds = 0.1;
#else
// (Android's decoders: no WMA)
constexpr const wchar_t* kExtensions[] = {L".mp3", L".m4a", L".aac", L".wav", L".flac", L".ogg"};
#endif

std::filesystem::path g_folder;

bool IsSong(const std::filesystem::path& path) {
  std::wstring ext = path.extension().wstring();
  std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
  return std::find(std::begin(kExtensions), std::end(kExtensions), ext) != std::end(kExtensions);
}

// The playlists: each subfolder (its first song, by name) and each song
// directly in the folder, sorted by name.
std::vector<std::pair<std::u16string, std::filesystem::path>> Playlists() {
  std::vector<std::pair<std::u16string, std::filesystem::path>> lists;
  std::error_code ec;
  for (auto it = std::filesystem::directory_iterator(g_folder, ec);
       !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    const std::filesystem::path& path = it->path();
    if (it->is_directory(ec)) {
      std::vector<std::filesystem::path> songs;
      std::error_code ec2;
      for (auto s = std::filesystem::recursive_directory_iterator(
               path, std::filesystem::directory_options::skip_permission_denied, ec2);
           !ec2 && s != std::filesystem::recursive_directory_iterator(); s.increment(ec2)) {
        if (s->is_regular_file(ec2) && IsSong(s->path())) songs.push_back(s->path());
      }
      if (!songs.empty()) {
        std::sort(songs.begin(), songs.end());
        lists.emplace_back(path.filename().u16string(), songs.front());
      }
    } else if (it->is_regular_file(ec) && IsSong(path)) {
      lists.emplace_back(path.stem().u16string(), path);
    }
  }
  std::sort(lists.begin(), lists.end());
  return lists;
}

// The playlists by the names the game is given: an entrance keeps its USER PLAYLIST song by name in 40 UTF-16
// characters (+0xCC, the last one the end), so a longer name - a song file named after its video, 78 characters -
// left the entrance an empty name and nothing played (report 28a2fa: Hurricane's song played from the jukebox, not
// in his entrance). A name over 39 characters is cut to 39; one the cut makes the same as another ends "~2", "~3".
constexpr size_t kGameNameChars = 39;
std::vector<std::pair<std::u16string, std::filesystem::path>> GamePlaylists() {
  auto lists = Playlists();
  std::set<std::u16string> taken;
  for (const auto& l : lists)
    if (l.first.size() <= kGameNameChars) taken.insert(l.first);
  for (auto& l : lists) {
    if (l.first.size() <= kGameNameChars) continue;
    std::u16string cut = l.first.substr(0, kGameNameChars);
    for (int n = 2; taken.count(cut); ++n) {
      const std::string num = "~" + std::to_string(n);
      const std::u16string tag(num.begin(), num.end());
      cut = l.first.substr(0, kGameNameChars - tag.size()) + tag;
    }
    taken.insert(cut);
    l.first = cut;
  }
  return lists;
}

#if defined(__ANDROID__) || defined(__SWITCH__)
// Test aid SVR2011_TEST_SOUND_LEVELS=1 for the two players on an SDL stream: the lines of the Windows player (below), its level as decoded,
// the volume asked for (before audio_mute) and what the stream took of it: a muted run says as much. The player's own thread only.
class LevelMeter {
 public:
  static bool On() {
    static const bool on = std::getenv("SVR2011_TEST_SOUND_LEVELS") != nullptr;
    return on;
  }
  void Begin(const std::filesystem::path& song, bool once) {
    if (!On()) return;
    const std::filesystem::path p = song.lexically_normal(), d = p.parent_path();
    const auto u = (d.parent_path().filename() / d.filename() / p.filename()).generic_u8string();
    name_.assign(u.begin(), u.end());  // (<mod>/<folder>/<file>)
    whole_ = once || song.extension() == ".wav";  // (a street sound's loop is silent for up to 2 minutes, then sounds)
    sum_ = heard_ = given_ = played_ = 0, peak_ = top_ = 0, samples_ = 0;
    started_ = zero_said_ = false, open_ = true, origin_us_ = 0;
    opened_at_ = std::chrono::steady_clock::now();
  }
  void Fed(const void* pcm, size_t bytes, int bytes_per_second) {  // (16-bit PCM)
    if (!open_) return;
    const size_t n = bytes / 2;
    double sum = 0;
    for (size_t i = 0; i < n; ++i) {
      int16_t v;
      std::memcpy(&v, static_cast<const char*>(pcm) + 2 * i, 2);
      const float f = float(v) / 32768.0f;
      sum += double(f) * f;
      peak_ = std::max(peak_, std::fabs(f));
    }
    sum_ += sum, heard_ += sum * volume_ * volume_;
    top_ = std::max(top_, volume_);
    samples_ += n, given_ += double(bytes) / std::max(1, bytes_per_second);
  }
  void Volume(float volume) { volume_ = volume; }
  void Paused() { origin_us_ = 0; }  // (and let go: its start is counted anew)
  int64_t Origin() const { return origin_us_; }  // (HostSoundOrigin; the stream is emptied in steps: the earliest reading is the nearest)
  // After each feed while it plays, with what still waits in the stream.
  void Step(int queued, int bytes_per_second) {
    if (!open_ || !samples_) return;
    played_ = std::max(played_, given_ - double(std::max(0, queued)) / std::max(1, bytes_per_second));
    if (played_ > 0.001) {
      const auto now = std::chrono::steady_clock::now().time_since_epoch();
      const int64_t origin = std::chrono::duration_cast<std::chrono::microseconds>(now).count() - int64_t(played_ * 1e6);
      if (!origin_us_ || origin < origin_us_) origin_us_ = origin;
    }
    if (!started_) {
      started_ = true;
      REXLOG_INFO("sound level: start {} volume {:.3f}, its first {:.2f} s: average {:.1f} dB, peak {:.1f} dB", name_, volume_, given_,
                  Rms(sum_), Db(peak_));
    }
    if (whole_ && peak_ == 0.0f && !zero_said_ && given_ >= 2.0) Silent();
  }
  void End(int queued, int bytes_per_second, bool ended, bool paused) {  // (before the stream is cleared)
    if (!open_) return;
    Step(queued, bytes_per_second);
    open_ = false;
    REXLOG_INFO("sound level: end {} volume {:.3f} (highest {:.3f}), average {:.1f} dB, peak {:.1f} dB, at its volume {:.1f} dB, "
                "{:.2f} s given, {:.2f} s played{}", name_, volume_, top_, Rms(sum_), Db(peak_), Rms(heard_), given_, played_,
                peak_ == 0.0f && !whole_ && !ended ? ", stopped before its sound came" : "");
    if (peak_ == 0.0f && !zero_said_ && (whole_ || ended)) Silent();
    if (played_ < 0.001 && !paused && std::chrono::steady_clock::now() - opened_at_ > std::chrono::seconds(1))
      REXLOG_WARN("sound level: NOT PLAYED {}: {:.2f} s given, none of it played", name_, given_);
  }

 private:
  static double Db(double v) { return 20.0 * std::log10(std::max(v, 1e-6)); }  // (-120: silence)
  double Rms(double sum) const { return Db(samples_ ? std::sqrt(sum / double(samples_)) : 0.0); }
  void Silent() {
    zero_said_ = true;
    REXLOG_WARN("sound level: SILENT {}: {:.2f} s given, all of it zero", name_, given_);
  }
  std::atomic<int64_t> origin_us_{0};
  std::string name_;
  float volume_ = 0, top_ = 0, peak_ = 0;
  double sum_ = 0, heard_ = 0, given_ = 0, played_ = 0;  // (as decoded; at its volume; seconds)
  uint64_t samples_ = 0;
  bool open_ = false, started_ = false, zero_said_ = false, whole_ = true;
  std::chrono::steady_clock::time_point opened_at_{};
};
#endif

#if defined(_WIN32)
// Plays one song on a loop on its own XAudio2 voice, on a thread of its own.
class Player {
 public:
  explicit Player(bool once = false) : once_(once) {}
  void LogVolume() { log_volume_ = true; }
  void Play(std::filesystem::path path, bool once) {
    once_ = once;
    Play(std::move(path));
  }
  // A song is playing or paused (not yet at its end, for a clip).
  bool Active() const { return active_; }
  int64_t Origin() const { return origin_us_; }  // (HostSoundOrigin)
  // As Play, at `gain` (a factor) for this file only - a clip's own level, whatever its name (every mod's
  // announcer call is voice.mp3).
  void PlayAt(std::filesystem::path path, float gain, bool once) {  // (gain 0: the file's own, SetSongGain)
    once_ = once;
    PlayAt(std::move(path), gain);
  }
  void PlayAt(std::filesystem::path path, float gain) {
    {
      std::lock_guard lock(mutex_);
      pending_gain_ = gain;
    }
    Play(std::move(path));
  }
  void Play(std::filesystem::path path) {
    std::lock_guard lock(mutex_);
    active_ = !path.empty();
    request_ = std::move(path);
    has_request_ = true;
    paused_ = false;
    wake_.notify_one();
  }
  void Stop() {
    std::lock_guard lock(mutex_);
    active_ = false;
    request_.clear();
    has_request_ = true;
    wake_.notify_one();
  }
  void Pause(bool paused) {
    std::lock_guard lock(mutex_);
    paused_ = paused;
    wake_.notify_one();
  }
  void SetPitch(float rate) { pitch_ = std::clamp(rate, 0.5f, 2.0f); }
  void SetVolume(float volume) {
    std::lock_guard lock(mutex_);
    game_volume_ = std::clamp(volume, 0.0f, 1.0f);
  }

  void Run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // (mfplat / mfreadwrite are delay-loaded: Windows "N" without the Media Feature Pack has neither)
    if (!LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) ||
        !LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) ||
        FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
      REXLOG_WARN("user music: Media Foundation unavailable (Windows N: the Media Feature Pack)");
      return;
    }
    if (!Engine()) {
      REXLOG_WARN("user music: no audio output");
      return;
    }
    for (;;) {
      std::filesystem::path request;
      bool has_request, paused;
      {
        std::unique_lock lock(mutex_);
        // Idle: sleep until asked; playing: top the queue up every 20 ms.
        wake_.wait_for(lock, voice_ ? std::chrono::milliseconds(20) : std::chrono::hours(1),
                       [&] { return has_request_ || (voice_ && paused_ != voice_paused_); });
        has_request = std::exchange(has_request_, false);
        request = request_;
        clip_gain_ = std::exchange(pending_gain_, 0.0f);
        paused = paused_;
      }
      if (has_request) {
        StopVoice();
        if (engine_lost_) {  // (the audio device went away or changed: this engine plays nothing any more)
          REXLOG_WARN("user music: the audio output stopped (XAudio2 error {:08X}: the audio device changed or "
                      "was lost) - opened again", uint32_t(engine_error_.load()));
          if (master_) master_->DestroyVoice();
          master_ = nullptr;
          xaudio2_.Reset();
          if (!Engine()) REXLOG_WARN("user music: no audio output");
        }
        song_ = request;
        if (!song_.empty() && !Open(song_)) song_.clear();
        if (song_.empty()) Over();
      }
      if (!voice_) continue;
      if (paused != voice_paused_) {
        paused ? voice_->Stop() : voice_->Start();
        voice_paused_ = paused;
        origin_us_ = 0;
      }
      UpdateVolume();
      if (voice_paused_) {
        if (once_) Feed();  // (ready to sound the moment it is let go)
        continue;
      }
      Feed();
      if (LevelsOn()) LevelStep();
      if (once_) NoteOrigin();
      CheckRendering();
      if (ended_) {
        XAUDIO2_VOICE_STATE state = {};
        voice_->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (state.BuffersQueued == 0) {  // from the top again, until stopped (a clip: once)
          StopVoice();
          if (once_) {
            song_.clear();
            Over();
          } else if (Open(song_)) {
            voice_->Start();
            voice_paused_ = false;
          } else {
            song_.clear();
          }
        }
      }
    }
  }

 private:
  // What this thread played is over - unless something else has been asked for meanwhile: a Stop and a Play right after it (a page's sound
  // replaced by the next one) left the new sound playing but not "active", so its voice counted as free (30 Dec, Story Designer's sounds).
  void Over() {
    std::lock_guard lock(mutex_);
    if (!has_request_) active_ = false;
  }
  // The XAudio2 engine and its output (again after the device went away: OnCriticalError).
  struct EngineEvents : IXAudio2EngineCallback {
    Player* player = nullptr;
    void STDMETHODCALLTYPE OnProcessingPassStart() noexcept override {}
    void STDMETHODCALLTYPE OnProcessingPassEnd() noexcept override {}
    void STDMETHODCALLTYPE OnCriticalError(HRESULT error) noexcept override {
      player->engine_error_ = error;
      player->engine_lost_ = true;
    }
  };
  bool Engine() {
    engine_lost_ = false;
    if (FAILED(XAudio2Create(&xaudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR)) || !xaudio2_ ||
        FAILED(xaudio2_->CreateMasteringVoice(&master_)))
      return false;
    events_.player = this;
    xaudio2_->RegisterForCallbacks(&events_);
    static const bool test_lost = std::getenv("SVR2011_TEST_AUDIO_LOST") != nullptr;  // (test: the first song's engine "lost")
    if (test_lost && log_volume_ && !test_lost_done_) test_lost_done_ = true, engine_error_ = 0x88890004, engine_lost_ = true;
    return true;
  }
  // The voice counts what it has played in steps of 10 ms: the earliest reading is the nearest.
  void NoteOrigin() {
    XAUDIO2_VOICE_STATE state = {};
    voice_->GetState(&state);
    if (!state.SamplesPlayed) return;
    const int64_t now = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const int64_t origin = now - int64_t(state.SamplesPlayed * 1000000 / rate_);
    if (!origin_us_ || origin < origin_us_) origin_us_ = origin;
  }
  // The user-music player: a song that rendered no sound in its first 2 s is noted (once a song).
  void CheckRendering() {
    if (!log_volume_ || checked_) return;
    if (std::chrono::steady_clock::now() - opened_at_ < std::chrono::seconds(2)) return;
    checked_ = true;
    XAUDIO2_VOICE_STATE state = {};
    voice_->GetState(&state);
    XAUDIO2_PERFORMANCE_DATA perf = {};
    xaudio2_->GetPerformanceData(&perf);
    if (state.SamplesPlayed == 0 || engine_lost_)
      REXLOG_WARN("user music: no sound after 2 s ({} samples played, {} buffers queued, volume {:.2f}, {} voice(s) "
                  "active{})", state.SamplesPlayed, state.BuffersQueued, volume_, perf.ActiveSourceVoiceCount,
                  engine_lost_ ? ", the audio device was lost" : "");
    else
      REXLOG_INFO("user music: playing ({} samples in 2 s, volume {:.2f})", state.SamplesPlayed, volume_);
  }

  bool Open(const std::filesystem::path& path) {
    song_gain_ = clip_gain_ > 0.0f ? clip_gain_ : SongGain(path);
    if (song_gain_ != 1.0f)
      REXLOG_INFO("user music: {} at {:.1f} dB (theme_gain)", path.filename().string(), 20.0f * std::log10(song_gain_));
    ComPtr<IMFSourceReader> reader;
    if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader))) {
      REXLOG_WARN("user music: cannot open {}", path.string());
      return false;
    }
    const DWORD stream = DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    reader->SetStreamSelection(stream, TRUE);
    ComPtr<IMFMediaType> want;
    MFCreateMediaType(&want);
    want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
    ComPtr<IMFMediaType> got;
    WAVEFORMATEX* format = nullptr;
    UINT32 format_size = 0;
    if (FAILED(reader->SetCurrentMediaType(stream, nullptr, want.Get())) ||
        FAILED(reader->GetCurrentMediaType(stream, &got)) ||
        FAILED(MFCreateWaveFormatExFromMFMediaType(got.Get(), &format, &format_size))) {
      REXLOG_WARN("user music: cannot decode {}", path.string());
      return false;
    }
    IXAudio2SourceVoice* voice = nullptr;
    const HRESULT hr = xaudio2_->CreateSourceVoice(&voice, format);
    block_align_ = std::max<uint32_t>(format->nBlockAlign, 1);
    bytes_per_buffer_ = uint32_t(format->nAvgBytesPerSec * kBufferSeconds);
    rate_ = std::max<uint32_t>(format->nSamplesPerSec, 1);
    bytes_per_buffer_ -= bytes_per_buffer_ % block_align_;
    CoTaskMemFree(format);
    if (FAILED(hr)) {
      REXLOG_WARN("user music: no voice for {}", path.string());
      return false;
    }
    reader_ = reader;
    voice_ = voice;
    ended_ = false;
    origin_us_ = 0;
    voice_paused_ = true;  // started by the loop (unless paused)
    volume_ = -1.0f;
    pitch_ = pitch_set_ = 1.0f;
    opened_at_ = std::chrono::steady_clock::now();
    checked_ = false;
    LevelReset();
    return true;
  }

  // Test aid SVR2011_TEST_SOUND_LEVELS=1: one line as a sound starts and one as it ends (a loop that is opened again each
  // turn: each turn), with its level as decoded, the volume asked for (before audio_mute) and what XAudio2 played of it.
  // A sound that is all zeros, or of which nothing was played, is a warning. On the player's own thread: no lock, no
  // allocation while it measures.
  static bool LevelsOn() {
    static const bool on = std::getenv("SVR2011_TEST_SOUND_LEVELS") != nullptr;
    return on;
  }
  void LevelReset() {
    level_sum_ = level_heard_ = 0, level_peak_ = level_top_ = 0;
    level_samples_ = level_bytes_ = level_played_ = 0;
    level_started_ = level_zero_said_ = false;
    level_whole_ = once_ || song_.extension() == ".wav";  // (a street sound's loop is silent for up to 2 minutes, then sounds)
  }
  void LevelFed(const std::vector<uint8_t>& pcm) {  // (32-bit float: Open asks for it)
    const size_t n = pcm.size() / sizeof(float);
    double sum = 0;
    for (size_t i = 0; i < n; ++i) {
      float f;
      std::memcpy(&f, pcm.data() + i * sizeof(float), sizeof(f));
      sum += double(f) * f;
      level_peak_ = std::max(level_peak_, std::fabs(f));
    }
    level_sum_ += sum, level_heard_ += sum * level_volume_ * level_volume_;
    level_top_ = std::max(level_top_, level_volume_);
    level_samples_ += n, level_bytes_ += pcm.size();
  }
  static double LevelDb(double v) { return 20.0 * std::log10(std::max(v, 1e-6)); }  // (-120: silence)
  double LevelRms(double sum) const { return LevelDb(level_samples_ ? std::sqrt(sum / double(level_samples_)) : 0.0); }
  double LevelGiven() const { return double(level_bytes_) / block_align_ / rate_; }
  std::string LevelName() const {  // (<mod>/<folder>/<file>)
    const std::filesystem::path p = song_.lexically_normal(), d = p.parent_path();
    const auto u = (d.parent_path().filename() / d.filename() / p.filename()).generic_u8string();
    return std::string(u.begin(), u.end());
  }
  void LevelStep() {  // (after each Feed while it plays)
    XAUDIO2_VOICE_STATE state = {};
    voice_->GetState(&state);
    level_played_ = std::max<uint64_t>(level_played_, state.SamplesPlayed);  // (0 again once the stream has ended)
    if (!level_started_) {
      level_started_ = true;
      REXLOG_INFO("sound level: start {} volume {:.3f}, its first {:.2f} s: average {:.1f} dB, peak {:.1f} dB", LevelName(),
                  level_volume_, LevelGiven(), LevelRms(level_sum_), LevelDb(level_peak_));
    }
    if (level_whole_ && level_peak_ == 0.0f && !level_zero_said_ && LevelGiven() >= 2.0) {  // (a loop may never end in a test)
      level_zero_said_ = true;
      REXLOG_WARN("sound level: SILENT {}: {:.2f} s given, all of it zero", LevelName(), LevelGiven());
    }
  }
  void LevelEnd() {  // (StopVoice, the voice still there)
    XAUDIO2_VOICE_STATE state = {};
    voice_->GetState(&state);
    level_played_ = std::max<uint64_t>(level_played_, state.SamplesPlayed);
    if (ended_ && !state.BuffersQueued && !engine_lost_) level_played_ = level_bytes_ / block_align_;  // (to its end)
    const double played = double(level_played_) / rate_;
    REXLOG_INFO("sound level: end {} volume {:.3f} (highest {:.3f}), average {:.1f} dB, peak {:.1f} dB, at its volume {:.1f} dB, "
                "{:.2f} s given, {:.2f} s played{}", LevelName(), level_volume_, level_top_, LevelRms(level_sum_),
                LevelDb(level_peak_), LevelRms(level_heard_), LevelGiven(), played,
                level_peak_ == 0.0f && !level_whole_ && !ended_ ? ", stopped before its sound came" : "");
    if (level_peak_ == 0.0f && !level_zero_said_ && (level_whole_ || ended_))
      REXLOG_WARN("sound level: SILENT {}: {:.2f} s given, all of it zero", LevelName(), LevelGiven());
    if (!level_played_ && !voice_paused_ && std::chrono::steady_clock::now() - opened_at_ > std::chrono::seconds(1))
      REXLOG_WARN("sound level: NOT PLAYED {}: {:.2f} s given, none of it played", LevelName(), LevelGiven());
  }

  void StopVoice() {
    if (voice_) {
      if (LevelsOn()) LevelEnd();
      voice_->DestroyVoice();  // stops it and drops its queue
      voice_ = nullptr;
    }
    reader_.Reset();
  }

  void UpdateVolume() {
    if (const float p = pitch_; p != pitch_set_ && SUCCEEDED(voice_->SetFrequencyRatio(p))) pitch_set_ = p;
    float game;
    {
      std::lock_guard lock(mutex_);
      game = game_volume_;
    }
    float v = game * song_gain_;  // (the song's own: a mod's theme_gain=)
    level_volume_ = v;
    const bool muted = rex::cvar::GetFlagByName("audio_mute") == "true";
    if (muted) v = 0.0f;
    if (v != volume_) {
      if (log_volume_)  // (as a song starts and when it changes: a silent song shows here)
        REXLOG_INFO("user music: volume {:.2f} (the game's {:.2f}, theme_gain {:.2f}{})", v, game, song_gain_,
                    muted ? ", audio_mute" : "");
      volume_ = v;
      voice_->SetVolume(v);
    }
  }

  // Tops the voice's queue up with decoded audio.
  void Feed() {
    XAUDIO2_VOICE_STATE state = {};
    voice_->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    uint32_t queued = state.BuffersQueued;
    while (!ended_ && queued < kQueued) {
      std::vector<uint8_t>& slot = slots_[next_slot_];
      slot.clear();
      bool rewound = false;
      while (slot.size() < bytes_per_buffer_) {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        if (FAILED(reader_->ReadSample(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr,
                                       &flags, nullptr, &sample)) ||
            (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) {
          // (a looped .wav goes on from its top without a gap: opened again it is silent for a moment every turn. Twice
          // in a row with nothing read: an empty file)
          if (!once_ && !(flags & MF_SOURCE_READERF_ERROR) && !rewound && song_.extension() == ".wav") {
            PROPVARIANT top = {};
            top.vt = VT_I8;
            rewound = SUCCEEDED(reader_->SetCurrentPosition(GUID_NULL, top));
            if (rewound) continue;
          }
          ended_ = true;
          break;
        }
        if (!sample) continue;
        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) continue;
        BYTE* data = nullptr;
        DWORD length = 0;
        if (SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
          slot.insert(slot.end(), data, data + length);
          if (length) rewound = false;
          buffer->Unlock();
        }
      }
      slot.resize(slot.size() - slot.size() % block_align_);
      if (slot.empty()) break;
      if (LevelsOn()) LevelFed(slot);
      XAUDIO2_BUFFER xb = {};
      xb.AudioBytes = uint32_t(slot.size());
      xb.pAudioData = slot.data();
      if (ended_) xb.Flags = XAUDIO2_END_OF_STREAM;
      if (FAILED(voice_->SubmitSourceBuffer(&xb))) {
        ended_ = true;
        break;
      }
      // Never more than kQueued < kSlots queued, so the slot written next is
      // one XAudio2 has finished with.
      next_slot_ = (next_slot_ + 1) % kSlots;
      ++queued;
    }
  }

  std::atomic<bool> once_;
  std::atomic<bool> active_{false};
  // Requests (any thread).
  std::mutex mutex_;
  std::condition_variable wake_;
  std::filesystem::path request_;
  bool has_request_ = false;
  bool paused_ = false;
  float game_volume_ = 1.0f;
  float song_gain_ = 1.0f;
  float pending_gain_ = 0.0f;  // (PlayAt's, until the player thread takes the request)
  float clip_gain_ = 0.0f;     // (the player thread's: the request's PlayAt gain, 0 = SongGain)
  std::atomic<bool> log_volume_{false};  // (the user-music player: LogVolume)

  // The player thread's own.
  ComPtr<IXAudio2> xaudio2_;
  IXAudio2MasteringVoice* master_ = nullptr;
  EngineEvents events_;
  std::atomic<bool> engine_lost_{false};
  std::atomic<long> engine_error_{0};
  bool test_lost_done_ = false;
  std::chrono::steady_clock::time_point opened_at_{};
  bool checked_ = true;
  IXAudio2SourceVoice* voice_ = nullptr;
  ComPtr<IMFSourceReader> reader_;
  std::filesystem::path song_;
  bool ended_ = false;
  bool voice_paused_ = true;
  float volume_ = -1.0f;
  std::atomic<float> pitch_{1.0f};
  float pitch_set_ = 1.0f;
  uint32_t block_align_ = 1;
  uint32_t rate_ = 48000;
  std::atomic<int64_t> origin_us_{0};
  uint32_t bytes_per_buffer_ = 0;
  std::array<std::vector<uint8_t>, kSlots> slots_;
  uint32_t next_slot_ = 0;
  // (SVR2011_TEST_SOUND_LEVELS: this sound's)
  float level_volume_ = 0, level_top_ = 0, level_peak_ = 0;
  double level_sum_ = 0, level_heard_ = 0;  // (as decoded; at its volume)
  uint64_t level_samples_ = 0, level_bytes_ = 0, level_played_ = 0;
  bool level_started_ = false, level_zero_said_ = false, level_whole_ = true;
};

#elif defined(__ANDROID__)

// Android: the phone's own decoders (NDK AMediaExtractor + AMediaCodec: mp3,
// m4a / aac, flac, wav...) into an SDL audio stream, on a thread of its own.
// A plain .wav (16-bit PCM) is read by itself, without a decoder: it starts at once, and a looped one goes on from its top
// without a gap.
class PcmFile {
 public:
  int rate = 0, channels = 0;
  int64_t bytes = 0;
  bool Open(const std::filesystem::path& path) {
    Close();
    in_.open(path, std::ios::binary);
    char id[12];
    if (!in_.read(id, 12) || std::memcmp(id, "RIFF", 4) || std::memcmp(id + 8, "WAVE", 4)) return Close(), false;
    in_.seekg(0, std::ios::end);
    const int64_t size = in_.tellg();
    for (int64_t at = 12; at + 8 <= size;) {
      uint8_t head[8], f[16];
      in_.seekg(at);
      if (!in_.read(reinterpret_cast<char*>(head), 8)) break;
      const int64_t n = head[4] | head[5] << 8 | head[6] << 16 | int64_t(head[7]) << 24;
      at += 8;
      if (!std::memcmp(head, "fmt ", 4)) {
        if (n < 16 || !in_.read(reinterpret_cast<char*>(f), 16)) break;
        if ((f[0] | f[1] << 8) != 1 || (f[14] | f[15] << 8) != 16) break;  // (another kind: the phone's decoder)
        channels = f[2] | f[3] << 8;
        rate = f[4] | f[5] << 8 | f[6] << 16 | int32_t(f[7]) << 24;
      } else if (!std::memcmp(head, "data", 4)) {
        if (channels < 1 || channels > 8 || rate < 1) break;
        bytes = std::min(n, size - at) / (2 * channels) * (2 * channels);
        if (bytes <= 0) break;
        top_ = at, at_ = 0;
        in_.seekg(top_);
        return true;
      }
      at += n + (n & 1);
    }
    return Close(), false;
  }
  explicit operator bool() const { return bytes > 0; }
  void Close() {
    if (in_.is_open()) in_.close();
    in_.clear();
    rate = channels = 0, bytes = 0;
  }
  // The next piece (whole frames); empty at the end.
  bool Read(std::vector<char>* out, int64_t want) {
    want = std::min(want / (2 * channels) * (2 * channels), bytes - at_);
    out->resize(size_t(std::max<int64_t>(want, 0)));
    if (want <= 0 || !in_.read(out->data(), want)) return out->clear(), false;
    at_ += want;
    return true;
  }
  void Rewind() {
    in_.clear();
    in_.seekg(top_);
    at_ = 0;
  }

 private:
  std::ifstream in_;
  int64_t top_ = 0, at_ = 0;
};

class Player {
 public:
  explicit Player(bool once = false) : once_(once) {}
  void LogVolume() { log_volume_ = true; }
  void Play(std::filesystem::path path, bool once) {
    once_ = once;
    Play(std::move(path));
  }
  // A song is playing or paused (not yet at its end, for a clip).
  bool Active() const { return active_; }
  int64_t Origin() const { return level_.Origin(); }  // (known with SVR2011_TEST_SOUND_LEVELS=1 only)
  // As Play, at `gain` (a factor) for this file only - a clip's own level, whatever its name (every mod's
  // announcer call is voice.mp3).
  void PlayAt(std::filesystem::path path, float gain, bool once) {  // (gain 0: the file's own, SetSongGain)
    once_ = once;
    PlayAt(std::move(path), gain);
  }
  void PlayAt(std::filesystem::path path, float gain) {
    {
      std::lock_guard lock(mutex_);
      pending_gain_ = gain;
    }
    Play(std::move(path));
  }
  void Play(std::filesystem::path path) {
    std::lock_guard lock(mutex_);
    active_ = !path.empty();
    request_ = std::move(path);
    has_request_ = true;
    paused_ = false;
    wake_.notify_one();
  }
  void Stop() {
    std::lock_guard lock(mutex_);
    active_ = false;
    request_.clear();
    has_request_ = true;
    wake_.notify_one();
  }
  void Pause(bool paused) {
    std::lock_guard lock(mutex_);
    paused_ = paused;
    wake_.notify_one();
  }
  void SetPitch(float rate) { pitch_ = std::clamp(rate, 0.5f, 2.0f); }
  void SetVolume(float volume) {
    std::lock_guard lock(mutex_);
    game_volume_ = std::clamp(volume, 0.0f, 1.0f);
  }

  void Run() {
    for (;;) {
      std::filesystem::path request;
      bool has_request, paused;
      {
        std::unique_lock lock(mutex_);
        wake_.wait_for(lock, Playing() ? std::chrono::milliseconds(20) : std::chrono::hours(1),
                       [&] { return has_request_ || (Playing() && paused_ != stream_paused_); });
        has_request = std::exchange(has_request_, false);
        request = request_;
        clip_gain_ = std::exchange(pending_gain_, 0.0f);
        paused = paused_;
      }
      if (has_request) {
        Close();
        song_ = request;
        if (!song_.empty() && !Open(song_)) song_.clear();
        if (song_.empty()) Over();
      }
      if (!Playing()) continue;
      if (paused != stream_paused_) {
        paused ? SDL_PauseAudioStreamDevice(stream_) : SDL_ResumeAudioStreamDevice(stream_);
        stream_paused_ = paused;
        level_.Paused();
        const auto now = std::chrono::steady_clock::now();
        if (paused) paused_at_ = now;
        else if (paused_at_ != std::chrono::steady_clock::time_point{}) started_ += now - paused_at_;  // (a pause isn't played time)
      }
      UpdateVolume();
      if (stream_paused_) {
        if (once_) Feed();  // (ready to sound the moment it is let go)
        continue;
      }
      Feed();
      if (LevelMeter::On()) level_.Step(SDL_GetAudioStreamQueued(stream_), bytes_per_second_);
      // (a sound played once is over at its length + 2 s whatever the decoder
      // and the stream say: on some phones neither reported the end)
      const auto played = std::chrono::steady_clock::now() - started_;
      const bool overdue = once_ && duration_us_ > 0 &&
                           played > std::chrono::microseconds(duration_us_) + std::chrono::seconds(2);
      if (overdue) REXLOG_INFO("user music: {} over by its length ({} s)", song_.filename().string(), duration_us_ / 1000000);
      // (decoded to the end: over once the stream has at most ~20 ms left or
      // stops draining - on some phones it never reached 0)
      bool drained = false;
      if (ended_) {
        const int queued = SDL_GetAudioStreamQueued(stream_);
        const auto now = std::chrono::steady_clock::now();
        if (queued != last_queued_) last_queued_ = queued, queued_since_ = now;
        drained = queued <= bytes_per_second_ / 50 || now - queued_since_ > std::chrono::milliseconds(250);
      }
      if (drained || overdue) {  // from the top again, until stopped (a clip: once)
        Close();
        if (once_ || !Open(song_)) song_.clear(), Over();
      }
    }
  }

 private:
  // What this thread played is over - unless something else has been asked for meanwhile: a Stop and a Play right after it (a page's sound
  // replaced by the next one) left the new sound playing but not "active", so its voice counted as free (30 Dec, Story Designer's sounds).
  void Over() {
    std::lock_guard lock(mutex_);
    if (!has_request_) active_ = false;
  }
  bool Playing() const { return codec_ || pcm_; }
  bool Open(const std::filesystem::path& path) {
    song_gain_ = clip_gain_ > 0.0f ? clip_gain_ : SongGain(path);
    if (song_gain_ != 1.0f)
      REXLOG_INFO("user music: {} at {:.1f} dB (theme_gain)", path.filename().string(), 20.0f * std::log10(song_gain_));
    if (path.extension() == ".wav" && pcm_.Open(path)) {
      SetFormat(pcm_.rate, pcm_.channels);
      if (!stream_) return Close(), false;
      duration_us_ = pcm_.bytes * 1000000 / bytes_per_second_;
      Fresh();
      return true;
    }
    fd_ = open(path.c_str(), O_RDONLY);
    if (fd_ < 0) {
      REXLOG_WARN("user music: cannot open {}", path.string());
      return false;
    }
    const off64_t size = lseek64(fd_, 0, SEEK_END);
    extractor_ = AMediaExtractor_new();
    if (AMediaExtractor_setDataSourceFd(extractor_, fd_, 0, size) != AMEDIA_OK) {
      REXLOG_WARN("user music: cannot read {}", path.string());
      Close();
      return false;
    }
    for (size_t i = 0; i < AMediaExtractor_getTrackCount(extractor_) && !codec_; ++i) {
      AMediaFormat* format = AMediaExtractor_getTrackFormat(extractor_, i);
      const char* mime = nullptr;
      if (AMediaFormat_getString(format, AMEDIAFORMAT_KEY_MIME, &mime) && mime &&
          std::strncmp(mime, "audio/", 6) == 0) {
        AMediaExtractor_selectTrack(extractor_, i);
        codec_ = AMediaCodec_createDecoderByType(mime);
        if (codec_ && (AMediaCodec_configure(codec_, format, nullptr, nullptr, 0) != AMEDIA_OK ||
                       AMediaCodec_start(codec_) != AMEDIA_OK)) {
          AMediaCodec_delete(codec_);
          codec_ = nullptr;
        }
        int32_t rate = 0, channels = 0;
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);
        SetFormat(rate, channels);
        int64_t duration = 0;
        duration_us_ = AMediaFormat_getInt64(format, AMEDIAFORMAT_KEY_DURATION, &duration) ? duration : 0;
      }
      AMediaFormat_delete(format);
    }
    if (!codec_ || !stream_) {
      REXLOG_WARN("user music: cannot decode {}", path.string());
      Close();
      return false;
    }
    Fresh();
    return true;
  }
  void Fresh() {
    ended_ = input_done_ = false;
    drain_rounds_ = 0;
    last_queued_ = -1;
    started_ = std::chrono::steady_clock::now();
    paused_at_ = {};
    stream_paused_ = true;  // started by the loop (unless paused)
    volume_ = -1.0f;
    pitch_ = pitch_set_ = 1.0f;
    SDL_SetAudioStreamFrequencyRatio(stream_, 1.0f);
    level_.Begin(song_, once_);
  }

  // The decoder's output (16-bit PCM): the stream's input format.
  void SetFormat(int32_t rate, int32_t channels) {
    if (rate <= 0 || channels <= 0) return;
    SDL_AudioSpec spec = {SDL_AUDIO_S16, channels, rate};
    if (!stream_) {
      stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
      if (!stream_) REXLOG_WARN("user music: no audio output ({})", SDL_GetError());
    } else {
      SDL_SetAudioStreamFormat(stream_, &spec, nullptr);
    }
    bytes_per_second_ = rate * channels * 2;
  }

  void Close() {
    if (stream_ && LevelMeter::On()) level_.End(SDL_GetAudioStreamQueued(stream_), bytes_per_second_, ended_, stream_paused_);
    pcm_.Close();
    if (codec_) {
      AMediaCodec_stop(codec_);
      AMediaCodec_delete(codec_);
      codec_ = nullptr;
    }
    if (extractor_) {
      AMediaExtractor_delete(extractor_);
      extractor_ = nullptr;
    }
    if (fd_ >= 0) {
      close(fd_);
      fd_ = -1;
    }
    if (stream_) SDL_PauseAudioStreamDevice(stream_), SDL_ClearAudioStream(stream_);
  }

  void UpdateVolume() {
    if (const float p = pitch_; p != pitch_set_ && SDL_SetAudioStreamFrequencyRatio(stream_, p)) pitch_set_ = p;
    float game;
    {
      std::lock_guard lock(mutex_);
      game = game_volume_;
    }
    float v = game * song_gain_;  // (the song's own: a mod's theme_gain=)
    level_.Volume(v);
    const bool muted = rex::cvar::GetFlagByName("audio_mute") == "true";
    if (muted) v = 0.0f;
    if (v != volume_) {
      if (log_volume_)  // (as a song starts and when it changes: a silent song shows here)
        REXLOG_INFO("user music: volume {:.2f} (the game's {:.2f}, theme_gain {:.2f}{})", v, game, song_gain_,
                    muted ? ", audio_mute" : "");
      volume_ = v;
      SDL_SetAudioStreamGain(stream_, v);
    }
  }

  // Keeps ~0.3 s decoded audio queued on the stream.
  void Feed() {
    if (pcm_) {
      bool rewound = false;  // (twice in a row with nothing read: the file has gone)
      while (!ended_ && SDL_GetAudioStreamQueued(stream_) < int(bytes_per_second_ * 0.3)) {
        if (pcm_.Read(&piece_, bytes_per_second_ / 10)) {
          rewound = false;
          SDL_PutAudioStreamData(stream_, piece_.data(), int(piece_.size()));
          level_.Fed(piece_.data(), piece_.size(), bytes_per_second_);
        } else if (!once_ && !rewound) {
          rewound = true;
          pcm_.Rewind();
        } else {
          ended_ = true;
          SDL_FlushAudioStream(stream_);
        }
      }
      return;
    }
    while (!ended_ && SDL_GetAudioStreamQueued(stream_) < int(bytes_per_second_ * 0.3)) {
      if (!input_done_) {
        const ssize_t in = AMediaCodec_dequeueInputBuffer(codec_, 2000);
        if (in >= 0) {
          size_t capacity = 0;
          uint8_t* buffer = AMediaCodec_getInputBuffer(codec_, size_t(in), &capacity);
          const ssize_t n = AMediaExtractor_readSampleData(extractor_, buffer, capacity);
          if (n < 0) {
            AMediaCodec_queueInputBuffer(codec_, size_t(in), 0, 0, 0,
                                         AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
            input_done_ = true;
            REXLOG_INFO("user music: {}: all read", song_.filename().string());
          } else {
            AMediaCodec_queueInputBuffer(codec_, size_t(in), 0, size_t(n),
                                         uint64_t(AMediaExtractor_getSampleTime(extractor_)), 0);
            AMediaExtractor_advance(extractor_);
          }
        }
      }
      AMediaCodecBufferInfo info = {};
      const ssize_t out = AMediaCodec_dequeueOutputBuffer(codec_, &info, 2000);
      if (out >= 0) {
        drain_rounds_ = 0;
        size_t capacity = 0;
        const uint8_t* data = AMediaCodec_getOutputBuffer(codec_, size_t(out), &capacity);
        if (data && info.size > 0) {
          SDL_PutAudioStreamData(stream_, data + info.offset, info.size);
          level_.Fed(data + info.offset, size_t(info.size), bytes_per_second_);
        }
        AMediaCodec_releaseOutputBuffer(codec_, size_t(out), false);
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
          ended_ = true;
          REXLOG_INFO("user music: {}: decoded to the end", song_.filename().string());
        }
      } else if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        AMediaFormat* format = AMediaCodec_getOutputFormat(codec_);
        int32_t rate = 0, channels = 0;
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);
        AMediaFormat_delete(format);
        SetFormat(rate, channels);
      } else if (out == AMEDIACODEC_INFO_TRY_AGAIN_LATER && input_done_) {
        // (draining: wait for the next round. Some decoders never hand back
        // a buffer flagged END_OF_STREAM: nothing more for ~0.5 s after the
        // last input is the end too - else a song played once never ends)
        if (++drain_rounds_ > 25 && !ended_) {
          ended_ = true;
          REXLOG_INFO("user music: {}: decoder done (no end flag)", song_.filename().string());
        }
        break;
      }
    }
  }

  // Requests (any thread).
  std::atomic<bool> once_;
  std::atomic<bool> active_{false};
  std::mutex mutex_;
  std::condition_variable wake_;
  std::filesystem::path request_;
  bool has_request_ = false;
  bool paused_ = false;
  float game_volume_ = 1.0f;
  float song_gain_ = 1.0f;
  float pending_gain_ = 0.0f;  // (PlayAt's, until the player thread takes the request)
  float clip_gain_ = 0.0f;     // (the player thread's: the request's PlayAt gain, 0 = SongGain)
  std::atomic<bool> log_volume_{false};  // (the user-music player: LogVolume)

  // The player thread's own.
  std::filesystem::path song_;
  int fd_ = -1;
  PcmFile pcm_;
  std::vector<char> piece_;
  LevelMeter level_;
  AMediaExtractor* extractor_ = nullptr;
  AMediaCodec* codec_ = nullptr;
  SDL_AudioStream* stream_ = nullptr;
  int bytes_per_second_ = 1;
  bool ended_ = false, input_done_ = false;
  int drain_rounds_ = 0;  // rounds without output since the last input
  int64_t duration_us_ = 0;  // the song's length (0: unknown)
  int last_queued_ = -1;     // the stream's queued bytes, and since when
  std::chrono::steady_clock::time_point queued_since_{};
  std::chrono::steady_clock::time_point started_{}, paused_at_{};
  bool stream_paused_ = true;
  float volume_ = -1.0f;
  std::atomic<float> pitch_{1.0f};
  float pitch_set_ = 1.0f;
};

#elif defined(__SWITCH__)
#include "nx_music_player.h"
#endif

Player* g_player = nullptr;  // lives for the whole run
Player* g_clips = nullptr;   // short clips, played once (PlayClip)

}  // namespace

std::filesystem::path UserMusicFolder() { return g_folder; }

void PlayClip(const std::filesystem::path& file, float db) {
  if (g_clips) g_clips->PlayAt(file, std::pow(10.0f, std::clamp(db, -40.0f, 12.0f) / 20.0f));
}

bool DecodeSound(const std::filesystem::path& file, double most_seconds, std::vector<float>* mono, int* rate) {
  mono->clear(), *rate = 0;
  // One piece of it: 16-bit or float, folded to one channel. False: enough.
  int channels = 0;
  const auto add = [&](const auto* v, size_t n, float scale) {
    if (channels < 1 || *rate < 1) return true;
    for (size_t i = 0; i + size_t(channels) <= n; i += size_t(channels)) {
      float sum = 0;
      for (int c = 0; c < channels; ++c) sum += float(v[i + size_t(c)]) * scale;
      mono->push_back(sum / float(channels));
    }
    return double(mono->size()) < most_seconds * *rate;
  };
#if defined(_WIN32)
  if (!LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) || !LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
    return false;  // (Windows N without the Media Feature Pack)
  const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
  if (SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
    {
      const DWORD stream = DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
      ComPtr<IMFSourceReader> reader;
      ComPtr<IMFMediaType> want, got;
      UINT32 hz = 0, count = 0;
      if (SUCCEEDED(MFCreateSourceReaderFromURL(file.c_str(), nullptr, &reader)) && SUCCEEDED(MFCreateMediaType(&want))) {
        reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        reader->SetStreamSelection(stream, TRUE);
        want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
        const auto format = [&] {
          got.Reset();
          if (FAILED(reader->GetCurrentMediaType(stream, &got)) || FAILED(got->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &hz)) ||
              FAILED(got->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &count)))
            return false;
          *rate = int(hz), channels = int(count);
          return true;
        };
        bool more = SUCCEEDED(reader->SetCurrentMediaType(stream, nullptr, want.Get())) && format();
        while (more) {
          DWORD flags = 0;
          ComPtr<IMFSample> sample;
          if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, nullptr, &sample)) || (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) break;
          if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !format()) break;
          ComPtr<IMFMediaBuffer> buffer;
          BYTE* data = nullptr;
          DWORD length = 0;
          if (!sample || FAILED(sample->ConvertToContiguousBuffer(&buffer)) || FAILED(buffer->Lock(&data, nullptr, &length))) continue;
          more = add(reinterpret_cast<const float*>(data), length / sizeof(float), 1.0f);
          buffer->Unlock();
        }
      }
    }
    MFShutdown();
  }
  if (com) CoUninitialize();
#elif defined(__ANDROID__)
  const int fd = open(file.c_str(), O_RDONLY);
  if (fd < 0) return false;
  AMediaExtractor* extractor = AMediaExtractor_new();
  AMediaCodec* codec = nullptr;
  const off64_t size = lseek64(fd, 0, SEEK_END);
  const auto format = [&](AMediaFormat* f) {
    int32_t hz = 0, count = 0;
    AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, &hz);
    AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &count);
    if (hz > 0 && count > 0) *rate = hz, channels = count;
  };
  if (AMediaExtractor_setDataSourceFd(extractor, fd, 0, size) == AMEDIA_OK)
    for (size_t i = 0; i < AMediaExtractor_getTrackCount(extractor) && !codec; ++i) {
      AMediaFormat* f = AMediaExtractor_getTrackFormat(extractor, i);
      const char* mime = nullptr;
      if (AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &mime) && mime && !std::strncmp(mime, "audio/", 6)) {
        AMediaExtractor_selectTrack(extractor, i);
        codec = AMediaCodec_createDecoderByType(mime);
        if (codec && (AMediaCodec_configure(codec, f, nullptr, nullptr, 0) != AMEDIA_OK || AMediaCodec_start(codec) != AMEDIA_OK)) {
          AMediaCodec_delete(codec);
          codec = nullptr;
        }
        format(f);
      }
      AMediaFormat_delete(f);
    }
  bool more = codec != nullptr, all_in = false;
  for (int idle = 0; more && idle < 100;) {  // (some decoders never flag the end: 100 rounds without output are one)
    if (!all_in)
      if (const ssize_t in = AMediaCodec_dequeueInputBuffer(codec, 2000); in >= 0) {
        size_t room = 0;
        uint8_t* to = AMediaCodec_getInputBuffer(codec, size_t(in), &room);
        const ssize_t n = to ? AMediaExtractor_readSampleData(extractor, to, room) : -1;
        all_in = n < 0;
        AMediaCodec_queueInputBuffer(codec, size_t(in), 0, all_in ? 0 : size_t(n), all_in ? 0 : uint64_t(AMediaExtractor_getSampleTime(extractor)),
                                     all_in ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0);
        if (!all_in) AMediaExtractor_advance(extractor);
      }
    AMediaCodecBufferInfo info = {};
    const ssize_t out = AMediaCodec_dequeueOutputBuffer(codec, &info, 5000);
    if (out >= 0) {
      idle = 0;
      size_t room = 0;
      const uint8_t* data = AMediaCodec_getOutputBuffer(codec, size_t(out), &room);
      if (data && info.size > 0) {
        std::vector<int16_t> piece(size_t(info.size) / 2);
        std::memcpy(piece.data(), data + info.offset, piece.size() * 2);
        more = add(piece.data(), piece.size(), 1.0f / 32768.0f);
      }
      AMediaCodec_releaseOutputBuffer(codec, size_t(out), false);
      if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) more = false;
    } else if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
      AMediaFormat* f = AMediaCodec_getOutputFormat(codec);
      format(f);
      AMediaFormat_delete(f);
    } else {
      ++idle;
    }
  }
  if (codec) AMediaCodec_stop(codec), AMediaCodec_delete(codec);
  AMediaExtractor_delete(extractor);
  close(fd);
#elif defined(__SWITCH__)
  thread_local const bool started = (nx::MediaThreadStart(), true);
  (void)started;
  nx::AudioReader reader;
  std::string error;
  if (!reader.Open(file, &error)) return false;
  std::vector<int16_t> piece;
  for (bool more = true; more && reader.Read(&piece);) {
    *rate = reader.rate(), channels = reader.channels();
    more = add(piece.data(), piece.size(), 1.0f / 32768.0f);
  }
#endif
  return !mono->empty() && *rate > 0;
}

// Host sounds (media mods): a pool of players, each one sound at a time.
namespace {
std::mutex g_pool_mutex;
std::vector<Player*> g_pool;
// A handle is its player plus kPool for each sound that player had before, so a number kept past its sound's end never
// means the next one's. It stays below 0x00800000 (media_mods.cpp gives the game 0x7F000001 + it as the sound's id).
constexpr int kPool = 16, kTurns = 0x80000;
std::array<int, kPool> g_pool_turn{};
Player* PoolPlayer(int h) {  // (g_pool_mutex held)
  if (h < 0 || size_t(h % kPool) >= g_pool.size() || h / kPool != g_pool_turn[size_t(h % kPool)]) return nullptr;
  return g_pool[size_t(h % kPool)];
}
}  // namespace

#if defined(__SWITCH__)
bool SongPlays(const std::filesystem::path& file) {
  static std::mutex mutex;
  static std::map<std::u16string, bool> known;
  std::lock_guard lock(mutex);
  const auto [it, fresh] = known.try_emplace(file.u16string(), false);
  if (fresh) {
    std::string error;
    it->second = nx::AudioReader().Open(file, &error);
    if (!it->second) REXLOG_WARN("user music: {} doesn't play here: {}", file.string(), error);
  }
  return it->second;
}
#endif

int HostSoundStart(const std::filesystem::path& file, bool loop, float volume, float gain_db) {
#if defined(__SWITCH__)
  if (!SongPlays(file)) return -1;  // (the game's own sound then)
#endif
  std::lock_guard lock(g_pool_mutex);
  size_t i = 0;
  while (i < g_pool.size() && g_pool[i]->Active()) ++i;
  if (i == g_pool.size()) {
    if (g_pool.size() >= size_t(kPool)) return -1;  // (enough at once)
    Player* p = new Player(true);
    g_pool.push_back(p);
    std::thread([p] {
#if defined(_WIN32)
      rex::thread::set_current_thread_name("Host sound");
#endif
      p->Run();
    }).detach();
  } else {
    g_pool_turn[i] = (g_pool_turn[i] + 1) % kTurns;
  }
  g_pool[i]->SetVolume(volume);
  g_pool[i]->PlayAt(file, gain_db ? std::pow(10.0f, gain_db / 20.0f) : 0.0f, !loop);
  return int(i) + kPool * g_pool_turn[i];
}
void HostSoundStop(int h) {
  std::lock_guard lock(g_pool_mutex);
  if (Player* p = PoolPlayer(h)) p->Stop();
}
void HostSoundPause(int h, bool paused) {
  std::lock_guard lock(g_pool_mutex);
  if (Player* p = PoolPlayer(h)) p->Pause(paused);
}
void HostSoundVolume(int h, float volume) {
  std::lock_guard lock(g_pool_mutex);
  if (Player* p = PoolPlayer(h)) p->SetVolume(volume);
}
void HostSoundPitch(int h, float rate) {
  std::lock_guard lock(g_pool_mutex);
  if (Player* p = PoolPlayer(h)) p->SetPitch(rate);
}
bool HostSoundActive(int h) {
  std::lock_guard lock(g_pool_mutex);
  const Player* p = PoolPlayer(h);
  return p && p->Active();
}
int HostSoundsActive() {
  std::lock_guard lock(g_pool_mutex);
  int n = 0;
  for (const Player* p : g_pool) n += p->Active();
  return n;
}
int64_t HostSoundOrigin(int h) {
  std::lock_guard lock(g_pool_mutex);
  if (const Player* p = PoolPlayer(h)) return p->Origin();
  return 0;
}

static std::vector<std::filesystem::path> FilesIn(const std::filesystem::path& folder) {
  std::vector<std::filesystem::path> songs;
  if (folder.empty()) return songs;
  std::error_code ec;
  for (auto s = std::filesystem::recursive_directory_iterator(
           folder, std::filesystem::directory_options::skip_permission_denied, ec);
       !ec && s != std::filesystem::recursive_directory_iterator(); s.increment(ec)) {
    std::error_code ec2;
    if (s->is_regular_file(ec2) && IsSong(s->path())) songs.push_back(s->path().lexically_relative(folder));
  }
  std::sort(songs.begin(), songs.end());
  return songs;
}

std::vector<std::filesystem::path> UserMusicSongs() { return FilesIn(g_folder); }

std::filesystem::path UserSoundsFolder() {
  static const std::filesystem::path test = [] {
    const char* e = std::getenv("SVR2011_SOUNDS");
    return std::filesystem::path(e ? e : "");
  }();
  if (!test.empty()) return test;
  return g_folder.empty() ? std::filesystem::path() : g_folder.parent_path() / "Sounds";
}

std::vector<std::filesystem::path> UserSounds() { return FilesIn(UserSoundsFolder()); }

void SetSongGain(const std::filesystem::path& file, float db) {
  db = std::clamp(db, -20.0f, 6.0f);
  std::lock_guard lock(g_gain_mutex);
  g_gains[GainKey(file)] = std::pow(10.0f, db / 20.0f);   // (0 dB kept too: a mod's theme copy isn't levelled again)
}

std::filesystem::path UserMusicSong(const std::string& name) {
  const std::u16string wanted = std::filesystem::path(std::u8string(name.begin(), name.end())).u16string();
  for (auto& [list, song] : Playlists())
    if (list == wanted) return song;
  return {};
}

std::filesystem::path GameUserSong(const std::u16string& name) {
  for (auto& [list, song] : GamePlaylists())
    if (list == name) return song;
  return {};
}

void InstallUserMusic(const std::filesystem::path& folder) {
  g_folder = folder;
  {
    std::lock_guard lock(g_gain_mutex);
    g_levels_path = folder / ".levels.txt";
  }
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);  // so players can find it
  std::filesystem::create_directories(UserSoundsFolder(), ec);
  g_player = new Player();
  g_player->LogVolume();
  std::thread([] {
#if defined(_WIN32)
    rex::thread::set_current_thread_name("User music");
#endif
    g_player->Run();
  }).detach();
  g_clips = new Player(true);
  std::thread([] {
#if defined(_WIN32)
    rex::thread::set_current_thread_name("Clips");
#endif
    g_clips->Run();
  }).detach();

  XmpApp::HostMusic music;
  music.list_playlists = [] {
    std::vector<std::u16string> names;
    for (auto& [name, song] : GamePlaylists()) names.push_back(name);
    REXLOG_INFO("user music: {} playlist(s) in {}", names.size(), g_folder.string());
    return names;
  };
  music.play = [](const std::u16string& name) {
    // The win (docs/VICTORY_SCENES.md 5): the game starts the song at the result, and the scene starts it again.
    // The song goes on through that; the owner's own track, if any, in its place.
    static std::u16string win_name;
    if (!WinMusicNow()) {
      win_name.clear();
    } else {
      if (win_name == name && g_player->Active()) {
        REXLOG_INFO("user music: the win's song started again: it goes on");
        return true;
      }
      win_name = name;
      std::filesystem::path track;
      float db = 0.0f;
      if (VictoryTrackOfPlaylist(name, &track, &db)) {
        REXLOG_INFO("user music: playing {} (the win's, {:+.1f} dB)", track.string(), db);
        JukeboxStopMyMusic();
        g_player->PlayAt(track, db ? std::pow(10.0f, db / 20.0f) : 1.0f);
        return true;
      }
    }
    for (auto& [list, song] : GamePlaylists()) {
      if (list == name) {
        REXLOG_INFO("user music: playing {}", song.string());
        JukeboxStopMyMusic();  // (the jukebox's MY MUSIC in the menus: jukebox.h)
        g_player->Play(song);
        return true;
      }
    }
    REXLOG_INFO("user music: no playlist named \"{}\" - nothing plays", std::filesystem::path(name).string());
    return false;
  };
  music.stop = [] {
    REXLOG_INFO("user music: stop");
    g_player->Stop();
  };
  music.pause = [] {
    REXLOG_INFO("user music: pause");
    g_player->Pause(true);
  };
  music.resume = [] {
    REXLOG_INFO("user music: resume");
    g_player->Pause(false);
  };
  music.set_volume = [](float volume) { g_player->SetVolume(volume); };
  // Test aid SVR2011_TEST_PLAYLIST_CHECK=1: at start, each name the game is given that GamePlaylists cut (39
  // characters, or a "~N" one) logged and played by that name - the entrance's lookup.
  if (std::getenv("SVR2011_TEST_PLAYLIST_CHECK")) {
    for (const auto& n : music.list_playlists()) {
      if (n.size() < kGameNameChars && n.find(u'~') == std::u16string::npos) continue;
      REXLOG_INFO("user music: test - game name \"{}\" ({} characters)", std::filesystem::path(n).string(), n.size());
      music.play(n);
      music.stop();
    }
  }
  XmpApp::SetHostMusic(std::move(music));
}

}  // namespace svr2011

// Saving an entrance whose music is USER PLAYLIST (CREATE AN ENTRANCE ->
// FINALIZE -> SAVE -> YES) waits in sub_8287DDB0 until the music manager is
// done (sub_8286FE30): the user song stopped and each channel of the game's
// music engine stopped - sub_8286F928 accepts channel flags 0, 0x01 or 0x20.
// The entrance-music channel the game paused (0x08) for the user song while
// the saved entrance already had one is never resumed, so the save waited
// forever on a frozen frame. A channel that is only paused counts as stopped
// here (the manager has already asked the channels to stop).
namespace {
std::atomic<uint32_t> g_channel_flags[3] = {0, 0, 0};  // last read, per channel
}

// Channel status: sub_825F31E8(engine, channel, &flags).
REX_EXTERN(__imp__sub_825F31E8);
REX_HOOK_RAW(sub_825F31E8) {
  const uint32_t channel = ctx.r4.u32, out = ctx.r5.u32;
  __imp__sub_825F31E8(ctx, base);
  if (channel < 3 && out) {
    g_channel_flags[channel] = __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + out));
  }
}

// "Channels stopped?" of the music manager's player (sub_8286F928).
REX_EXTERN(__imp__sub_8286F928);
REX_HOOK_RAW(sub_8286F928) {
  for (auto& f : g_channel_flags) f = 0;
  __imp__sub_8286F928(ctx, base);
  if (ctx.r3.u32) return;
  bool paused = false;
  for (auto& f : g_channel_flags) {
    const uint32_t flags = f;
    if (flags == 0x08) {
      paused = true;
    } else if (flags && !(flags & 0x21)) {
      return;  // really still playing
    }
  }
  if (paused) ctx.r3.u64 = 1;
}
