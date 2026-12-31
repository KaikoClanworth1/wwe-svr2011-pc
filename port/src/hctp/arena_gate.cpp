// HCTP's gate 201 (row 30-30; re_doors.md 3, re_play_rules.md 12.3, 17.44 [C]): room 30's ramp leads up to the arena, everybody goes along, the match goes on.
// 2011 can't change its stage in mid-match, so the arena is loaded there as the next match, by the road of the Slobber Knocker ANYWHERE from room to room
// (slobber_anywhere.cpp, whose hooks ask here): the scene goes down as QUIT has it, "the match again", set up anew, loaded. The arena comes with the rooms in its
// file (backstage_choice.h BackstageArenaLoads), so the way back, and every later one, is the backstage access as it is, without a load.
// - The same men: the menus' set-up is kept as this match began, and its six people go into the new one byte for byte (attires, Created Superstars, controllers,
//   teams). The rule is the ring's FALLS COUNT ANYWHERE for two, three or four; two on two 2011's EXTREME RULES, where everybody is legal (its tornado tag is not
//   among the access' matches). Pins count anywhere, no count-out, no disqualification, the room match's minutes with what is used up taken off.
// - What goes along [C]: the four health parts, the special meter, the clock. The weapon in the hand is lost in HCTP; it goes along here as at every door (the user's wish).
//   At the ring 2011's meter counts: full with a special in stock.
// - REMATCH and RESTART begin in the room the match began in: that set-up, and its live rules, are put back.
// Shut: online, in a story, in a Slobber Knocker, with six men or one against two, once the match is decided. HCTP's match begun in the Fountain Square goes to its
// Insurrextion arena; 2011 has none: SmackDown's, as from the others.
// Test aid SVR2011_TEST_ARENA_GATE=1: on; 2: and the player is sent up 600 updates after the room began.
#include "hctp/arena_gate.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "arena_mods.h"
#include "backstage_access.h"
#include "backstage_choice.h"
#include "generated/default/svr2011_init.h"
#include "hctp/hctp.h"
#include "hctp/slobber_anywhere.h"
#include "match_record.h"
#include "p2p.h"
#include "util.h"

