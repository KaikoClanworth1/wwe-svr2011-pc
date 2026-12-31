// 2011's replay recorders, a match's weapons and a backstage room's objects: neither writes past its row any more.
//
// Each keeps its objects for the last 401 frames: +132 places, +140 the turns of their parts (10 bytes each, a fixed number in a frame), +148
// seen or not. sub_82254520(recorder, frame) writes one frame of the weapons (+172 of them, +176 parts: 30 and 100; 15 and 50 in a backstage
// match, sub_828B4BD8), sub_822560B8 one of a room's objects (+164, +168: 28 and 135) [C asm; the numbers are in sub_821A1CD8].
// For an object that is drawn they stop at the last part; for one that is not they clear its parts with no such test. The last frame's row
// then went on over the next block of the block heap, its header first [C: rooms, block F9FB32EC behind 541350 bytes = 401 x 135 x 10; the
// ring, 20261228-023015_ctest, block F9F4D60C behind 401000 = 401 x 100 x 10: 27 weapons of 103 parts, a kendo stick has 10]. In every other
// frame it was the start of the row written next.
// So the clearing itself stops where the row ends, whatever a mod's model has (ReplayClear_..., svr2011_config.toml: r5 the bytes, r27 the
// first part's number in the row). What has no place in the row is not recorded, as 2011 does with one that is drawn.
#include "hctp/hctp.h"

#include <algorithm>

namespace {
struct Recording {
  uint8_t* base;
  uint32_t objects, limit;  // the recorder's own numbers
  uint32_t seen = 0, parts = 0;  // this frame's
};
thread_local Recording* t_now = nullptr;

void Clear(PPCRegister& bytes, const PPCRegister& first) {
  if (!t_now) return;
  const int64_t room = (int64_t(t_now->limit) - first.s32) * 10;
  if (bytes.s32 > room) bytes.u64 = uint64_t(std::max<int64_t>(room, 0));
}
void Parts(const PPCRegister& parts) {
  if (t_now) ++t_now->seen, t_now->parts += parts.u32;
}

// (one line a match, and one more when its parts first go past the row; each kind's frames are written one after the other)
struct Told {
  uint32_t clock = ~0u;
  bool over = false;
};
void Tell(Told& t, const char* kind, const Recording& r) {
  const uint32_t clock = svr2011::hctp::Rd32(r.base + 0x82E3CD0C);  // the match's frames
  const bool fresh = t.clock == ~0u || clock < t.clock, over = r.parts > r.limit;
  t.clock = clock;
  if (fresh) t.over = false;
  if (!fresh && (!over || t.over)) return;
  t.over = over;
  REXLOG_INFO("replay recorder: {} - {} of at most {}, {} parts, room for {} in a frame{}", kind, r.seen, r.objects, r.parts, r.limit,
              over ? " (the rest is not recorded)" : "");
}
}  // namespace

// (svr2011_config.toml: the model's number of parts, as the game has just asked for it; the clearing of one that is not drawn)
void ReplayParts_822545A4(PPCRegister& r3) { Parts(r3); }
void ReplayClear_82254930(PPCRegister& r5, PPCRegister& r27) { Clear(r5, r27); }
void ReplayParts_82256170(PPCRegister& r3) { Parts(r3); }
void ReplayClear_82256418(PPCRegister& r5, PPCRegister& r27) { Clear(r5, r27); }

REX_EXTERN(__imp__sub_82254520);
REX_HOOK_RAW(sub_82254520) {
  using svr2011::hctp::Rd32;
  Recording r{base, Rd32(base + ctx.r3.u32 + 172), Rd32(base + ctx.r3.u32 + 176)};
  t_now = &r;
  __imp__sub_82254520(ctx, base);
  t_now = nullptr;
  static Told told;
  Tell(told, "weapons", r);
}

REX_EXTERN(__imp__sub_822560B8);
void ReplayRoomsRecorded(PPCContext& ctx, uint8_t* base, uint32_t rec, uint32_t frame, void (*record)(PPCContext&, uint8_t*));  // (replay_rooms.cpp)
namespace {
void RecordObjects(PPCContext& ctx, uint8_t* base) {
  using svr2011::hctp::Rd32;
  Recording r{base, Rd32(base + ctx.r3.u32 + 164), Rd32(base + ctx.r3.u32 + 168)};
  t_now = &r;
  __imp__sub_822560B8(ctx, base);
  t_now = nullptr;
}
}  // namespace
REX_HOOK_RAW(sub_822560B8) {
  using svr2011::hctp::Rd32;
  const uint32_t rec = ctx.r3.u32, frame = ctx.r4.u32;
  Recording r{base, Rd32(base + rec + 164), Rd32(base + rec + 168)};
  t_now = &r;
  __imp__sub_822560B8(ctx, base);
  t_now = nullptr;
  ReplayRoomsRecorded(ctx, base, rec, frame, RecordObjects);  // (all the room's objects, not only the 28)
  static Told told;
  if (r.seen) Tell(told, "room objects", r);
}
