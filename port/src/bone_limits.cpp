// A superstar with more bones than 2011's own (attires of other games: long hair in chains, every part with the whole skeleton): the fixed
// tables that a bone count runs past. [C asm; not reproduced in a game yet: potential fixes]
//
// 1. The replay recorder of a person (sub_82258130; two of each in a match). Its set-up sub_8225A9A0(recorder, person) fills three tables of
//    the block heap that sub_82258A90 made with fixed sizes, without a full test:
//      +192   512 bytes   what of a bone is recorded: the body's bones, then those of all the parts (component 'SUBM'), blood included
//      +148   512 u16     the parts' bones, counted within each part: a part's whole row is written before the test for 512
//      +140   512 u16     the body's bone of the same name, or 65535
//    and each frame sub_82258CC0 copies the matrices of the body's bones and of the part bones the body lacks into
//      +200, +208   22,400 bytes = 350 matrices
//    2011's fullest attire has 365 bones in all; Seth Rollins of 2K24, three times the whole skeleton, 807. What ran past the end went over the
//    next block's header (reports 8a93e6, 9e916b: "a u16 table 0, 1, 2, ... ran past its room", reel_save.cpp - that is +148).
//    Players' mods reach it too: the blood overlays that blood.cpp makes at the load carry the body's whole skeleton, 2 x 102 instead of the
//    file's 132. Mankind (102 of his hair part's 175 bones are the body's) then has 102 + 175 + 102 + 204 = 583: 71 bytes past +192, the block
//    asked for by 82258BE8 that was found broken at every match start with him (10 Dec).
//    Here: a person past those sizes gets tables of his real size first. Without room, or past kMostBones, he is not recorded at all (the
//    game's own way for a recorder without a person: +136 = 0).
//    sub_8225AE68(to, from) copies one recorder's tables into another by the size of its own: both get the same size first.
// 2. The same recorder keeps a place, not only a turn, for bones by name (the face's and all "kami", "hira"): +176 of them in a frame, 142, no
//    test when they are written (sub_82259E10). 2011's fullest attires (ch109, ch174, ch294) have exactly 142. Past it a frame's row went on over the next frame's, the last one's over the next block.
//    Here: the ones past the row lose that mark. Their turn is still recorded; their place is the model's own, which a hair chain's bone keeps
//    anyway. For a body's bone the game does that itself (sub_82259070, 8225962C), for a part's the place was left at 0: BonePlace below.
// 3. The turns of a frame are +172, 240. The bones past them (the body first, then the parts in their order) were left where they stood when
//    the replay began: the man moves away, his hair stretches after him. Here they follow their parent, stiff, in the model's own pose
//    (FollowBody, FollowPart) - and the rest of that part's bones the body does have are copied from it, which the game no longer got to.
//    Which hair stays stiff is the model's choice: what comes last in the parts.
// 4. The hair physics' chains (sub_8216D3C0) have 16 nodes each, the root counted, and the search for a root's children never stopped there.
//
// A saved clip holds neither table: only the two counts of its row (240 turns, 142 places) and the rows; the tables are made for the people on
// screen when it is played. Clips saved before still open.
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"

REX_EXTERN(sub_821DC338);  // (the block heap: size, align -> a handle {data, size}, 0 without room)
REX_EXTERN(sub_821DB638);  // (its free)
REX_EXTERN(sub_8269DFB0);  // (a person's component, from +1120)
REX_EXTERN(sub_826E4E70);  // (a model's bone of a name, or -1)
REX_EXTERN(__imp__sub_8225A9A0);
REX_EXTERN(__imp__sub_8225AE68);
REX_EXTERN(__imp__sub_8216D3C0);