namespace svr2011::hctp {
namespace {
constexpr bool kArenaGate = true;  // THE SWITCH (on since 30 Dec 2026, exe_m43: eve_gatea5, eve_gateb5, eve_gatec8)
constexpr uint32_t kSetup = 0x82EDEB48, kGame = 0x82E3DDFC, kLive = 0x82E3DE00, kStory = 0x82E3C1F4, kCard = 0x82EC4B50, kWeaponObjects = 0x82DE0220;
constexpr uint32_t kSlotsFrom = 424, kSlotsTo = 424 + 30 * 2116;  // (the people in the set-up; sub_828BD278 clears them)
constexpr uint32_t kSlotUsed = 468, kSlotSize = 2116;             // (a superstar's number there, 255: nobody [C sub_828BB418])
constexpr uint32_t kSetupRules = 12;                              // (the rules the set-up is built with, laid out as the live ones [C sub_828BD278])
constexpr uint32_t kFlowMenus = 0x82008E28, kFlowOther = 0x82008BC8;
constexpr uint32_t kStats = 2572;
constexpr int kArena = 0, kRoom = 30, kMost = 4;

struct Kept {
  bool there = false;
  int health[4] = {}, full = 0, weapon = -1;
  MeterKept meter;
};
struct State {
  bool on = false;       // (a match of HCTP's rooms from the menus: it may go up)
  bool leaving = false;  // (through the gate, or back to its room for a new start: the scene goes down)
  bool again = false;    // (... to its own room)
  bool down = false;
  bool arena = false;    // (it goes on in the arena)
  bool stood = false;    // (... and they have stood at the top of its stage)
  bool ended = false;    // (... and that match is over: the winner, the results)
  uint32_t phase = 0;    // (the flow's, for the log)
  int row = -1;
  uint32_t rule = 0, counted = 0, gone = 0;
  std::vector<uint8_t> setup;
  uint8_t live[64] = {};
  Kept man[6];
};
State g_gate;

int Mode() {
  static const int mode = [] { const char* v = std::getenv("SVR2011_TEST_ARENA_GATE"); return v ? std::atoi(v) : kArenaGate ? 1 : 0; }();
  return mode;
}
void Say(const std::string& s) {
  REXLOG_INFO("arena gate: {}", s);
  UpdateLogNote("arena gate: " + s);
}
int Half(const uint8_t* base, uint32_t a) { return int16_t(uint16_t(base[a]) << 8 | base[a + 1]); }
void SetHalf(uint8_t* base, uint32_t a, int v) { base[a] = uint8_t(uint32_t(v) >> 8), base[a + 1] = uint8_t(v); }
uint32_t Stats(const uint8_t* base, uint32_t man) {
  const uint32_t s = Rd32(base + man + kStats);
  return s >= 0x10000u && s < 0xF0000000u ? s : 0;
}
template <typename F>
uint32_t Call(PPCContext& ctx, uint8_t* base, F fn, std::initializer_list<int64_t> args) {
  PPCRegister* r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6};
  size_t i = 0;
  for (const int64_t a : args) r[i++]->s64 = a;
  fn(ctx, base);
  return ctx.r3.u32;
}

// The ring's rule for the men who are in the room (0: none). Man +1800: his side.
uint32_t RingRule(const uint8_t* base) {
  int n = 0, side[8] = {};
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i)) side[n++] = int(Rd32(base + f + 1800));
  if (n < 2 || n > kMost) return 0;
  int sides = 0;
  for (int i = 0; i < n; ++i) sides += std::find(side, side + i, side[i]) == side + i;
  if (sides == n) return n == 2 ? 0x2B : n == 3 ? 0x2F : 0x30;
  const bool two = n == 4 && sides == 2 && std::count(side, side + 4, side[0]) == 2;
  return two ? 0x4E : 0;
}

// (the last steps of every set-up, as the menus and boot.cpp have them)
void SetUpEnd(PPCContext& ctx, uint8_t* base) {
  Call(ctx, base, sub_828C3EA8, {});
  Call(ctx, base, sub_82574050, {kLive + 288});
  base[kLive + 282] = base[kLive + 283] = 0;
}

bool SetUpArena(PPCContext& ctx, uint8_t* base) {
  const uint32_t setup = Rd32(base + kSetup), rule = g_gate.rule;
  if (!setup || !rule || g_gate.setup.size() != kSlotsTo) return false;
  const PPCContext saved = ctx;
  svr2011::UseBackstageRow(-1);
  Call(ctx, base, sub_82594990, {setup, 0});
  Call(ctx, base, sub_828BD278, {setup, rule, 0});
  base[setup + kSetupRules + 38] = 0;  // (ENTRANCES: the match goes on, nobody walks in again; the live rules' own alone changed nothing [eve_gatea4_m42])
  Call(ctx, base, sub_828BD1F0, {setup, kArena, 0});
  std::memcpy(base + setup + kSlotsFrom, g_gate.setup.data() + kSlotsFrom, kSlotsTo - kSlotsFrom);
  Call(ctx, base, sub_828BB418, {setup});
  if (const uint32_t game = Rd32(base + kGame)) Wr32(base + game + 16, 1);
  Call(ctx, base, sub_828BC5E8, {setup});
  const uint32_t sp = ctx.r1.u32, unpacked = (sp - 0x300) & ~15u, live = unpacked + 0x80;  // (scratch under the stack pointer)
  ctx.r1.u64 = sp - 0x800;
  std::memset(base + unpacked, 0, 0x100);
  if (const uint32_t profile = Call(ctx, base, sub_8257A4A8, {})) {
    Call(ctx, base, sub_828C4748, {unpacked, profile + 0x40000 + 3350 + rule * 28});
    Call(ctx, base, sub_828C48E8, {rule, live, unpacked});
    std::memcpy(base + kLive, base + live, 64);
  }
  ctx.r1.u64 = sp;
  // (falls count anywhere, out of the ring as long as they like, no count-out, no disqualification; the room match's minutes)
  base[kLive + 1] = 2, base[kLive + 4] = 1, base[kLive + 5] = 0, base[kLive + 27] = 0;
  base[kLive + 8] = g_gate.live[8], base[kLive + 57] = g_gate.live[57];
  base[kLive + 38] = 0;  // (ENTRANCES, as in the set-up)
  SetUpEnd(ctx, base);
  ctx = saved;
  const bool way_back = svr2011::BackstageArenaLoads(base);
  Say(fmt::format("the arena is set up: rule {:02X}, arena {}, {} minutes of which {} updates are gone; {}; {} MB of memory free", base[kLive], Rd32(base + kLive + 64), base[kLive + 8],
                  g_gate.gone, way_back ? "with the way back" : "WITHOUT a way back", svr2011::ConsoleMemoryFree()));
  return true;
}

