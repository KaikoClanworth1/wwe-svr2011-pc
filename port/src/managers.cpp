// WWE SmackDown vs. Raw 2011 - managers playable: the character select's "?"
// tile opens a list of the managers and valets (as the DIVAS, CAW and DLC
// tiles open theirs) instead of the random roulette.
//
// Managers are complete characters (they wrestle a full match); only the
// select screen kept them out (roster record +221 "selectable" = 0). Each
// player's cursor (the select screen's player object) has 8 character lists
// at +8116 (2580 bytes each: count, 322 ids, 322 enable flags); the game uses
// only list 6 (cursor+5228 is always 6) and copies it to all 8. List 7 here
// holds the managers and cursor+5228 = 7 means "the managers list is open":
// - filled after every copy / rebuild of the lists (sub_8245DE00,
//   sub_82448A90);
// - A on the "?" tile (kind 4, sub_824621F8) opens it the way the DIVAS / CAW
//   / DLC tiles open theirs (list mode cursor+28916 = 1, so B and the generic
//   "a list is open" paths work), without the roulette;
// - browsing (sub_8245F1C0): every entry is valid, the highlight stays on the
//   "?" tile (2, 2);
// - B (sub_82462310) and coming back from attire select (sub_8245F0C8) keep
//   or end the managers mode.
// Picking one goes through the game's own checks (sub_82734CA0).
// Modded characters: add their ids to kManagers.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"
#include "random_pick.h"
#include "superstar_mods.h"
#include "cae_steps.h"
#include "match_types.h"
#include "../modmaker/svrfmt/bytes.h"

REXCVAR_DEFINE_BOOL(managers_tile, true, "Gameplay",
                    "Character select: the \"?\" tile opens the managers (Paul Bearer, The Hurricane, ...) "
                    "instead of a random pick");

