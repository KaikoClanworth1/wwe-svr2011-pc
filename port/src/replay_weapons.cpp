// WWE SmackDown vs. Raw 2011 - more than nine chosen weapons in the replays.
//
// The weapons' replay recorder (sub_82253C10(recorder, clock, weapons, parts): +172, +176) keeps 30 weapons and 100 parts a frame. With many
// chosen weapons a match has up to 42 of them, 274 parts: what has no place stands still in the replay, or isn't seen. Every size in the
// recorder and in a clip comes from its own two numbers (a saved clip carries them), so in such a match both of its sets (sub_821DA990; the
// second one's, sub_821DA560, can come later) are made for 44 and 280.
// - A set's tables are 1,335 KB then, 555 before: more than the block heap has. The four big ones of each set come from the fallback memory
//   (OutsideBlock, caw_limits.h), taken for both sets before the first is made. Without that room both keep 30 and 100.
// - So do online matches: memory differs from game to game.
// - A clip's recorder made from such a clip (sub_82253C90) has its tables there too, as long as there is room.
// - They go back with the recorder, or with the block heap at a match's end or restart.
//
// Test aid: SVR2011_TEST_REPLAY_WEAPONS=0 - never; 1 - in every offline match.
#include "caw_limits.h"
#include "p2p.h"
#include "weapons_page.h"

#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <mutex>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"

namespace {
constexpr uint32_t kWeapons = 30, kParts = 100, kManyWeapons = 44, kManyParts = 280;
constexpr uint32_t kFrames = 401;
// (sub_822541A8: 12 bytes a weapon, 10 a part, a byte a weapon twice; the eight small ones, a byte a weapon, stay in the block heap)
constexpr uint32_t kTables[] = {kFrames * kManyWeapons * 12, kFrames * kManyParts * 10, kFrames * kManyWeapons, kFrames * kManyWeapons};
constexpr uint32_t kSmallest = 4096;

struct Kept {
  uint32_t handle, size;
};
std::mutex g_mutex;
std::vector<Kept> g_kept;  // taken for this match's sets, not used yet
uint32_t g_gone = 0;       // OutsideBlocksTimesGone when they were taken
bool g_many = false;
thread_local bool t_making = false;

uint32_t U32(const uint8_t* base, uint32_t at) { return REX_LOAD_U32(at); }

void DropKept() {
  if (g_gone == svr2011::OutsideBlocksTimesGone())
    for (const Kept& k : g_kept) svr2011::OutsideFree(k.handle);
  g_kept.clear();
}

bool Decide(uint8_t* base) {
  static const char* test = std::getenv("SVR2011_TEST_REPLAY_WEAPONS");
  DropKept();
  if (test && *test == '0') return false;
  if (svr2011::P2PMatchLobby().in || svr2011::P2POnlineMode()) return false;
  if (!test && !svr2011::ManyWeaponsChosen(base)) return false;
  g_gone = svr2011::OutsideBlocksTimesGone();
  for (int set = 0; set < 2; ++set)
    for (const uint32_t size : kTables) {
      const uint32_t handle = svr2011::OutsideBlock(base, size, nullptr);
      if (!handle) {
        DropKept();
        REXLOG_WARN("[svr2011] replay recorder: no fallback memory for {} weapons - {} and {} parts, as without them", kManyWeapons, kWeapons,
                    kParts);
        return false;
      }
      g_kept.push_back({handle, size});
    }
  REXLOG_INFO("[svr2011] replay recorder: many weapons - room for {} and {} parts in a frame, both sets", kManyWeapons, kManyParts);
  return true;
}
}  // namespace

namespace svr2011 {
uint32_t WeaponTableBlock(uint8_t* base, uint32_t size) {
  if (!t_making || size < kSmallest) return 0;
  {
    std::lock_guard lock(g_mutex);
    if (g_gone == OutsideBlocksTimesGone())
      for (auto it = g_kept.begin(); it != g_kept.end(); ++it)
        if (it->size == size) {
          const uint32_t handle = it->handle;
          g_kept.erase(it);
          return handle;
        }
  }
  return OutsideBlock(base, size, "a replay's weapon table");  // (0: the block heap's, as the game asks)
}
}  // namespace svr2011

// (a match's two sets of recorders: the first is made in here)
REX_EXTERN(__imp__sub_821DA990);
REX_HOOK_RAW(sub_821DA990) {
  {
    std::lock_guard lock(g_mutex);
    g_many = Decide(base);
  }
  __imp__sub_821DA990(ctx, base);
}

// (the recorder made for a match; a backstage one, 15 and 50, stays)
REX_EXTERN(__imp__sub_82253C10);
REX_HOOK_RAW(sub_82253C10) {
  if (ctx.r4.u32 == kWeapons && ctx.r5.u32 == kParts) {
    std::lock_guard lock(g_mutex);
    if (g_many) ctx.r4.u64 = kManyWeapons, ctx.r5.u64 = kManyParts;
  }
  __imp__sub_82253C10(ctx, base);
}

// (a recorder's tables, for r4 frames)
REX_EXTERN(__imp__sub_822541A8);
REX_HOOK_RAW(sub_822541A8) {
  t_making = U32(base, ctx.r3.u32 + 172) > kWeapons;
  __imp__sub_822541A8(ctx, base);
  t_making = false;
}