bool SetUpRoomAgain(PPCContext& ctx, uint8_t* base) {
  const uint32_t setup = Rd32(base + kSetup);
  if (!setup || g_gate.setup.size() != kSlotsTo) return false;
  const PPCContext saved = ctx;
  svr2011::BackstageChoiceOut(base);
  svr2011::UseBackstageRow(g_gate.row);
  std::memcpy(base + setup, g_gate.setup.data(), kSlotsTo);
  Call(ctx, base, sub_828BB418, {setup});
  if (const uint32_t game = Rd32(base + kGame)) Wr32(base + game + 16, 1);
  Call(ctx, base, sub_828BC5E8, {setup});
  std::memcpy(base + kLive, g_gate.live, sizeof g_gate.live);
  SetUpEnd(ctx, base);
  ctx = saved;
  Say(fmt::format("the match begins again in its room: rule {:02X}, arena {}, row {}", base[kLive], Rd32(base + kLive + 64), svr2011::g_active_row));
  return svr2011::g_active_row == g_gate.row;
}

// They stand at the top of the stage, still in the black: what each had.
void PutThings(PPCContext& ctx, uint8_t* base) {
  for (uint32_t i = 0; i < 6; ++i) {
    Kept& k = g_gate.man[i];
    const uint32_t man = Rd32(base + kChars + 4 * i);
    if (!std::exchange(k.there, false) || !man) continue;
    std::string health = "?";
    if (const uint32_t s = Stats(base, man)) {
      const int full = Half(base, s + 64);
      health.clear();
      for (uint32_t p = 0; p < 4; ++p) {
        const int v = k.full > 0 && full > 0 ? std::clamp(k.health[p] * full / k.full, 0, full) : k.health[p];
        SetHalf(base, s + 56 + 2 * p, v);
        health += fmt::format("{}{}", p ? " / " : "", v);
      }
      health += fmt::format(" of {} (was of {})", full, k.full);
      WrF(base + s + 144, k.meter.stock > 0 ? 1.0f : float(k.meter.points) / 100.0f), WrF(base + s + 148, 0.0f);
    }
    std::string weapon = "none";
    if (k.weapon >= 0) {
      const float yaw = RdF(base + man + 276), x = RdF(base + man + 288) + 6.0f * FacingX(yaw), z = RdF(base + man + 296) + 6.0f * FacingZ(yaw);
      const bool made = SpawnWeapon(ctx, base, k.weapon, x, RdF(base + man + 292), z);
      const bool hand = made && TakeInHand(ctx, base, man, k.weapon);
      weapon = fmt::format("{} {}", k.weapon, hand ? "in his hands" : made ? "lies before him" : "could not be made");
    }
    Say(fmt::format("fighter {} at the arena: health {}, {} specials in stock and {} points, weapon {}", i, health, k.meter.stock, k.meter.points, weapon));
  }
}
}  // namespace

