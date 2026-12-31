// The Mod Maker on Android: svrfmt/png.h without Windows. Loading is svrfmt/png.cpp's own (stb_image, the same
// formats); saving a PNG is written here with Android's zlib, where the Windows build asks the Windows Imaging
// Component. The Android build compiles this file INSTEAD of svrfmt/png.cpp.
// The PNG is 8-bit RGBA, not interlaced, each row with filter 0 ("none"): any reader takes it. The bytes differ
// from the Windows build's file (another compressor), the picture does not.
#include "svrfmt/png.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_TGA
#define STBI_ONLY_BMP
#define STBI_ONLY_PSD
#include "stb_image.h"

#include <zlib.h>

#include <cstdio>
#include <vector>

namespace svrfmt {

bool LoadImageFile(const std::string& path, Image& out) {
  int w, h, n;
  stbi_uc* p = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (!p) return false;
  out.w = w;
  out.h = h;
  out.rgba.assign(p, p + size_t(w) * h * 4);
  stbi_image_free(p);
  return true;
}

bool LoadImageMemory(const uint8_t* data, size_t size, Image& out) {
  int w, h, n;
  stbi_uc* p = stbi_load_from_memory(data, int(size), &w, &h, &n, 4);
  if (!p) return false;
  out.w = w;
  out.h = h;
  out.rgba.assign(p, p + size_t(w) * h * 4);
  stbi_image_free(p);
  return true;
}

namespace {

void Be32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v >> 24));
  out.push_back(uint8_t(v >> 16));
  out.push_back(uint8_t(v >> 8));
  out.push_back(uint8_t(v));
}

// One PNG chunk: length, type, data, CRC over type + data.
void Chunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t size) {
  Be32(out, uint32_t(size));
  const size_t start = out.size();
  out.insert(out.end(), type, type + 4);
  if (size) out.insert(out.end(), data, data + size);
  Be32(out, uint32_t(crc32(0, out.data() + start, uInt(out.size() - start))));
}

}  // namespace

bool SavePng(const std::string& path, const Image& img) {
  if (img.w <= 0 || img.h <= 0 || img.rgba.size() < size_t(img.w) * img.h * 4) return false;
  const size_t row = size_t(img.w) * 4;
  std::vector<uint8_t> raw((row + 1) * img.h);
  for (int y = 0; y < img.h; ++y) {
    raw[(row + 1) * y] = 0;  // (filter: none)
    std::copy(img.rgba.begin() + row * y, img.rgba.begin() + row * (y + 1), raw.begin() + (row + 1) * y + 1);
  }
  uLongf packed_size = compressBound(uLong(raw.size()));
  std::vector<uint8_t> packed(packed_size);
  if (compress2(packed.data(), &packed_size, raw.data(), uLong(raw.size()), 6) != Z_OK) return false;

  std::vector<uint8_t> file = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> head;
  Be32(head, uint32_t(img.w));
  Be32(head, uint32_t(img.h));
  head.insert(head.end(), {8, 6, 0, 0, 0});  // (8 bits, RGBA, deflate, adaptive filters, not interlaced)
  Chunk(file, "IHDR", head.data(), head.size());
  Chunk(file, "IDAT", packed.data(), packed_size);
  Chunk(file, "IEND", nullptr, 0);

  // (written aside and renamed: a stopped app leaves no half picture under the real name)
  const std::string part = path + ".part";
  FILE* f = std::fopen(part.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(file.data(), 1, file.size(), f) == file.size();
  if (std::fclose(f) != 0 || !ok) {
    std::remove(part.c_str());
    return false;
  }
  if (std::rename(part.c_str(), path.c_str()) != 0) {
    std::remove(part.c_str());
    return false;
  }
  return true;
}

}  // namespace svrfmt