namespace {

// Stephanie McMahon, Theodore Long, Paul Bearer, Tiffany, The Hurricane
// (Hornswoggle, 195, is left out: his moves and animations are broken).
constexpr uint32_t kManagers[] = {147, 186, 251, 296, 274};

// Cursor (player object) fields.
constexpr uint32_t kScreen = 272, kPlayer = 284, kCol = 88, kRow = 72;
constexpr uint32_t kListIndex = 5228, kListMode = 28916;
constexpr uint32_t kSelection = 0x82EDE630, kSlotOpen = 60;  // (the selection's pointer; a slot's "may be picked for")
constexpr uint32_t kLists = 8116, kListSize = 2580, kManagerList = 7, kMasterList = 6;
constexpr uint32_t kListIds = 322;  // (a list's room: count, 322 ids, 322 flags)
constexpr uint32_t kTileKindRandom = 4;

using svrfmt::Rd32, svrfmt::Wr32;

// Test aid SVR2011_TEST_PICK=<id>,<id>,... (test games only - the exe in runs\svrtest\): scripted input can't steer the
// grid cursor to a given superstar, so each A on the grid goes to the "?" tile and its list holds only the next id of
// the queue; the next A picks it through the game's own checks (a team's two members in a tag match: report 5f5787).
std::vector<uint32_t> g_test_pick;
size_t g_test_pick_next = 0;
uint32_t g_test_pick_id = 0;  // (the id the "?" list holds now; 0 = the managers as usual)
void TestPickInit() {
  static bool done = false;
  if (done) return;
  done = true;
  const char* e = std::getenv("SVR2011_TEST_PICK");
  if (!e) return;
  std::string exe = rex::filesystem::GetExecutableFolder().string();
  std::transform(exe.begin(), exe.end(), exe.begin(), [](unsigned char c) { return c == '/' ? '\\' : char(std::tolower(c)); });
  if (exe.find("\\runs\\svrtest\\") == std::string::npos) return;  // (a test game only)
  for (const char* p = e; *p;) {
    char* end = nullptr;
    const unsigned long v = std::strtoul(p, &end, 10);
    if (end == p) break;
    if (v) g_test_pick.push_back(uint32_t(v));
    p = *end ? end + 1 : end;
  }
  REXLOG_INFO("[svr2011] character select: test picks {} id(s) (SVR2011_TEST_PICK)", g_test_pick.size());
}

// The random superstar a cursor's list holds instead (random_pick.h), by the list's address - until the player goes back
// to the grid.
std::map<uint32_t, uint32_t> g_random_in;
constexpr uint32_t ManagerListOf(uint32_t cursor) { return cursor + kLists + kManagerList * kListSize; }

// Fills the list at `list` (count, ids, enable flags) with the managers.
void FillManagers(uint8_t* base, uint32_t list) {
  if (const auto it = g_random_in.find(list); it != g_random_in.end() && !g_test_pick_id) {
    Wr32(base, list + 4, it->second);
    Wr32(base, list + 4 + 1288, 1);
    Wr32(base, list, 1);
    return;
  }
  if (g_test_pick_id) {  // (SVR2011_TEST_PICK: only that one)
    Wr32(base, list + 4, g_test_pick_id);
    Wr32(base, list + 4 + 1288, 1);
    Wr32(base, list, 1);
    return;
  }
  uint32_t n = 0;
  for (uint32_t id : kManagers) {
    Wr32(base, list + 4 + n * 4, id);
    Wr32(base, list + 4 + 1288 + n * 4, 1);
    ++n;
  }
  for (uint32_t id : svr2011::SuperstarModIds()) {  // (arenas branch: superstar mods, superstar_mods.cpp)
    if (n >= kListIds) break;  // (the list's room: big_roster can have more mods than that)
    Wr32(base, list + 4 + n * 4, id);
    Wr32(base, list + 4 + 1288 + n * 4, 1);
    ++n;
  }
  Wr32(base, list, n);
}

// The random superstar gone from the list: the managers and mods again.
void DropRandom(uint8_t* base, uint32_t cursor) {
  if (g_random_in.erase(ManagerListOf(cursor))) FillManagers(base, ManagerListOf(cursor));
}

bool ManagersOpen(uint8_t* base, uint32_t cursor) { return Rd32(base, cursor + kListIndex) == kManagerList; }

// Problem reports ("the select screen got stuck"): a line when a character select sets its players up - once per
// screen, again after 15 s (the same screen object comes back for the next match).
void NoteSelectOpen(uint32_t screen) {
  static uint32_t last = 0;
  static auto at = std::chrono::steady_clock::time_point{};
  const auto now = std::chrono::steady_clock::now();
  if (screen == last && now - at < std::chrono::seconds(15)) return;
  last = screen, at = now;
  REXLOG_INFO("[svr2011] character select: open (screen {:08X})", screen);
  svr2011::CaeStepsLeave("back at the select screen");  // (CREATE AN ENTRANCE: cae_steps.h)
}

}  // namespace

// The cursor's lists copied from the screen's (cursor, source).
REX_EXTERN(__imp__sub_8245DE00);
REX_HOOK_RAW(sub_8245DE00) {
  const uint32_t cursor = ctx.r3.u32;
  NoteSelectOpen(Rd32(base, cursor + kScreen));
  g_random_in.erase(ManagerListOf(cursor));
  __imp__sub_8245DE00(ctx, base);
  if (REXCVAR_GET(managers_tile)) FillManagers(base, cursor + kLists + kManagerList * kListSize);
}

// The cursor's lists rebuilt (screen, out = cursor+8116, player).
REX_EXTERN(__imp__sub_82448A90);
REX_HOOK_RAW(sub_82448A90) {
  const uint32_t out = ctx.r4.u32;
  NoteSelectOpen(ctx.r3.u32);
  __imp__sub_82448A90(ctx, base);
  if (REXCVAR_GET(managers_tile) && out) FillManagers(base, out + kManagerList * kListSize);
}

// The other rebuild of the cursor's lists (screen, out, player): sub_82462CF8 takes it when the slot isn't the grid's,
// then looks for the slot's character in the open list and picks the list's first if it isn't there.
REX_EXTERN(__imp__sub_8244B238);
REX_HOOK_RAW(sub_8244B238) {
  const uint32_t out = ctx.r4.u32;
  __imp__sub_8244B238(ctx, base);
  if (REXCVAR_GET(managers_tile) && out) {
    const auto r3 = ctx.r3.u64;
    FillManagers(base, out + kManagerList * kListSize);
    ctx.r3.u64 = r3;
  }
}

