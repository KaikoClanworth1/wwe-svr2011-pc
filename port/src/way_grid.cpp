// The computer's way finding in the backstage rooms of HCTP and SYM.
//
// 2011 finds a way on a grid of squares. Its backstage has one of 40 x 22 over x -10..340, z -535..-340 (sub_8281AC68), and every place asked for is
// first pulled into that rectangle (sub_8281B970). Some of our rooms are bigger (SYM's 120: x -73..323, z -588..-195), so there a way could end at the
// rectangle's edge. And its walls were marked once, at the match's load, when the triangles of all rooms of a world still lie one over the
// other, and never again when the men change rooms [C by reading, 27 Dec; neither seen in a run].
//
// Here, for a room of a mod (its rectangle: the 'room' line of its hctp.txt; a room on its own has none, there it is the box round its collision): at the load the game's own grid is made again with the squares of the biggest room (its memory is
// taken once, so a change of rooms can't run out of it), and put over the room the men are in. After a change it is put over the new room and its
// walls marked again, in the grid's own step (sub_827F1998). Online that step runs inside the match's update (sub_827EBC60), so both
// sides do it in the same one; alone it is the computer's own thread, the only one that looks for ways. 2011's own rooms: nothing is done.
// Any other backstage area of a mod (one of another game, one somebody made) too, but only if its collision, or else its fight box (box=),
// goes past 2011's rectangle.
//
// Test aid SVR2011_TEST_ROOM_GRID_OFF=1: the fixed grid, as before.

#include "way_grid.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "arena_mods.h"
#include "backstage_access.h"
#include "generated/default/svr2011_init.h"

