// Test of src/weapon_sound_file.h, without the game: names, .wav kinds, the change to the mix's rate, the mix itself.
//   clang++ -std=c++20 -O1 -I src tools/dev/test_weapon_sounds.cpp -o <somewhere>/tws.exe
#include <cstdio>
#include <sstream>

#include "weapon_sound_file.h"

using namespace svr2011::weapon_sound;

namespace {
int bad = 0, checks = 0;
void Check(bool ok, const char* what) {
  ++checks;
  if (!ok) ++bad, std::printf("FAIL %s\n", what);
}
void Le(std::string& s, uint32_t v, int n) {
  for (int i = 0; i < n; ++i) s += char(v >> 8 * i);
}
// A tone of `hz` for `seconds`, half of full level, as a .wav of this kind.
std::string Wav(int kind, int bits, int channels, int rate, double hz, double seconds, bool longform = false) {
  std::string d;
  for (int i = 0; i < int(seconds * rate); ++i) {
    const double v = 0.5 * std::sin(6.283185307 * hz * i / rate);
    for (int c = 0; c < channels; ++c) {
      if (kind == 3) {
        const float f = float(v);
        d.append(reinterpret_cast<const char*>(&f), 4);
      } else if (bits == 8) {
        d += char(int(std::lround(v * 127)) + 128);
      } else {
        Le(d, uint32_t(int32_t(std::llround(v * 2147483647.0))) >> (32 - bits), bits / 8);
      }
    }
  }
  std::string f, s = "RIFF";
  Le(f, longform ? 0xFFFE : uint32_t(kind), 2), Le(f, uint32_t(channels), 2), Le(f, uint32_t(rate), 4), Le(f, uint32_t(rate * channels * bits / 8), 4);
  Le(f, uint32_t(channels * bits / 8), 2), Le(f, uint32_t(bits), 2);
  if (longform) Le(f, 22, 2), Le(f, uint32_t(bits), 2), Le(f, 0, 4), Le(f, uint32_t(kind), 2), f += std::string(14, '\0');
  Le(s, uint32_t(4 + 8 + f.size() + 8 + 3 + 1 + 8 + d.size()), 4);
  s += "WAVEfmt ", Le(s, uint32_t(f.size()), 4), s += f;
  s += "LIST", Le(s, 3, 4), s += std::string("abc\0", 4);  // (an odd piece between, with its filling)
  s += "data", Le(s, uint32_t(d.size()), 4), s += d;
  return s;
}
double Rms(const std::vector<int16_t>& v) {
  double s = 0;
  for (const int16_t x : v) s += double(x) * x;
  return v.empty() ? 0 : std::sqrt(s / double(v.size())) / 32768.0;
}
}  // namespace

int main() {
  for (const char* n : {"hit.wav", "Hit 1.MP3", "a-b_c.wav", "console.wav", "com.wav", "sch\xC3\xBCssel.wav", "a..wav"}) Check(!BadName(n), n);
  for (const char* n : {"", "../hit.wav", "a/b.wav", "a\\b.wav", "C:hit.wav", "/hit.wav", ".hit.wav", "..", "hit.ogg", "hit", ".wav", "hit.wav ", "hit.wav.",
                        "nul.wav", "COM1.wav", "lpt9.mp3", "aux.x.wav", "a\nb.wav", "hit.exe", "a*.wav"})
    Check(BadName(n) != nullptr, n);
  Check(BadName(std::string(120, 'a') + ".wav") != nullptr, "a long name");
  Check(Names("a.wav, b.wav ,,c.mp3\r") == std::vector<std::string>{"a.wav", "b.wav", "c.mp3"}, "names");
  Check(Names("").empty() && Names(" , ").empty(), "no names");

  struct { int kind, bits, channels, rate; bool longform; } kinds[] = {{1, 16, 1, 48000, false}, {1, 16, 2, 44100, false}, {1, 8, 1, 11025, false},
      {1, 24, 2, 96000, false}, {1, 32, 1, 22050, false}, {3, 32, 2, 48000, false}, {1, 24, 2, 48000, true}, {3, 32, 1, 44100, true}};
  for (const auto& k : kinds) {
    std::istringstream in(Wav(k.kind, k.bits, k.channels, k.rate, 440, 0.5, k.longform));
    std::vector<float> m;
    int rate = 0;
    const char* why = ReadWav(in, &m, &rate);
    char what[80];
    std::snprintf(what, sizeof(what), "wav kind %d, %d bits, %d channels, %d Hz: %s", k.kind, k.bits, k.channels, k.rate, why ? why : "");
    Check(!why && rate == k.rate && std::abs(int(m.size()) - k.rate / 2) <= 1, what);
    const auto out = AtMixRate(m, rate);
    Check(std::abs(int(out.size()) - 24000) <= 3 && std::fabs(Rms(out) - 0.35355) < 0.01, what);
    double worst = 0;
    for (size_t i = 100; i + 100 < out.size(); ++i) worst = std::max(worst, std::fabs(out[i] / 32767.0 - 0.5 * std::sin(6.283185307 * 440 * double(i) / 48000)));
    Check(worst < 0.03, "the tone is the same at the mix's rate");
  }
  for (const std::string& s : {std::string(), std::string("RIFF"), std::string("ID3 this is no wav at all"), Wav(1, 16, 1, 48000, 440, 0), Wav(2, 16, 1, 48000, 440, 0.1),
                               Wav(1, 16, 9, 48000, 440, 0.1), Wav(1, 16, 1, 48000, 440, 0.1).substr(0, 40)}) {
    std::istringstream in(s);
    std::vector<float> m;
    int rate = 0;
    Check(ReadWav(in, &m, &rate) != nullptr, "a bad .wav");
  }
  {  // (every cut of a good one: refused or read, never past its end)
    const std::string s = Wav(1, 24, 2, 48000, 440, 0.002, true);
    for (size_t n = 0; n < s.size(); ++n) {
      std::istringstream in(s.substr(0, n));
      std::vector<float> m;
      int rate = 0;
      ReadWav(in, &m, &rate);
    }
    Check(true, "cut files");
  }
  {
    std::vector<uint8_t> frame(1024 * 6, 0);
    std::vector<int16_t> pcm(300, 16384);
    float peak = 0;
    MixInto(frame.data(), pcm.data(), 300, 0.5f, &peak);
    MixInto(frame.data(), pcm.data(), 10, 0.5f, &peak);
    const auto at = [&](size_t c, size_t i) {
      const uint8_t* p = &frame[1024 * c + 4 * i];
      const uint32_t v = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
      float f;
      std::memcpy(&f, &v, 4);
      return f;
    };
    Check(at(0, 0) == 0.5f && at(1, 9) == 0.5f && at(0, 10) == 0.25f && at(1, 255) == 0.25f && at(2, 0) == 0.0f && at(5, 255) == 0.0f && peak == 0.25f, "the mix");
  }
  Check(Carries(0) == 1.0f && Carries(200) == 1.0f && Carries(2000) == 0.0f && Carries(600) > Carries(1200), "distance");
  std::printf("%d checks, %d failed\n", checks, bad);
  return bad ? 1 : 0;
}
