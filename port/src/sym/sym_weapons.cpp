// A 2011 table in a room mod (the user, 24 Dec: weapons 2011 already has stay 2011's, tables for example).
// The tables' motions (type 11: carry, set up, lean, put him through it) aren't with the other weapons' (MOT/WEPB) but in the
// rule's group, MOT/RUBS child 7. sub_82325E78 asks for that child (bit 7) in two of the game's backstage areas only, the two
// with tables (sub_821855B0: rules 0x20, 0x6E, 0x75). Our rooms play as area 0, so a man who picked a table up there would have
// nothing to play. Here that one question is answered yes when the room mod loads weapon 5; every other caller gets the game's
// answer. 3 MB of motions, as in those two areas. Without a table in the row's weapon lists: nothing changes.
// (Written, not built.)
#include "sym/sym.h"

REX_EXTERN(__imp__sub_821855B0);
REX_HOOK_RAW(sub_821855B0) {
  constexpr uint32_t kRuleMotions = 0x82325FCC;  // (sub_82325E78, after its call)
  constexpr int kTable = 5;
  const bool motions = uint32_t(ctx.lr) == kRuleMotions;
  __imp__sub_821855B0(ctx, base);
  const int r = svr2011::g_active_row;
  if (!motions || ctx.r3.u32 || r < 0 || size_t(r) >= svr2011::BackstageRows().size()) return;
  const auto& row = svr2011::BackstageRows()[size_t(r)];
  if (row.hctp <= 0 || !svr2011::hctp::HctpArenaLive(base)) return;  // (the arena: the row stays set after its match)
  const bool table = std::count(row.load_weapons.begin(), row.load_weapons.end(), kTable) ||
                     std::any_of(row.weapons.begin(), row.weapons.end(), [](const auto& w) { return w.model == kTable; });
  if (!table) return;
  ctx.r3.u64 = 1;
  REXLOG_INFO("sym: '{}' has a table - the game's table motions load too (MOT/RUBS child 7)", row.label);
}
