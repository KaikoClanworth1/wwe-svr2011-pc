// A backstage room's objects in the replays and highlights: as they were at that moment, all of them.
//
// 2011's recorder of a room's objects (sub_822560B8, replay_table.cpp) keeps 28 objects and 135 parts, one of its own rooms' worth. A world of
// HCTP has 156 objects, SYM's 115: every other one was shown as it is now - a car that is hit later was a wreck before anyone touched it [C: the
// user's match of 28 Dec, "room objects - 28 of at most 28"]. Its tables can't grow: a highlight has 5.5 MB in its file whatever is in it.
//
// So the objects' history is kept here, for the whole match and after it (MATCH HIGHLIGHTS is a scene of its own: the match is unloaded first and the
// game's block heap with it [C m28_symend]), and the game's own functions still do the work:
// - A recorder of our own (kObjects, kParts, two frames) in the fallback memory. Whenever the game records a frame of its 28, the same function
//   writes ours; what is new in it goes to the history, by the number of the recording.
// - That number goes into the game's own table, as the place of its 28th object, which it no longer keeps for one (its id is taken out): so it
//   comes along into a clip, a highlight's file and back.
// - A frame played: the two numbers are read, our two frames filled from the history, and the game's function plays ours instead of its own.
// - What the objects are now is kept and put back by the same functions, around the game's.
// - A ring match with a way backstage has the rooms' objects too, but no recorder of a room's objects: the game makes that one in its own backstage
//   matches only (sub_821A1CD8). Such a match gets one from us, for one object and one part: it is there for the number alone and keeps nothing itself.
//   The objects lie in the same slot, and every function of its kind passes over an empty id and a slot without a package [C asm].
// A clip without a number of a match still kept (an older one, or no memory for ours) plays as before. Nothing here is read by the match itself.
#include "hctp/hctp.h"
#include "backstage_access.h"
#include "caw_limits.h"
#include "guest_mem.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace svr2011::hctp {
namespace {
// Every read and write of guest memory here goes by GuestMem: the block heap with the game's tables is above 0xE0000000, and ours may be, where a plain
// base + address is 4 KB off on Windows [C m27, the live tables; it was the crash of m26_start30, a write to 0x37].
using svr2011::GuestMem;
uint32_t G32(uint8_t* base, uint32_t a) { return Rd32(GuestMem(base, a)); }
void P32(uint8_t* base, uint32_t a, uint32_t v) { Wr32(GuestMem(base, a), v); }

constexpr uint32_t kGameObjects = 28, kRingObjects = 1;  // (sub_821A1CD8's number, and that of ours for a ring match; the last one's place is the stamp's)
constexpr uint32_t kObjects = 256, kParts = 1200, kFrames = 2;
constexpr uint32_t kPlace = 12, kPart = 10, kList = 30;  // (bytes: an object's place, a part's turn; the attachments of one, sub_822556B0)
constexpr uint32_t kSlot = 2;                            // (the stage's package: +212)
constexpr uint32_t kPackages = 0x82E3DBC8;
constexpr uint16_t kNone = 0xFFFF;
constexpr float kMagic = 20110.0f;
constexpr size_t kMost = 96u << 20;  // (bytes of history: beyond it the older half goes)

// Our recorder's block: its fields as sub_822555A0 leaves them, one handle {data, size} for each table, the tables.
constexpr uint32_t kFields = 256;
struct Table {
  uint32_t field, size;
};
constexpr Table kTables[] = {{132, kFrames * kObjects * kPlace}, {140, kFrames * kParts * kPart}, {148, kFrames * kObjects}, {156, kObjects * 2},
                             {172, kObjects}, {180, kObjects}, {188, kObjects}, {196, kObjects}, {204, kObjects}, {216, kObjects * kList}};
constexpr uint32_t kTableCount = uint32_t(std::size(kTables));

struct Track {  // one object: a state each time it changed
  struct At {
    uint32_t n, from, size;
  };
  std::vector<At> at;
  std::vector<uint8_t> bytes;  // (seen, place, turns)
};
struct Ours {
  uint32_t handle = 0, gone = 0;  // (the block, and OutsideBlocksTimesGone when it was taken)
  uint32_t rec = 0, data[kTableCount] = {};
  bool held = false, back = false, told = false, refused = false;
} g;
struct History {
  uint32_t match = 0;  // its number, in the stamp (0: none)
  uint32_t gone = 0;   // (OutsideBlocksTimesGone while it is recorded: another scene's recording begins a new one)
  uint32_t n = 0;      // recordings so far
  size_t bytes = 0;
  double us = 0;  // (the time ours took, for the log)
  std::map<uint16_t, Track> tracks;
};
History g_now, g_before;  // (the one before goes when the new one has kLasts recordings: a scene that records a frame or two takes nothing away)
constexpr uint32_t kLasts = 600;
// (the match is recorded in a job on another thread. The game holds a lock for each set of recorders [L sub_821A0CA0, sub_821A0D00, sub_821A1048,
// sub_821A10B8, sub_821A0B78: +688], but a highlight's set is another one than the match's, and g is one for all. Taken inside the game's lock only)
std::mutex g_lock;

bool Alive() { return g.rec && g.gone == svr2011::OutsideBlocksTimesGone(); }

bool Make(uint8_t* base) {
  if (Alive()) return true;
  if (g.refused && g.gone == svr2011::OutsideBlocksTimesGone()) return false;
  g = {};
  g.gone = svr2011::OutsideBlocksTimesGone();
  uint32_t size = kFields + 8 * kTableCount;
  for (const Table& t : kTables) size += (t.size + 15) & ~15u;
  g.handle = svr2011::OutsideBlock(base, size, nullptr);
  if (!g.handle) {
    g.refused = true;
    REXLOG_WARN("replay rooms: no fallback memory for {} KB - the room's objects as before", size / 1024);
    return false;
  }
  g.rec = G32(base, g.handle);
  std::memset(GuestMem(base, g.rec), 0, size);
  uint32_t handles = g.rec + kFields, at = (handles + 8 * kTableCount + 15) & ~15u;
  for (uint32_t i = 0; i < kTableCount; ++i, handles += 8) {
    P32(base, handles, at), P32(base, handles + 4, kTables[i].size);
    P32(base, g.rec + kTables[i].field, handles);  // (+4, the offset, stays 0)
    g.data[i] = at;
    at += (kTables[i].size + 15) & ~15u;
  }
  P32(base, g.rec + 164, kObjects), P32(base, g.rec + 168, kParts), P32(base, g.rec + 212, kSlot);
  std::memset(GuestMem(base, g.data[3]), 0xFF, kObjects * 2);
  return true;
}

uint16_t IdOf(uint8_t* base, uint32_t k) {
  const uint8_t* p = GuestMem(base, g.data[3] + 2 * k);
  return uint16_t(p[0] << 8 | p[1]);
}

// Are our ids those of the objects the stage's package has now? (sub_82255A48's order: the numbers that have an object, the first that fit)
bool IdsAreNow(uint8_t* base) {
  const uint32_t packages = G32(base, kPackages), package = packages ? G32(base, packages + 4 * kSlot) : 0;
  uint32_t k = 0;
  for (uint32_t id = 0; package && id < 512 && k < kObjects; ++id)
    if (G32(base, package + 2200 + 4 * id) && IdOf(base, k++) != id) return false;
  return k == kObjects || IdOf(base, k) == kNone;
}

// How many parts the game's functions count for the object of an id: 0 when it isn't there (they pass it over).
// It leaves ctx changed: who calls it puts it back, once for all the objects.
uint32_t PartsOf(PPCContext& ctx, uint8_t* base, uint16_t id) {
  if (id == kNone || id >= 512) return 0;
  const uint32_t packages = G32(base, kPackages), package = packages ? G32(base, packages + 4 * kSlot) : 0;
  const uint32_t object = package ? G32(base, package + 2200 + 4 * uint32_t(id)) : 0, node = object ? G32(base, object + 84) : 0;
  if (!node) return 0;
  ctx.r3.u64 = node;
  ctx.ctr.u64 = G32(base, G32(base, node) + 8);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  const int32_t n = ctx.r3.s32;
  return n > 0 ? uint32_t(n) : 0;
}

void Forget() {  // (the older half; of each object the state it had then stays)
  const uint32_t cut = g_now.n / 2 + (g_now.tracks.empty() ? 0 : 1);
  g_now.bytes = 0;
  for (auto& [id, t] : g_now.tracks) {
    auto it = std::upper_bound(t.at.begin(), t.at.end(), cut, [](uint32_t n, const Track::At& a) { return n < a.n; });
    if (it != t.at.begin()) --it;
    if (it != t.at.begin()) {
      const uint32_t from = it->from;
      t.bytes.erase(t.bytes.begin(), t.bytes.begin() + from);
      t.at.erase(t.at.begin(), it);
      for (Track::At& a : t.at) a.from -= from;
      t.bytes.shrink_to_fit(), t.at.shrink_to_fit();
    }
    g_now.bytes += t.bytes.size() + t.at.size() * sizeof(Track::At);
  }
  REXLOG_INFO("replay rooms: the history's older half given up ({} KB left, {} recordings)", g_now.bytes / 1024, g_now.n);
}

void Keep(PPCContext& ctx, uint8_t* base) {
  uint32_t part = 0;
  std::vector<uint8_t> now;
  for (uint32_t k = 0; k < kObjects; ++k) {
    const uint16_t id = IdOf(base, k);
    if (id == kNone) break;  // (the ids come first, then none)
    const uint32_t parts = PartsOf(ctx, base, id);
    if (!parts) continue;
    if (part + parts > kParts) break;
    const uint8_t seen = *GuestMem(base, g.data[2] + k);
    now.assign(1, seen);
    if (seen) {
      const uint8_t *place = GuestMem(base, g.data[0] + k * kPlace), *turn = GuestMem(base, g.data[1] + part * kPart);
      now.insert(now.end(), place, place + kPlace);
      now.insert(now.end(), turn, turn + parts * kPart);
    }
    part += parts;
    Track& t = g_now.tracks[id];
    if (!t.at.empty() && t.at.back().size == now.size() && !std::memcmp(t.bytes.data() + t.at.back().from, now.data(), now.size())) continue;
    t.at.push_back({g_now.n, uint32_t(t.bytes.size()), uint32_t(now.size())});
    t.bytes.insert(t.bytes.end(), now.begin(), now.end());
    g_now.bytes += now.size() + sizeof(Track::At);
  }
  if (g_now.bytes > kMost) Forget();
}

// Our frame `frame` as it was at recording n of a history.
void Fill(PPCContext& ctx, uint8_t* base, uint32_t frame, const History& h, uint32_t n) {
  const uint32_t places = g.data[0] + frame * kObjects * kPlace, turns = g.data[1] + frame * kParts * kPart, seen = g.data[2] + frame * kObjects;
  std::memset(GuestMem(base, places), 0, kObjects * kPlace), std::memset(GuestMem(base, turns), 0, kParts * kPart);
  std::memset(GuestMem(base, seen), 0, kObjects);
  uint32_t part = 0;
  for (uint32_t k = 0; k < kObjects; ++k) {
    const uint16_t id = IdOf(base, k);
    if (id == kNone) break;
    const uint32_t parts = PartsOf(ctx, base, id);
    if (!parts) continue;
    if (part + parts > kParts) break;
    if (const auto it = h.tracks.find(id); it != h.tracks.end() && !it->second.at.empty()) {
      const Track& t = it->second;
      auto a = std::upper_bound(t.at.begin(), t.at.end(), n, [](uint32_t v, const Track::At& e) { return v < e.n; });
      if (a != t.at.begin()) --a;
      const uint8_t* p = t.bytes.data() + a->from;
      if (a->size == 1 + kPlace + parts * kPart) {
        *GuestMem(base, seen + k) = p[0];
        std::memcpy(GuestMem(base, places + k * kPlace), p + 1, kPlace);
        std::memcpy(GuestMem(base, turns + part * kPart), p + 1 + kPlace, parts * kPart);
      }
    }
    part += parts;
  }
}

uint32_t StampAt(uint8_t* base, uint32_t rec, uint32_t frame) {
  const uint32_t objects = G32(base, rec + 164);
  return G32(base, G32(base, rec + 132)) + G32(base, rec + 136) + (frame * objects + objects - 1) * kPlace;
}
// (and its tables are there with their memory)
bool GamesOwn(uint8_t* base, uint32_t rec) {
  const uint32_t objects = G32(base, rec + 164);
  if ((objects != kGameObjects && objects != kRingObjects) || G32(base, rec + 212) != kSlot) return false;
  const uint32_t places = G32(base, rec + 132), ids = G32(base, rec + 156);
  return places && ids && G32(base, places) && G32(base, ids);
}
// The recording a frame of the game's (or of a clip's) recorder has the number of, and of which history: 0 none that is kept.
uint32_t Stamp(uint8_t* base, uint32_t rec, uint32_t frame, const History*& h) {
  const uint32_t at = StampAt(base, rec, frame);
  if (RdF(GuestMem(base, at + 8)) != kMagic) return 0;
  const float n = RdF(GuestMem(base, at)), match = RdF(GuestMem(base, at + 4));
  h = g_now.match && match == float(g_now.match) ? &g_now : g_before.match && match == float(g_before.match) ? &g_before : nullptr;
  return h && n >= 1.0f && n <= float(h->n) ? uint32_t(n) : 0;
}
// A match's number: another one in every match of every start of the game, as a clip can come from a file. (a float holds it exactly)
uint32_t NewMatch() {
  static uint32_t last = uint32_t(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() % 8000000);
  return ++last;
}
void TakeStampsId(uint8_t* base, uint32_t rec) {
  const uint32_t at = G32(base, G32(base, rec + 156)) + G32(base, rec + 160) + 2 * (G32(base, rec + 164) - 1);
  std::memset(GuestMem(base, at), 0xFF, 2);
}
}  // namespace
}  // namespace svr2011::hctp

