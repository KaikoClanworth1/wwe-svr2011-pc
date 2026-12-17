// Part of src/music.cpp on Switch (inside its anonymous namespace): the player, with FFmpeg's readers (nx_media.h)
// into an SDL audio stream (sdl3_nx/sdl_nx.cpp mixes it with the game's sound). The calls are the other players'.
class Player {
 public:
  explicit Player(bool once = false) : once_(once) {}
  void LogVolume() { log_volume_ = true; }
  void Play(std::filesystem::path path) { Request(std::move(path), 0.0f, once_); }
  void Play(std::filesystem::path path, bool once) { Request(std::move(path), 0.0f, once); }
  // At `gain` (a factor) for this file only; 0: the file's own (SetSongGain).
  void PlayAt(std::filesystem::path path, float gain) { Request(std::move(path), gain, once_); }
  void PlayAt(std::filesystem::path path, float gain, bool once) { Request(std::move(path), gain, once); }
  void Stop() { Request({}, 0.0f, once_); }
  void Pause(bool paused) {
    std::lock_guard lock(mutex_);
    paused_ = paused;
    wake_.notify_one();
  }
  void SetVolume(float volume) {
    std::lock_guard lock(mutex_);
    volume_ = std::clamp(volume, 0.0f, 1.0f);
  }
  bool Active() const { return active_; }

  void Run() {
    svr2011::nx::MediaThreadStart();
    for (;;) {
      bool asked, paused, once;
      float volume;
      {
        std::unique_lock lock(mutex_);
        if (reader_) {
          wake_.wait_for(lock, std::chrono::milliseconds(20), [&] { return asked_; });
        } else {
          wake_.wait(lock, [&] { return asked_; });
        }
        asked = std::exchange(asked_, false);
        if (asked) song_ = request_, gain_ = request_gain_;
        paused = paused_, volume = volume_, once = once_;
      }
      if (asked) {
        Close();
        if (!song_.empty() && !Open()) Finished();
      }
      if (!reader_) continue;
      SetGain(volume);
      if (paused != stream_paused_) {
        paused ? SDL_PauseAudioStreamDevice(stream_) : SDL_ResumeAudioStreamDevice(stream_);
        stream_paused_ = paused;
      }
      if (paused) continue;
      Feed(once);
      if (ended_ && SDL_GetAudioStreamQueued(stream_) <= bytes_per_second_ / 50) {
        Close();
        Finished();
      }
    }
  }

 private:
  void Request(std::filesystem::path path, float gain, bool once) {
    std::lock_guard lock(mutex_);
    active_ = !path.empty();
    request_ = std::move(path);
    request_gain_ = gain;
    once_ = once;
    paused_ = false;
    asked_ = true;
    wake_.notify_one();
  }
  // Over, unless another song has been asked for meanwhile.
  void Finished() {
    std::lock_guard lock(mutex_);
    if (!asked_) active_ = false;
  }

  bool Open() {
    const float own = gain_ > 0.0f ? gain_ : SongGain(song_);
    song_gain_ = own;
    auto reader = std::make_unique<svr2011::nx::AudioReader>();
    std::string error;
    if (!reader->Open(song_, &error)) {
      REXLOG_WARN("user music: cannot play {}: {}", song_.string(), error);
      return false;
    }
    if (!stream_) {
      if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        REXLOG_WARN("user music: no audio output");
        return false;
      }
      const SDL_AudioSpec spec = {SDL_AUDIO_S16LE, reader->channels(), reader->rate()};
      stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    }
    reader_ = std::move(reader);
    rate_ = channels_ = 0;
    ended_ = false;
    stream_paused_ = true;  // (the loop starts it, unless paused)
    set_gain_ = -1.0f;
    cpu_from_ = svr2011::nx::MediaThreadSeconds();
    decoded_ = 0;
    REXLOG_INFO("user music: {}: {} Hz, {} channel(s), {:.1f} s", song_.filename().string(), reader_->rate(),
                reader_->channels(), reader_->seconds());
    return true;
  }
  void Close() {
    if (reader_ && decoded_ > 0)
      REXLOG_INFO("user music: {}: {:.1f} s decoded, {:.2f} ms of processor time a second", song_.filename().string(),
                  decoded_, (svr2011::nx::MediaThreadSeconds() - cpu_from_) * 1000.0 / decoded_);
    reader_.reset();
    if (stream_) SDL_PauseAudioStreamDevice(stream_), SDL_ClearAudioStream(stream_);
    stream_paused_ = true;
  }
  void SetGain(float volume) {
    const bool muted = rex::cvar::GetFlagByName("audio_mute") == "true";
    const float v = muted ? 0.0f : volume * song_gain_;
    if (v == set_gain_) return;
    if (log_volume_)
      REXLOG_INFO("user music: volume {:.2f} (the game's {:.2f}, theme_gain {:.2f}{})", v, volume, song_gain_,
                  muted ? ", audio_mute" : "");
    set_gain_ = v;
    SDL_SetAudioStreamGain(stream_, v);
  }
  // Keeps half a second decoded. A song that isn't played once goes on from its start with no gap.
  void Feed(bool once) {
    bool again = false;
    while (!ended_ && SDL_GetAudioStreamQueued(stream_) <= bytes_per_second_ / 2) {
      if (!reader_->Read(&samples_)) {
        std::string error;
        auto next = std::make_unique<svr2011::nx::AudioReader>();
        if (once || again || !next->Open(song_, &error)) {
          ended_ = true;
          return;
        }
        reader_ = std::move(next);
        again = true;  // (a file with no sound at all: not for ever)
        continue;
      }
      again = false;
      if (reader_->rate() != rate_ || reader_->channels() != channels_) {
        rate_ = reader_->rate(), channels_ = reader_->channels();
        const SDL_AudioSpec spec = {SDL_AUDIO_S16LE, channels_, rate_};
        SDL_SetAudioStreamFormat(stream_, &spec, nullptr);
        bytes_per_second_ = rate_ * channels_ * 2;
      }
      decoded_ += double(samples_.size()) / (double(rate_) * channels_);
      SDL_PutAudioStreamData(stream_, samples_.data(), int(samples_.size() * 2));
    }
  }

  std::atomic<bool> active_{false}, log_volume_{false};
  std::mutex mutex_;  // (the requests', any thread)
  std::condition_variable wake_;
  std::filesystem::path request_;
  float request_gain_ = 0.0f, volume_ = 1.0f;
  bool asked_ = false, paused_ = false, once_ = false;

  // The player thread's own.
  std::filesystem::path song_;
  std::unique_ptr<svr2011::nx::AudioReader> reader_;
  SDL_AudioStream* stream_ = nullptr;
  std::vector<int16_t> samples_;
  float gain_ = 0.0f, song_gain_ = 1.0f, set_gain_ = -1.0f;
  int rate_ = 0, channels_ = 0, bytes_per_second_ = 1;
  bool ended_ = false, stream_paused_ = true;
  double cpu_from_ = 0, decoded_ = 0;
};