namespace {

constexpr uint32_t kBackstageSlot = 20;  // (the grids' manager: ring, round it, chamber, backstage from +8)
constexpr float kPad = 15.0f;            // (a gate can lie on the room's edge)

uint32_t R32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void W32(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
void WF(uint8_t* p, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  W32(p, v);
}

struct Area {
  int number = 0;
  float x0 = 0, z0 = 0, x1 = 0, z1 = 0;
  int tri_first = 0, tri_last = -1;  // (its triangles in the world's collision; none: all are its own)
  int w() const { return svr2011::WaySquares(x0, x1); }
  int h() const { return svr2011::WaySquares(z0, z1); }
};

// (the match's: set at its load, then used by the grid's step only)
std::vector<Area> g_areas;
uint32_t g_grid = 0, g_squares = 0;  // (the grid that is ours, 0 none; how many squares it has memory for)
uint32_t g_done = 0;
std::atomic<uint32_t> g_wanted{0};  // (a count of the changes << 16 | the room's number)

std::vector<Area> ReadAreas(const std::string& dir) {
  std::vector<Area> all;
  std::ifstream in(std::filesystem::path(dir) / "hctp.txt");
  for (std::string line; std::getline(in, line);) {
    std::istringstream ls(line);
    std::string what;
    if (!(ls >> what) || what != "room") continue;
    Area a;
    double skip = 0;
    ls >> a.number;
    for (int i = 0; i < 5; ++i) ls >> skip;
    if (!(ls >> a.x0 >> a.x1 >> a.z0 >> a.z1) || !(a.x0 < a.x1) || !(a.z0 < a.z1)) continue;
    if (!(ls >> a.tri_first >> a.tri_last) || a.tri_first < 0) a.tri_first = 0, a.tri_last = -1;
    a.x0 -= kPad, a.z0 -= kPad, a.x1 += kPad, a.z1 += kPad;
    all.push_back(a);
  }
  return all;
}

}  // namespace

void svr2011::WayGridRoom(int number) {
  g_wanted.store(((g_wanted.load(std::memory_order_relaxed) >> 16) + 1) << 16 | (uint32_t(number) & 0xFFFF), std::memory_order_release);
}

namespace {
thread_local uint32_t t_trip = 0;
}
uint32_t svr2011::WayGridWalls::Now() { return t_trip; }
svr2011::WayGridWalls::WayGridWalls(uint8_t* base, uint32_t trip, uint32_t first, uint32_t last, uint32_t scratch) : was(t_trip) {
  const uint32_t n = trip ? R32(base + trip + 176) : 0, list = trip ? R32(base + trip + 180) : 0;
  if (!list || first > last || last >= n) return;
  std::memcpy(base + scratch, base + trip, 192);
  W32(base + scratch + 176, last - first + 1), W32(base + scratch + 180, list + 4 * first);
  t_trip = scratch;
}
svr2011::WayGridWalls::~WayGridWalls() { t_trip = was; }

REX_EXTERN(sub_82150000);
REX_EXTERN(sub_8269A478);
REX_EXTERN(sub_8269AC60);
REX_EXTERN(sub_8269B2D0);
REX_EXTERN(sub_821874C8);
REX_EXTERN(sub_8281B118);
REX_EXTERN(sub_8281BBE8);
REX_EXTERN(sub_8281E398);

namespace {

// Is there that much in the heap? (The game doesn't look whether its squares and its list of the free ones got theirs.)
bool HeapHas(PPCContext& ctx, uint8_t* base, uint32_t heap, uint32_t bytes) {
  const auto saved = ctx;
  sub_8269A478(ctx, base);
  const uint32_t before = ctx.r3.u32;
  ctx.r3.u64 = heap;
  sub_8269AC60(ctx, base);
  ctx.r3.u64 = bytes;
  sub_82150000(ctx, base);
  const uint32_t got = ctx.r3.u32;
  if (got) {
    ctx.r4.u64 = 1;
    sub_8269B2D0(ctx, base);
  }
  ctx.r3.u64 = before;
  sub_8269AC60(ctx, base);
  ctx = saved;
  return got != 0;
}

// A room on its own (no 'room' line): the box round the stage's collision, or round its walls alone if all of it is too long for a grid.
// A triangle there: +0 four rows of four, a place in the world (as a row) into its own plane; +64 its corners in that plane, x and z three times.
constexpr uint32_t kStage = 0x82E35530;
uint32_t StageTrip(PPCContext& ctx, uint8_t* base) {
  const uint32_t stage = R32(base + kStage);
  if (!stage) return 0;
  const auto saved = ctx;
  ctx.r3.u64 = stage;
  sub_821874C8(ctx, base);
  const uint32_t trip = ctx.r3.u32;
  ctx = saved;
  return trip;
}
bool AreaOfStage(PPCContext& ctx, uint8_t* base, int number, Area& out) {
  const uint32_t trip = StageTrip(ctx, base);
  if (!trip) return false;
  const uint32_t n = R32(base + trip + 176), list = R32(base + trip + 180);
  if (!list || n > 20000) return false;
  const auto f = [&](uint32_t at) {
    const uint32_t v = R32(base + at);
    float x;
    std::memcpy(&x, &v, 4);
    return x;
  };
  constexpr float kNone = 1.0e9f, kFar = 4000.0f;
  Area all{number, kNone, kNone, -kNone, -kNone}, walls = all;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t t = R32(base + list + 4 * i);
    if (!t) continue;
    float m[4][3], c[3][3];  // (the matrix, the cofactors of its 3 x 3)
    for (uint32_t r = 0; r < 4; ++r)
      for (uint32_t k = 0; k < 3; ++k) m[r][k] = f(t + 16 * r + 4 * k);
    for (int r = 0; r < 3; ++r)
      for (int k = 0; k < 3; ++k)
        c[r][k] = m[(r + 1) % 3][(k + 1) % 3] * m[(r + 2) % 3][(k + 2) % 3] - m[(r + 1) % 3][(k + 2) % 3] * m[(r + 2) % 3][(k + 1) % 3];
    const float det = m[0][0] * c[0][0] + m[0][1] * c[0][1] + m[0][2] * c[0][2];
    if (!(std::fabs(det) > 1.0e-9f)) continue;
    float at[3][3];
    bool far = false;
    for (uint32_t v = 0; v < 3; ++v) {
      const float q[3] = {f(t + 64 + 8 * v) - m[3][0], -m[3][1], f(t + 68 + 8 * v) - m[3][2]};
      for (int k = 0; k < 3; ++k) at[v][k] = (q[0] * c[k][0] + q[1] * c[k][1] + q[2] * c[k][2]) / det, far |= !(std::fabs(at[v][k]) < kFar);
    }
    if (far) continue;  // (a filler)
    const auto add = [&](Area& a) {
      for (const auto& p : at) a.x0 = std::min(a.x0, p[0]), a.x1 = std::max(a.x1, p[0]), a.z0 = std::min(a.z0, p[2]), a.z1 = std::max(a.z1, p[2]);
    };
    add(all);
    if (std::max({at[0][1], at[1][1], at[2][1]}) - std::min({at[0][1], at[1][1], at[2][1]}) > 0.5f) add(walls);
  }
  const auto fits = [](const Area& a) {
    return a.x0 < a.x1 && a.z0 < a.z1 && a.x1 - a.x0 + 2 * kPad <= 120 * 8.75f && a.z1 - a.z0 + 2 * kPad <= 120 * 8.75f;
  };
  if (!fits(all) && !fits(walls)) return false;
  out = fits(all) ? all : walls;
  out.x0 -= kPad, out.z0 -= kPad, out.x1 += kPad, out.z1 += kPad;
  return true;
}

}  // namespace