// The next person to be picked for (screen, the person just confirmed): 1 when a cursor was opened. TEAM MATCHES: the game
// walks a list made for its own two sides, and a third side's partner can fall out of it - 2 VS 2 VS 2 went 0 2 4 1 5 and
// stood there, person 3 never opened. So when the game opens nobody, nobody is choosing any more and somebody is left, his
// cursor is opened the game's own way (what sub_8244B568 itself does at its end). In any other state nothing is changed:
// another player still choosing, or everybody confirmed.
REX_EXTERN(__imp__sub_8244B568);
REX_HOOK_RAW(sub_8244B568) {
  const uint32_t screen = ctx.r3.u32, person = ctx.r4.u32;
  __imp__sub_8244B568(ctx, base);
  const uint32_t people = svr2011::TeamRowPeople();
  if (ctx.r3.u32 || !people || people > 6 || person >= people) return;
  constexpr uint32_t kDone = 10512 * 4, kCursors = 44, kFirstController = 42256;
  const uint32_t mgr = Rd32(base, kSelection), page = mgr ? Rd32(base, mgr + 13520) : 9;
  if (page > 8 || Rd32(base, mgr + page * 1352 + 88) != people) return;
  const auto slot = [&](uint32_t n) { return mgr + 120 + page * 1352 + n * 204; };
  if (!Rd32(base, screen + kDone + person * 4)) return;
  uint32_t left = people;
  for (uint32_t n = 0; n < people; ++n) {
    if (Rd32(base, screen + kDone + n * 4)) continue;
    if (Rd32(base, slot(n) + kSlotOpen)) return;  // (somebody is choosing)
    if (left == people) left = n;
  }
  const uint32_t cursor = left < people ? Rd32(base, screen + kCursors + left * 4) : 0;
  if (!cursor) return;
  uint32_t controller = Rd32(base, slot(person) + 56);
  if (int32_t(controller) < 0) controller = Rd32(base, screen + kFirstController);
  REXLOG_INFO("[svr2011] character select: nobody left choosing, player {} opened for controller {} (team {}, had controller {}, "
              "may be picked by {:X})",
              left, controller, Rd32(base, slot(left) + 12), int32_t(Rd32(base, slot(left) + 56)), Rd32(base, slot(left) + 64));
  const auto saved = ctx;
  ctx.r3.u64 = mgr, ctx.r4.u64 = left, ctx.r5.u64 = controller;
  sub_827335B8(ctx, base);
  ctx.r3.u64 = cursor, ctx.r4.u64 = 0;
  sub_82464A10(ctx, base);
  ctx.r3.u64 = cursor;
  sub_82462E58(ctx, base);
  ctx = saved;
  ctx.r3.u64 = 1;
}

namespace {
// The managers list opened from the grid, the cursor on the "?" tile.
void OpenManagers(PPCContext& ctx, uint8_t* base, uint32_t cursor) {
  const auto saved = ctx;
  // (as the DIVAS / CAW / DLC tiles: sub_824621F8's own sequence)
  Wr32(base, cursor + kListIndex, kManagerList);
  Wr32(base, cursor + kListMode, 1);
  ctx.r3.u64 = Rd32(base, cursor + kScreen);
  ctx.r4.u64 = Rd32(base, cursor + kPlayer);
  sub_8244FF78(ctx, base);
  ctx.r3.u64 = cursor;
  sub_8245E2C8(ctx, base);
  const uint32_t index = ctx.r3.u32;
  ctx.r3.u64 = cursor;
  ctx.r4.u64 = index;
  sub_8245FFA0(ctx, base);
  ctx.r3.u64 = cursor;
  sub_8245F530(ctx, base);
  ctx.r3.u64 = cursor + 44;
  const uint32_t vtable = Rd32(base, cursor + 44);
  ctx.ctr.u64 = Rd32(base, vtable + 80);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  ctx.r3.u64 = cursor;
  ctx.r4.u64 = 0;
  sub_82462118(ctx, base);  // (the panel shows the first manager)
  REXLOG_INFO("[svr2011] managers list opened (player {}, cursor {:08X})", Rd32(base, cursor + kPlayer), cursor);
  ctx = saved;
}

}  // namespace