namespace {
constexpr uint32_t kFlags = 512, kEntries = 512, kMatrices = 350;  // 2011's sizes
constexpr uint32_t kMostBones = 4096;                              // body and parts together (six people: 60 KB of tables, 3 MB of matrices at most)
constexpr uint8_t kRecorded = 1, kPlaced = 2, kPlaceLeftOut = 4;   // a bone's flags (4: ours, the game reads only the two)
constexpr uint32_t kChainNodes = 16;

std::atomic<uint8_t*> g_base{nullptr};
// (a model's bones, for the replay's own hooks, which can't ask the model: kept for the people over the turns' room only)
struct Skeleton {
  uint32_t nodes = 0, count = 0;  // nodes: 80 bytes a bone, +48 its parent
};
std::mutex g_skeletons_mutex;
std::map<uint32_t, Skeleton> g_skeletons;

thread_local uint32_t t_entries = 0;  // the set-up's room in +140 / +148, 0: 2011's
thread_local bool t_chain_cut = false;

uint32_t U32(uint8_t* base, uint32_t at) { return REX_LOAD_U32(at); }
void Put32(uint8_t* base, uint32_t at, uint32_t v) { REX_STORE_U32(at, v); }

// (a model's own function: +8 its number of bones)
uint32_t BoneCount(PPCContext& ctx, uint8_t* base, uint32_t model) {
  ctx.r3.u64 = model;
  ctx.ctr.u64 = U32(base, U32(base, model) + 8);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  return ctx.r3.s32 > 0 ? ctx.r3.u32 : 0;
}

struct Bones {
  uint32_t body = 0, parts = 0, own = 0;  // own: the parts' bones that the body lacks
  uint32_t all() const { return body + parts; }
  uint32_t matrices() const { return body + own; }
};
// (one log line a person and match: he has two recorders, set up right after each other, and more for a clip)
bool Fresh(uint32_t person, const Bones& n, bool room) {
  struct Told {
    uint32_t all = 0;
    bool room = false;
    std::chrono::steady_clock::time_point at{};
  };
  static std::mutex mutex;
  static std::map<uint32_t, Told> told;
  const auto now = std::chrono::steady_clock::now();
  std::lock_guard lock(mutex);
  Told& t = told[person];
  const bool fresh = t.all != n.all() || t.room != room || now - t.at > std::chrono::seconds(30);
  t = {n.all(), room, now};
  return fresh;
}

Bones Count(PPCContext ctx, uint8_t* base, uint32_t person) {
  Bones n;
  const uint32_t body = U32(base, person + 84);
  if (!body) return n;
  n.body = BoneCount(ctx, base, body);
  ctx.r3.u64 = person + 1120, ctx.r4.u64 = 0x5355424D;  // 'SUBM'
  sub_8269DFB0(ctx, base);
  const uint32_t list = ctx.r3.u32 ? U32(base, ctx.r3.u32 + 24) : 0;
  if (!list) return n;
  const uint32_t first = U32(base, list + 56), end = U32(base, list + 64);
  for (uint32_t at = first; at + 32 <= end; at += 32) n.parts += BoneCount(ctx, base, U32(base, at));
  n.own = n.parts;
  if (n.matrices() <= kMatrices) return n;  // (room for all of them: no need to look for the names)
  n.own = 0;
  for (uint32_t at = first; at + 32 <= end; at += 32) {
    const uint32_t part = U32(base, at), count = BoneCount(ctx, base, part), names = U32(base, part + 192);
    for (uint32_t i = 0; i < count; ++i) {
      ctx.r3.u64 = names, ctx.r4.u64 = i;
      ctx.ctr.u64 = U32(base, U32(base, names) + 12);
      REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
      ctx.r4.u64 = ctx.r3.u32, ctx.r3.u64 = body;
      sub_826E4E70(ctx, base);
      if (ctx.r3.s32 == -1) ++n.own;
    }
  }
  return n;
}

Skeleton SkeletonOf(PPCContext ctx, uint8_t* base, uint32_t model) {
  Skeleton s;
  s.count = BoneCount(ctx, base, model);
  if (!s.count) return s;
  const uint32_t names = U32(base, model + 192);
  ctx.r3.u64 = names, ctx.r4.u64 = 0;
  ctx.ctr.u64 = U32(base, U32(base, names) + 12);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  s.nodes = ctx.r3.u32;
  return s;
}
void KeepSkeletons(PPCContext ctx, uint8_t* base, uint32_t person) {
  std::map<uint32_t, Skeleton> found;
  const uint32_t body = U32(base, person + 84);
  if (body) found[body] = SkeletonOf(ctx, base, body);
  ctx.r3.u64 = person + 1120, ctx.r4.u64 = 0x5355424D;  // 'SUBM'
  sub_8269DFB0(ctx, base);
  if (const uint32_t list = ctx.r3.u32 ? U32(base, ctx.r3.u32 + 24) : 0)
    for (uint32_t at = U32(base, list + 56), end = U32(base, list + 64); at + 32 <= end; at += 32) {
      const uint32_t part = U32(base, at);
      found[part] = SkeletonOf(ctx, base, part);
    }
  std::lock_guard lock(g_skeletons_mutex);
  if (g_skeletons.size() > 256) g_skeletons.clear();  // (the models of matches long over)
  for (const auto& [model, s] : found) g_skeletons[model] = s;
}
Skeleton Kept(uint32_t model) {
  std::lock_guard lock(g_skeletons_mutex);
  const auto it = g_skeletons.find(model);
  return it == g_skeletons.end() ? Skeleton{} : it->second;
}

// A bone's matrix in the world from its own (+176) and its parent's (+180), as sub_821605F0(out, own, parent's); the root stays as it is.
void Follow(uint8_t* base, uint32_t model, const Skeleton& s, uint32_t bone) {
  const int32_t parent = int32_t(U32(base, s.nodes + 80 * bone + 48));
  if (parent < 0 || uint32_t(parent) >= bone) return;  // (parents come first)
  const uint32_t own = U32(base, model + 176) + 64 * bone, world = U32(base, model + 180);
  const auto read = [&](uint32_t at, float (&m)[16]) {
    for (uint32_t i = 0; i < 16; ++i) m[i] = std::bit_cast<float>(U32(base, at + 4 * i));
  };
  float a[16], b[16];
  read(own, a), read(world + 64 * uint32_t(parent), b);
  for (uint32_t row = 0; row < 4; ++row)
    for (uint32_t col = 0; col < 4; ++col) {
      const float v = a[4 * row] * b[col] + a[4 * row + 1] * b[4 + col] + a[4 * row + 2] * b[8 + col] + a[4 * row + 3] * b[12 + col];
      Put32(base, world + 64 * bone + 4 * (4 * row + col), std::bit_cast<uint32_t>(v));
    }
}

// One of a recorder's tables ({handle, offset} at `at`) made `size` bytes, cleared; false: no room, the old one stays.
bool Resize(PPCContext ctx, uint8_t* base, uint32_t at, uint32_t size) {
  ctx.r3.u64 = size, ctx.r4.u64 = 16;
  ctx.lr = 0x8225A9A0;  // (for the block heap's log)
  sub_821DC338(ctx, base);
  const uint32_t made = ctx.r3.u32, old = U32(base, at);
  if (!made) return false;
  std::memset(REX_RAW_ADDR(U32(base, made)), 0, size);
  Put32(base, at, made);
  Put32(base, at + 4, 0);
  if (old) {
    ctx.r3.u64 = old;
    sub_821DB638(ctx, base);
  }
  return true;
}
bool AtLeast(const PPCContext& ctx, uint8_t* base, uint32_t at, uint32_t size) {
  const uint32_t handle = U32(base, at);
  return handle && (U32(base, handle + 4) >= size || Resize(ctx, base, at, size));
}
}  // namespace