using namespace svr2011::hctp;

// (a match's set of recorders is made, r3: 140 places, f1: its clock; the tables of all of them come at its end, by sub_821A15F0, in the heap that is
// set then. A ring match with a way backstage: one for the rooms' objects first)
namespace {
constexpr uint32_t kSetPlaces = 140, kObjectsKind = 0x82005C48;  // (the recorder's vtable)
thread_local uint32_t t_set = 0;
thread_local double t_clock = 0;

void AddForRing(PPCContext& ctx, uint8_t* base, uint32_t set) {
  uint32_t place = 0;
  for (uint32_t i = 0; i < kSetPlaces; ++i) {
    const uint32_t at = set + 4 * i, rec = G32(base, at);
    if (!rec && !place) place = at;
    if (rec && G32(base, rec) == kObjectsKind) return;  // (a backstage match's own)
  }
  if (!place) return;
  const auto saved = ctx;
  sub_8269ACE0(ctx, base);  // (as the game makes its own: a block of 224 bytes, or one of a pool)
  const bool heap = ctx.r3.u32 != 0;
  ctx.r3.u64 = heap ? 224 : 14, ctx.r4.u64 = 1;
  if (heap)
    sub_8269A8D8(ctx, base);
  else
    sub_8269BA30(ctx, base);
  if (const uint32_t rec = ctx.r3.u32) {
    ctx.r4.u64 = kRingObjects, ctx.r5.u64 = 1, ctx.r6.u64 = kSlot;
    ctx.f1.f64 = t_clock;
    sub_822555A0(ctx, base);
    P32(base, place, rec);
    REXLOG_INFO("replay rooms: a ring match with a way backstage - its replays keep the rooms' objects too");
  } else {
    REXLOG_WARN("replay rooms: no room for a ring match's recorder - the rooms' objects in its replays are as they are now");
  }
  ctx = saved;
}
}  // namespace