namespace svr2011 {
namespace {
// The "?" tile's place on this grid (false: none, or not the grid whose tile is ours).
bool TileAt(PPCContext& ctx, uint8_t* base, uint32_t cursor, uint32_t* col, uint32_t* row) {
  const auto saved = ctx;
  const uint32_t screen = Rd32(base, cursor + kScreen);
  bool found = false;
  ctx.r3.u64 = screen;
  sub_82449A58(ctx, base);
  if (ctx.r3.u32 == 1)
    for (uint32_t r = 0; r < 8 && !found; ++r)
      for (uint32_t c = 0; c < 32 && !found; ++c) {
        ctx.r3.u64 = screen, ctx.r4.u64 = c, ctx.r5.u64 = r;
        sub_8244C710(ctx, base);
        if (ctx.r3.u32 == kTileKindRandom) *col = c, *row = r, found = true;
      }
  ctx = saved;
  return found;
}
}  // namespace

// The record of this cursor's slot in the selection (0: none).
static uint32_t SlotOf(uint8_t* base, uint32_t cursor) {
  const uint32_t mgr = Rd32(base, kSelection), page = mgr ? Rd32(base, mgr + 13520) : 9, slot = Rd32(base, cursor + kPlayer);
  return page > 8 || slot > 5 ? 0 : mgr + 120 + page * 1352 + slot * 204;
}

// May this one be chosen here? The game's own answer (sub_82734CA0: 2 = yes - unlocked, the match type's gender, the
// tag teams, who is picked already), asked as it does for its lists (sub_8245E2C8): with the character in the slot.
static bool Allowed(PPCContext& ctx, uint8_t* base, uint32_t cursor, uint32_t id) {
  const auto saved = ctx;
  ctx.r3.u64 = Rd32(base, kSelection), ctx.r4.u64 = Rd32(base, cursor + kPlayer), ctx.r5.u64 = id;
  sub_82732938(ctx, base);
  ctx.r3.u64 = Rd32(base, kSelection), ctx.r4.u64 = Rd32(base, cursor + kPlayer);
  sub_82734CA0(ctx, base);
  const bool yes = ctx.r3.u32 == 2;
  ctx = saved;
  return yes;
}

bool RandomPickPossible(PPCContext& ctx, uint8_t* base, uint32_t cursor) {
  // (every frame: the tile's place is looked for once per screen)
  static uint32_t screen = 0;
  static bool has = false;
  static auto at = std::chrono::steady_clock::time_point{};
  const auto now = std::chrono::steady_clock::now();
  if (!REXCVAR_GET(managers_tile) || Rd32(base, cursor + kListMode) > 3) return false;
  const uint32_t record = SlotOf(base, cursor);
  if (!record || !Rd32(base, record + kSlotOpen)) return false;  // (a locked slot: the game's check takes nobody in it)
  if (const uint32_t s = Rd32(base, cursor + kScreen); s != screen || now - at > std::chrono::seconds(1)) {
    uint32_t col = 0, row = 0;
    screen = s, at = now, has = TileAt(ctx, base, cursor, &col, &row);
  }
  return has;
}

uint32_t RandomPickShow(PPCContext& ctx, uint8_t* base, uint32_t cursor) {
  uint32_t col = 0, row = 0;
  if (!TileAt(ctx, base, cursor, &col, &row)) return 0;
  // The grid's list (its flags: unlocked), the managers and the mods - of these, one the game lets this slot have
  // (Allowed). Not the created superstars (ids below 50, with the top bit set in such a list).
  std::vector<uint32_t> pool;
  const uint32_t master = cursor + kLists + kMasterList * kListSize, n = std::min<uint32_t>(Rd32(base, master), kListIds);
  for (uint32_t i = 0; i < n; ++i)
    if (const uint32_t id = Rd32(base, master + 4 + i * 4); id >= 50 && id < 1000 && Rd32(base, master + 4 + 1288 + i * 4)) pool.push_back(id);
  for (uint32_t id : kManagers) pool.push_back(id);
  for (uint32_t id : SuperstarModIds()) pool.push_back(id);
  static uint32_t last = 0;
  std::erase(pool, last);
  static std::mt19937 rng{std::random_device{}()};
  std::shuffle(pool.begin(), pool.end(), rng);
  // (sub_82732938 writes these three of the slot's: put back after the asking)
  const uint32_t record = SlotOf(base, cursor);
  if (!record) return 0;
  const uint32_t was[3] = {Rd32(base, record), Rd32(base, record + 16), Rd32(base, record + 28)};
  const auto it = std::find_if(pool.begin(), pool.end(), [&](uint32_t who) { return Allowed(ctx, base, cursor, who); });
  Allowed(ctx, base, cursor, was[0]);  // (who was there, last: sub_82732938's hook notes the pick)
  Wr32(base, record, was[0]), Wr32(base, record + 16, was[1]), Wr32(base, record + 28, was[2]);
  if (it == pool.end()) return 0;
  const uint32_t id = last = *it;
  // (as A on the "?" tile, from the grid, with only them in its list)
  g_random_in[ManagerListOf(cursor)] = id;
  FillManagers(base, ManagerListOf(cursor));
  Wr32(base, cursor + kListIndex, kMasterList);
  Wr32(base, cursor + kListMode, 0);
  Wr32(base, cursor + kCol, col);
  Wr32(base, cursor + kRow, row);
  OpenManagers(ctx, base, cursor);
  return id;
}
}  // namespace svr2011