REX_HOOK_RAW(sub_8225A9A0) {
  g_base = base;
  const uint32_t recorder = ctx.r3.u32, person = ctx.r4.u32;
  if (!person) {
    __imp__sub_8225A9A0(ctx, base);
    return;
  }
  const Bones n = Count(ctx, base, person);
  if (n.all() > kFlags || n.matrices() > kMatrices) {
    bool room = n.all() <= kMostBones;
    room = room && AtLeast(ctx, base, recorder + 192, n.all());
    room = room && AtLeast(ctx, base, recorder + 140, std::max(kEntries, n.parts) * 2);
    room = room && AtLeast(ctx, base, recorder + 148, std::max(kEntries, n.parts) * 2);
    // (a clip's recorder has no matrices: +80)
    for (const uint32_t at : {200u, 208u})
      if (room && U32(base, recorder + at) && n.matrices() > kMatrices) room = AtLeast(ctx, base, recorder + at, n.matrices() * 64);
    if (Fresh(U32(base, recorder + 132), n, room))
      REXLOG_INFO("replay recorder: person {} is over the stock size - {} bones of {} (body {}, parts {}), {} matrices of {}: {}",
                  U32(base, recorder + 132), n.all(), kFlags, n.body, n.parts, n.matrices(), kMatrices,
                  room ? "bigger tables" : n.all() > kMostBones ? "too many, not recorded" : "no room for bigger tables, not recorded");
    if (!room) {
      ctx.r4.u64 = 0;
      __imp__sub_8225A9A0(ctx, base);
      return;
    }
    // (the game clears the first 512 only)
    const uint32_t flags = U32(base, recorder + 192);
    std::memset(REX_RAW_ADDR(U32(base, flags) + U32(base, recorder + 196)), 0, U32(base, flags + 4));
  }
  t_entries = std::max(kEntries, n.parts);
  __imp__sub_8225A9A0(ctx, base);
  t_entries = 0;

  const uint32_t most = U32(base, recorder + 176), flags = U32(base, U32(base, recorder + 192)) + U32(base, recorder + 196);
  const uint32_t turns = U32(base, recorder + 172);
  if (n.all() > turns) KeepSkeletons(ctx, base, person);
  uint32_t placed = 0, turned = 0;
  for (uint32_t i = 0; i < n.all(); ++i) {
    const uint8_t f = REX_LOAD_U8(flags + i);
    turned += f & kRecorded;
    if ((f & (kRecorded | kPlaced)) != (kRecorded | kPlaced) || ++placed <= most) continue;
    REX_STORE_U8(flags + i, uint8_t((f & ~kPlaced) | kPlaceLeftOut));
  }
  if (turned > turns)
    REXLOG_INFO("replay recorder: person {} - {} bones to record, room for {}: the rest follow their parents", U32(base, recorder + 132), turned,
                turns);
  if (placed > most)
    REXLOG_INFO("replay recorder: person {} - {} bones with a place of their own, room for {}: the rest keep their model's", U32(base, recorder + 132),
                placed, most);
}