bool ArenaGateOn() { return Mode() > 0; }

void ArenaMatchLoads(const uint8_t* base) {
  g_gate = {};
  const int row = svr2011::g_active_row;
  const uint32_t setup = Rd32(base + kSetup);
  if (!ArenaGateOn() || !setup || row < 0 || size_t(row) >= svr2011::BackstageRows().size() || Rd32(base + kStory) || svr2011::P2POnlineMode()) return;
  const int room = svr2011::BackstageRows()[size_t(row)].hctp;
  if (room < 30 || room > 36 || Rd32(base + kLive + 64) != 78) return;
  g_gate.on = true, g_gate.row = row;
  g_gate.setup.assign(base + setup, base + setup + kSlotsTo);
  std::memcpy(g_gate.live, base + kLive, sizeof g_gate.live);
}

bool ArenaGateOpen(const uint8_t* base) {
  if (!g_gate.on || g_gate.arena || g_gate.leaving || HctpRoom() != kRoom || !HctpRoomMatch() || AnywhereMatch() || Rd32(base + 0x82E3DF20) || !RingRule(base)) return false;
  static int said = 2;
  const int ready = svr2011::BackstageArenaGate(base, kArena);
  if (std::exchange(said, ready) != ready) Say(ready > 0 ? "open" : ready ? "shut: the arena can't be loaded from here" : "its arena's file is being made");
  return ready > 0;
}

bool ArenaTestGo(const uint8_t* base) {
  static uint32_t went = 0;  // (the match's clock at the last time: once a match)
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (frame < went) went = 0;
  if (Mode() < 2 || went || frame < 600 || !ArenaGateOpen(base)) return false;
  went = frame;
  return true;
}

bool ArenaThrough(uint8_t* base, int door) {
  if (door != kArenaDoor || !g_gate.on) return false;
  if (g_gate.leaving) return true;
  const uint32_t rule = RingRule(base);
  if (!rule) return false;
  const uint32_t frame = Rd32(base + kMatchFrames), stood = ClockStood();
  g_gate.leaving = true, g_gate.rule = rule, g_gate.gone = frame > stood ? frame - stood : 0;
  for (uint32_t i = 0; i < 6; ++i) {
    Kept& k = g_gate.man[i] = {};
    const uint32_t man = Rd32(base + kChars + 4 * i);
    if (!man) continue;
    k.there = true, k.meter = MeterTake(base, man);
    if (const uint32_t s = Stats(base, man)) {
      for (uint32_t p = 0; p < 4; ++p) k.health[p] = Half(base, s + 56 + 2 * p);
      k.full = Half(base, s + 64);
    }
    const uint32_t slot = Rd32(base + man + 1828), w = slot < 72 ? Rd32(base + kWeaponObjects + 4 * slot) : 0;
    k.weapon = w ? int(Rd32(base + w + 80)) : -1;
    Say(fmt::format("fighter {} goes up: health {} / {} / {} / {} of {}, {} specials in stock and {} points, weapon {}", i, k.health[0], k.health[1], k.health[2], k.health[3], k.full,
                    k.meter.stock, k.meter.points, k.weapon));
  }
  Say(fmt::format("through after {} updates; {} MB of memory free", g_gate.gone, svr2011::ConsoleMemoryFree()));
  return true;
}

uint32_t ArenaClockGone() { return g_gate.arena ? g_gate.gone : 0; }

