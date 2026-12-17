// The player's own music and movies on Switch, read with FFmpeg (port/switch/media/CMakeLists.txt):
// songs (mp3, m4a / aac, flac, wav, ogg) as 16-bit PCM, H.264 .mp4 movies as NV12 frames of a given size.
// One object per file and thread; nothing here is shared.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace svr2011::nx {

class AudioReader {
 public:
  AudioReader();
  ~AudioReader();
  bool Open(const std::filesystem::path& file, std::string* error);
  // The next samples, interleaved, `channels()` at `rate()` (both can change from one call to the next).
  // False: the end.
  bool Read(std::vector<int16_t>* samples);
  int rate() const { return rate_; }
  int channels() const { return channels_; }  // 1 or 2 (more: folded to 2)
  double seconds() const { return seconds_; }  // 0: unknown

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  int rate_ = 0, channels_ = 0;
  double seconds_ = 0;
};

class VideoReader {
 public:
  VideoReader();
  ~VideoReader();
  bool Open(const std::filesystem::path& file, std::string* error);
  int width() const { return width_; }
  int height() const { return height_; }
  double seconds() const { return seconds_; }
  // The next frame, scaled to w x h (even numbers): w * h bytes of Y, then w * h / 2 of UV pairs; its time from the
  // start. `late`: the reader is behind; frames no other frame needs aren't decoded. False: the end.
  bool Read(uint32_t w, uint32_t h, bool late, uint8_t* nv12, double* time);
  bool Restart();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  int width_ = 0, height_ = 0;
  double seconds_ = 0;
};

// The H.264 movie's facts, and whether one picture of it decodes.
bool ProbeVideo(const std::filesystem::path& file, double* seconds, uint32_t* w, uint32_t* h, std::string* error);

}  // namespace svr2011::nx