// (svr2011_config.toml: the set-up's test for 512 parts' bones)
void PersonReplayRoom_8225ADF8(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& bone) {
  cr.compare<int32_t>(bone.s32, int32_t(t_entries ? t_entries : kEntries), xer);
}

// (a part's bone in a replay, its turn just set, its place 0: the recorder, the body's and the earlier parts' bones, this one's number in its
// part and that x 64, the part)
void BonePlace_82259A2C(PPCRegister& recorder, PPCRegister& before, PPCRegister& bone, PPCRegister& offset, PPCRegister& part) {
  uint8_t* base = g_base.load();
  if (!base) return;
  const uint32_t flags = U32(base, U32(base, recorder.u32 + 192)) + U32(base, recorder.u32 + 196);
  if (!(REX_LOAD_U8(flags + before.u32 + bone.u32) & kPlaceLeftOut)) return;
  const uint32_t from = U32(base, part.u32 + 176) + offset.u32, to = U32(base, part.u32 + 180) + offset.u32;
  for (uint32_t i = 48; i < 60; i += 4) Put32(base, to + i, U32(base, from + i));
}

// (a replay's frame: the end of the loop over the body's bones, early when the frame has no more turns; bone: the next one)
void ReplayFollowBody_822597BC(PPCRegister& recorder, PPCRegister& body, PPCRegister& bone, PPCRegister& count) {
  uint8_t* base = g_base.load();
  if (!base || bone.s32 >= count.s32) return;
  const Skeleton s = Kept(body.u32);
  const uint32_t flags = U32(base, U32(base, recorder.u32 + 192)) + U32(base, recorder.u32 + 196);
  for (uint32_t i = bone.u32; i < std::min(s.count, count.u32); ++i)
    if (REX_LOAD_U8(flags + i) & kRecorded) Follow(base, body.u32, s, i);  // (the others are left alone in every replay)
}

// (the same for a part's bones, whose number in the body stands at `map`, 65535: none; the skin matrices of those are made right after this)
void ReplayFollowPart_82259CFC(PPCRegister& map, PPCRegister& bone, PPCRegister& body, PPCRegister& part) {
  uint8_t* base = g_base.load();
  if (!base) return;
  const Skeleton s = Kept(part.u32);
  for (uint32_t i = bone.u32; i < s.count; ++i) {
    const uint32_t in_body = REX_LOAD_U16(map.u32 + 2 * i);
    if (in_body == 0xFFFF) {
      Follow(base, part.u32, s, i);
      continue;
    }
    for (const uint32_t at : {180u, 184u})
      std::memcpy(REX_RAW_ADDR(U32(base, part.u32 + at) + 64 * i), REX_RAW_ADDR(U32(base, body.u32 + at) + 64 * in_body), 64);
  }
}

REX_HOOK_RAW(sub_8225AE68) {
  const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
  bool same = true;
  for (const uint32_t at : {140u, 148u, 192u, 200u, 208u}) {
    const uint32_t a = U32(base, to + at), b = U32(base, from + at);
    if (a && b && U32(base, a + 4) != U32(base, b + 4)) same = Resize(ctx, base, to + at, U32(base, b + 4)) && same;
  }
  __imp__sub_8225AE68(ctx, base);
  if (same) return;
  Put32(base, to + 136, 0);  // (no person: not played)
  REXLOG_WARN("replay recorder: no room to copy a person's bigger tables - left out of this replay");
}

// (svr2011_config.toml: a hair chain's next child, found or -1; r27 the children so far)
void HairChainNodes_8216D538(PPCCRRegister& cr, PPCXERRegister& xer, PPCRegister& found, PPCRegister& children) {
  if (found.s32 != -1 && children.u32 + 1 >= kChainNodes) {
    t_chain_cut = true;
    cr.compare<int32_t>(-1, -1, xer);
  }
}

REX_HOOK_RAW(sub_8216D3C0) {
  const uint32_t name = ctx.r4.u32;
  t_chain_cut = false;
  __imp__sub_8216D3C0(ctx, base);
  if (!t_chain_cut) return;
  std::string chain;
  for (uint32_t i = 0; i < 16 && REX_LOAD_U8(name + i); ++i) chain += char(REX_LOAD_U8(name + i));
  REXLOG_WARN("hair physics: chain {} has more than {} nodes (the root counted) - the rest do not move by themselves", chain, kChainNodes);
}
