#include "room_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

#include "pac.h"
#include "png.h"
#include "texture.h"

namespace svrfmt {

namespace {

enum Look { kCloud, kDot, kFlame, kDrop };
struct Kind {
  const char* name;
  float height;                 // metres
  float rate;                   // new ones an update
  int life;                     // updates
  float up, side;               // units an update; sideways: a random part
  float pull;                   // down, units an update each update
  float around;                 // they start this far round the place
  float size0, size1;           // units
  int in, out;                  // fades in over `in` updates, starts to fade out at `out`
  bool adds;                    // adds light (fire), else covers
  bool turns;                   // any turn at birth
  Look look;
  uint8_t rgba[4];
};
constexpr Kind kKinds[] = {
    {"smoke", 0.2f, 0.4f, 120, 0.25f, 0.07f, 0, 2, 3.5f, 12, 12, 50, false, true, kCloud, {120, 120, 122, 120}},
    {"steam", 0.2f, 0.6f, 70, 0.45f, 0.10f, 0, 1, 2, 8, 6, 28, false, true, kCloud, {235, 238, 240, 90}},
    {"fire", 0.1f, 1.0f, 34, 0.32f, 0.07f, 0, 3, 5, 1.5f, 4, 14, true, true, kFlame, {255, 140, 40, 200}},
    {"sparks", 1.5f, 1.5f, 34, 0.35f, 0.35f, 0.03f, 0.3f, 0.45f, 0.25f, 0, 24, true, false, kDot, {255, 210, 110, 255}},
    {"fog", 0.5f, 0.25f, 300, 0, 0.05f, 0, 45, 18, 26, 70, 200, false, true, kCloud, {200, 205, 210, 45}},
    {"dust", 1.5f, 0.4f, 240, 0, 0.03f, 0, 45, 0.3f, 0.3f, 50, 180, true, false, kDot, {220, 210, 180, 90}},
    {"drips", 3.5f, 0.25f, 34, 0, 0, 0.06f, 1, 0.5f, 0.5f, 0, 32, false, false, kDrop, {170, 200, 230, 200}},
};
const Kind* KindOf(const std::string& n) {
  for (const auto& k : kKinds)
    if (n == k.name) return &k;
  return nullptr;
}
int RateQuarters(const Kind& k, float strength) { return std::clamp(int(std::lround(k.rate * strength * 4)), 1, 16); }

void Name(Bytes& b, const std::string& s, size_t n) {
  for (size_t i = 0; i < n; ++i) b.push_back(i < s.size() ? uint8_t(s[i]) : 0);
}
void F(Bytes& b, float v) { uint32_t u; std::memcpy(&u, &v, 4); AppLe32(b, u); }
size_t Up(size_t n) { return (n + 15) & ~size_t(15); }

struct Cmd {
  uint32_t id;
  std::vector<float> v;
  uint32_t start = 0, end = 0xFFFFFFFFu, extra = 0;
  std::string tex;
};

// One layer (tools/hctp/hctp_fx.py write_prtc; pictures turned to the camera). The head's sum is the memory it takes.
Bytes Script(bool adds, int pool, const std::vector<Cmd>& cmds, const std::string& tex) {
  size_t mem = 0, vals = 0;
  std::vector<uint32_t> seen;
  for (const Cmd& c : cmds) {
    mem += Up(c.extra), vals += (c.tex.empty() ? 0 : 16) + 4 * c.v.size();
    if (std::find(seen.begin(), seen.end(), c.id) != seen.end()) continue;
    seen.push_back(c.id);
    mem += Up(size_t(c.id == 27 ? 8 : c.id == 13 || c.id == 25 || c.id == 30 || c.id == 19 ? 4 : 0) * size_t(pool));
  }
  const size_t size = 288 + 336 + 48 * cmds.size() + vals + 144 * size_t(pool) + mem + 288 + 16;
  Bytes b = {'P', 'R', 'T', 'C'};
  for (uint32_t v : {0x600u, uint32_t(size), 0x10001u, 0u, 0u, 288u, 336u, 48u, 48u, 144u, 104u, 288u, 16u, 1u, 1u, uint32_t(cmds.size()),
                     uint32_t(pool), uint32_t(pool), uint32_t(pool), 1u, 1u, uint32_t(mem)})
    AppLe32(b, v);
  Name(b, "rootchk", 8), AppLe32(b, 0), AppLe32(b, adds ? 1 : 0), Name(b, "name[0]", 16);
  for (int v : {pool, int(cmds.size()), 0, 0, 0, 4, 0, 0, 0, 0, 0, 0}) b.push_back(uint8_t(v)), b.push_back(uint8_t(v >> 8));
  for (const Cmd& c : cmds) {
    Name(b, "cmd_chk", 8);
    AppLe32(b, c.id), AppLe32(b, c.start), AppLe32(b, c.end), AppLe32(b, uint32_t((c.tex.empty() ? 0 : 4) + c.v.size()));
    if (!c.tex.empty()) Name(b, c.tex + ".tga", 16);
    for (float v : c.v) F(b, v);
    AppLe32(b, c.extra);
  }
  Name(b, "texture", 8), AppLe32(b, 1), Name(b, "tex_group", 20), Name(b, tex + ".tga", 16);
  return b;
}

uint32_t Mix(uint32_t x, uint32_t y) {
  uint32_t h = x * 374761393u + y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
float Soft(float x, float y) {  // (smooth noise, 0..1)
  const int ix = int(std::floor(x)), iy = int(std::floor(y));
  float fx = x - float(ix), fy = y - float(iy);
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
  const auto v = [&](int a, int b) { return float(Mix(uint32_t(a), uint32_t(b)) & 0xFFFF) / 65535.0f; };
  return (v(ix, iy) * (1 - fx) + v(ix + 1, iy) * fx) * (1 - fy) + (v(ix, iy + 1) * (1 - fx) + v(ix + 1, iy + 1) * fx) * fy;
}
Image Picture(const Kind& k) {
  constexpr int S = 64;
  Image im;
  im.w = im.h = S;
  im.rgba.resize(size_t(S) * S * 4);
  for (int y = 0; y < S; ++y)
    for (int x = 0; x < S; ++x) {
      const float u = (float(x) + 0.5f) / S * 2 - 1, v = (float(y) + 0.5f) / S * 2 - 1;
      float r = std::hypot(u, v), a = 0, hot = 0;
      if (k.look == kCloud) a = std::pow(std::max(0.0f, 1 - r), 0.8f) * (0.45f + 0.9f * (Soft(u * 3 + 9, v * 3 + 9) * 0.65f + Soft(u * 7 + 31, v * 7 + 31) * 0.35f));
      if (k.look == kDot) a = std::pow(std::max(0.0f, 1 - r), 1.6f), hot = a;
      if (k.look == kFlame) a = std::pow(std::max(0.0f, 1 - r), 1.1f) * (0.5f + 0.8f * Soft(u * 4 + 5, v * 3 + 5)), hot = std::max(0.0f, 0.75f - r);
      if (k.look == kDrop) r = std::hypot(u * 3.2f, v), a = std::pow(std::max(0.0f, 1 - r), 0.6f), hot = 0.2f;
      uint8_t* o = &im.rgba[(size_t(y) * S + size_t(x)) * 4];
      for (int c = 0; c < 3; ++c) o[c] = uint8_t(std::clamp(float(k.rgba[c]) + (255.0f - float(k.rgba[c])) * hot, 0.0f, 255.0f));
      o[3] = uint8_t(std::clamp(a, 0.0f, 1.0f) * float(k.rgba[3]));
    }
  return im;
}

}  // namespace

const std::vector<std::string>& EffectKinds() {
  static const std::vector<std::string> all = [] {
    std::vector<std::string> v;
    for (const auto& k : kKinds) v.push_back(k.name);
    return v;
  }();
  return all;
}
bool EffectMotionOf(const RoomEffect& e, EffectMotion& m) {
  const Kind* k = KindOf(e.kind);
  if (!k) return false;
  m = {float(RateQuarters(*k, e.strength)) / 4, k->up * e.size, k->side * e.size, k->pull, k->around * e.size, k->size0 * e.size,
       k->size1 * e.size, k->life, k->in, k->out, k->adds, k->turns};
  return true;
}
bool EffectPicture(const RoomEffect& e, Image& out) {
  const Kind* k = KindOf(e.kind);
  if (!k) return false;
  if (e.picture.empty()) out = Picture(*k);
  else if (!LoadImageFile(e.picture, out)) return false;
  const auto pot = [](int v) { int p = 64; while (p < v && p < 256) p <<= 1; return p; };
  if (pot(out.w) != out.w || pot(out.h) != out.h) out = Resize(out, pot(out.w), pot(out.h));
  for (size_t p = 0; p + 3 < out.rgba.size(); p += 4)
    for (size_t q = 0; q < 3; ++q) out.rgba[p + q] = uint8_t(std::clamp(float(out.rgba[p + q]) * e.tint[q], 0.0f, 255.0f));
  return true;
}
float EffectHeight(const std::string& kind) { const Kind* k = KindOf(kind); return k ? k->height : 0; }
int EffectParticles(const RoomEffect& e) {
  const Kind* k = KindOf(e.kind);
  return k ? std::clamp(int(std::ceil(float(RateQuarters(*k, e.strength)) / 4 * float(k->life))) + 2, 4, 160) : 0;
}

bool AddEffects(const Bytes& stock, const std::vector<RoomEffect>& effects, Bytes& out, std::vector<int>& ids, std::string* error) {
  ids.clear();
  if (effects.empty()) return out = stock, true;
  std::vector<PachEntry> pack, inside;
  if (!PachRead(stock, pack)) return *error = "gm.pac's backstage effects can't be read", false;
  Bytes head(12);  // (a stock picture block's header)
  PachEntry* shares = nullptr;
  std::vector<bool> taken(255);
  for (auto& e : pack) {
    if (e.id == 16000) { shares = &e; continue; }
    if (e.id < taken.size()) taken[e.id] = true;
  }
  if (!shares) return *error = "gm.pac's backstage effects have another layout", false;
  for (const auto& e : pack)
    if (e.id != 16000 && PachRead(Unpack(e.data), inside) && inside.size() > 1 && inside[1].data.size() > 16) {
      std::copy_n(inside[1].data.begin() + 4, 12, head.begin());
      break;
    }
  Bytes table = Unpack(shares->data);
  if (table.size() < 2 || table.size() < 2 + 36 * size_t(table[0])) return *error = "gm.pac's backstage effects have another layout", false;
  table.resize(2 + 36 * size_t(table[0]));
  std::map<std::string, std::pair<int, std::string>> made;  // picture -> the effect that holds it, its name
  int next = 100;
  std::vector<PachEntry> more;
  for (const auto& e : effects) {
    const Kind* k = KindOf(e.kind);
    if (!k) return *error = "there is no effect \"" + e.kind + "\"", false;
    while (next < 255 && taken[size_t(next)]) ++next;
    if (next >= 255 || table[0] == 255) return *error = "too many effects", false;
    const int id = next++;
    ids.push_back(id);
    char key[64];
    std::snprintf(key, sizeof key, "|%.3f %.3f %.3f", e.tint[0], e.tint[1], e.tint[2]);
    const std::string what = (e.picture.empty() ? e.kind : e.picture) + key;
    const bool first = !made.count(what);
    if (first) made[what] = {id, "rmfx" + std::to_string(id)};
    const auto& [master, tex] = made[what];
    const int quarters = RateQuarters(*k, e.strength);
    std::vector<Cmd> c;
    c.push_back({0, {quarters % 4 ? 0.0f : float(quarters / 4), quarters % 4 ? float(quarters) : 0.0f, float(k->life), 0, 0, 0, 0, 0}, 1});
    c.push_back({22, std::vector<float>(8, 0.0f), 0, 0xFFFFFFFFu, 0x60, tex});
    c.push_back({20, {0, -k->up * e.size, 0, k->side * e.size, 0, k->side * e.size, 0, 0}});
    c.push_back({21, {0, 0, 0, 0, 0, k->turns ? 360.0f : 0.0f, 0, 0}});
    c.push_back({13, {k->size0 * e.size, k->size1 * e.size, 0, 0, float(k->life), 0, 0, 0}});
    c.push_back({2, {float(k->in), float(k->out), 0, 0, 0, 0, 0, 0}, 0, 0xFFFFFFFFu, 0x10});
    if (k->pull > 0) c.push_back({1, {0, -k->pull, 0, 1, 0, 0, 0, 0}});
    if (k->around > 0) c.push_back({3, {k->around * e.size, 0, 0, 0}});
    std::vector<PachEntry> one = {{0, Script(k->adds, EffectParticles(e), c, tex)}};
    if (first) {
      Image im;
      if (!EffectPicture(e, im)) return *error = "the picture " + e.picture + " can't be read", false;
      const Bytes dds = DdsEncode(im, DxtFormat::kDxt5);
      Bytes b;
      AppLe32(b, 1);
      App(b, head);
      Name(b, tex, 16), Name(b, "dds", 4);
      AppLe32(b, uint32_t(dds.size())), AppLe32(b, 48), AppLe32(b, 0);
      App(b, dds);
      while (b.size() % 16) b.push_back(0);
      one.push_back({1, b});
    } else {
      ++table[0];
      const size_t at = table.size();
      table.resize(at + 36);
      table[at + 2] = 2;
      const float pair[2] = {float(id), float(master)};
      std::memcpy(&table[at + 4], pair, 8);
    }
    more.push_back({uint32_t(id), BpeEncode(PachWrite(one))});
  }
  shares->data = BpeEncode(table);
  pack.insert(pack.end(), more.begin(), more.end());
  std::sort(pack.begin(), pack.end(), [](const PachEntry& a, const PachEntry& b) { return a.id < b.id; });
  out = PachWrite(pack);
  return true;
}

}  // namespace svrfmt