REX_EXTERN(__imp__sub_821A1CD8);
REX_HOOK_RAW(sub_821A1CD8) {
  t_set = svr2011::BackstageAccessOn() ? ctx.r3.u32 : 0;
  t_clock = ctx.f1.f64;
  __imp__sub_821A1CD8(ctx, base);
  t_set = 0;
}
REX_EXTERN(__imp__sub_821A15F0);
REX_HOOK_RAW(sub_821A15F0) {
  if (t_set && ctx.r3.u32 == t_set) t_set = 0, AddForRing(ctx, base, ctx.r3.u32);
  __imp__sub_821A15F0(ctx, base);
}

// (the ids of a recorder's objects: every one of the stage's package, the first ones that fit)
REX_EXTERN(__imp__sub_82255A48);
REX_EXTERN(__imp__sub_822556B0);
REX_EXTERN(__imp__sub_822558C8);
REX_HOOK_RAW(sub_82255A48) {
  const uint32_t rec = ctx.r3.u32;
  __imp__sub_82255A48(ctx, base);
  if (!HctpRoomLoaded()) return;
  std::lock_guard lock(g_lock);
  if (!GamesOwn(base, rec) || !Make(base)) return;
  TakeStampsId(base, rec);
}

// (the frame is in the game's table: ours with it. replay_table.cpp calls this after sub_822560B8)
void ReplayRoomsRecorded(PPCContext& ctx, uint8_t* base, uint32_t rec, uint32_t frame, void (*record)(PPCContext&, uint8_t*)) {
  if (!HctpRoomLoaded()) return;
  std::lock_guard lock(g_lock);
  if (!GamesOwn(base, rec) || !Make(base)) return;
  const auto began = std::chrono::steady_clock::now();
  if (!g_now.match || g_now.gone != g.gone) {
    if (g_now.n >= kLasts) g_before = std::move(g_now);
    g_now = {};
    g_now.match = NewMatch(), g_now.gone = g.gone;
  }
  TakeStampsId(base, rec);  // (a recorder that began before our memory was there)
  const auto saved = ctx;
  if (g_now.n % 256 == 0 && (!g.held || g.back)) {  // (objects can still be missing at the first)
    ctx.r3.u64 = g.rec;
    __imp__sub_82255A48(ctx, base);
  }
  ++g_now.n;
  ctx = saved;
  ctx.r3.u64 = g.rec, ctx.r4.u64 = 0;
  record(ctx, base);
  ctx = saved;
  Keep(ctx, base);
  ctx = saved;
  g_now.us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
  const uint32_t at = StampAt(base, rec, frame);
  WrF(GuestMem(base, at), float(g_now.n)), WrF(GuestMem(base, at + 4), float(g_now.match)), WrF(GuestMem(base, at + 8), kMagic);
  if (g_now.n != kLasts) return;
  g_before = {};
  REXLOG_INFO("replay rooms: {} of the rooms' objects kept, {} KB for {} recordings, {:.0f} us each", g_now.tracks.size(), g_now.bytes / 1024, g_now.n,
              g_now.us / g_now.n);
}