std::vector<svr2011::WayGridArea> svr2011::WayGridAreas(const std::string& dir) {
  std::vector<WayGridArea> all;
  if (!dir.empty())
    for (const Area& a : ReadAreas(dir)) all.push_back({a.number, {a.x0, a.z0, a.x1, a.z1}});
  return all;
}

bool svr2011::WayGridOver(PPCContext& ctx, uint8_t* base, uint32_t grid, uint32_t squares, const float (&at)[4]) {
  const uint32_t w = uint32_t(WaySquares(at[0], at[2])), h = uint32_t(WaySquares(at[1], at[3])), first = R32(base + grid + 32);
  if (!first || w * h > squares) return false;
  uint8_t* g = base + grid;
  const float cx = (at[2] - at[0]) / float(w), cz = (at[3] - at[1]) / float(h);
  W32(g + 36, w), W32(g + 40, h);
  WF(g + 44, cx), WF(g + 48, cz), WF(g + 52, std::sqrt(cx * cx + cz * cz));
  for (uint32_t i = 0; i < 4; ++i) WF(g + 64 + 4 * i, at[i]);
  constexpr uint8_t kFresh[10] = {0xFF, 0xFF};  // (sub_828516C8's: came from nowhere, free, nobody)
  for (uint32_t i = 0; i < squares; ++i) std::memcpy(base + first + 10 * i, kFresh, 10);
  const auto saved = ctx;
  ctx.r3.u64 = grid;
  sub_8281BBE8(ctx, base);  // (the bounds places are pulled into)
  ctx = saved;
  return true;
}

namespace {

// The grid over that room: its rectangle, its squares fresh, its walls from the collision as it is now.
void PutOver(PPCContext& ctx, uint8_t* base, const Area& a) {
  const auto saved = ctx;
  const uint32_t w = uint32_t(a.w()), h = uint32_t(a.h()), first = R32(base + g_grid + 32);
  if (!first || w * h > g_squares) return;
  if (!svr2011::WayGridOver(ctx, base, g_grid, g_squares, {a.x0, a.z0, a.x1, a.z1})) return;
  {
    const uint32_t trip = a.tri_last >= a.tri_first ? StageTrip(ctx, base) : 0;
    ctx.r1.u64 = (saved.r1.u32 - 0x200) & ~15u;
    const svr2011::WayGridWalls own(base, trip, uint32_t(a.tri_first), uint32_t(a.tri_last), ctx.r1.u32 + 0x100);  // (its own walls, not the other rooms')
    ctx.r3.u64 = g_grid;
    sub_8281B118(ctx, base);  // (the walls, and the list of the free squares)
  }
  ctx = saved;
  uint32_t walls = 0;
  for (uint32_t i = 0; i < w * h; ++i) walls += base[first + 10 * i + 3] == 1;
  REXLOG_INFO("way grid: room {}, x {:.0f}..{:.0f} z {:.0f}..{:.0f}, {} x {} squares, {} of {} are wall", a.number, a.x0, a.x1, a.z0, a.z1, w, h, walls,
              w * h);
}

}  // namespace