// A on a tile (cursor): the "?" tile opens the managers list.
REX_EXTERN(__imp__sub_824621F8);
REX_HOOK_RAW(sub_824621F8) {
  const uint32_t cursor = ctx.r3.u32;
  TestPickInit();
  if (Rd32(base, cursor + kListMode) == 0) DropRandom(base, cursor);
  const uint32_t pick_mode = Rd32(base, cursor + kListMode);
  static uint32_t pick_opened = 0;  // (the cursor whose "?" list a pick just opened: its next A takes that pick)
  if (pick_mode != 0 && cursor == pick_opened) {
    pick_opened = 0;
  } else if (g_test_pick_next < g_test_pick.size() && pick_mode >= 1 && pick_mode <= 3 && ManagersOpen(base, cursor)) {
    // (SVR2011_TEST_PICK: the game left the "?" list open for this player - it holds the next id, the A takes it)
    g_test_pick_id = g_test_pick[g_test_pick_next++];
    FillManagers(base, cursor + kLists + kManagerList * kListSize);
    Wr32(base, cursor + kRow, 0);
    REXLOG_INFO("[svr2011] character select: test pick {} (player {}, list open, {} left)", g_test_pick_id,
                Rd32(base, cursor + kPlayer), g_test_pick.size() - g_test_pick_next);
  } else if (g_test_pick_next < g_test_pick.size() && pick_mode == 0) {
    // (SVR2011_TEST_PICK: this A is on the "?" tile, whose list holds the queue's next id)
    const auto saved = ctx;
    const uint32_t screen = Rd32(base, cursor + kScreen);
    bool found = false;
    for (uint32_t row = 0; row < 8 && !found; ++row)
      for (uint32_t col = 0; col < 32 && !found; ++col) {
        ctx.r3.u64 = screen, ctx.r4.u64 = col, ctx.r5.u64 = row;
        sub_8244C710(ctx, base);
        if (ctx.r3.u32 == kTileKindRandom) Wr32(base, cursor + kCol, col), Wr32(base, cursor + kRow, row), found = true;
      }
    ctx = saved;
    if (found) {
      g_test_pick_id = g_test_pick[g_test_pick_next++];
      // (the lists were filled when the screen set up - with the managers or an earlier pick: fill this one again)
      FillManagers(base, cursor + kLists + kManagerList * kListSize);
      pick_opened = cursor;
      REXLOG_INFO("[svr2011] character select: test pick {} (player {}, {} left)", g_test_pick_id,
                  Rd32(base, cursor + kPlayer), g_test_pick.size() - g_test_pick_next);
    } else {
      REXLOG_WARN("[svr2011] character select: test pick - no \"?\" tile on this grid");
    }
  }
  // Test aid SVR2011_TEST_TILE=<column>,<row>: A on the grid is A on that tile (scripted input can't steer the
  // cursor reliably there - big roster's portrait shots open the Mods list this way)
  if (const char* tile = std::getenv("SVR2011_TEST_TILE"); tile && Rd32(base, cursor + kListMode) == 0) {
    int col = 0, row = 0;
    if (std::sscanf(tile, "%d,%d", &col, &row) == 2) {
      Wr32(base, cursor + kCol, uint32_t(col));
      Wr32(base, cursor + kRow, uint32_t(row));
    }
  }
  REXLOG_INFO("[svr2011] character select: player {} A on the tile at column {} row {}{}", Rd32(base, cursor + kPlayer),
              Rd32(base, cursor + kCol), Rd32(base, cursor + kRow), Rd32(base, cursor + kListMode) ? " (a list is open)" : "");
  // (Match Creator sets the lists up without the two calls above: fill them here)
  if (REXCVAR_GET(managers_tile) && Rd32(base, cursor + kListMode) == 0 &&
      Rd32(base, cursor + kLists + kManagerList * kListSize) == 0)
    FillManagers(base, cursor + kLists + kManagerList * kListSize);
  if (!REXCVAR_GET(managers_tile) || Rd32(base, cursor + kListMode) != 0 ||
      Rd32(base, cursor + kLists + kManagerList * kListSize) == 0) {
    __imp__sub_824621F8(ctx, base);
    return;
  }
  const auto saved = ctx;
  const uint32_t screen = Rd32(base, cursor + kScreen);
  ctx.r3.u64 = screen;
  sub_82449A58(ctx, base);
  const bool grid = ctx.r3.u32 == 1;
  ctx.r3.u64 = screen;
  ctx.r4.u64 = Rd32(base, cursor + kCol);
  ctx.r5.u64 = Rd32(base, cursor + kRow);
  sub_8244C710(ctx, base);
  const bool ours = grid && ctx.r3.u32 == kTileKindRandom;
  if (!grid && ctx.r3.u32 == kTileKindRandom)
    REXLOG_INFO("[svr2011] managers: \"?\" tile left to the game (screen {:08X} +42240 = {})", screen,
                Rd32(base, screen + 42240));
  if (!ours) {
    ctx = saved;
    __imp__sub_824621F8(ctx, base);
    return;
  }
  ctx = saved;
  OpenManagers(ctx, base, cursor);
  ctx.r3.u64 = 0;
}