// (what the objects are now, kept before a clip and put back after it: ours before the game's changes any, and after it)
REX_HOOK_RAW(sub_822556B0) {
  std::lock_guard lock(g_lock);
  if (Alive() && (g_now.n || g_before.n) && (!g.held || g.back) && GamesOwn(base, ctx.r3.u32)) {
    const auto saved = ctx;
    ctx.r3.u64 = g.rec;
    __imp__sub_82255A48(ctx, base);  // (nothing is recorded in the highlights' scene: our ids are filled here)
    ctx = saved;
    ctx.r3.u64 = g.rec;
    __imp__sub_822556B0(ctx, base);
    ctx = saved;
    g.held = true, g.back = false;
  }
  __imp__sub_822556B0(ctx, base);
}
REX_HOOK_RAW(sub_822558C8) {
  std::lock_guard lock(g_lock);
  const bool ours = Alive() && g.held && GamesOwn(base, ctx.r3.u32);
  __imp__sub_822558C8(ctx, base);
  if (!ours) return;
  const auto saved = ctx;
  ctx.r3.u64 = g.rec;
  __imp__sub_822558C8(ctx, base);
  ctx = saved;
  g.back = true;
}

// (a moment played: r4, r5 the two frames, f1 how far between them)
REX_EXTERN(__imp__sub_82256440);
REX_HOOK_RAW(sub_82256440) {
  std::lock_guard lock(g_lock);
  if (Alive() && g.held && !g.back && GamesOwn(base, ctx.r3.u32)) {
    const History *ha = nullptr, *hb = nullptr;
    const uint32_t a = Stamp(base, ctx.r3.u32, ctx.r4.u32, ha), b = Stamp(base, ctx.r3.u32, ctx.r5.u32, hb);
    if (a && b) {
      const auto saved = ctx;
      if (!IdsAreNow(base)) {  // (objects built since: what is kept goes by the place in the list, so back with the old one first)
        ctx.r3.u64 = g.rec;
        __imp__sub_822558C8(ctx, base);
        ctx = saved, ctx.r3.u64 = g.rec;
        __imp__sub_82255A48(ctx, base);
        ctx = saved, ctx.r3.u64 = g.rec;
        __imp__sub_822556B0(ctx, base);
        ctx = saved;
      }
      Fill(ctx, base, 0, *ha, a), Fill(ctx, base, 1, *hb, b);
      ctx = saved;
      ctx.r3.u64 = g.rec, ctx.r4.u64 = 0, ctx.r5.u64 = 1;
      if (!g.told)
        REXLOG_INFO("replay rooms: played from the history, recordings {} and {} of {}{}", a, b, ha->n,
                              ha == &g_now && g_now.gone == g.gone ? "" : " (the match is over)");
      g.told = true;
    } else if (!g.told) {
      REXLOG_WARN("replay rooms: a clip plays that has no number of a match still kept - the game's own 28");
      g.told = true;
    }
  } else if (Alive() && !g.told && GamesOwn(base, ctx.r3.u32)) {
    REXLOG_WARN("replay rooms: a clip plays that kept nothing of the objects first - the game's own 28");
    g.told = true;
  }
  __imp__sub_82256440(ctx, base);
}