// REMATCH at the ring starts the match again on the stage there is: no scene goes down and nobody asks what comes next [seen: eve_gatea3_m41, the second match
// began in the arena]. So the flow's phases are watched: 11 is the match, and once it has ended, any phase that sets a match up (1, 2, 3, 9, 10, 13 [C 0x822FF720,
// 0x822FF448]) or is one is that REMATCH: down as QUIT does it, and the match again in its room.
static void ArenaStartsAgain(PPCContext& ctx, uint8_t* base, uint32_t flow) {
  constexpr uint32_t kPhaseMatch = 11;
  const uint32_t kind = Rd32(base + flow), phase = Rd32(base + flow + 4);
  if (!g_gate.arena || !phase || (kind != kFlowMenus && kind != kFlowOther)) return;
  const uint32_t id = Rd32(base + phase + 4), was = g_gate.phase;
  if (id == was) return;
  g_gate.phase = id;
  Say(fmt::format("the flow {:08X} goes from phase {} to {}{}", kind, was, id, g_gate.stood ? "" : " (nobody at the arena yet)"));
  if (!g_gate.stood) return;
  if (was == kPhaseMatch) g_gate.ended = true;
  const bool starts = id == 1 || id == 2 || id == 3 || id == 9 || id == 10 || id == kPhaseMatch || id == 13;
  if (!g_gate.ended || !starts) return;
  g_gate.again = g_gate.leaving = g_gate.down = true;
  Say("rematch: from the room it began in");
  AnywhereDown(ctx, base, flow);
}

void ArenaFlow(PPCContext& ctx, uint8_t* base, uint32_t flow) {
  if (!g_gate.on || !flow) return;
  if (!g_gate.leaving) {
    if (const uint32_t card = Rd32(base + kCard)) g_gate.counted = Rd32(base + card + 20);
    if (g_gate.arena && svr2011::BackstageArenaArrived()) {
      const PPCContext saved = ctx;
      PutThings(ctx, base);
      ctx = saved;
      g_gate.stood = true;
    }
    ArenaStartsAgain(ctx, base, flow);
    return;
  }
  const uint32_t kind = Rd32(base + flow), phase = Rd32(base + flow + 4);
  if (g_gate.down || !phase || (kind != kFlowMenus && kind != kFlowOther)) return;
  g_gate.down = true;
  Say(fmt::format("the scene goes down (flow {:08X}, from phase {})", kind, Rd32(base + phase + 4)));
  AnywhereDown(ctx, base, flow);
}

bool ArenaAgain(PPCContext& ctx, uint8_t* base, uint32_t flow) {
  if (!g_gate.on || !g_gate.arena) return false;
  g_gate.again = g_gate.leaving = g_gate.down = true;
  Say("restart: from the room it began in");
  if (flow) AnywhereDown(ctx, base, flow);
  return true;
}

void ArenaNext(PPCContext& ctx, uint8_t* base) {
  if (!g_gate.on) return;
  constexpr uint32_t kAnotherMatch = 2;
  Say(fmt::format("the scene is gone, next: {}{}; {} MB of memory free", ctx.r3.u32, g_gate.leaving ? ", ours: 2" : "", svr2011::ConsoleMemoryFree()));
  if (g_gate.leaving) ctx.r3.u64 = kAnotherMatch;
  else if (ctx.r3.u32 == 1) return;  // (the winner's scene, then this again)
  else if (ctx.r3.u32 != kAnotherMatch) g_gate = {};  // (to the menus)
  else g_gate.again = g_gate.arena;                   // (REMATCH)
}

bool ArenaRestart(PPCContext& ctx, uint8_t* base) {
  if (!g_gate.on || (!g_gate.leaving && !g_gate.again)) return false;
  if (g_gate.leaving) {  // (one match: only its end counts, and a recording would stop at the ramp)
    if (const uint32_t card = Rd32(base + kCard)) Wr32(base + card + 20, g_gate.counted);
    svr2011::MatchRecordDrop();
  }
  const bool to_room = g_gate.again;
  g_gate.leaving = g_gate.again = g_gate.down = false;
  if (!(to_room ? SetUpRoomAgain(ctx, base) : SetUpArena(ctx, base))) {
    REXLOG_WARN("arena gate: the {} could not be set up", to_room ? "room" : "arena");
    g_gate = {};
    return false;
  }
  g_gate.arena = !to_room, g_gate.stood = g_gate.ended = false, g_gate.phase = 0;
  sub_82197C40(ctx, base);
  return true;
}

}  // namespace svr2011::hctp
