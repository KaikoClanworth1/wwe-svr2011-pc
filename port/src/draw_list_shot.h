// For test pictures: an ImGui draw list's triangles filled in software, as a 24-bit .bmp - over black, or over a picture of
// the game's frame (RGB, 3 bytes a pixel). A hidden test window can't be captured and frame shots are taken before the
// overlay. It shows what is drawn, not that the screen showed it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <map>
#include <vector>

#include <imgui.h>

namespace svr2011 {

// The pictures drawn with textures of their own (AddImage), by texture: a test's shots can't read them back, so whoever makes
// one for a shot puts its pixels here. Any other is filled as if it were the fonts' picture.
struct ShotPicture {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
};
inline std::map<const void*, ShotPicture>& ShotPictures() {
  static auto* pictures = new std::map<const void*, ShotPicture>;
  return *pictures;
}

inline void SaveDrawList(const ImDrawList* dl, ImGuiIO& io, const std::string& file, const std::vector<uint8_t>& under = {},
                         uint32_t under_w = 0, uint32_t under_h = 0) {
  const int w = int(io.DisplaySize.x), h = int(io.DisplaySize.y);
  const ImTextureData* tex = io.Fonts ? io.Fonts->TexData : nullptr;
  if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || !tex || !tex->Pixels) return;
  std::vector<float> rgb(size_t(w) * h * 3, 0.0f);
  if (under_w && under_h && under.size() >= size_t(under_w) * under_h * 3)
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        for (int c = 0; c < 3; ++c)
          rgb[(size_t(y) * w + x) * 3 + c] = under[(size_t(uint64_t(y) * under_h / h) * under_w + size_t(uint64_t(x) * under_w / w)) * 3 + c] / 255.0f;
  const ShotPicture* own = nullptr;  // (the command's)
  const auto texel = [&](int x, int y, float out[4]) {
    if (own) {
      x = std::clamp(x, 0, own->w - 1), y = std::clamp(y, 0, own->h - 1);
      for (int i = 0; i < 4; ++i) out[i] = own->rgba[(size_t(y) * own->w + x) * 4 + i] / 255.0f;
      return;
    }
    x = std::clamp(x, 0, tex->Width - 1), y = std::clamp(y, 0, tex->Height - 1);
    const unsigned char* p = tex->Pixels + (size_t(y) * tex->Width + x) * tex->BytesPerPixel;
    if (tex->BytesPerPixel == 4) {
      for (int i = 0; i < 4; ++i) out[i] = p[i] / 255.0f;
    } else {
      out[0] = out[1] = out[2] = 1.0f, out[3] = p[0] / 255.0f;
    }
  };
  const auto sample = [&](float u, float v, float out[4]) {  // (bilinear)
    const float x = u * (own ? own->w : tex->Width) - 0.5f, y = v * (own ? own->h : tex->Height) - 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    float a[4], b[4], c[4], d[4];
    texel(x0, y0, a), texel(x0 + 1, y0, b), texel(x0, y0 + 1, c), texel(x0 + 1, y0 + 1, d);
    for (int i = 0; i < 4; ++i)
      out[i] = (a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (c[i] * (1 - fx) + d[i] * fx) * fy;
  };
  for (const ImDrawCmd& cmd : dl->CmdBuffer) {
    const auto pic = cmd.TexRef._TexData ? ShotPictures().end() : ShotPictures().find(reinterpret_cast<const void*>(cmd.TexRef._TexID));
    own = pic != ShotPictures().end() ? &pic->second : nullptr;
    for (unsigned e = 0; e + 2 < cmd.ElemCount; e += 3) {
      const ImDrawVert* v[3];
      for (int i = 0; i < 3; ++i) v[i] = &dl->VtxBuffer[int(cmd.VtxOffset + dl->IdxBuffer[int(cmd.IdxOffset + e + i)])];
      const float area = (v[1]->pos.x - v[0]->pos.x) * (v[2]->pos.y - v[0]->pos.y) -
                         (v[2]->pos.x - v[0]->pos.x) * (v[1]->pos.y - v[0]->pos.y);
      if (area == 0.0f) continue;
      const int x0 = std::max(0, int(std::floor(std::min({v[0]->pos.x, v[1]->pos.x, v[2]->pos.x}))));
      const int x1 = std::min(w - 1, int(std::ceil(std::max({v[0]->pos.x, v[1]->pos.x, v[2]->pos.x}))));
      const int y0 = std::max(0, int(std::floor(std::min({v[0]->pos.y, v[1]->pos.y, v[2]->pos.y}))));
      const int y1 = std::min(h - 1, int(std::ceil(std::max({v[0]->pos.y, v[1]->pos.y, v[2]->pos.y}))));
      for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
          const float px = x + 0.5f, py = y + 0.5f;
          float b[3];
          b[0] = ((v[1]->pos.x - px) * (v[2]->pos.y - py) - (v[2]->pos.x - px) * (v[1]->pos.y - py)) / area;
          b[1] = ((v[2]->pos.x - px) * (v[0]->pos.y - py) - (v[0]->pos.x - px) * (v[2]->pos.y - py)) / area;
          b[2] = 1.0f - b[0] - b[1];
          if (b[0] < 0 || b[1] < 0 || b[2] < 0) continue;
          float col[4] = {0, 0, 0, 0}, uv[2] = {0, 0};
          for (int i = 0; i < 3; ++i) {
            for (int c = 0; c < 4; ++c) col[c] += b[i] * float((v[i]->col >> (8 * c)) & 0xFF) / 255.0f;
            uv[0] += b[i] * v[i]->uv.x, uv[1] += b[i] * v[i]->uv.y;
          }
          float t[4];
          sample(uv[0], uv[1], t);
          const float a = col[3] * t[3];
          float* out = &rgb[(size_t(y) * w + x) * 3];
          for (int c = 0; c < 3; ++c) out[c] = out[c] * (1 - a) + col[c] * t[c] * a;
        }
    }
  }
  const int row = (w * 3 + 3) & ~3;
  std::vector<unsigned char> bmp(54 + size_t(row) * h, 0);
  const auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; ++i) bmp[at + i] = uint8_t(v >> (8 * i)); };
  bmp[0] = 'B', bmp[1] = 'M';
  put32(2, uint32_t(bmp.size())), put32(10, 54), put32(14, 40), put32(18, uint32_t(w)), put32(22, uint32_t(h));
  bmp[26] = 1, bmp[28] = 24;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      for (int c = 0; c < 3; ++c)
        bmp[54 + size_t(h - 1 - y) * row + x * 3 + (2 - c)] =
            uint8_t(std::clamp(rgb[(size_t(y) * w + x) * 3 + c], 0.0f, 1.0f) * 255.0f + 0.5f);
  if (FILE* f = std::fopen(file.c_str(), "wb")) {
    std::fwrite(bmp.data(), 1, bmp.size(), f);
    std::fclose(f);
  }
}

}  // namespace svr2011
