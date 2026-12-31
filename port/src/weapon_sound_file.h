// WWE SmackDown vs. Raw 2011 - a weapon mod's own sounds: the parts without the game (weapon_sounds.h has the rest).
// Tested alone: tools/dev/test_weapon_sounds.cpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <istream>
#include <iterator>
#include <string>
#include <vector>

namespace svr2011::weapon_sound {

// What a mod may bring. A blow, a landing or a break is over in a second or two. A file is held decoded for as long as the game runs, 0.1 MB a
// second: the limits keep a mod at 2.3 MB, and what is read as a match loads small on a phone too.
constexpr size_t kMostFiles = 4;                    // (for one event, taken in turn)
constexpr uint64_t kMostBytes = 2 * 1024 * 1024;    // a file (6 s of 48 kHz stereo in 24 bits are 1.7 MB)
constexpr double kMostSeconds = 6.0;                // a file
constexpr double kMostSecondsMod = 24.0;            // all of a mod's
constexpr int kRate = 48000;                        // (the game's mix)

inline std::string Lower(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

// Why a name can't be used, nullptr: it can. A plain file name in the mod's own folder: no way out of it, on any system.
inline const char* BadName(const std::string& n) {
  if (n.empty()) return "there is no name";
  if (n.size() > 100) return "the name is too long";
  for (const unsigned char c : n)
    if (c < 0x20 || std::strchr("/\\:<>\"|?*", c)) return "only a plain file name in the mod's own folder is taken";
  if (n[0] == '.' || n.back() == '.' || n.back() == ' ') return "only a plain file name in the mod's own folder is taken";
  const std::string l = Lower(n);
  if (l.size() < 5 || (l.compare(l.size() - 4, 4, ".wav") && l.compare(l.size() - 4, 4, ".mp3"))) return "it is no .wav and no .mp3";
  const std::string stem = l.substr(0, l.find('.'));
  const bool numbered = stem.size() == 4 && (!stem.compare(0, 3, "com") || !stem.compare(0, 3, "lpt")) && stem[3] >= '0' && stem[3] <= '9';
  if (numbered || stem == "con" || stem == "prn" || stem == "aux" || stem == "nul") return "Windows keeps that name for itself";
  return nullptr;
}

// "a.wav, b.wav" -> its names (an empty one between two commas is left out).
inline std::vector<std::string> Names(const std::string& value) {
  std::vector<std::string> out;
  for (size_t at = 0; at <= value.size();) {
    const size_t end = std::min(value.find(',', at), value.size());
    size_t a = at, b = end;
    while (a < b && (value[a] == ' ' || value[a] == '\t')) ++a;
    while (b > a && (value[b - 1] == ' ' || value[b - 1] == '\t' || value[b - 1] == '\r')) --b;
    if (b > a) out.push_back(value.substr(a, b - a));
    at = end + 1;
  }
  return out;
}

// A .wav (PCM of 8, 16, 24 or 32 bits, or 32-bit float) as one channel. nullptr: read; else why not.
inline const char* ReadWav(std::istream& in, std::vector<float>* mono, int* rate) {
  mono->clear();
  std::string d((std::istreambuf_iterator<char>(in)), {});
  const auto* p = reinterpret_cast<const uint8_t*>(d.data());
  const auto u16 = [&](size_t a) { return uint32_t(p[a] | p[a + 1] << 8); };
  const auto u32 = [&](size_t a) { return u16(a) | u16(a + 2) << 16; };
  if (d.size() < 12 || std::memcmp(p, "RIFF", 4) || std::memcmp(p + 8, "WAVE", 4)) return "it is no .wav file";
  uint32_t kind = 0, channels = 0, bits = 0, hz = 0;
  for (size_t at = 12; at + 8 <= d.size();) {
    const size_t n = std::min<size_t>(u32(at + 4), d.size() - at - 8), body = at + 8;
    if (!std::memcmp(p + at, "fmt ", 4) && n >= 16) {
      kind = u16(body), channels = u16(body + 2), hz = u32(body + 4), bits = u16(body + 14);
      if (kind == 0xFFFE && n >= 26) kind = u16(body + 24);  // (the long form: the kind is the first of its number)
    } else if (!std::memcmp(p + at, "data", 4)) {
      const bool pcm = kind == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32), real = kind == 3 && bits == 32;
      if ((!pcm && !real) || !channels || channels > 8 || hz < 4000 || hz > 192000) return "it is a kind of .wav that isn't read (PCM of 8 to 32 bits, or 32-bit float)";
      const size_t step = bits / 8, frame = step * channels, frames = n / frame;
      mono->resize(frames);
      for (size_t i = 0; i < frames; ++i) {
        float sum = 0;
        for (uint32_t c = 0; c < channels; ++c) {
          const uint8_t* s = p + body + i * frame + c * step;
          float v = 0;
          if (real) std::memcpy(&v, s, 4), v = std::isfinite(v) ? std::clamp(v, -4.0f, 4.0f) : 0.0f;
          else if (bits == 8) v = (float(s[0]) - 128.0f) / 128.0f;
          else {
            uint32_t w = 0;
            for (size_t k = 0; k < step; ++k) w |= uint32_t(s[k]) << (32 - 8 * step + 8 * k);
            v = float(int32_t(w)) / 2147483648.0f;
          }
          sum += v;
        }
        (*mono)[i] = sum / float(channels);
      }
      *rate = int(hz);
      return frames ? nullptr : "it is empty";
    }
    at = body + n + (n & 1);
  }
  return "it has no sound in it";
}

// At the mix's rate, as 16 bits.
inline std::vector<int16_t> AtMixRate(const std::vector<float>& in, int rate) {
  std::vector<int16_t> out;
  if (in.empty() || rate <= 0) return out;
  const auto at = [&](int64_t i) { return in[size_t(std::clamp<int64_t>(i, 0, int64_t(in.size()) - 1))]; };
  const size_t n = size_t(double(in.size()) * kRate / rate);
  out.resize(std::max<size_t>(n, 1));
  // (a faster file: what lies between two places is averaged, or it would come back as other tones)
  const double step = double(rate) / kRate;
  for (size_t i = 0; i < out.size(); ++i) {
    float v = 0;
    if (step > 1.0) {
      const double a = double(i) * step, b = a + step;
      double sum = 0;
      for (int64_t k = int64_t(a); double(k) < b; ++k) sum += at(k) * (std::min(b, double(k + 1)) - std::max(a, double(k)));
      v = float(sum / step);
    } else {
      const double x = double(i) * step;
      const int64_t k = int64_t(x);
      const float t = float(x - double(k)), p0 = at(k - 1), p1 = at(k), p2 = at(k + 1), p3 = at(k + 2);
      v = p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
    }
    out[i] = int16_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
  }
  return out;
}

// How far a sound carries: HCTP's curve for its rooms (hctp/audio.cpp Near), full within 200, silent from 2000 on, on the ground plane.
inline float Carries(float d) { return d <= 200.0f ? 1.0f : d >= 2000.0f ? 0.0f : 1.0f - std::sin(d / 2000.0f * 1.57079633f); }

// `count` places of a sound from `from` on into the game's mix: 256 samples a channel, left first, then right, big-endian floats.
inline void MixInto(uint8_t* frame, const int16_t* pcm, size_t count, float gain, float* peak) {
  for (size_t i = 0; i < count && i < 256; ++i) {
    const float add = float(pcm[i]) / 32768.0f * gain;
    *peak = std::max(*peak, std::fabs(add));
    for (size_t c = 0; c < 2; ++c) {
      uint8_t* at = frame + 1024 * c + 4 * i;
      uint32_t v = uint32_t(at[0]) << 24 | uint32_t(at[1]) << 16 | uint32_t(at[2]) << 8 | at[3];
      float f;
      std::memcpy(&f, &v, 4);
      f += add;
      std::memcpy(&v, &f, 4);
      at[0] = uint8_t(v >> 24), at[1] = uint8_t(v >> 16), at[2] = uint8_t(v >> 8), at[3] = uint8_t(v);
    }
  }
}

}  // namespace svr2011::weapon_sound
