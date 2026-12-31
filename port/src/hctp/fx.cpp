// HCTP rooms: effects and sounds (re_effects.md section 5). The converter writes, per placed HCTP emitter that has a
// 2011 effect, 'fx <HCTP row> <slot> <effect id> <x> <y> <z> <yaw> <always 0|1>' (slot 0 the match pack - sparks
// 81-83, fire 210-213 -, slot 3 the room's merged pack), and 'sound <HCTP SE> <wav in the mod>' for the sounds 2011
// has no match for. Here:
//  - always-on rows (the fountains) run from the room's first frames, restarted when they stop, killed when the room
//    is left;
//  - the other rows are started by their gimmick (FxRow: the row's line nearest the gimmick, at its place or at the
//    event's), with HCTP's times as updates, and stopped after them;
//  - the generator's lights-out (CChangeLightColor 160 frames at 0.15): a dark overlay, drawn with the door fade;
//  - own sounds (HostSoundStart, local only: the match itself never depends on them).
// Effects and sounds are local; nothing in the match state depends on them, so both machines online stay alike.
#include "guest_mem.h"
#include "hctp/hctp.h"

#include "music.h"

namespace svr2011::hctp {

namespace {

constexpr uint32_t kFxMgr = 0x82DDBBC8;  // (the effect manager; slot s's pack at mgr + 52 + 8 s + 4)

struct Timed {
  int slot = 0, id = 0;
  int left = 0;
  bool kill = false;
};
std::vector<Timed> g_fx_stops;
// rows started later (the generator's three sparks): row, near x / z, updates to wait, updates it runs
struct Sched {
  int row = 0;
  float x = 0, z = 0;
  int wait = 0, run = 0;
};
std::vector<Sched> g_fx_sched;
int g_dim_left = 0, g_dim_total = 0;
float g_dim_level = 1.0f;
bool g_own_start = false;  // (FxPut's own call of the game's start)
bool g_asked[256] = {};    // (what 2011 itself has started in this match, for the log)
int g_always_t = 0;
size_t g_always_room = size_t(-1);

uint32_t FxPack(uint8_t* base, int slot) {
  const uint32_t m = Rd32(base + kFxMgr);
  return m && slot >= 0 && slot < 16 ? Rd32(base + m + 52 + 8 * uint32_t(slot) + 4) : 0;
}

bool FxHas(uint8_t* base, int slot, int id) {
  const uint32_t p = FxPack(base, slot);
  if (!p || id < 0 || id >= int(Rd32(svr2011::GuestMem(base, p + 3152)))) return false;
  const uint32_t defs = Rd32(svr2011::GuestMem(base, p + 80));  // (heap 40 full: fallback memory from 0xE0000000 up)
  return defs && Rd32(svr2011::GuestMem(base, defs + 432u * uint32_t(id) + 40)) != 0;
}

void FxCmd(PPCContext& ctx, uint8_t* base, bool kill, int slot, int id) {
  const auto saved = ctx;
  ctx.r1.u64 = (saved.r1.u32 - 0x100) & ~15u;
  const uint32_t req = ctx.r1.u32 + 0x80;
  std::memset(base + req, 0, 24);
  base[req + 0] = uint8_t(slot), base[req + 1] = uint8_t(id);
  ctx.r3.u64 = req;
  if (kill)
    sub_82152288(ctx, base);  // (op 2: kill)
  else
    sub_82152268(ctx, base);  // (op 1: stop - no new particles)
  ctx = saved;
}

const FxSpot* Nearest(int row, float x, float z) {
  const FxSpot* best = nullptr;
  float bd = 1e18f;
  for (const FxSpot& s : Cur().fx)
    if (s.row == row) {
      const float d = (s.x - x) * (s.x - x) + (s.z - z) * (s.z - z);
      if (d < bd) bd = d, best = &s;
    }
  // (the bike's and the forklift's rows, when they are in another room: the parking lot's)
  if (const int home = best || !RideRow(row) ? -1 : RideHome(); home >= 0)
    for (const FxSpot& s : g_rooms[size_t(home)].fx)
      if (s.row == row) return &s;
  return best;
}

}  // namespace

// (start = false: one that runs already, only placed)
static bool FxPut(PPCContext& ctx, uint8_t* base, int slot, int id, float x, float y, float z, float yaw, bool start) {
  if (!FxHas(base, slot, id)) {
    if (g_log && start) REXLOG_INFO("hctp: effect {}/{} not in its pack - not shown", slot, id);
    return false;
  }
  const auto saved = ctx;
  ctx.r1.u64 = (saved.r1.u32 - 0x200) & ~15u;
  const uint32_t req = ctx.r1.u32 + 0x80, rot = ctx.r1.u32 + 0xA0, mtx = ctx.r1.u32 + 0x100;
  std::memset(base + req, 0, 24);
  base[req + 0] = uint8_t(slot), base[req + 1] = uint8_t(id);
  if (start) {
    // (1: hidden by what stands before it, as sub_82534D40 starts its effects; 0 drew the shower's steam over the punching
    // bag and the exhaust over the forklift [C build 40])
    Wr32(base + req + 8, 1);
    ctx.r3.u64 = req;
    g_own_start = true;
    sub_82152258(ctx, base);  // (op 0: start)
    g_own_start = false;
  }
  ctx.r3.u64 = mtx;
  sub_821505A0(ctx, base);  // (identity)
  WrF(base + rot + 0, 0), WrF(base + rot + 4, yaw), WrF(base + rot + 8, 0), WrF(base + rot + 12, 1);
  ctx.r3.u64 = mtx, ctx.r4.u64 = rot;
  sub_8269F3F0(ctx, base);  // (the rotation, as sub_82534D40 does)
  WrF(base + mtx + 48, x), WrF(base + mtx + 52, y), WrF(base + mtx + 56, z), WrF(base + mtx + 60, 1);
  ctx.r3.u64 = uint32_t(slot), ctx.r4.u64 = uint32_t(id), ctx.r5.u64 = mtx;
  sub_82151950(ctx, base);  // (placed)
  ctx = saved;
  return true;
}

bool FxAt(PPCContext& ctx, uint8_t* base, int slot, int id, float x, float y, float z, float yaw) {
  return FxPut(ctx, base, slot, id, x, y, z, yaw, true);
}

void FxMove(PPCContext& ctx, uint8_t* base, int slot, int id, float x, float y, float z, float yaw) {
  FxPut(ctx, base, slot, id, x, y, z, yaw, false);
}

void FxStop(PPCContext& ctx, uint8_t* base, int slot, int id, bool kill) {
  if (FxHas(base, slot, id)) FxCmd(ctx, base, kill, slot, id);
}

bool FxPlaying(PPCContext& ctx, uint8_t* base, int slot, int id) {
  if (!FxHas(base, slot, id)) return false;
  const auto saved = ctx;
  ctx.r3.u64 = uint32_t(slot), ctx.r4.u64 = uint32_t(id);
  sub_82152300(ctx, base);
  const bool on = ctx.r3.u32 != 0;
  ctx = saved;
  return on;
}

bool FxRow(PPCContext& ctx, uint8_t* base, int row, float x, float z, const float* at, int run, float turn) {
  const FxSpot* s = Nearest(row, x, z);
  if (!s) return false;
  const float px = at ? at[0] : s->x, py = at ? at[1] : s->y, pz = at ? at[2] : s->z;
  if (!FxAt(ctx, base, s->slot, s->id, px, py, pz, s->yaw + turn)) return false;
  if (run > 0) g_fx_stops.push_back({s->slot, s->id, run, false});
  // (the generator's sparks jump off the floor: HCTP's type 14 turns each round at it, which no 2011 particle command does. The
  // converter's rows 100 + n and 200 + n are bursts from where they land, started with row n; they run out by themselves)
  if (row >= 48 && row <= 50 && !at)
    for (const int bounce : {100 + row, 200 + row})
      if (Nearest(bounce, x, z)) FxRow(ctx, base, bounce, x, z);
  if (g_log) REXLOG_INFO("hctp: effect row {} ({}/{}) at ({:.1f} {:.1f} {:.1f}) for {}", row, s->slot, s->id, px, py, pz, run);
  return true;
}

void FxRowMove(PPCContext& ctx, uint8_t* base, int row, float x, float z, const float* at, float turn) {
  if (const FxSpot* s = Nearest(row, x, z)) FxPut(ctx, base, s->slot, s->id, at[0], at[1], at[2], s->yaw + turn, false);
}

void FxRowLater(int row, float x, float z, int wait, int run) { g_fx_sched.push_back({row, x, z, wait, run}); }

void FxRowStop(PPCContext& ctx, uint8_t* base, int row, float x, float z) {
  if (const FxSpot* s = Nearest(row, x, z)) FxStop(ctx, base, s->slot, s->id, false);
}

void LightsOut(int updates, float level) {
  g_dim_left = g_dim_total = updates;
  g_dim_level = std::clamp(level, 0.0f, 1.0f);
}

void PlaySound(int se) {
  const auto it = Cur().sounds.find(se);
  if (it == Cur().sounds.end()) return;
  const std::filesystem::path file = std::filesystem::path(Cur().dir) / it->second;
  const int h = svr2011::HostSoundStart(file, false, 0.8f);
  if (g_log) REXLOG_INFO("hctp: sound {} ({}): handle {}", se, it->second, h);
}

void UpdateFx(PPCContext& ctx, uint8_t* base) {
  // timed stops and later starts
  for (size_t k = 0; k < g_fx_stops.size();) {
    if (--g_fx_stops[k].left > 0) {
      ++k;
      continue;
    }
    FxStop(ctx, base, g_fx_stops[k].slot, g_fx_stops[k].id, g_fx_stops[k].kill);
    g_fx_stops.erase(g_fx_stops.begin() + std::ptrdiff_t(k));
  }
  for (size_t k = 0; k < g_fx_sched.size();) {
    if (--g_fx_sched[k].wait > 0) {
      ++k;
      continue;
    }
    FxRow(ctx, base, g_fx_sched[k].row, g_fx_sched[k].x, g_fx_sched[k].z, nullptr, g_fx_sched[k].run);
    g_fx_sched.erase(g_fx_sched.begin() + std::ptrdiff_t(k));
  }
  // the lights-out overlay: dark at once, back over its last quarter
  if (g_dim_left > 0) {
    --g_dim_left;
    const float back = g_dim_total > 0 ? std::min(1.0f, float(g_dim_left) / std::max(1.0f, float(g_dim_total) * 0.25f)) : 0.0f;
    g_dim.store((1.0f - g_dim_level) * back);
  } else {
    g_dim.store(0.0f);
  }
  // always-on rows: from the room's first frames (its objects set up), kept running
  if (Cur().set_up_frames < 30) return;
  if (g_always_room != g_cur) g_always_room = g_cur, g_always_t = 0;
  // (the match's first room: the pack isn't there yet at the first try; asked again soon, not 2 s later)
  static bool missing = false;
  const int t = g_always_t++;
  if (t % 120 != 0 && !(missing && t < 300 && t % 6 == 0)) return;
  missing = false;
  for (const FxSpot& s : Cur().fx)
    if (s.always && !FxPlaying(ctx, base, s.slot, s.id) && !FxAt(ctx, base, s.slot, s.id, s.x, s.y, s.z, s.yaw)) missing = true;
}

void RoomFxOff(PPCContext& ctx, uint8_t* base) {
  ForgetWater();
  for (const FxSpot& s : Cur().fx) FxStop(ctx, base, s.slot, s.id, true);
  g_fx_stops.clear();
  g_fx_sched.clear();
  g_always_room = size_t(-1);
}

void ForgetFx() {
  ForgetWater();
  std::fill(std::begin(g_asked), std::end(g_asked), false);
  g_fx_stops.clear();
  g_fx_sched.clear();
  g_dim_left = g_dim_total = 0;
  g_dim.store(0.0f);
  g_always_room = size_t(-1);
}

}  // namespace svr2011::hctp

// sub_82152258(request: slot, id, ..): an effect starts. In an HCTP room it is noted, once each and match, when 2011's own code starts one of
// the room's pack (slot 3), and whether the pack has it: which of 2011's own the packs must carry is not known. Nothing is changed.
REX_EXTERN(__imp__sub_82152258);
REX_HOOK_RAW(sub_82152258) {
  using namespace svr2011::hctp;
  if (const uint32_t req = ctx.r3.u32; req && base[req] == 3 && !g_own_start && HctpRoomActive()) {
    if (const uint32_t id = base[req + 1]; !g_asked[id]) {
      g_asked[id] = true;
      const bool has = id == 255 || FxHas(base, 3, int(id));  // (255: all of them)
      UpdateLogNote(fmt::format("effects: 2011 itself starts 3/{} in room {} (lr {:08X}){}", id, Cur().number, uint32_t(ctx.lr), has ? "" : " - NOT IN THE PACK"));
      if (!has && g_log) REXLOG_INFO("hctp: the game asked for effect 3/{}, not in the pack (lr {:08X})", id, uint32_t(ctx.lr));
    }
  }
  __imp__sub_82152258(ctx, base);
}