// A backstage grid is set up (the grid), at a match's load.
REX_EXTERN(__imp__sub_8281AC68);
REX_HOOK_RAW(sub_8281AC68) {
  const uint32_t grid = ctx.r3.u32;
  __imp__sub_8281AC68(ctx, base);
  g_grid = 0;
  static const bool off = std::getenv("SVR2011_TEST_ROOM_GRID_OFF") != nullptr;
  const int row = svr2011::g_active_row;
  if (off || !grid || !R32(base + grid + 32) || row < 0 || size_t(row) >= svr2011::BackstageRows().size()) return;
  const auto& mod = svr2011::BackstageRows()[size_t(row)];
  g_areas.clear();
  if (mod.hctp > 0) g_areas = ReadAreas(mod.dir);
  if (g_areas.empty()) {
    Area a;
    bool known = AreaOfStage(ctx, base, mod.hctp, a);
    if (mod.hctp <= 0) {
      if (!known && mod.has_box && mod.box[2] > 0 && mod.box[3] > 0 && mod.box[2] < 450.0f && mod.box[3] < 450.0f) {
        a = {0, mod.box[0] - mod.box[2] - kPad, mod.box[1] - mod.box[3] - kPad, mod.box[0] + mod.box[2] + kPad, mod.box[1] + mod.box[3] + kPad};
        known = true;
      }
      // (2011's rectangle holds it: as it was)
      if (known && a.x0 + kPad >= -10.0f && a.x1 - kPad <= 340.0f && a.z0 + kPad >= -535.0f && a.z1 - kPad <= -340.0f) return;
      if (known) REXLOG_INFO("way grid: '{}' goes past 2011's rectangle: x {:.0f}..{:.0f}, z {:.0f}..{:.0f}", mod.label, a.x0, a.x1, a.z0, a.z1);
    }
    if (!known) {
      REXLOG_WARN("way grid: room {} has no 'room' line and no box from its collision: 2011's own grid stays", mod.hctp);
      return;
    }
    g_areas.push_back(a);
  }
  const Area *start = &g_areas[0], *most = &g_areas[0];
  for (const Area& a : g_areas) {
    if (a.number == mod.hctp) start = &a;
    if (a.w() * a.h() > most->w() * most->h()) most = &a;
  }
  const uint32_t squares = uint32_t(most->w() * most->h()), heap = R32(base + grid + 16);
  if (!HeapHas(ctx, base, heap, squares * 14 + 1024)) {
    REXLOG_WARN("way grid: no {} bytes in heap {} for {} squares: 2011's own grid stays", squares * 14 + 1024, heap, squares);
    return;
  }
  const auto saved = ctx;
  ctx.r1.u64 = (saved.r1.u32 - 0x200) & ~15u;
  const uint32_t desc = ctx.r1.u32 + 0x100;
  std::memset(base + desc, 0, 48);
  base[desc + 4] = uint8_t(most->w()), base[desc + 5] = uint8_t(most->h());
  WF(base + desc + 16, most->x0), WF(base + desc + 20, most->z0), WF(base + desc + 24, most->x1), WF(base + desc + 28, most->z1);
  std::memcpy(base + desc + 32, base + grid + 96, 8);  // (who stands from which height to which is in the way: as it had)
  ctx.r3.u64 = grid, ctx.r4.u64 = desc;
  sub_8281E398(ctx, base);
  ctx = saved;
  if (!R32(base + grid + 32)) return;
  g_grid = grid, g_squares = squares;
  g_done = g_wanted.load(std::memory_order_acquire);
  REXLOG_INFO("way grid: {} rooms, memory for {} squares (room {}) from heap {}", g_areas.size(), squares, most->number, heap);
  PutOver(ctx, base, *start);
}

// The grids' step (their manager).
REX_EXTERN(__imp__sub_827F1998);
REX_HOOK_RAW(sub_827F1998) {
  svr2011::BackstageAccessGridStep(ctx, base, ctx.r3.u32);  // (a ring match backstage)
  if (const uint32_t mgr = ctx.r3.u32; g_grid && mgr && R32(base + mgr + kBackstageSlot) == g_grid)
    if (const uint32_t wanted = g_wanted.load(std::memory_order_acquire); wanted != g_done) {
      g_done = wanted;
      for (const Area& a : g_areas)
        if (uint32_t(a.number) == (wanted & 0xFFFF)) {
          PutOver(ctx, base, a);
          break;
        }
    }
  __imp__sub_827F1998(ctx, base);
}
