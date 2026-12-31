#include "room_build.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "arena.h"
#include "model_objects.h"
#include "png.h"
#include "room_model.h"

namespace svrfmt {

namespace fs = std::filesystem;

namespace {

constexpr float kPi = 3.14159265f;
// The middle of every room's floor in the game's world (units of 10 cm, y down): the parking room's place, where the
// stock backstage cameras look. Rooms of one world lie one over the other; the game shows the current one only.
constexpr float kMidX = 125.0f, kMidZ = -410.0f;
constexpr int kBlock = 20;           // stage models a room
// The numbers of a block a room may use beside its first (not in every block of bg78; 2, 5, 18 and 6, 7, 11, 16 are hidden
// at times). The first there is takes the pictures with holes or soft edges.
constexpr int kMore[] = {19, 17, 15, 14, 13, 12, 10, 9, 8, 4, 3, 1};
constexpr float kLit = 0.6f;         // the game doubles a stage's vertex colours (bg78's own are 0x93)
constexpr int kFirstRoom = 200;      // room numbers (25, 26, 30-36 and 120-138 belong to converted rooms with rules of their own)
constexpr uint32_t kPairs = 1003, kSolids = 1004, kTextures = 400, kFlags = 50001, kLights = 30000;
constexpr float kDoorIn = 8.0f;      // a door's mark stands this far in from its wall: 2011's walls keep a man about 6 off
constexpr float kDoorWide = 12.0f, kDoorHigh = 22.0f;

using Vec = std::array<float, 3>;
Vec Sub(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec Cross(const Vec& a, const Vec& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
float Dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float Len(const Vec& a) { return std::sqrt(Dot(a, a)); }

// room metres -> world units (the camera looks along -z, so its right is -x)
float WorldX(float x) { return kMidX - 10.0f * x; }
float WorldZ(float z) { return kMidZ - 10.0f * z; }
// a turn in the room (0 to the back, 90 right) -> the game's yaw, which faces (-sin a, -cos a)
float Yaw(float turn) {
  float a = turn * kPi / 180.0f;  // (right = -x = -sin a at 90)
  while (a > kPi) a -= 2 * kPi;
  while (a <= -kPi) a += 2 * kPi;
  return a;
}
float YawDegrees(float turn) {
  float a = std::fmod(turn, 360.0f);
  return a < 0 ? a + 360.0f : a;
}

std::string Fmt(const char* f, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, f);
  std::vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  return buf;
}

// ---- the built-in pictures: plain, tileable, made here (nothing of any game)

uint32_t Hash(uint32_t x, uint32_t y, uint32_t s) {
  uint32_t h = x * 374761393u + y * 668265263u + s * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
float Noise(int x, int y, int cell, uint32_t s, int size) {  // (tileable value noise, 0..1)
  const int n = std::max(1, size / cell);
  const int cx = x / cell, cy = y / cell;
  const float fx = float(x % cell) / float(cell), fy = float(y % cell) / float(cell);
  const auto v = [&](int i, int j) { return float(Hash(uint32_t(i % n), uint32_t(j % n), s) & 0xFFFF) / 65535.0f; };
  const float ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
  return (v(cx, cy) * (1 - ux) + v(cx + 1, cy) * ux) * (1 - uy) + (v(cx, cy + 1) * (1 - ux) + v(cx + 1, cy + 1) * ux) * uy;
}

struct Pattern {
  const char* name;
  float metres;  // how much of the wall or floor one picture covers
};
constexpr Pattern kPatterns[] = {{"concrete", 4}, {"bricks", 2},      {"white tiles", 2}, {"dark tiles", 2},
                                 {"planks", 2},   {"red carpet", 2},  {"blue carpet", 2}, {"painted wall", 4},
                                 {"metal", 2},    {"asphalt", 4}};

bool Pat(const std::string& name, Image& out, float* metres) {
  const Pattern* p = nullptr;
  for (const auto& k : kPatterns)
    if (name == k.name) p = &k;
  if (!p) return false;
  *metres = p->metres;
  constexpr int S = 256;
  out.w = out.h = S;
  out.rgba.assign(size_t(S) * S * 4, 255);
  const std::string n = name;
  for (int y = 0; y < S; ++y)
    for (int x = 0; x < S; ++x) {
      const float grain = float(Hash(uint32_t(x), uint32_t(y), 7) & 255) / 255.0f - 0.5f;
      const float soft = Noise(x, y, 64, 3, S) * 0.6f + Noise(x, y, 16, 5, S) * 0.4f - 0.5f;
      float r = 0, g = 0, b = 0;
      const auto set = [&](float rr, float gg, float bb, float k) { r = rr * k, g = gg * k, b = bb * k; };
      if (n == "concrete") set(150, 150, 146, 1 + 0.18f * soft + 0.06f * grain);
      if (n == "asphalt") set(70, 71, 74, 1 + 0.2f * soft + 0.3f * grain);
      if (n == "painted wall") set(176, 178, 170, (y > S - 88 ? 0.62f : 1.0f) * (1 + 0.05f * soft + 0.02f * grain));
      if (n == "red carpet") set(120, 24, 28, 1 + 0.1f * soft + 0.35f * grain);
      if (n == "blue carpet") set(30, 44, 96, 1 + 0.1f * soft + 0.35f * grain);
      if (n == "bricks") {
        const int row = y / 16, bx = (x + (row % 2 ? 32 : 0)) % S;
        const bool gap = y % 16 < 2 || bx % 64 < 2;
        const float tone = 0.85f + 0.3f * float(Hash(uint32_t(bx / 64), uint32_t(row), 11) & 255) / 255.0f;
        if (gap) set(140, 134, 126, 1 + 0.1f * grain);
        else set(140, 70, 54, tone * (1 + 0.15f * soft + 0.1f * grain));
      }
      if (n == "white tiles" || n == "dark tiles") {
        const bool gap = x % 32 < 2 || y % 32 < 2;
        const float tone = 0.95f + 0.08f * float(Hash(uint32_t(x / 32), uint32_t(y / 32), 13) & 255) / 255.0f;
        const bool dark = n[0] == 'd';
        if (gap) set(dark ? 34.f : 130.f, dark ? 35.f : 132.f, dark ? 38.f : 130.f, 1);
        else set(dark ? 62.f : 212.f, dark ? 66.f : 216.f, dark ? 74.f : 214.f, tone * (1 + 0.02f * grain));
      }
      if (n == "planks") {
        const int k = x / 32;
        const bool gap = x % 32 < 1 || (y + int(Hash(uint32_t(k), 0, 17) % 256)) % 256 < 2;
        const float tone = 0.8f + 0.3f * float(Hash(uint32_t(k), 1, 19) & 255) / 255.0f;
        set(150, 104, 62, (gap ? 0.45f : tone) * (1 + 0.18f * (Noise(x * 8 % S, y, 32, 23, S) - 0.5f) + 0.08f * grain));
      }
      if (n == "metal") {
        const bool seam = x % 64 < 2;
        const bool rib = x % 16 < 4;
        set(128, 134, 142, (seam ? 0.5f : rib ? 1.12f : 0.95f) * (1 + 0.08f * soft + 0.05f * grain));
      }
      uint8_t* o = &out.rgba[(size_t(y) * S + size_t(x)) * 4];
      o[0] = uint8_t(std::clamp(r, 0.f, 255.f)), o[1] = uint8_t(std::clamp(g, 0.f, 255.f)), o[2] = uint8_t(std::clamp(b, 0.f, 255.f));
    }
  return true;
}

Image DoorPicture() {
  Image d;
  d.w = 128, d.h = 256;
  d.rgba.assign(size_t(d.w) * d.h * 4, 255);
  for (int y = 0; y < d.h; ++y)
    for (int x = 0; x < d.w; ++x) {
      const bool frame = x < 9 || x >= d.w - 9 || y < 9;
      const bool panel = x > 26 && x < d.w - 26 && ((y > 34 && y < 116) || (y > 140 && y < 232));
      const bool edge = panel && (x < 30 || x >= d.w - 30 || y < 38 || (y > 112 && y < 116) || (y > 140 && y < 144) || y > 228);
      const int hx = x - (d.w - 20), hy = y - 132;
      const bool handle = hx * hx + hy * hy < 26;
      float c[3] = {104, 72, 48};
      if (frame) c[0] = 58, c[1] = 58, c[2] = 62;
      if (panel) c[0] = 92, c[1] = 62, c[2] = 40;
      if (edge) c[0] = 66, c[1] = 44, c[2] = 28;
      if (handle) c[0] = 200, c[1] = 196, c[2] = 180;
      const float g = 1 + 0.06f * (float(Hash(uint32_t(x), uint32_t(y / 6), 29) & 255) / 255.0f - 0.5f);
      uint8_t* o = &d.rgba[(size_t(y) * d.w + size_t(x)) * 4];
      for (int k = 0; k < 3; ++k) o[k] = uint8_t(std::clamp(c[k] * g, 0.f, 255.f));
    }
  return d;
}

// ---- collision: a triangle's record (tools/svr08_stage.py): its frame (row vectors, local = world * R + t; the local
// y axis points into the solid, as a drawn triangle's cross product does), its corners in that plane, its reach

struct Solid {
  Vec c[3];
  uint8_t attr = 0xFF;  // (what 2011's own room walls have; a thing that reacts has its own)
  int thing = -1;
};

void PutF(Bytes& b, float v) { uint32_t u; std::memcpy(&u, &v, 4); AppLe32(b, u); }

bool SolidRecord(const Solid& s, Bytes& out) {
  Vec n = Cross(Sub(s.c[1], s.c[0]), Sub(s.c[2], s.c[0]));
  const float l = Len(n);
  if (l < 1e-3f) return false;
  for (float& v : n) v /= l;
  Vec up = std::fabs(n[1]) > 0.9f ? Vec{0, 0, 1} : Vec{0, -1, 0};
  const float along = Dot(up, n);
  for (int k = 0; k < 3; ++k) up[k] -= along * n[k];
  const float ul = Len(up);
  for (float& v : up) v /= ul;
  const Vec ex = Cross(n, up);
  float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}, xl = 1e9f, xh = -1e9f;
  for (const Vec& c : s.c) {
    const float q[2] = {Dot(c, ex), Dot(c, up)};
    for (int k = 0; k < 2; ++k) lo[k] = std::min(lo[k], q[k]), hi[k] = std::max(hi[k], q[k]);
    xl = std::min(xl, c[0]), xh = std::max(xh, c[0]);
  }
  const float mx = (lo[0] + hi[0]) / 2, mz = (lo[1] + hi[1]) / 2;
  const float m[16] = {ex[0], n[0], up[0], xl, ex[1], n[1], up[1], xh, ex[2], n[2], up[2], 0, -mx, -Dot(s.c[0], n), -mz, 1};
  for (float v : m) PutF(out, v);
  float reach = 0;
  for (const Vec& c : s.c) {
    const float x = Dot(c, ex) - mx, z = Dot(c, up) - mz;
    PutF(out, x), PutF(out, z);
    reach = std::max({reach, std::fabs(x), std::fabs(z)});
  }
  PutF(out, reach);
  AppLe32(out, s.attr);
  return true;
}

// The rooms' triangles as entry 1004 and its index 1003. No number in the index may end in 0xFF (the game's packing needs a
// byte that never occurs): those records are far-away fillers. first / last: each room's range.
struct Collision {
  Bytes solids, index;
  std::vector<int> first, last;
  std::map<int, std::vector<int>> of_thing;
  size_t count = 0;
};
Collision MakeCollision(const std::vector<std::vector<Solid>>& rooms) {
  Collision c;
  Bytes recs;
  uint32_t n = 0;
  std::vector<std::vector<uint16_t>> cells(200);
  const Solid filler = {{{0, 5000, 0}, {1, 5000, 0}, {0, 5000, 1}}};
  for (const auto& room : rooms) {
    c.first.push_back(int(n));
    for (const Solid& s : room) {
      Bytes one;
      if (!SolidRecord(s, one)) continue;
      while ((n & 0xFF) == 0xFF) SolidRecord(filler, recs), ++n;
      App(recs, one);
      if (s.thing >= 0) c.of_thing[s.thing].push_back(int(n));
      // (a little over: a wall on the line between two strips is in both)
      const float z0 = std::min({s.c[0][2], s.c[1][2], s.c[2][2]}) - 0.05f, z1 = std::max({s.c[0][2], s.c[1][2], s.c[2][2]}) + 0.05f;
      const auto band = [](float z) { return int(std::floor(std::fabs(z) / 10.0f)); };
      if (z1 >= 0)
        for (int k = band(std::max(z0, 0.0f)); k <= band(z1); ++k)
          if (2 * k < 200) cells[size_t(2 * k)].push_back(uint16_t(n));
      if (z0 < 0)
        for (int k = band(std::min(z1, 0.0f)); k <= band(z0); ++k)
          if (2 * k + 1 < 200) cells[size_t(2 * k + 1)].push_back(uint16_t(n));
      ++n, ++c.count;
    }
    c.last.push_back(int(n) - 1);
  }
  c.solids = {'H', 'M', 'D', ' '};
  AppLe32(c.solids, n);
  App(c.solids, recs);
  c.solids.resize(c.solids.size() + 256);  // (room to unpack in place; the count says where it ends)
  std::vector<uint16_t> pairs, list;
  for (auto& cell : cells) {
    if ((cell.size() & 0xFF) == 0xFF) cell.push_back(cell.back());
    while ((list.size() & 0xFF) == 0xFF) list.push_back(list.empty() ? uint16_t(0) : list.back());
    pairs.push_back(uint16_t(list.size())), pairs.push_back(uint16_t(cell.size()));
    list.insert(list.end(), cell.begin(), cell.end());
  }
  for (const auto* v : {&pairs, &list})
    for (uint16_t k : *v) c.index.push_back(uint8_t(k)), c.index.push_back(uint8_t(k >> 8));
  c.index.resize(c.index.size() + 1024);
  return c;
}

// ---- the solid things of a room from above: where a door is reached, where men can stand

struct Seg { float ax, az, bx, bz; };
std::vector<Seg> FromAbove(const std::vector<Solid>& solids) {
  std::vector<Seg> out;
  for (const Solid& s : solids) {
    Seg far{};
    float most = -1;
    for (int k = 0; k < 3; ++k) {
      const Vec &a = s.c[k], &b = s.c[(k + 1) % 3];
      if (const float l = std::hypot(b[0] - a[0], b[2] - a[2]); l > most) most = l, far = {a[0], a[2], b[0], b[2]};
    }
    out.push_back(far);
  }
  return out;
}
float Away(const Seg& s, float x, float z) {  // (a place's distance from it)
  const float dx = s.bx - s.ax, dz = s.bz - s.az, l = dx * dx + dz * dz;
  const float t = l > 0 ? std::clamp(((x - s.ax) * dx + (z - s.az) * dz) / l, 0.0f, 1.0f) : 0.0f;
  return std::hypot(x - s.ax - t * dx, z - s.az - t * dz);
}
// How far along x,z -> x+dx,z+dz (0..1) the way first meets one; 1: it is free.
float FirstHit(const std::vector<Seg>& all, float x, float z, float dx, float dz) {
  float first = 1;
  for (const Seg& s : all) {
    const float ex = s.bx - s.ax, ez = s.bz - s.az, det = dx * ez - dz * ex;
    if (std::fabs(det) < 1e-6f) continue;
    const float t = ((s.ax - x) * ez - (s.az - z) * ex) / det, u = ((s.ax - x) * dz - (s.az - z) * dx) / det;
    if (t >= 0 && t < first && u >= -0.001f && u <= 1.001f) first = t;
  }
  return first;
}
bool CanStand(const std::vector<Seg>& all, float x, float z) {
  for (const Seg& s : all)
    if (Away(s, x, z) < 7) return false;
  return true;
}

// ---- drawn pieces

struct Piece {
  std::vector<Vertex> verts;
  std::vector<std::array<float, 2>> uvs;
  std::vector<std::array<uint16_t, 3>> tris;
};

// A flat panel: corners p, p+u, p+u+v, p+v; `into` = the direction into the solid (the side nobody sees). Cut into cells
// so the light can change over it. uv: metres of picture per unit
void Panel(Piece& out, const Vec& p, const Vec& u, const Vec& v, const Vec& into, float cover, bool whole_picture = false) {
  const float lu = Len(u), lv = Len(v);
  const int nu = whole_picture ? 1 : std::clamp(int(lu / 20.0f), 1, 40), nv = whole_picture ? 1 : std::clamp(int(lv / 20.0f), 1, 40);
  const uint16_t base = uint16_t(out.verts.size());
  for (int j = 0; j <= nv; ++j)
    for (int i = 0; i <= nu; ++i) {
      const float a = float(i) / float(nu), b = float(j) / float(nv);
      Vertex x;
      for (int k = 0; k < 3; ++k) x.pos[k] = p[k] + a * u[k] + b * v[k], x.normal[k] = into[k];
      x.color = 0xFFFFFFFFu;
      out.verts.push_back(x);
      if (whole_picture) out.uvs.push_back({a, b});
      else out.uvs.push_back({a * lu / cover, b * lv / cover});
    }
  const bool turn = Dot(Cross(u, v), into) < 0;
  for (int j = 0; j < nv; ++j)
    for (int i = 0; i < nu; ++i) {
      const uint16_t k = uint16_t(base + j * (nu + 1) + i), w = uint16_t(nu + 1);
      const uint16_t q[4] = {k, uint16_t(k + 1), uint16_t(k + w + 1), uint16_t(k + w)};
      if (turn) out.tris.push_back({q[0], q[2], q[1]}), out.tris.push_back({q[0], q[3], q[2]});
      else out.tris.push_back({q[0], q[1], q[2]}), out.tris.push_back({q[0], q[2], q[3]});
    }
}

void Quad(std::vector<Solid>& out, const Vec& p, const Vec& u, const Vec& v, const Vec& into) {
  const Vec a = p, b = {p[0] + u[0], p[1] + u[1], p[2] + u[2]}, d = {p[0] + v[0], p[1] + v[1], p[2] + v[2]},
            c = {b[0] + v[0], b[1] + v[1], b[2] + v[2]};
  if (Dot(Cross(u, v), into) < 0) out.push_back({{a, c, b}}), out.push_back({{a, d, c}});
  else out.push_back({{a, b, c}}), out.push_back({{a, c, d}});
}

// A face a man could touch: upright, reaching into his height (0.5 to 1.8 m), as far as 2011 finds walls
void AddUpright(std::vector<Solid>& out, const Solid& s) {
  const Vec n = Cross(Sub(s.c[1], s.c[0]), Sub(s.c[2], s.c[0]));
  const float l = Len(n);
  if (l < 4.0f || std::fabs(n[1]) > 0.7f * l) return;
  const float top = std::min({s.c[0][1], s.c[1][1], s.c[2][1]}), low = std::max({s.c[0][1], s.c[1][1], s.c[2][1]});
  if (top > -5 || low < -18) return;
  if (std::max({std::fabs(s.c[0][2]), std::fabs(s.c[1][2]), std::fabs(s.c[2][2])}) > 590) return;
  out.push_back(s);
}
const std::string kBlockThing = "builtin:block";  // (something to bump into, not drawn)

// ---- the stage's light set 100 (entry 30000) as an even fill: the rooms' own light is in their vertex colours

bool EvenFill(Bytes& b, float level) {
  if (b.size() < 0x114) return false;
  const uint32_t n = Le32(&b[0x110]);
  if (b.size() < 0x114 + 16 * size_t(n)) return false;
  const size_t base = 0x114 + 16 * size_t(n);
  int fills = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* e = &b[0x114 + 16 * i];
    const int y = e[0], set = Le16(e + 2);
    const uint32_t off = Le32(e + 4), frames = Le32(e + 8);
    if (set != 100 || !(y <= 1 || (y >= 10 && y <= 13))) continue;
    size_t p = base + off;
    for (uint32_t f = 0; f < frames && p < b.size();) {
      const uint8_t c = b[p];
      if (c < 0x60) {
        ++p, f += c;
        continue;
      }
      const size_t size = c == 0x60 ? (p + 2 < b.size() ? Le16(&b[p + 1]) : 0) : size_t(c - 0x60), head = c == 0x60 ? 3 : 1;
      size_t q = p + head;
      const size_t end = q + size;
      if (end > b.size()) return false;
      if (size && b[q] & 0x80) q += 1 + size_t(b[q] & 0x7F);
      if (end - q == 25) {
        const uint16_t v = y <= 1 ? uint16_t(std::clamp(level, 0.0f, 15.0f) * 4096.0f) : uint16_t(0);
        for (int k = 0; k < 3; ++k) b[q + 19 + size_t(k) * 2] = uint8_t(v), b[q + 20 + size_t(k) * 2] = uint8_t(v >> 8);
        fills += y <= 1;
      }
      p = end, ++f;
    }
  }
  return fills > 0;
}

// ---- gimmick.pac: 2011's parking package without its cars and hot spots, its common wrestler motions kept

// An object the game can move (its type 23 record): object kFirstObject + n, record kFirstRecord + n, n its place in the list
constexpr int kFirstObject = 1000, kFirstRecord = 100;
// A room's first object motion. 2011 has motions of its own at 13100-13103, 13110-13112, 13117, 13118, 13130-13132 and
// 13135 (hctp-doors, 30 Dec, counted from the installed game with DLC.pac): a room that took one played the game's, and
// part of it was read as "fade the screen to one colour". So: 13000 for the first room, then 13200, 13270 ... 13760 -
// all within 12500-13899, none in 13100-13139.
constexpr int ObjectMotionOf(int room) { return room == 0 ? 13000 : 13200 + 70 * (room - 1); }
constexpr int kObjectMotions = 70;  // (numbers a room may use from its first)
constexpr bool GameMotion(int first, int count) { return first < 13140 && first + count > 13100; }
constexpr bool MotionsFree() {
  for (int k = 0; k < kMaxRooms; ++k)
    if (GameMotion(ObjectMotionOf(k), kObjectMotions) || ObjectMotionOf(k) < 12500 || ObjectMotionOf(k) + kObjectMotions > 13900) return false;
  return true;
}
static_assert(MotionsFree(), "a room's object motions would use numbers of the game's own (13100-13139) or leave 12500-13899");
struct Mover {
  Bytes model;
  float pos[3], yaw;
};

bool GimmickPac(const std::string& gm, const std::string& name, const std::vector<Mover>& movers, const std::vector<BundleTexture>& pictures,
                const std::vector<RoomEffect>& effects, Bytes& out, std::vector<int>& ids, std::string* error) {
  Epac e;
  Bytes raw;
  if (!ReadFile(gm, raw) || !EpacRead(raw, e)) return *error = "can't read " + gm, false;
  const Bytes* pk = nullptr;
  for (const auto& g : e.groups)
    if (g.type == "GMGB")
      for (const auto& x : g.entries)
        if (x.name == "78PK") pk = &x.data;
  std::vector<PachEntry> top, sub;
  if (!pk || !PachRead(*pk, top) || top.empty() || !PachRead(Unpack(top[0].data), sub)) return *error = "gm.pac has no backstage package (78PK)", false;
  const auto part = [&](uint32_t id) -> PachEntry* {
    for (auto& s : sub)
      if (s.id == id) return &s;
    return nullptr;
  };
  for (uint32_t k = 0; k < 6; ++k)
    if (!part(k)) return *error = "gm.pac's backstage package has another layout", false;
  const Bytes tab = Unpack(part(0)->data), head = Unpack(part(1)->data), pool = Unpack(part(2)->data);
  // (its fixed placeholders only: type 0)
  struct Rec { uint16_t id, type; Bytes words; };
  std::vector<Rec> recs;
  for (size_t o = 0; o + 8 <= tab.size(); o += 8) {
    const uint16_t id = Le16(&tab[o]), type = Le16(&tab[o + 2]), count = Le16(&tab[o + 4]), at = Le16(&tab[o + 6]);
    if (type || (size_t(at) + count) * 4 > pool.size()) continue;
    recs.push_back({id, type, Bytes(pool.begin() + long(at) * 4, pool.begin() + (long(at) + count) * 4)});
  }
  for (size_t n = 0; n < movers.size(); ++n) {
    Bytes one;
    for (float v : {float(kFirstObject + int(n)), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}) PutF(one, v);
    std::erase_if(recs, [&](const Rec& r) { return r.id == kFirstRecord + int(n); });
    recs.push_back({uint16_t(kFirstRecord + int(n)), 23, std::move(one)});
  }
  if (!movers.empty()) std::stable_sort(recs.begin(), recs.end(), [](const Rec& x, const Rec& y) { return x.id < y.id; });
  Bytes ntab, npool;
  uint32_t kept = 0, words = 0;
  for (const Rec& r : recs) {
    const uint16_t count = uint16_t(r.words.size() / 4);
    for (uint16_t v : {r.id, r.type, count, uint16_t(words)}) ntab.push_back(uint8_t(v)), ntab.push_back(uint8_t(v >> 8));
    App(npool, r.words);
    words += count, ++kept;
  }
  Bytes nhead = head;
  if (nhead.size() < 12) return *error = "gm.pac's backstage package has a short header", false;
  PutLe32(&nhead[4], kept), PutLe32(&nhead[8], words);
  std::vector<PachEntry> places;
  if (!PachRead(Unpack(part(3)->data), places)) return *error = "gm.pac's backstage places can't be read", false;
  Bytes loc;
  for (const auto& p : places)
    if (p.id == 10000) loc = Unpack(p.data);
  if (loc.size() < 16) return *error = "gm.pac's backstage places can't be read", false;
  loc.resize(16);
  PutLe32(&loc[0], uint32_t(movers.size()));
  for (size_t n = 0; n < movers.size(); ++n) {
    for (float v : movers[n].pos) PutF(loc, v);
    AppLe32(loc, uint32_t(kFirstRecord + int(n)));
    for (float v : {0.0f, movers[n].yaw, 0.0f}) PutF(loc, v);
    AppLe32(loc, 0);
  }
  const auto pack = [](const Bytes& v) {
    if (v.size() < 4096) return BpeEncode(v);
    Bytes p = BpeEncode(v);
    return p.size() + 64 <= v.size() ? p : v;
  };
  part(0)->data = pack(ntab), part(1)->data = pack(nhead), part(2)->data = pack(npool);
  part(3)->data = pack(PachWrite({{10000, loc}}));
  std::vector<PachEntry> models = {{0, BundleWrite(pictures)}};
  for (size_t n = 0; n < movers.size(); ++n) models.push_back({uint32_t(kFirstObject + int(n)), movers[n].model});
  part(4)->data = pack(PachWrite(models));
  std::vector<PachEntry> only;
  for (uint32_t k = 0; k < 6; ++k) only.push_back(*part(k));
  std::vector<PachEntry> package = {{0, PachWrite(only)}};
  for (auto& t : top)
    if (t.id == 1) {
      if (!effects.empty()) {
        Bytes with;
        if (!AddEffects(Unpack(t.data), effects, with, ids, error)) return false;
        t.data = std::move(with);
      }
      package.push_back(t);
    }
  if (package.size() < 2) return *error = "gm.pac's backstage package has no effects", false;
  Epac o = e;
  o.groups.clear();
  o.groups.push_back({"GMGB", {{name, PachWrite(package)}}});
  o.toc_extra = 0;
  out = EpacWrite(o);
  return true;
}

std::string Slug(const std::string& s) {
  std::string o;
  for (char c : s) o += std::isalnum(uint8_t(c)) ? char(std::tolower(uint8_t(c))) : '_';
  while (!o.empty() && o.front() == '_') o.erase(o.begin());
  while (!o.empty() && o.back() == '_') o.pop_back();
  return o.empty() ? "my_backstage" : o;
}
// gimmick=: 4 characters, its own in every mod (with the same one twice, the second mod's things are missing in the game).
// U...: 2011, HCTP and SYM have 78, SR and SY.
std::string PackageName(const std::string& id, const std::vector<std::string>& taken) {
  uint32_t from = 2166136261u;
  for (char c : id) from = (from ^ uint8_t(c)) * 16777619u;
  std::string s;
  for (uint32_t n = 0; n < 46656; ++n) {
    uint32_t h = from + n;
    s = "U";
    for (int k = 0; k < 3; ++k, h /= 36) s += "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[h % 36];
    if (std::find(taken.begin(), taken.end(), s) == taken.end()) break;
  }
  return s;
}
std::string Ext(const std::string& f) {
  const auto u = fs::u8path(f).extension().u8string();
  std::string e(u.begin(), u.end());
  for (char& c : e) c = char(std::tolower(uint8_t(c)));
  return e;
}
std::string OneLine(std::string s) {
  for (char& c : s)
    if (uint8_t(c) < 32) c = ' ';
  return s;
}
// The door prompt's text: the game shows it as written, in capitals and plain letters like its own.
std::string PromptName(const std::string& s) {
  std::string o;
  for (char c : s)
    if (uint8_t(c) >= 32 && uint8_t(c) < 127) o += char(std::toupper(uint8_t(c)));
  while (!o.empty() && o.back() == ' ') o.pop_back();
  while (!o.empty() && o.front() == ' ') o.erase(o.begin());
  return o;
}
bool Exists(const std::string& f) {
  std::error_code ec;
  return fs::is_regular_file(fs::u8path(f), ec);
}
int ModelAt(const Arena& a, int id) {
  for (size_t i = 0; i < a.models.size(); ++i)
    if (int(a.models[i].id) == id) return int(i);
  return -1;
}
float WallHalf(const RoomSpec& r, Wall w) { return (w == Wall::kBack || w == Wall::kFront ? r.width : r.depth) / 2; }
constexpr const char* kWallNames[] = {"back", "right", "front", "left"};

}  // namespace

const std::vector<std::string>& RoomPatterns() {
  static const std::vector<std::string> all = [] {
    std::vector<std::string> v;
    for (const auto& p : kPatterns) v.push_back(p.name);
    return v;
  }();
  return all;
}

bool RoomPicture(const std::string& pattern, Image& out, float* metres) {
  if (pattern == "door") return out = DoorPicture(), *metres = 0, true;
  return Pat(pattern, out, metres);
}

void RoomToWorld(float x, float z, float* wx, float* wz) { *wx = WorldX(x), *wz = WorldZ(z); }
void WorldToRoom(float wx, float wz, float* x, float* z) { *x = (kMidX - wx) / 10, *z = (kMidZ - wz) / 10; }

ObjectPlace PlaceOfObject(const RoomObject& o) {
  return {{WorldX(o.x), -10 * o.y, WorldZ(o.z)}, (180.0f - o.turn) * kPi / 180.0f, {o.scale * o.stretch[0], o.scale * o.stretch[1], o.scale * o.stretch[2]}};
}
std::array<float, 3> ObjectPlace::At(const float p[3]) const {
  const float x = p[0] * scale[0], z = p[2] * scale[2], c = std::cos(yaw), s = std::sin(yaw);
  return {pos[0] + x * c + z * s, pos[1] + p[1] * scale[1], pos[2] - x * s + z * c};
}
std::vector<std::array<float, 2>> ObjectOutline(const RoomObject& o, const RoomModel& m) {
  const ObjectPlace p = PlaceOfObject(o);
  std::vector<std::array<float, 2>> line;
  if (o.hit == "auto") {
    line = Outline(m, p.scale, 10 * o.y);
  } else if (o.hit == "box") {
    float lo[2] = {m.lo[0] * p.scale[0], m.lo[2] * p.scale[2]}, hi[2] = {m.hi[0] * p.scale[0], m.hi[2] * p.scale[2]};
    for (int k = 0; k < 2; ++k)
      if (hi[k] - lo[k] < 0.8f) { const float c = (lo[k] + hi[k]) / 2; lo[k] = c - 0.4f, hi[k] = c + 0.4f; }
    line = {{lo[0], lo[1]}, {hi[0], lo[1]}, {hi[0], hi[1]}, {lo[0], hi[1]}};
  }
  const float c = std::cos(p.yaw), s = std::sin(p.yaw);
  for (auto& q : line) q = {p.pos[0] + q[0] * c + q[1] * s, p.pos[2] - q[0] * s + q[1] * c};
  return line;
}

DoorPlace PlaceOf(const RoomSpec& r, const DoorEnd& e) {
  const float hw = r.width * 5, hd = r.depth * 5, in = kDoorIn, a = e.along * 10;
  switch (e.wall) {  // (its right as one faces the wall from inside)
    case Wall::kBack: return {kMidX - a, kMidZ - hd + in, Yaw(0)};
    case Wall::kRight: return {kMidX - hw + in, kMidZ + a, Yaw(90)};
    case Wall::kFront: return {kMidX + a, kMidZ + hd - in, Yaw(180)};
    default: return {kMidX + hw - in, kMidZ - a, Yaw(270)};
  }
}

void CheckRooms(const RoomWorld& w, RoomReport& rep) {
  auto& bad = rep.errors;
  auto& warn = rep.warnings;
  if (w.rooms.empty()) bad.push_back("There is no room yet.");
  if (int(w.rooms.size()) > kMaxRooms) bad.push_back(Fmt("%d rooms: at most %d fit.", int(w.rooms.size()), kMaxRooms));
  if (int(w.rooms.size()) > 5 && int(w.rooms.size()) <= kMaxRooms) warn.push_back("More than 5 rooms has never been played: test it well.");
  size_t weapons = 0, effects = 0, thing_models = 0;
  for (size_t i = 0; i < w.rooms.size(); ++i) {
    const RoomSpec& r = w.rooms[i];
    const std::string who = Fmt("Room %d (%s): ", int(i) + 1, r.name.c_str());
    if (!(r.width >= kRoomMin && r.width <= kRoomMaxWide)) bad.push_back(who + Fmt("the width must be %g to %g metres.", kRoomMin, kRoomMaxWide));
    if (!(r.depth >= kRoomMin && r.depth <= kRoomMaxDeep)) bad.push_back(who + Fmt("the depth must be %g to %g metres.", kRoomMin, kRoomMaxDeep));
    if (!(r.height >= 2.4f && r.height <= 20)) bad.push_back(who + "the height must be 2.4 to 20 metres.");
    float m;
    Image img;
    if (r.model.empty()) {
      for (const auto* p : {&r.floor, &r.walls})
        if (!Pat(*p, img, &m) && !Exists(*p)) bad.push_back(who + "the picture \"" + *p + "\" is not there.");
    } else if (!Exists(r.model)) {
      bad.push_back(who + "the model \"" + r.model + "\" is not there.");
    }
    if (!(r.model_scale > 0)) bad.push_back(who + "the model's size must be above 0.");
    int reacting = 0;
    for (const auto& o : r.objects) {
      if (!o.does.empty()) {
        const std::string which = who + RoomThingName(o.file) + ": ";
        ++reacting, thing_models += o.does == "break" && !o.broken.empty() ? 2 : 1;
        if (o.does != "break" && o.does != "tip" && o.does != "drop") bad.push_back(which + "does= must be break, tip or drop.");
        if (o.file == kBlockThing) bad.push_back(which + "an invisible wall can't break or fall.");
        if (o.hits < 1 || o.hits > 100) bad.push_back(which + "it must take 1 to 100 hits.");
        if (o.does == "drop" && o.y < 0.05f) warn.push_back(which + "it stands on the floor already, so it can't fall down. Lift it first.");
        if (o.y > 1.65f) warn.push_back(which + "it hangs too high for anybody to hit. Its lower edge must be under 1.7 metres.");
        if (o.does == "break" && !o.broken.empty() && o.broken.rfind("builtin:", 0) && o.broken.rfind("game:", 0) && !Exists(o.broken))
          bad.push_back(which + "its broken look \"" + o.broken + "\" is not there.");
        if (o.leaves.find_first_of(" ,;=\t") != std::string::npos) bad.push_back(which + "the weapon it leaves has no usable name.");
        weapons += !o.leaves.empty();
        if (!o.sound.empty() && !Exists(o.sound)) bad.push_back(which + "the sound \"" + o.sound + "\" is not there.");
        else if (!o.sound.empty() && Ext(o.sound) != ".wav" && Ext(o.sound) != ".mp3") bad.push_back(which + "its sound must be a WAV or MP3 file.");
      }
      if (o.file.rfind("builtin:", 0) && o.file.rfind("game:", 0) && !Exists(o.file)) bad.push_back(who + "the object \"" + o.file + "\" is not there.");
      if (!o.picture.empty() && !Exists(o.picture)) bad.push_back(who + "the picture \"" + o.picture + "\" is not there.");
      if (o.hit != "auto" && o.hit != "box" && o.hit != "exact" && o.hit != "none") bad.push_back(who + "hit= must be auto, box, exact or none.");
      if (!(o.scale > 0) || !(o.stretch[0] > 0) || !(o.stretch[1] > 0) || !(o.stretch[2] > 0)) bad.push_back(who + "an object's size must be above 0.");
      if (std::fabs(o.x) > r.width / 2 || std::fabs(o.z) > r.depth / 2) warn.push_back(who + "an object stands outside the room.");
    }
    for (const auto& p : r.weapons) {
      if (p.weapon.empty() || p.weapon.find_first_of(" ,;=\t") != std::string::npos) bad.push_back(who + "a weapon has no usable name.");
      if (std::fabs(p.x) > r.width / 2 - 0.5f || std::fabs(p.z) > r.depth / 2 - 0.5f) bad.push_back(who + "a weapon lies outside the room or in its wall.");
      ++weapons;
    }
    if (reacting > kMaxThings) bad.push_back(who + Fmt("%d objects that break or fall: at most %d fit in a room.", reacting, kMaxThings));
    int flying = 0;
    for (const auto& e : r.effects) {
      flying += EffectParticles(e);
      if (!std::count(EffectKinds().begin(), EffectKinds().end(), e.kind)) bad.push_back(who + "there is no effect \"" + e.kind + "\".");
      if (!e.picture.empty() && !Exists(e.picture)) bad.push_back(who + "the picture \"" + e.picture + "\" is not there.");
      if (!(e.size > 0) || !(e.strength > 0)) bad.push_back(who + "an effect's size and strength must be above 0.");
      if (std::fabs(e.x) > r.width / 2 || std::fabs(e.z) > r.depth / 2 || e.y < 0) warn.push_back(who + "an effect is outside the room.");
      ++effects;
    }
    if (flying > 600) warn.push_back(who + "very many effects at once: it may slow the game down.");
    for (const auto& s : r.sounds) {
      if (!Exists(s.file)) bad.push_back(who + "the sound \"" + s.file + "\" is not there.");
      else if (Ext(s.file) != ".wav" && Ext(s.file) != ".mp3") bad.push_back(who + "a room's sound must be a WAV or MP3 file.");
    }
    if (!r.model.empty() && r.solid != "box" && r.solid != "model" && !Exists(r.solid)) bad.push_back(who + "solid= must be box, model or a 3D file that is there.");
  }
  if (weapons > 32) bad.push_back(Fmt("%d weapons: at most 32 can lie in the rooms.", int(weapons)));
  if (thing_models > size_t(kMaxThingModels)) bad.push_back(Fmt("%d objects that break or fall, with their broken looks: at most %d fit.", int(thing_models), kMaxThingModels));
  if (effects > 100) bad.push_back(Fmt("%d effects: at most 100 fit.", int(effects)));
  std::vector<std::pair<int, DoorPlace>> ends;
  std::set<int> reached = {0};
  for (size_t i = 0; i < w.doors.size(); ++i) {
    const std::string who = Fmt("Door %d: ", int(i) + 1);
    for (const DoorEnd* e : {&w.doors[i].a, &w.doors[i].b}) {
      if (e->room < 0 || e->room >= int(w.rooms.size())) { bad.push_back(who + "it leads to a room that isn't there."); continue; }
      const RoomSpec& r = w.rooms[size_t(e->room)];
      if (std::fabs(e->along) > WallHalf(r, e->wall) - 1.0f) bad.push_back(who + "it stands past the corner of " + r.name + ".");
      const DoorPlace p = PlaceOf(r, *e);
      for (const auto& [room, q] : ends)
        if (room == e->room && std::fabs(q.x - p.x) < 20 && std::fabs(q.z - p.z) < 20)
          bad.push_back(who + "it is too close to another door in " + r.name + " (2 metres apart at least).");
      ends.push_back({e->room, p});
    }
    if (w.doors[i].a.room == w.doors[i].b.room) bad.push_back(who + "both its sides are in the same room.");
  }
  for (size_t pass = 0; pass < w.rooms.size(); ++pass)
    for (const auto& d : w.doors)
      if (reached.count(d.a.room)) reached.insert(d.b.room);
      else if (reached.count(d.b.room)) reached.insert(d.a.room);
  for (size_t i = 0; i < w.rooms.size(); ++i)
    if (!reached.count(int(i))) bad.push_back(Fmt("Room %d (%s) has no door leading to it.", int(i) + 1, w.rooms[i].name.c_str()));
  if (w.music.size() > 16) bad.push_back("At most 16 songs.");
  for (const auto& m : w.music)
    if (!Exists(m)) bad.push_back("The song \"" + m + "\" is not there.");
    else if (Ext(m) != ".mp3") bad.push_back("The song \"" + m + "\" must be an MP3 file.");
}

static bool BuildRoomsAs(const RoomWorld& w, const std::string& game_pac, std::map<std::string, Bytes>& files, RoomReport& rep, bool runs) {
  CheckRooms(w, rep);
  if (!rep.errors.empty()) return false;
  const auto fail = [&](const std::string& s) { return rep.errors.push_back(s), false; };
  const std::string id = w.id.empty() ? Slug(w.name) : Slug(w.id);
  Arena a;
  std::string err;
  if (!a.Load(game_pac + "/bg/bg78.pac", &err)) return fail("Can't read the game's backstage (bg78.pac): " + err);
  const auto entry = [&](uint32_t k) -> PachEntry* {
    for (auto& e : a.entries)
      if (e.id == k) return &e;
    return nullptr;
  };
  for (uint32_t k : {kPairs, kSolids, kFlags, kLights})
    if (!entry(k)) return fail("The game's bg78.pac has another layout.");
  ArenaTextureSet* tex = nullptr;
  for (auto& b : a.bundles)
    if (b.id == kTextures) tex = &b;
  const int host0 = ModelAt(a, 0);
  if (!tex || host0 < 0) return fail("The game's bg78.pac has another layout.");
  if (&a.bundles[0] != tex) return fail("The game's bg78.pac has another layout (textures).");

  // the shell: every model of 2011's own rooms emptied, the pictures only they used taken out
  Mesh like;
  for (const auto& s : a.models[size_t(host0)].model.meshes)
    if (DiffuseSlot(s) >= 0) { like = s; break; }
  if (like.params.empty()) return fail("The game's bg78.pac has another layout (materials).");
  for (auto& p : like.params)
    if (p.name == "g_fSpecularLev" && p.value.size() >= 4) PutBeF(p.value.data(), 0.0f);
  const auto lower = [](std::string s) { for (char& c : s) c = char(std::tolower(uint8_t(c))); return s; };
  std::set<std::string> theirs, others;
  for (const auto& m : a.models)
    for (const auto& t : m.model.textures) (m.id < 200 ? theirs : others).insert(lower(t));
  std::erase_if(tex->textures, [&](const BundleTexture& t) { return theirs.count(lower(t.name)) && !others.count(lower(t.name)); });
  tex->changed = true;
  for (auto& m : a.models) {
    if (m.id >= 200) continue;
    Mesh s = like;
    s.verts.assign(3, s.verts.empty() ? Vertex{} : s.verts[0]);
    s.uvs.assign(3, {0, 0});
    s.weights.assign(1, std::vector<Weight>(3, Weight{{0, 0, 0, 0}, 1.f}));
    s.palette = {1};
    s.strips.assign(1, Strip{6, {0, 1, 2}});
    for (auto& p : s.params)
      if (p.type == 0x0F && p.value.size() >= 4) PutBe32(p.value.data(), 0xFFFFFFFFu);
    Bound(s);
    Node n = m.model.nodes.empty() ? Node{} : m.model.nodes[0];
    for (int k = 0; k < 3; ++k) n.t[k] = n.r[k] = 0;
    n.parent = -1;
    m.model.nodes = {n};
    m.model.meshes = {s};
    m.model.textures.clear();
    m.changed = true;
  }

  const Model blank = a.models[size_t(host0)].model;  // (one empty mesh on one node that stands still)
  struct Reacts {
    int room = 0, object = 0, first = 0, count = 1;  // its models among the movers: the whole one, the broken one
    ObjectPlace at;
    float box[6] = {}, foot[2] = {};
  };
  std::vector<Reacts> reacts;
  std::vector<Mover> movers;
  std::vector<BundleTexture> mover_pics;

  std::map<std::string, std::string> made;  // picture or pattern -> its name in the texture set
  std::map<std::string, float> covers;
  const auto picture = [&](const std::string& what, float* cover) -> std::string {
    if (const auto it = made.find(what); it != made.end()) return *cover = covers[what], it->second;
    Image img;
    float m = 4;
    if (what == "\x01" "door") img = DoorPicture();
    else if (what == "\x01" "white") img.w = img.h = 4, img.rgba.assign(64, 255);
    else if (!Pat(what, img, &m) && !LoadImageFile(what, img)) return "";
    const auto pot = [](int v) { int p = 4; while (p < v && p < 1024) p <<= 1; return p; };
    if (pot(img.w) != img.w || pot(img.h) != img.h) img = Resize(img, pot(img.w), pot(img.h));
    const std::string name = Fmt("rm_pic%02d", int(made.size()));
    tex->textures.push_back({name, "dds", DdsEncode(img, DxtFormat::kDxt1)});
    covers[what] = *cover = m;
    return made[what] = name;
  };
  std::vector<std::vector<Solid>> solids(w.rooms.size());
  std::vector<std::vector<Seg>> own_walls(w.rooms.size());
  std::vector<std::array<DoorPlace, 2>> placed(w.doors.size());
  std::vector<std::array<float, 4>> area(w.rooms.size());
  std::string flags;
  struct Thing { RoomModel m; std::vector<std::string> names; };
  std::map<std::string, Thing> things;  // (each model and its pictures once, however many stand there)
  std::map<std::string, Thing> moving;  // (the same for the objects' package)
  for (size_t k = 0; k < w.rooms.size(); ++k) {
    const RoomSpec& r = w.rooms[k];
    const int mi = ModelAt(a, kBlock * int(k)), si = [&] {
      for (int m : kMore)
        if (const int at = ModelAt(a, kBlock * int(k) + m); at >= 0) return at;
      return -1;
    }();
    if (mi < 0) return fail(Fmt("The game's bg78.pac has no place for room %d.", int(k) + 1));
    Model& M = a.models[size_t(mi)].model;
    for (auto& p : M.meshes[0].params)  // (AddObjectFile copies its material: the picture slot has to be there)
      if (p.name == "texDiffuse" && p.value.size() >= 4) PutBe32(p.value.data(), 0);
    M.textures = {picture("concrete", &covers["concrete"])};
    const float hw = r.width * 5, hd = r.depth * 5, h = r.height * 10;
    const float x0 = kMidX - hw, x1 = kMidX + hw, z0 = kMidZ - hd, z1 = kMidZ + hd;
    area[k] = {x0, x1, z0, z1};
    const auto add = [&](Piece& p, const std::string& t) {
      if (p.tris.empty()) return;
      Mesh s = like;
      s.verts = std::move(p.verts), s.uvs = std::move(p.uvs);
      s.weights.assign(1, std::vector<Weight>(s.verts.size(), Weight{{0, 0, 0, 0}, 1.f}));
      s.palette = {1};
      s.strips.assign(1, Strip{6, TrianglesToStrip(p.tris)});
      SetDiffuseSlot(s, TextureSlot(M, t));
      Bound(s);
      M.meshes.push_back(std::move(s));
    };
    if (r.model.empty()) {
      float cf = 4, cw = 4;
      const std::string tf = picture(r.floor, &cf), tw = picture(r.walls, &cw);
      if (tf.empty() || tw.empty()) return fail("A picture of " + r.name + " can't be read.");
      Piece floor, walls;
      Panel(floor, {x1, 0, z0}, {x0 - x1, 0, 0}, {0, 0, z1 - z0}, {0, 1, 0}, cf * 10);
      // (no wall on the camera's side: it stands there)
      Panel(walls, {x1, -h, z0}, {x0 - x1, 0, 0}, {0, h, 0}, {0, 0, -1}, cw * 10);
      Panel(walls, {x0, -h, z0}, {0, 0, z1 - z0}, {0, h, 0}, {-1, 0, 0}, cw * 10);
      Panel(walls, {x1, -h, z1}, {0, 0, z0 - z1}, {0, h, 0}, {1, 0, 0}, cw * 10);
      add(floor, tf), add(walls, tw);
    }
    // (a door of a room with walls of its own stands at those, not at the outer box)
    const auto place = [&](const DoorEnd& e) {
      DoorPlace p = PlaceOf(r, e);
      if (own_walls[k].empty()) return p;
      const float ox = -std::sin(p.out), oz = -std::cos(p.out), far = (e.wall == Wall::kBack || e.wall == Wall::kFront ? r.depth : r.width) * 5;
      const float x = p.x - ox * (far - kDoorIn), z = p.z - oz * (far - kDoorIn);  // (the room's middle line)
      const float reach = FirstHit(own_walls[k], x, z, ox * far, oz * far) * far - kDoorIn;
      p.x = x + ox * std::max(reach, 0.0f), p.z = z + oz * std::max(reach, 0.0f);
      return p;
    };
    const auto file = [&](const std::string& path, const AddOptions& o, size_t* first) {
      AddReport ar;
      *first = M.meshes.size();
      AddOptions with = o;
      with.runs = runs;
      const bool ok = AddObjectFile(a, mi, path, with, ar);
      for (const auto& e : ar.errors) rep.errors.push_back(r.name + ": " + e);
      for (const auto& e : ar.warnings) rep.warnings.push_back(r.name + ": " + e);
      for (size_t q = *first; q < M.meshes.size(); ++q) M.meshes[q].palette = {1};
      return ok;
    };
    size_t from = 0;
    if (!r.model.empty()) {
      AddOptions o;
      o.pos[0] = kMidX, o.pos[2] = kMidZ, o.scale = r.model_scale, o.yaw_degrees = 180.0f - r.model_turn;
      o.pos[1] = -r.model_lift;  // (y points down)
      if (!file(r.model, o, &from)) return false;
      // (every falling weapon lands at height 0 in the game, whatever is below it [hctp-core, 28 Dec 2026]: where the
      // model's floor is lower - a pit, steps down - a dropped weapon would hang in the air. Said, with how far.)
      float lowest = 0;
      for (size_t q = from; q < M.meshes.size(); ++q)
        for (const auto& v : M.meshes[q].verts) lowest = std::max(lowest, v.pos[1]);
      if (lowest > 0.5f) {
        rep.low_floors.push_back({int(k), lowest});
        rep.warnings.push_back(r.name + Fmt(": the room's model goes %d cm below height 0. The lowest floor must be at height 0: a dropped weapon lands at height 0 "
                                            "and would hang in the air over a lower floor. Raise the room.", int(std::lround(lowest * 10))));
      }
      if (r.solid != "box") {
        // its upright faces that reach into a man's height (0.5 to 1.8 m), as far as 2011 finds walls
        const size_t drawn = M.meshes.size();
        size_t walls = from;
        if (r.solid != "model" && !file(r.solid, o, &walls)) return false;
        for (size_t q = walls; q < M.meshes.size(); ++q)
          for (const auto& st : M.meshes[q].strips)
            for (const auto& t : StripToTriangles(st.indices)) {
              Solid s;
              for (int c = 0; c < 3; ++c) std::memcpy(s.c[c].data(), M.meshes[q].verts[t[size_t(c)]].pos, 12);
              AddUpright(solids[k], s);
            }
        M.meshes.resize(drawn);  // (a file of walls only is not drawn)
        own_walls[k] = FromAbove(solids[k]);
        if (solids[k].empty()) rep.warnings.push_back(r.name + ": the model has no walls a man could touch - the four plain walls are used.");
        if (solids[k].size() > 1500) return fail(r.name + Fmt(": %d wall pieces in the model are too many (1500). Use solid=box, or a simpler model.", int(solids[k].size())));
      }
    }
    // (the four outer walls always: nobody leaves the room where the model has a hole)
    const Vec up = {0, -200, 0};
    Quad(solids[k], {x1, 10, z0}, {x0 - x1, 0, 0}, up, {0, 0, -1}), Quad(solids[k], {x1, 10, z1}, {x0 - x1, 0, 0}, up, {0, 0, 1});
    Quad(solids[k], {x0, 10, z0}, {0, 0, z1 - z0}, up, {-1, 0, 0}), Quad(solids[k], {x1, 10, z0}, {0, 0, z1 - z0}, up, {1, 0, 0});
    // the light: brighter from above and the front, a little darker toward the corners and up the walls
    const auto light = [&](const float pos[3], const float n[3], uint32_t c) {
      float l = 0.78f + 0.16f * std::fabs(n[1]) + 0.06f * std::fabs(n[2]);
      const float ex = std::fabs(pos[0] - kMidX) / hw, ez = std::fabs(pos[2] - kMidZ) / hd;
      l *= 1.0f - 0.22f * std::min(1.0f, std::max(ex * ex, ez * ez) * (std::fabs(n[1]) > 0.7f ? 1.0f : 0.4f));
      uint32_t o = c & 0xFF000000u;
      for (int q = 0; q < 3; ++q) {
        const float x = float((c >> (16 - 8 * q)) & 255) * l * kLit * r.brightness * r.tint[q];
        o |= uint32_t(std::clamp(x, 0.0f, 255.0f)) << (16 - 8 * q);
      }
      return o;
    };
    // (an object the game moves is a model of its own: about its own foot, its size and the room's light in it)
    const auto mover = [&](const RoomObject& ob, const std::string& what, int tip, const std::string& pic, const ObjectPlace& pl) -> const RoomModel* {
      const std::string key = what + "|" + std::to_string(tip) + "|" + pic;
      auto it = moving.find(key);
      if (it == moving.end()) {
        Thing th;
        if (!LoadRoomModel(what, game_pac, tip, pic, th.m, &err)) return err = r.name + ": " + err, nullptr;
        for (const auto& note : th.m.notes) rep.warnings.push_back(r.name + ", " + RoomThingName(what) + ": " + note);
        for (size_t q = 0; q < th.m.pictures.size(); ++q) {
          th.names.push_back(Fmt("rm_t%02d_%d", int(moving.size()), int(q)));
          mover_pics.push_back({th.names.back(), "dds", th.m.pictures[q].data});
        }
        it = moving.emplace(key, std::move(th)).first;
      }
      const RoomModel& om = it->second.m;
      const float c = std::cos(pl.yaw), s = std::sin(pl.yaw);
      Model J = blank;
      J.name = Fmt("rm_thing%d", int(movers.size()));
      J.meshes.clear(), J.textures.clear();
      std::map<std::string, Piece> own;
      const auto close = [&](Piece& p, const std::string& t) {
        if (p.tris.empty()) return;
        Mesh m = like;
        m.verts = std::move(p.verts), m.uvs = std::move(p.uvs);
        m.weights.assign(1, std::vector<Weight>(m.verts.size(), Weight{{0, 0, 0, 0}, 1.f}));
        m.palette = {1};
        m.strips.assign(1, Strip{6, TrianglesToStrip(p.tris)});
        SetDiffuseSlot(m, TextureSlot(J, t));
        Bound(m);
        J.meshes.push_back(std::move(m));
      };
      for (const auto& part : om.parts) {
        std::string t = part.picture >= 0 ? it->second.names[size_t(part.picture)] : std::string("rm_twhite");
        if (part.picture < 0 && std::none_of(mover_pics.begin(), mover_pics.end(), [&](const BundleTexture& b) { return b.name == t; })) {
          Image white;
          white.w = white.h = 4, white.rgba.assign(64, 255);
          mover_pics.push_back({t, "dds", DdsEncode(white, DxtFormat::kDxt1)});
        }
        Piece* into = &own[t];
        if (into->verts.size() + part.verts.size() > 64000) close(*into, t), *into = Piece();
        const uint16_t at = uint16_t(into->verts.size());
        for (size_t q = 0; q < part.verts.size(); ++q) {
          Vertex v = part.verts[q];
          const auto w3 = pl.At(v.pos);
          const float n[3] = {v.normal[0] * c + v.normal[2] * s, v.normal[1], -v.normal[0] * s + v.normal[2] * c};
          v.color = light(w3.data(), n, v.color);
          for (int e = 0; e < 3; ++e) v.pos[e] *= pl.scale[e];
          into->verts.push_back(v), into->uvs.push_back(part.uvs[q]);
        }
        for (const auto& q : part.tris) into->tris.push_back({uint16_t(at + q[0]), uint16_t(at + q[1]), uint16_t(at + q[2])});
      }
      for (auto& [t, p] : own) close(p, t);
      if (J.meshes.empty() || J.meshes.size() > 64) return err = r.name + ": " + RoomThingName(what) + (J.meshes.empty() ? " has no shape." : " has too many different pictures to break or fall."), nullptr;
      FitNodeSpheres(J);
      movers.push_back({JboyWrite(J), {pl.pos[0], pl.pos[1], pl.pos[2]}, pl.yaw});
      return &om;
    };
    std::map<std::string, Piece> pieces;
    int nth_object = -1;
    for (const auto& ob : r.objects) {
      ++nth_object;
      const size_t solid_from = solids[k].size();
      const std::string key = ob.file + "|" + std::to_string(ob.tip) + "|" + ob.picture;
      const bool moves = !ob.does.empty();
      Reacts re;
      const RoomModel* whole = nullptr;
      if (moves) {
        re.room = int(k), re.object = nth_object, re.first = int(movers.size()), re.at = PlaceOfObject(ob);
        whole = mover(ob, ob.file, ob.tip, ob.picture, re.at);
        if (!whole) return fail(err);
        if (ob.does == "break" && !ob.broken.empty()) {
          if (!mover(ob, ob.broken, 0, "", re.at)) return fail(err);
          re.count = 2;
        }
        for (int e = 0; e < 3; ++e) re.box[2 * e] = 1e9f, re.box[2 * e + 1] = -1e9f;
        for (const auto& part : whole->parts)
          for (const auto& v : part.verts) {
            const auto p = re.at.At(v.pos);
            for (int e = 0; e < 3; ++e) re.box[2 * e] = std::min(re.box[2 * e], p[size_t(e)]), re.box[2 * e + 1] = std::max(re.box[2 * e + 1], p[size_t(e)]);
          }
        re.foot[0] = (whole->hi[0] - whole->lo[0]) / 2 * re.at.scale[0], re.foot[1] = (whole->hi[2] - whole->lo[2]) / 2 * re.at.scale[2];
      }
      auto it = moves ? things.end() : things.find(key);
      if (!moves && it == things.end()) {
        Thing th;
        if (!LoadRoomModel(ob.file, game_pac, ob.tip, ob.picture, th.m, &err)) return fail(r.name + ": " + err);
        for (const auto& note : th.m.notes) rep.warnings.push_back(r.name + ", " + RoomThingName(ob.file) + ": " + note);
        if (ob.file != kBlockThing)
          for (size_t q = 0; q < th.m.pictures.size(); ++q) {
            th.names.push_back(Fmt("rm_o%02d_%d", int(things.size()), int(q)));
            tex->textures.push_back({th.names.back(), "dds", th.m.pictures[q].data});
          }
        it = things.emplace(key, std::move(th)).first;
      }
      const RoomModel& om = moves ? *whole : it->second.m;
      const ObjectPlace pl = PlaceOfObject(ob);
      const float c = std::cos(pl.yaw), s = std::sin(pl.yaw);
      if (ob.file != kBlockThing && !moves)
        for (const auto& part : om.parts) {  // (what has the same picture is one piece, whatever object it belongs to)
          std::string t = part.picture >= 0 ? it->second.names[size_t(part.picture)] : std::string();
          if (t.empty()) {
            float cover;
            t = picture("\x01" "white", &cover);
          }
          Piece* into = &pieces[t];
          if (into->verts.size() + part.verts.size() > 64000) add(*into, t), *into = Piece();
          const uint16_t at = uint16_t(into->verts.size());
          for (size_t q = 0; q < part.verts.size(); ++q) {
            Vertex v = part.verts[q];
            const auto p = pl.At(v.pos);
            const float nx = v.normal[0], nz = v.normal[2];
            for (int e = 0; e < 3; ++e) v.pos[e] = p[size_t(e)];
            v.normal[0] = nx * c + nz * s, v.normal[2] = -nx * s + nz * c;
            into->verts.push_back(v), into->uvs.push_back(part.uvs[q]);
          }
          for (const auto& q : part.tris) into->tris.push_back({uint16_t(at + q[0]), uint16_t(at + q[1]), uint16_t(at + q[2])});
        }
      if (ob.hit == "exact") {
        const size_t before = solids[k].size();
        for (const auto& part : om.parts)
          for (const auto& q : part.tris) {
            Solid one;
            for (size_t e = 0; e < 3; ++e) one.c[e] = pl.At(part.verts[q[e]].pos);
            AddUpright(solids[k], one);
          }
        if (solids[k].size() - before > 600) return fail(r.name + ": " + RoomThingName(ob.file) + " has too many faces to bump into. Choose \"Automatic\" or \"Box\" for it.");
      }
      const auto line = ObjectOutline(ob, om);
      for (size_t q = 0; q < line.size(); ++q) {  // (from under the floor to over everybody's head: nobody gets on top)
        const auto &a0 = line[q], &a1 = line[(q + 1) % line.size()];
        float mx = 0, mz = 0;
        for (const auto& p : line) mx += p[0] / float(line.size()), mz += p[1] / float(line.size());
        const Vec along = {a1[0] - a0[0], 0, a1[1] - a0[1]};
        Vec in = {-along[2], 0, along[0]};
        if (in[0] * (mx - a0[0]) + in[2] * (mz - a0[1]) < 0) in = {-in[0], 0, -in[2]};
        Quad(solids[k], {a0[0], 10, a0[1]}, along, {0, std::min(-40.0f, pl.pos[1] + om.lo[1] * pl.scale[1] - 10), 0}, in);
      }
      if (moves) {
        const int nth = int(std::count_if(reacts.begin(), reacts.end(), [&](const Reacts& x) { return x.room == int(k); }));
        for (size_t q = solid_from; q < solids[k].size(); ++q) solids[k][q].attr = uint8_t(0xA0 + nth), solids[k][q].thing = int(reacts.size());
        reacts.push_back(re);
      }
    }
    for (auto& [t, piece] : pieces) add(piece, t);
    for (size_t n = 0; n < w.doors.size(); ++n)
      for (int which = 0; which < 2; ++which) {
        const RoomDoor& d = w.doors[n];
        const DoorEnd* e = which ? &d.b : &d.a;
        if (e->room != int(k)) continue;
        const DoorPlace p = placed[n][size_t(which)] = place(*e);
        if (!d.draw || e->wall == Wall::kFront) continue;
        const Vec out = {-std::sin(p.out), 0, -std::cos(p.out)}, side = {-out[2], 0, out[0]};
        const float at = kDoorIn - 0.3f;  // (just off the wall)
        Piece leaf;
        float cover;
        Panel(leaf, {p.x + out[0] * at - side[0] * kDoorWide / 2, -kDoorHigh, p.z + out[2] * at - side[2] * kDoorWide / 2},
              {side[0] * kDoorWide, 0, side[2] * kDoorWide}, {0, kDoorHigh, 0}, out, 40, true);
        add(leaf, picture("\x01" "door", &cover));
      }
    M.meshes.erase(M.meshes.begin());  // (the placeholder)
    for (auto& s : M.meshes)
      for (auto& v : s.verts) v.color = light(v.pos, v.normal, v.color);
    // pictures with holes or soft edges go into the block's see-through model
    if (si >= 0) {
      std::set<std::string> soft;
      for (const auto& t : tex->textures) {
        DdsInfo info;
        if (DdsInfoOf(t.data, info) && info.format != DxtFormat::kDxt1) soft.insert(t.name);
      }
      Model& S = a.models[size_t(si)].model;
      const uint32_t S_id = a.models[size_t(si)].id;
      std::vector<Mesh> keep, moved;
      for (auto& s : M.meshes) {
        const int slot = DiffuseSlot(s);
        const std::string t = slot >= 0 && slot < int(M.textures.size()) ? M.textures[size_t(slot)] : "";
        if (!soft.count(t)) { keep.push_back(std::move(s)); continue; }
        SetDiffuseSlot(s, TextureSlot(S, t));
        moved.push_back(std::move(s));
      }
      if (keep.empty()) return fail(r.name + ": every picture has transparency - at least the floor must be solid.");
      M.meshes = std::move(keep);
      if (!moved.empty()) S.meshes = std::move(moved), FitNodeSpheres(S), flags += std::to_string(S_id) + " n s\r\n";
    }
    if (M.meshes.size() > 64) {
      // (a model of 99 pieces crashed a room at load; the numbers the game leaves alone take the rest)
      size_t at = 64;
      for (int id2 : kMore) {
        if (at >= M.meshes.size()) break;
        const int xi = ModelAt(a, kBlock * int(k) + id2);
        if (xi < 0 || xi == si) continue;
        Model& X = a.models[size_t(xi)].model;
        X.meshes.clear();
        for (; at < M.meshes.size() && X.meshes.size() < 64; ++at) {
          Mesh s = M.meshes[at];
          const int slot = DiffuseSlot(s);
          SetDiffuseSlot(s, TextureSlot(X, slot >= 0 && slot < int(M.textures.size()) ? M.textures[size_t(slot)] : M.textures[0]));
          X.meshes.push_back(std::move(s));
        }
        FitNodeSpheres(X);
        flags += std::to_string(kBlock * int(k) + id2) + " n\r\n";
      }
      if (at < M.meshes.size()) return fail(r.name + Fmt(": %d separate pieces are too many. Join parts with the same material.", int(M.meshes.size())));
      M.meshes.resize(64);
    }
    FitNodeSpheres(M);
    flags += std::to_string(kBlock * int(k)) + " n\r\n";
  }

  // the stage's text (one line a model), collision and light
  {
    const Bytes old = Unpack(entry(kFlags)->data);
    std::istringstream in(std::string(old.begin(), old.end()));
    std::string line, rest;
    std::map<int, std::string> mine;
    { std::istringstream f(flags); while (std::getline(f, line)) if (!line.empty()) mine[std::atoi(line.c_str())] = line.substr(0, line.find('\r')); }
    std::string text;
    for (const auto& [n, l] : mine) text += l + "\r\n";
    bool first = true;
    while (std::getline(in, line)) {
      while (!line.empty() && line.back() == '\r') line.pop_back();
      if (!line.empty() && std::isdigit(uint8_t(line[0])) && std::atoi(line.c_str()) < 200) continue;
      rest += (first ? "" : "\r\n") + line, first = false;
    }
    text += rest;
    Bytes t(text.begin(), text.end());
    while (t.size() < 1024) t.push_back('\r'), t.push_back('\n');
    entry(kFlags)->data = BpeEncode(t);
    if (entry(kFlags)->data.size() + 64 > t.size()) return fail("The stage's list does not pack small enough.");
  }
  const Collision col = MakeCollision(solids);
  for (const auto& [n, raw] : {std::pair<uint32_t, const Bytes*>{kSolids, &col.solids}, {kPairs, &col.index}}) {
    Bytes p = BpeEncode(*raw);
    if (p.size() + 64 > raw->size()) return fail("The rooms' walls do not pack small enough: too many wall pieces.");
    entry(n)->data = std::move(p);
  }
  {
    Bytes l = Unpack(entry(kLights)->data);
    if (!EvenFill(l, 1.0f)) rep.warnings.push_back("The stage's light could not be set: the rooms get the parking lot's.");
    else entry(kLights)->data = BpeEncode(l);
  }
  const ArenaGeometry g = GeometryOf(a);
  if (g.Over()) return fail(Fmt("Too much 3D detail: %d points (at most %d), %d pieces (at most %d).", int(g.verts), int(kMaxArenaVertsNew), int(g.meshes), int(kMaxArenaMeshesNew)));
  if (a.StageLast()) a.file_max = size_t(17) << 20;
  const auto smaller = a.FitFile({});
  if (!smaller.empty()) rep.warnings.push_back(Fmt("%d pictures were made smaller to fit.", int(smaller.size())));
  files["arena.pac"] = a.Save(&err);
  if (!err.empty()) return fail(err);
  if (files["arena.pac"].size() > (size_t(17) << 20)) return fail("The rooms are too big for the game (17 MB). Use smaller pictures or fewer models.");
  const std::string package = PackageName(id, w.taken);
  std::vector<RoomEffect> effects;
  for (const auto& r : w.rooms) effects.insert(effects.end(), r.effects.begin(), r.effects.end());
  std::vector<int> effect_ids;
  if (!GimmickPac(game_pac + "/gm.pac", package, movers, mover_pics, effects, files["gimmick.pac"], effect_ids, &err)) return fail(err);
  if (files["gimmick.pac"].size() > (size_t(6) << 20)) return fail("The objects that break or fall are too big together. Use simpler models for them, or fewer.");
  if (files["gimmick.pac"].size() > (size_t(4) << 20)) rep.warnings.push_back("The objects that break or fall are bigger together than in any room tried so far. Test it well.");
  size_t effect = 0;

  // ---- hctp.txt
  std::string t;
  std::string load, at_bell;
  if (!w.music.empty()) t += Fmt("music music vol=%.2f\n", w.music_level);
  for (size_t k = 0; k < w.rooms.size(); ++k) {
    const RoomSpec& r = w.rooms[k];
    const int no = kFirstRoom + int(k), m0 = kBlock * int(k);
    int obj_first = kFirstObject, obj_last = kFirstObject - 1;
    for (const auto& re : reacts)
      if (re.room == int(k)) {
        if (obj_last < obj_first) obj_first = kFirstObject + re.first;
        obj_last = kFirstObject + re.first + re.count - 1;
      }
    if (GameMotion(ObjectMotionOf(int(k)), kObjectMotions))
      return fail(Fmt("Room %d would use motion numbers that the game uses itself (13100 to 13139). Nothing was made.", int(k) + 1));
    t += Fmt("room %d %d %d %d %d %d %.1f %.1f %.1f %.1f %d %d 1 0\n", no, m0, m0 + kBlock - 1, obj_first, obj_last, ObjectMotionOf(int(k)),
             area[k][0], area[k][1], area[k][2], area[k][3], col.first[k], col.last[k]);
    if (const std::string n = PromptName(r.name); !n.empty()) t += "name " + n + "\n";
    t += Fmt("cam %d dist=100,450 k=2.5\n", no);
    // (a soft light from above and the camera's side: no light may shine from behind the men into the camera - they would
    // get a bright edge)
    const float b = std::clamp(r.brightness, 0.2f, 1.5f);
    t += Fmt("light %d %.3f %.3f %.3f 0.30 0.75 -0.59 %.3f %.3f %.3f -0.50 0.60 -0.62 %.3f %.3f %.3f 0 1 0 0 0 0\n", no, 0.22f * b * r.tint[0],
             0.22f * b * r.tint[1], 0.22f * b * r.tint[2], 0.38f * b * r.tint[0], 0.38f * b * r.tint[1], 0.38f * b * r.tint[2],
             0.16f * b * r.tint[0], 0.16f * b * r.tint[1], 0.16f * b * r.tint[2]);
    for (size_t n = 0; n < r.sounds.size(); ++n) {
      const std::string f = Fmt("audio/room%d_%d", int(k) + 1, int(n) + 1) + Ext(r.sounds[n].file);
      if (!ReadFile(r.sounds[n].file, files[f])) return fail("Can't read " + r.sounds[n].file);
      t += Fmt("amb %d %s vol=%.2f\n", no, f.c_str(), std::clamp(r.sounds[n].level, 0.0f, 2.0f));
    }
    for (const auto& e : r.effects) {  // (rows from 1000: the core's own objects start the low ones)
      t += Fmt("fx %d 3 %d %.1f %.1f %.1f 0.0000 1\n", 1000 + int(effect), effect_ids[effect], WorldX(e.x), -10 * e.y, WorldZ(e.z));
      ++effect;
    }
    // what reacts: the object, its walls and what it does ('thing' lines: src/hctp/things.cpp; a game without that leaves it standing)
    for (size_t n = 0, nth = 0; n < reacts.size(); ++n) {
      const Reacts& re = reacts[n];
      if (re.room != int(k)) continue;
      const RoomObject& ob = r.objects[size_t(re.object)];
      std::string recs, models, tris;
      for (int q = re.first; q < re.first + re.count; ++q) recs += (recs.empty() ? "" : ",") + std::to_string(kFirstRecord + q), models += (models.empty() ? "" : ",") + std::to_string(kFirstObject + q);
      if (const auto it = col.of_thing.find(int(n)); it != col.of_thing.end())
        for (int q : it->second) tris += (tris.empty() ? "" : ",") + std::to_string(q);
      t += Fmt("prop thing%d %d thing %d %.2f %.2f %.2f %.4f", int(n), kFirstObject + re.first, 0xA0 + int(nth++), re.at.pos[0], re.at.pos[1], re.at.pos[2], re.at.yaw) + " recs=" + recs +
           " tris=" + tris + Fmt(" box=%.2f,%.2f,%.2f,%.2f,%.2f,%.2f m=", re.box[0], re.box[1], re.box[2], re.box[3], re.box[4], re.box[5]) + models + Fmt(" still=%d\n", kFirstRecord + re.first);
      t += Fmt("thing thing%d ", int(n)) + ob.does + Fmt(" hits=%d foot=%.2f,%.2f", ob.hits, re.foot[0], re.foot[1]);
      if (ob.vanish) t += " fade=180";
      if (!ob.leaves.empty()) {
        t += " leaves=" + ob.leaves;
        if ((";" + load + ";").find(";" + ob.leaves + ";") == std::string::npos) load += (load.empty() ? "" : ";") + ob.leaves;
      }
      std::string se;
      if (!ob.sound.empty()) {
        const std::string f = Fmt("audio/thing%d_%d", int(k) + 1, re.object + 1) + Ext(ob.sound);
        if (!ReadFile(ob.sound, files[f])) return fail("Can't read " + ob.sound);
        t += Fmt(" se=%d", 1000 + int(n)), se = Fmt("se %d %d 0 ", no, 1000 + int(n)) + f + "\n";
      }
      t += "\n" + se;
    }
    for (const auto& p : r.weapons) {
      if ((";" + load + ";").find(";" + p.weapon + ";") == std::string::npos) load += (load.empty() ? "" : ";") + p.weapon;
      if (k == 0) at_bell += (at_bell.empty() ? "" : ";") + p.weapon + Fmt(",%.1f,0.0,%.1f,%.0f", WorldX(p.x), WorldZ(p.z), YawDegrees(p.turn));
      else t += "spawn " + p.weapon + Fmt(" %.1f 0.0 %.1f %.4f\n", WorldX(p.x), WorldZ(p.z), Yaw(p.turn));
    }
    const std::vector<Seg> walls = FromAbove(solids[k]);
    for (size_t n = 0; n < w.doors.size(); ++n)
      for (int side = 0; side < 2; ++side) {
        const DoorEnd& e = side ? w.doors[n].b : w.doors[n].a;
        if (e.room != int(k)) continue;
        const DoorPlace p = placed[n][size_t(side)];
        const float ix = std::sin(p.out), iz = std::cos(p.out), sx = -iz, sz = ix;  // (into the room; across it)
        // where the eight stand who come in: in front of the door, inside the room, none in another's place
        constexpr float kSpots[8][2] = {{-9, 20}, {9, 20}, {-9, 36}, {9, 36}, {-20, 28}, {20, 28}, {0, 28}, {0, 44}};
        std::vector<std::array<float, 2>> at;
        const auto fits = [&](float x, float z) {
          if (x < area[k][0] + 9 || x > area[k][1] - 9 || z < area[k][2] + 9 || z > area[k][3] - 9) return false;
          for (const auto& o : at)
            if (std::hypot(o[0] - x, o[1] - z) < 10) return false;
          return CanStand(walls, x, z) && FirstHit(walls, p.x, p.z, x - p.x, z - p.z) >= 1;
        };
        const auto spot = [&](float across, float into) { return std::array<float, 2>{p.x + sx * across + ix * into, p.z + sz * across + iz * into}; };
        for (const auto& q : kSpots) {
          std::array<float, 2> best = spot(q[0], q[1]);
          if (!fits(best[0], best[1])) {  // (something stands there: the nearest free place in front of the door)
            float least = 1e9f;
            for (float across = -60; across <= 60; across += 3)
              for (float into = 14; into <= 90; into += 3)
                if (const auto c = spot(across, into); std::hypot(across - q[0], into - q[1]) < least && fits(c[0], c[1]))
                  least = std::hypot(across - q[0], into - q[1]), best = c;
            if (least > 1e8f)
              return fail(Fmt("Door %d: there is not enough free floor in front of it in ", int(n) + 1) + r.name + " (eight people must fit).");
          }
          at.push_back(best);
        }
        std::string spots;
        for (const auto& q : at) spots += (spots.empty() ? "" : ";") + Fmt("%.2f,%.2f", q[0], q[1]);
        float in = p.out + kPi;
        if (in > kPi) in -= 2 * kPi;
        // (exit act 0: no walk-out motion - straight through)
        t += Fmt("door %d %d %.2f 0.00 %.2f 0 %.4f ", 300 + int(n) * 2 + side, 300 + int(n) * 2 + 1 - side, p.x, p.z, p.out) + spots + Fmt(" %.4f\n", in);
      }
  }
  files["hctp.txt"] = Bytes(t.begin(), t.end());
  for (size_t n = 0; n < w.music.size(); ++n)
    if (!ReadFile(w.music[n], files[Fmt("music/bgm%02d.mp3", int(n))])) return fail("Can't read " + w.music[n]);

  // ---- manifest.txt: start places for 2, 3, 4 and 6 men, round the first room's middle, each facing it
  std::string start;
  const std::vector<Seg> round_start = FromAbove(solids[0]);
  bool start_free = true;
  const auto stand = [&](float x, float z) {
    const float sx = WorldX(w.start[0] + x), sz = WorldZ(w.start[1] + z);
    start_free &= CanStand(round_start, sx, sz);
    start += (start.empty() ? "" : ";") + Fmt("%.1f,%.1f,%.0f", sx, sz, YawDegrees(std::atan2(-x, -z) * 180.0f / kPi));
  };
  stand(-1.2f, 0), stand(1.2f, 0);
  for (int k = 0; k < 3; ++k) stand(1.8f * std::sin(k * 2 * kPi / 3), 1.8f * std::cos(k * 2 * kPi / 3));
  for (int k = 0; k < 4; ++k) stand(k & 1 ? 1.6f : -1.6f, k & 2 ? 1.4f : -1.4f);
  for (int k = 0; k < 6; ++k) stand(k < 3 ? -1.8f : 1.8f, float(k % 3 - 1) * 1.9f);
  if (!start_free) return fail(w.rooms[0].name + ": something solid stands where the match starts. Keep 2.5 metres round the start (the middle of the first room) free.");
  std::string loads;
  for (char c : load) loads += c == ';' ? ',' : c;
  const std::string m = "type=backstage\nid=" + id + "\nname=" + OneLine(w.name) + "\nauthor=" + OneLine(w.author) + "\nversion=" + OneLine(w.version) +
                        "\nneeds=2.3.0\nlayout=1\narea=0\nrow=" + OneLine(w.row.empty() ? w.name : w.row) + "\nhctp=" + std::to_string(kFirstRoom) + "\ngimmick=" + package +
                        Fmt("\nbox=%.1f,%.1f,%.1f,%.1f", kMidX, kMidZ, w.rooms[0].width * 5, w.rooms[0].depth * 5) + "\nstart=" + start +
                        "\nweapons=" + (at_bell.empty() ? "none" : at_bell) + (loads.empty() ? "" : "\nload_weapons=" + loads) + "\n";
  for (std::istringstream lines(m); std::getline(lines, err);)
    if (err.size() > 4000) return fail("Too many weapons in the first room.");
  files["manifest.txt"] = Bytes(m.begin(), m.end());
  rep.arena_bytes = files["arena.pac"].size(), rep.meshes = g.meshes, rep.verts = g.verts, rep.solids = col.count;
  rep.notes.push_back(Fmt("%d rooms, %d doors, %d wall pieces, arena.pac %.1f MB", int(w.rooms.size()), int(w.doors.size()), int(col.count),
                          double(rep.arena_bytes) / 1048576.0));
  return true;
}

bool BuildRooms(const RoomWorld& w, const std::string& game_pac, std::map<std::string, Bytes>& files, RoomReport& rep) {
  if (BuildRoomsAs(w, game_pac, files, rep, false)) return true;
  // Refused for its 3D detail: once more with the models' triangles joined into runs (less than half the indices - the
  // backstages of WWE '12 to 2K14). Rooms that could be built before are built as before.
  const auto detail = [](const std::string& e) { return e.find("3D detail") != std::string::npos; };
  if (rep.errors.empty() || !std::all_of(rep.errors.begin(), rep.errors.end(), detail)) return false;
  files.clear(), rep = {};
  return BuildRoomsAs(w, game_pac, files, rep, true);
}

// ---- text

bool RoomsFromText(const std::string& text, const std::string& dir, RoomWorld& w, std::string* error) {
  w = RoomWorld{};
  std::istringstream in(text);
  std::string line, sec;
  int no = 0;
  const auto bad = [&](const std::string& why) { return *error = Fmt("line %d: ", no) + why, false; };
  const auto path = [&](const std::string& v) -> std::string {
    if (v.empty() || v.rfind("builtin:", 0) == 0 || v.rfind("game:", 0) == 0) return v;
    const fs::path p = fs::u8path(v);
    if (p.is_absolute()) return v;
    const auto u = (fs::u8path(dir) / p).generic_u8string();
    return std::string(u.begin(), u.end());
  };
  const auto end_of = [&](const std::string& v, DoorEnd& e) {  // "<room>,<wall>,<along>"
    char wall[16] = {};
    if (std::sscanf(v.c_str(), "%d , %15[a-z] , %f", &e.room, wall, &e.along) < 2) return false;
    --e.room;
    for (int k = 0; k < 4; ++k)
      if (!std::strcmp(wall, kWallNames[k])) return e.wall = Wall(k), true;
    return false;
  };
  while (std::getline(in, line)) {
    ++no;
    if (no == 1 && line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
    while (!line.empty() && std::isspace(uint8_t(line.back()))) line.pop_back();
    size_t s = 0;
    while (s < line.size() && std::isspace(uint8_t(line[s]))) ++s;
    line.erase(0, s);
    if (line.empty() || line[0] == '#' || line[0] == ';') continue;
    if (line[0] == '[') {
      sec = line.substr(1, line.find(']') - 1);
      if (sec == "room") w.rooms.emplace_back();
      else if (sec == "door") w.doors.emplace_back();
      else if (sec == "object" || sec == "weapon" || sec == "sound" || sec == "effect") {
        if (w.rooms.empty()) return bad("[" + sec + "] before the first [room]");
        RoomSpec& r = w.rooms.back();
        if (sec == "object") r.objects.emplace_back();
        if (sec == "weapon") r.weapons.emplace_back();
        if (sec == "sound") r.sounds.emplace_back();
        if (sec == "effect") r.effects.emplace_back();
      } else if (sec != "world") return bad("unknown section [" + sec + "]");
      continue;
    }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) return bad("expected key=value");
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    const auto num = [&](float& f) {
      char* e = nullptr;
      const float x = std::strtof(v.c_str(), &e);
      if (e == v.c_str() || *e || !std::isfinite(x)) return false;
      return f = x, true;
    };
    bool ok = true, known = true;
    if (sec == "world") {
      if (k == "id") w.id = v; else if (k == "name") w.name = v; else if (k == "author") w.author = v; else if (k == "version") w.version = v;
      else if (k == "row") w.row = v; else if (k == "music") w.music.push_back(path(v)); else if (k == "music_level") ok = num(w.music_level);
      else if (k == "start") ok = std::sscanf(v.c_str(), "%f,%f", &w.start[0], &w.start[1]) == 2; else known = false;
    } else if (sec == "room") {
      RoomSpec& r = w.rooms.back();
      const auto look = [&](std::string& to) { to = std::count(RoomPatterns().begin(), RoomPatterns().end(), v) ? v : path(v); };
      if (k == "name") r.name = v; else if (k == "width") ok = num(r.width); else if (k == "depth") ok = num(r.depth); else if (k == "height") ok = num(r.height);
      else if (k == "floor") look(r.floor); else if (k == "walls") look(r.walls); else if (k == "model") r.model = path(v);
      else if (k == "model_scale") ok = num(r.model_scale); else if (k == "model_turn") ok = num(r.model_turn); else if (k == "model_lift") ok = num(r.model_lift); else if (k == "solid") r.solid = v == "box" || v == "model" ? v : path(v);
      else if (k == "brightness") ok = num(r.brightness);
      else if (k == "tint") ok = std::sscanf(v.c_str(), "%f,%f,%f", &r.tint[0], &r.tint[1], &r.tint[2]) == 3; else known = false;
    } else if (sec == "object") {
      RoomObject& o = w.rooms.back().objects.back();
      if (k == "file") o.file = path(v); else if (k == "x") ok = num(o.x); else if (k == "y") ok = num(o.y); else if (k == "z") ok = num(o.z);
      else if (k == "turn") ok = num(o.turn); else if (k == "scale") ok = num(o.scale); else if (k == "solid") o.hit = v == "0" ? "none" : "box";
      else if (k == "hit") o.hit = v; else if (k == "picture") o.picture = v; else if (k == "tip") o.tip = std::atoi(v.c_str()) & 3;
      else if (k == "wide") ok = num(o.stretch[0]); else if (k == "high") ok = num(o.stretch[1]); else if (k == "deep") ok = num(o.stretch[2]);
      else if (k == "does") o.does = v; else if (k == "hits") o.hits = std::atoi(v.c_str()); else if (k == "vanish") o.vanish = v != "0"; else if (k == "broken") o.broken = path(v);
      else if (k == "leaves") o.leaves = v; else if (k == "sound") o.sound = path(v);
      else known = false;
    } else if (sec == "weapon") {
      RoomWeapon& o = w.rooms.back().weapons.back();
      if (k == "weapon") o.weapon = v; else if (k == "x") ok = num(o.x); else if (k == "z") ok = num(o.z); else if (k == "turn") ok = num(o.turn); else known = false;
    } else if (sec == "sound") {
      RoomSound& o = w.rooms.back().sounds.back();
      if (k == "file") o.file = path(v); else if (k == "level") ok = num(o.level); else known = false;
    } else if (sec == "effect") {
      RoomEffect& o = w.rooms.back().effects.back();
      if (k == "kind") o.kind = v; else if (k == "picture") o.picture = path(v); else if (k == "x") ok = num(o.x); else if (k == "y") ok = num(o.y);
      else if (k == "z") ok = num(o.z); else if (k == "size") ok = num(o.size); else if (k == "strength") ok = num(o.strength);
      else if (k == "tint") ok = std::sscanf(v.c_str(), "%f,%f,%f", &o.tint[0], &o.tint[1], &o.tint[2]) == 3; else known = false;
    } else if (sec == "door") {
      RoomDoor& d = w.doors.back();
      if (k == "from") ok = end_of(v, d.a); else if (k == "to") ok = end_of(v, d.b); else if (k == "draw") d.draw = v != "0"; else known = false;
    } else return bad("a value before the first section");
    if (!known) return bad("unknown setting " + k + " in [" + sec + "]");
    if (!ok) return bad("can't read the value of " + k);
  }
  return true;
}

std::string RoomsToText(const RoomWorld& w) {
  std::string t = "[world]\nid=" + OneLine(w.id) + "\nname=" + OneLine(w.name) + "\nauthor=" + OneLine(w.author) + "\nversion=" + OneLine(w.version) +
                  "\nrow=" + OneLine(w.row) + "\n";
  for (const auto& m : w.music) t += "music=" + m + "\n";
  t += Fmt("music_level=%g\n", w.music_level);
  if (w.start[0] != 0 || w.start[1] != 0) t += Fmt("start=%g,%g\n", w.start[0], w.start[1]);
  for (const auto& r : w.rooms) {
    t += "\n[room]\nname=" + OneLine(r.name) + Fmt("\nwidth=%g\ndepth=%g\nheight=%g\n", r.width, r.depth, r.height);
    t += "floor=" + r.floor + "\nwalls=" + r.walls + "\n";
    if (!r.model.empty()) t += "model=" + r.model + Fmt("\nmodel_scale=%g\nmodel_turn=%g\nsolid=", r.model_scale, r.model_turn) + r.solid + "\n" + (r.model_lift != 0 ? Fmt("model_lift=%g\n", r.model_lift) : std::string());
    t += Fmt("brightness=%g\ntint=%g,%g,%g\n", r.brightness, r.tint[0], r.tint[1], r.tint[2]);
    for (const auto& o : r.objects) {
      t += "[object]\nfile=" + o.file + Fmt("\nx=%g\ny=%g\nz=%g\nturn=%g\nscale=%g\nwide=%g\nhigh=%g\ndeep=%g\ntip=%d\nhit=", o.x, o.y, o.z, o.turn, o.scale, o.stretch[0], o.stretch[1], o.stretch[2], o.tip) +
           o.hit + (o.picture.empty() ? "" : "\npicture=" + o.picture) + "\n";
      if (o.does.empty()) continue;
      t += "does=" + o.does + Fmt("\nhits=%d\nvanish=%d\n", o.hits, int(o.vanish));
      if (!o.broken.empty()) t += "broken=" + o.broken + "\n";
      if (!o.leaves.empty()) t += "leaves=" + o.leaves + "\n";
      if (!o.sound.empty()) t += "sound=" + o.sound + "\n";
    }
    for (const auto& o : r.weapons) t += "[weapon]\nweapon=" + o.weapon + Fmt("\nx=%g\nz=%g\nturn=%g\n", o.x, o.z, o.turn);
    for (const auto& o : r.sounds) t += "[sound]\nfile=" + o.file + Fmt("\nlevel=%g\n", o.level);
    for (const auto& o : r.effects)
      t += "[effect]\nkind=" + o.kind + (o.picture.empty() ? "" : "\npicture=" + o.picture) +
           Fmt("\nx=%g\ny=%g\nz=%g\nsize=%g\nstrength=%g\ntint=%g,%g,%g\n", o.x, o.y, o.z, o.size, o.strength, o.tint[0], o.tint[1], o.tint[2]);
  }
  const auto end_of = [](const DoorEnd& e) { return Fmt("%d,%s,%g", e.room + 1, kWallNames[int(e.wall)], e.along); };
  for (const auto& d : w.doors) t += "\n[door]\nfrom=" + end_of(d.a) + "\nto=" + end_of(d.b) + Fmt("\ndraw=%d\n", int(d.draw));
  return t;
}

const std::vector<std::string>& RoomTemplates() {
  static const std::vector<std::string> all = {"One room", "Two rooms with a door", "Backstage tour (four rooms)"};
  return all;
}

RoomWorld RoomTemplate(int which) {
  const auto room = [](const char* name, float wide, float deep, const char* floor, const char* walls) {
    RoomSpec r;
    r.name = name, r.width = wide, r.depth = deep, r.floor = floor, r.walls = walls;
    return r;
  };
  RoomWorld w;
  w.rooms.push_back(room("Garage", 18, 14, "concrete", "bricks"));
  w.rooms[0].weapons.push_back({"4", -6, 4, 0});  // (a steel chair)
  if (which >= 1) {
    w.rooms.push_back(room("Locker Room", 14, 10, "white tiles", "painted wall"));
    w.doors.push_back({{0, Wall::kRight, 0}, {1, Wall::kLeft, 0}});
  }
  if (which >= 2) {
    w.rooms.push_back(room("Office", 12, 10, "blue carpet", "planks"));
    w.rooms.push_back(room("Loading Bay", 24, 16, "asphalt", "metal"));
    w.rooms[3].weapons.push_back({"63", 6, 5, 0});  // (a trash can)
    w.doors.push_back({{1, Wall::kBack, 0}, {2, Wall::kLeft, 0}});
    w.doors.push_back({{2, Wall::kRight, 0}, {3, Wall::kLeft, 0}});
    w.doors.push_back({{3, Wall::kBack, 0}, {0, Wall::kBack, 0}});
  }
  return w;
}

}  // namespace svrfmt
