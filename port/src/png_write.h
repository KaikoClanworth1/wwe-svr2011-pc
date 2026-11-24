// WWE SmackDown vs. Raw 2011 - a small PNG writer (8-bit RGB, stored deflate: no zlib in the game) and an
// integer box shrink. The in-game report's screenshot and the test frame shots (native_renderer.cpp) use it.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace svr2011::png {

inline uint32_t Crc(const uint8_t* p, size_t n, uint32_t c = 0) {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  c = ~c;
  for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return ~c;
}

inline void Be32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }

// rgb: w * h * 3 bytes, rows top to bottom.
inline bool Write(const std::filesystem::path& file, const std::vector<uint8_t>& rgb, uint32_t w, uint32_t h) {
  std::vector<uint8_t> raw;
  raw.reserve(size_t(w * 3 + 1) * h);
  for (uint32_t y = 0; y < h; ++y) {
    raw.push_back(0);
    raw.insert(raw.end(), rgb.begin() + size_t(y) * w * 3, rgb.begin() + size_t(y + 1) * w * 3);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (const uint8_t c : raw) a = (a + c) % 65521, b = (b + a) % 65521;
  for (size_t at = 0; at < raw.size() || raw.empty();) {
    const size_t n = std::min<size_t>(65535, raw.size() - at);
    z.push_back(at + n == raw.size() ? 1 : 0);
    z.push_back(uint8_t(n)), z.push_back(uint8_t(n >> 8)), z.push_back(uint8_t(~n)), z.push_back(uint8_t(~n >> 8));
    z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
    at += n;
    if (raw.empty()) break;
  }
  const uint32_t adler = b << 16 | a;
  for (int s = 24; s >= 0; s -= 8) z.push_back(uint8_t(adler >> s));
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  auto chunk = [&](const char* type, const std::vector<uint8_t>& d) {
    uint8_t len[4], crc[4];
    Be32(len, uint32_t(d.size()));
    std::vector<uint8_t> body(type, type + 4);
    body.insert(body.end(), d.begin(), d.end());
    Be32(crc, Crc(body.data(), body.size()));
    out.write(reinterpret_cast<const char*>(len), 4);
    out.write(reinterpret_cast<const char*>(body.data()), std::streamsize(body.size()));
    out.write(reinterpret_cast<const char*>(crc), 4);
  };
  out.write("\x89PNG\r\n\x1a\n", 8);
  std::vector<uint8_t> ihdr(13, 0);
  Be32(ihdr.data(), w), Be32(ihdr.data() + 4, h);
  ihdr[8] = 8, ihdr[9] = 2;  // (8-bit RGB)
  chunk("IHDR", ihdr);
  chunk("IDAT", z);
  chunk("IEND", {});
  return bool(out);
}

// The picture shrunk by a whole factor (each pixel the mean of an f x f block) until it is at most max_w wide;
// max_w 0 or a picture already that narrow: as it is.
inline void Shrink(std::vector<uint8_t>& rgb, uint32_t& w, uint32_t& h, uint32_t max_w) {
  const uint32_t f = max_w ? std::max(1u, (w + max_w - 1) / max_w) : 1;
  if (f == 1) return;
  const uint32_t sw = w / f, sh = h / f;
  std::vector<uint8_t> out(size_t(sw) * sh * 3);
  for (uint32_t y = 0; y < sh; ++y)
    for (uint32_t x = 0; x < sw; ++x)
      for (uint32_t c = 0; c < 3; ++c) {
        uint32_t sum = 0;
        for (uint32_t dy = 0; dy < f; ++dy)
          for (uint32_t dx = 0; dx < f; ++dx) sum += rgb[(size_t(y * f + dy) * w + x * f + dx) * 3 + c];
        out[(size_t(y) * sw + x) * 3 + c] = uint8_t(sum / (f * f));
      }
  rgb = std::move(out), w = sw, h = sh;
}

}  // namespace svr2011::png