// The list entry under the cursor (cursor): in the managers list every entry
// is valid, the highlight stays on the "?" tile.
REX_EXTERN(__imp__sub_8245F1C0);
REX_HOOK_RAW(sub_8245F1C0) {
  const uint32_t cursor = ctx.r3.u32;
  const uint32_t mode = Rd32(base, cursor + kListMode);
  if (!ManagersOpen(base, cursor) || mode < 1 || mode > 3) {
    __imp__sub_8245F1C0(ctx, base);
    return;
  }
  const uint32_t count = Rd32(base, cursor + kLists + kManagerList * kListSize);
  if (count == 0) {
    ctx.r3.u64 = 3;
    return;
  }
  int32_t index = int32_t(Rd32(base, cursor + kRow));
  index = ((index % int32_t(count)) + int32_t(count)) % int32_t(count);
  Wr32(base, cursor + kRow, uint32_t(index));
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 128;  // (a frame for the out values)
  const uint32_t col = ctx.r1.u32 + 80, row = ctx.r1.u32 + 84;
  Wr32(base, col, 2);
  Wr32(base, row, 2);
  ctx.r3.u64 = Rd32(base, cursor + kScreen);
  ctx.r4.u64 = Rd32(base, cursor + kPlayer);
  ctx.r5.u64 = col;
  ctx.r6.u64 = row;
  sub_82450090(ctx, base);
  ctx = saved;
  ctx.r3.u64 = 1;
}

// B in a list (cursor): leaving the managers list goes back to the grid.
REX_EXTERN(__imp__sub_82462310);
REX_HOOK_RAW(sub_82462310) {
  const uint32_t cursor = ctx.r3.u32;
  const uint32_t mode = Rd32(base, cursor + kListMode);
  if (ManagersOpen(base, cursor) && mode >= 1 && mode <= 3) {
    Wr32(base, cursor + kListIndex, kMasterList);
    Wr32(base, cursor + kRow, 0);
    DropRandom(base, cursor);
  }
  __imp__sub_82462310(ctx, base);
}

// A player takes the slot (cursor): sub_82462440 finds the slot's character in the open list and puts the cursor there.
// A mod or manager has no tile in the grid, so the cursor stayed on the first tile, Batista, and a second A took him
// (report e4f886: a Universe match with a mod on its card). Here that list is the M list, open at the character - the
// M tile's list, as sub_8245F0C8 below then keeps it. Everyone with a tile is as before.
// Test aid SVR2011_TEST_SLOT_LIST_OFF=1: the game's.
REX_EXTERN(__imp__sub_8245FFA0);
REX_HOOK_RAW(sub_8245FFA0) {
  static const bool log = std::getenv("SVR2011_TEST_SEL_LOG") != nullptr;
  if (log) {
    const uint32_t c = ctx.r3.u32;
    const auto saved = ctx;
    ctx.r3.u64 = Rd32(base, 0x82EE0000u - 6608u);
    ctx.r4.u64 = Rd32(base, c + kPlayer);
    sub_827323B8(ctx, base);
    const uint32_t rec = ctx.r3.u32, id = Rd32(base, rec);
    ctx = saved;
    REXLOG_INFO("[svr2011] sel: FFA0 lr {:08X} cursor {:08X} player {} index {} list {} mode {} col {} row {} id {} ({:08X} {:08X} {:08X})", uint32_t(ctx.lr), c,
                Rd32(base, c + kPlayer), ctx.r4.u32, Rd32(base, c + kListIndex), Rd32(base, c + kListMode), Rd32(base, c + kCol),
                Rd32(base, c + kRow), id, Rd32(base, rec + 4), Rd32(base, rec + 8), Rd32(base, rec + 12));
  }
  __imp__sub_8245FFA0(ctx, base);
}

REX_EXTERN(__imp__sub_82462440);
REX_HOOK_RAW(sub_82462440) {
  static const bool off = std::getenv("SVR2011_TEST_SLOT_LIST_OFF") != nullptr;
  const uint32_t cursor = ctx.r3.u32;
  if (!off && REXCVAR_GET(managers_tile) && Rd32(base, cursor + kListIndex) == kMasterList && Rd32(base, cursor + kListMode) == 0) {
    const auto saved = ctx;
    ctx.r3.u64 = Rd32(base, 0x82EE0000u - 6608u);  // (the set-up records: 0x82EDE630)
    ctx.r4.u64 = Rd32(base, cursor + kPlayer);
    sub_827323B8(ctx, base);
    const uint32_t id = Rd32(base, ctx.r3.u32);
    ctx = saved;
    const auto holds = [&](uint32_t which) {
      const uint32_t list = cursor + kLists + which * kListSize, n = std::min<uint32_t>(Rd32(base, list), kListIds);
      for (uint32_t i = 0; i < n; ++i)
        if (Rd32(base, list + 4 + i * 4) == id) return true;
      return false;
    };
    // (a Universe card and Match Creator set the lists up without the two calls above)
    if (Rd32(base, cursor + kLists + kManagerList * kListSize) == 0) FillManagers(base, cursor + kLists + kManagerList * kListSize);
    if (holds(kManagerList)) {  // (the grid's list holds them too, but they have no tile there)
      Wr32(base, cursor + kListIndex, kManagerList);
      REXLOG_INFO("[svr2011] character select: player {} starts in the M list at id {}", Rd32(base, cursor + kPlayer), id);
    }
  }
  __imp__sub_82462440(ctx, base);
}

// The list mode worked out again from the picked character (cursor): with the
// managers list open it stays a list.
REX_EXTERN(__imp__sub_8245F0C8);
REX_HOOK_RAW(sub_8245F0C8) {
  const uint32_t cursor = ctx.r3.u32;
  __imp__sub_8245F0C8(ctx, base);
  if (ManagersOpen(base, cursor)) Wr32(base, cursor + kListMode, 1);
}
