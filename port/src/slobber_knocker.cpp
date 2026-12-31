// WWE SmackDown vs. Raw 2011 - Slobber Knocker: player 1 against an endless
// line of opponents, one at a time, until pinned (HANDICAP -> SLOBBER
// KNOCKER, match_types.cpp: the gauntlet rule 0x52, player 1 and the first
// opponent picked, the 2 waiting opponents random).
//
// The gauntlet (research: docs/MATCH_TYPES_RESEARCH.md):
// - characters (0x82E3CC50, u32[9]: people 0-5, then the referee and the
//   commentators): +446 state (0 in the match, 1 waiting, 4 beaten / out),
//   +447 how it lost (0 still in), +448 who beat it, +1800 team, +2624 role
//   (3 waiting entrant), +80 its superstar (sub_828B7028 -> id);
// - the falls / match-end judge sub_82245618: for a character that lost
//   (+447) it brings in a waiting one of its team (+446 = 0) - the match ends
//   only when that team has none left.
// Here a beaten opponent's slot is loaded with a new random superstar who
// then waits, so the opponents' team always has someone to come in; the
// match ends when player 1 loses. The number beaten is shown over the match.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include <imgui.h>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/ui/imgui_dialog.h>

#include "generated/default/svr2011_init.h"
#include "backstage_access.h"
#include "hctp/slobber_anywhere.h"
#include "match_record.h"
#include "match_hud.h"
#include "match_types.h"
#include "../modmaker/svrfmt/bytes.h"
#include "big_roster.h"
#include "util.h"

namespace {

constexpr uint32_t kLive = 0x82E3DE00, kChars = 0x82E3CC50, kGauntlet = 0x52;
constexpr uint32_t kState = 446, kLost = 447, kBeatenBy = 448, kTeam = 1800, kRole = 2624;
constexpr uint32_t kOpponents = 1;  // (their team; player 1's is 0)
constexpr uint32_t kBusy = 476;  // (0 once a beaten character has left - the Royal Rumble's test before it unloads one)

using svrfmt::Rd32, svrfmt::Wr32;
uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }

using svr2011::NowMs;

std::atomic<int> g_beaten{0};    // opponents beaten this match
std::atomic<int64_t> g_seen{0};  // ms: the match's last update (the count is shown)
std::set<uint32_t> g_counted;    // characters counted (their fall)
uint32_t g_frames = 0;

bool Running(uint8_t* base) { return svr2011::SlobberKnockerMatch() && base[kLive] == kGauntlet; }

std::string Characters(uint8_t* base) {
  std::string all;
  const uint32_t infos = Rd32(base + 0x82E3DDFC);
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t c = Rd32(base + kChars + i * 4)) {
      const uint32_t person = Rd32(base + c + 2660);
      const uint32_t info = infos && person < 33 ? infos + 128 + person * 52 : 0;
      all += fmt::format(" {}:{:08X} state {} lost {} by {} team {} role {} area {} +476 {:08X} +2348 {} person {} entry {}",
                         i, c, base[c + kState], base[c + kLost], base[c + kBeatenBy], Rd32(base + c + kTeam),
                         Rd32(base + c + kRole), base[c + 444], Rd32(base + c + kBusy), Rd32(base + c + 2348), person,
                         info ? int16_t(Rd16(base + info + 40)) : -1);
    }
  return all;
}

// Falls of player 1's opponents, counted once each.
void CountFalls(uint8_t* base) {
  const uint32_t player = Rd32(base + kChars);
  if (!player) return;
  const uint32_t team = Rd32(base + player + kTeam);
  for (uint32_t i = 1; i < 6; ++i) {
    const uint32_t c = Rd32(base + kChars + i * 4);
    if (!c || !base[c + kLost] || Rd32(base + c + kTeam) == team || g_counted.count(c)) continue;
    g_counted.insert(c);
    ++g_beaten;
    REXLOG_INFO("slobber knocker: opponent {} beaten - {} so far", i, g_beaten.load());
  }
}

bool WaiterReady(uint8_t* base, uint32_t team) {
  for (uint32_t i = 1; i < 6; ++i) {
    const uint32_t c = Rd32(base + kChars + i * 4);
    if (c && base[c + kState] == 1 && !base[c + kLost] && Rd32(base + c + kTeam) == team &&
        Rd32(base + c + kRole) == 3)
      return true;
  }
  return false;
}

// -- The next opponent ---------------------------------------------------
//
// A beaten opponent, once gone (state 4, the judge done with it - lost back
// to 0 - and +476 0: it has left), waits again for its turn like a gauntlet
// entrant: state 1, role 3, not walked in yet (+2348 0), an entry time (info
// +40, s16: the gauntlet's entry task sub_82328AA0 walks a waiting entrant
// to the ring once the match time has passed it; 0 never). So the opponents'
// team always has someone to come in, and the line goes round the 4
// opponents (the one picked and 3 random).
// Not done: a new superstar each time. Reloading a beaten opponent's slot
// mid-match (the Royal Rumble's unload sub_8217CCD8 + the run-in task's
// load: sub_822F5AD8, sub_8217CB48 / CB68, sub_8224AB90) works most times but
// the characters' job (thread 22, sub_82252610 -> sub_82258CC0, a component
// of the character) can still hold the old character - a crash; the game's
// swap task (sub_825BDF60) is for empty person slots only (the draw crashed).
// A safe point to free a character would be needed (the Royal Rumble's
// eliminated ones: sub_8223FD78).
constexpr uint32_t kOutFrames = 60;  // (gone 1 s before it waits again)

uint32_t g_out_frames[6] = {};

uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t r3) {
  const auto saved = ctx;
  ctx.r3.u64 = r3;
  fn(ctx, base);
  const uint32_t result = ctx.r3.u32;
  ctx = saved;
  return result;
}

void RecycleStep(PPCContext& ctx, uint8_t* base) {
  const uint32_t player = Rd32(base + kChars);
  if (!player || Rd32(base + kLive + 288)) return;  // (+288: the match is decided)
  if (svr2011::BackstageAccessAway()) return;  // (a beaten one is hidden then on his way out: not shown doesn't mean he has left)
  for (uint32_t i = 1; i < 6; ++i) {
    const uint32_t c = Rd32(base + kChars + i * 4);
    const bool out = c && base[c + kState] == 4 && !base[c + kLost] && !Rd32(base + c + kBusy) &&
                     Rd32(base + c + kTeam) != Rd32(base + player + kTeam);
    g_out_frames[i] = out ? g_out_frames[i] + 1 : 0;
    if (!out || g_out_frames[i] < kOutFrames) continue;
    g_out_frames[i] = 0;
    base[c + kState] = 1;
    Wr32(base + c + kRole, 3);
    Wr32(base + c + 2348, 0);
    if (const uint32_t info = Call(ctx, base, sub_82573EC8, Call(ctx, base, sub_8257C178, Rd32(base + c + 2660))))
      base[info + 40] = 0, base[info + 41] = 1;
    g_counted.erase(c);
    REXLOG_INFO("slobber knocker: opponent {} waits to come in again", i);
  }
}

// The count, over the match (match_hud.h: only while the match runs).
class Count final : public rex::ui::ImGuiDialog {
 public:
  explicit Count(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (NowMs() - g_seen.load() > 500 || !svr2011::MatchHudVisible()) return;
    svr2011::DrawHudPanel(io.DisplaySize.x, io.DisplaySize.y, "SLOBBER KNOCKER",
                          "BEATEN: " + std::to_string(g_beaten.load()));
  }
};

}  // namespace

namespace svr2011 {

void InstallSlobberKnockerOverlay(rex::ui::ImGuiDrawer* drawer) { new Count(drawer); }

void SlobberKnockerStart() {
  g_beaten = 0;
  g_counted.clear();
  g_frames = 0;
  for (uint32_t& f : g_out_frames) f = 0;
}

void SlobberKnockerUpdate(PPCContext& ctx, uint8_t* base) {
  ++g_frames;
  if (Rd32(base + kChars) && int32_t(Rd32(base + 0x82E3CD0C)) > 0) g_seen = NowMs();  // (a match running)
  // Test aids (with the count shown: g_frames counts from the select screen):
  // SVR2011_TEST_SK_LOG=1 - the characters once a second;
  // SVR2011_TEST_SK_BEAT=<s> - every <s> seconds the opponent in the match
  // loses (as if pinned by player 1).
  static const bool log = std::getenv("SVR2011_TEST_SK_LOG") != nullptr;
  static const int beat = [] { const char* v = std::getenv("SVR2011_TEST_SK_BEAT"); return v ? std::atoi(v) : 0; }();
  if (log && g_frames % 60 == 0) REXLOG_INFO("slobber knocker: characters{}", Characters(base));
  // SVR2011_TEST_SK_LOSE=<s> - after <s> seconds player 1 loses.
  static const int lose = [] { const char* v = std::getenv("SVR2011_TEST_SK_LOSE"); return v ? std::atoi(v) : 0; }();
  if (lose > 0 && g_frames == uint32_t(lose * 60))
    if (const uint32_t player = Rd32(base + kChars)) {
      base[player + kLost] = 1;
      REXLOG_INFO("slobber knocker: test - player 1 loses");
    }
  if (beat > 0 && g_frames % uint32_t(beat * 60) == 0) {
    const uint32_t player = Rd32(base + kChars);
    for (uint32_t i = 1; player && i < 6; ++i) {
      const uint32_t c = Rd32(base + kChars + i * 4);
      if (!c || base[c + kState] != 0 || base[c + kLost] || base[c + 444] != 0 ||
          Rd32(base + c + kTeam) == Rd32(base + player + kTeam))
        continue;
      base[c + kLost] = 1;
      base[c + kBeatenBy] = 0;
      REXLOG_INFO("slobber knocker: test - opponent {} loses", i);
      break;
    }
  }
}

}  // namespace svr2011

// The falls / match-end judge: sub_82245618(...) -> 1 when the match is over.
REX_EXTERN(__imp__sub_82245618);
REX_HOOK_RAW(sub_82245618) {
  svr2011::ThreeStagesBeforeJudge(ctx, base);  // (three_stages.cpp: a fall that doesn't end the match)
  svr2011::LumberjackBeforeJudge(base);   // (match_types.cpp)
  svr2011::GauntletEliminatorBeforeJudge(ctx, base);  // (gauntlet_eliminator.cpp: a fall that eliminates)
  svr2011::hctp::AnywhereBeforeJudge(base);  // (hctp/slobber_anywhere.cpp: a fall that isn't the last)
  // Test aid: SVR2011_TEST_FALL_LOG=1 - every match: the characters each time
  // one's state / lost byte changes, and the judge's result.
  static const bool fall_log = std::getenv("SVR2011_TEST_FALL_LOG") != nullptr;
  if (fall_log) {
    static std::string last;
    std::string now;
    for (uint32_t i = 0; i < 6; ++i)
      if (const uint32_t c = Rd32(base + kChars + i * 4)) now += fmt::format("{}{}", base[c + kState], base[c + kLost]);
    if (now != last) {
      last = now;
      std::string opt;
      for (uint32_t i = 0; i < 64; ++i) opt += fmt::format("{:02X}", base[kLive + i]);
      REXLOG_INFO("falls: rule {:02X} live+288 {} live {};{}", base[kLive], Rd32(base + kLive + 288), opt,
                  Characters(base));
    }
  }
  const bool running = Running(base);
  if (running) CountFalls(base);
  if (running) RecycleStep(ctx, base);
  // An opponent lost with no one waiting to come in (the beaten ones not gone
  // yet): one of those waits now - else the gauntlet would end.
  if (running) {
    const uint32_t player = Rd32(base + kChars);
    for (uint32_t i = 1; player && i < 6; ++i) {
      const uint32_t c = Rd32(base + kChars + i * 4);
      if (!c || !base[c + kLost] || Rd32(base + c + kTeam) == Rd32(base + player + kTeam) ||
          WaiterReady(base, Rd32(base + c + kTeam)))
        continue;
      for (uint32_t k = 1; k < 6; ++k) {
        const uint32_t w = Rd32(base + kChars + k * 4);
        if (!w || w == c || base[w + kState] != 4 || base[w + kLost] || Rd32(base + w + kTeam) != Rd32(base + c + kTeam))
          continue;
        base[w + kState] = 1;
        Wr32(base + w + kRole, 3);
        Wr32(base + w + 2348, 0);
        if (const uint32_t info = Call(ctx, base, sub_82573EC8, Call(ctx, base, sub_8257C178, Rd32(base + w + 2660))))
          base[info + 40] = 0, base[info + 41] = 1;
        g_counted.erase(w);
        REXLOG_INFO("slobber knocker: opponent {} waits to come in again (early)", k);
        break;
      }
      break;
    }
  }
  const bool chamber = svr2011::TeamChamberBeforeJudge(base);  // (match_types.cpp)
  __imp__sub_82245618(ctx, base);
  if (chamber) svr2011::TeamChamberAfterJudge(base);
  if (fall_log && ctx.r3.u32 == 1) {
    static uint32_t ended = 0;
    if (Rd32(base + kLive + 288) != ended)
      REXLOG_INFO("falls: the judge ends the match (live+288 {}, winner {}, loser {})", Rd32(base + kLive + 288),
                  base[kLive + 9968], base[kLive + 9969]);
    ended = Rd32(base + kLive + 288);
  }
  if (running && ctx.r3.u32 == 1)
    REXLOG_INFO("slobber knocker: the match is over - {} beaten;{}", g_beaten.load(), Characters(base));
}

// sub_828061E8(pair): on a worker thread, a pair of characters (+0, +20)
// gets two values from each one's +2572 (+656, +660) - or, when the game
// says so, both are zeroed and nothing read. In an ELIMINATION match
// (fatal-4-way, Fold) the pair's +20 was NULL once one had been eliminated:
// a read of guest 0xA0C over and over, then a hang. A pair missing a
// character takes the zeroing path.
// Called from the update below (sub_8280CFD0) after its own pick of the people the CPU looks at - +8, +12, +16 and +20,
// each read through right after (their +444, +446 ...). In a ROYAL RUMBLE the pick could find nobody once the
// opponent was thrown out (all three NULL: an access violation at the +444 read - 2 of 3 heavy 15-man rumbles on
// PC, 3 Nov, main too): the empty ones become the character himself and stay so - more of the CPU's code reads +20
// after the update in the same frame (sub_82811D58 -> sub_827F6C20, a read of guest 0x538 when it was put back to
// NULL) - until the next update's guard below finds someone in the ring for +20.
namespace {
thread_local uint32_t t_update_pair = 0;  // (inside sub_8280CFD0 for this pair)
thread_local bool t_stand_in = false;    // (+8 / +12 / +16 / +20 given the character this update: logged)
constexpr uint32_t kLooksAt[] = {8, 12, 16, 20};  // (+16 too: an empty one read at its +304 - guest 0x130 - in a stalled rumble, 3 Nov)
}  // namespace
// One superstar twice in a Royal Rumble (report 261503: two Candice Michelles - a superstar mod - in a 30-man,
// all-women Rumble). The game's random fill (sub_82735608) keeps its 24 random entrants apart from the 6 picks by
// "same person" (record +228, sub_828B6DF0), and the entrant editor checks each pick against the ones made in that
// visit (sub_82734CA0's list at +13696) - but an entrant already in the list from the random fill or an earlier visit
// isn't in either, and mods are picked from the EXTRA list (managers.cpp), whose entries are all enabled, so the
// grid's greyed tile can't warn. So, as the list goes into the match: a repeat (same id, same person or same name) is
// swapped for a superstar not in the list yet - selectable, not DLC, of the repeat's gender (an all-women Rumble
// stays one). The 6 picks' positions keep theirs; the other copy is the one swapped. Logs each swap.
// Since suggestion 397c76 (18 Dec) a list the player has seen and left in the entrant editor is the player's: with
// same_superstar_twice its repeats stay (the editor offers everyone - roster.cpp). The editor's done, sub_82491298(screen),
// copies its 30 (+636, 12 bytes each: the id first) into the list; the copy is kept here, and an entry still holding
// its id counts as picked. Repeats the player never saw (the fill after, or no visit) still go.
namespace svr2011 {
bool SameTwiceAllowed(uint32_t rule);  // (roster.cpp: one superstar may be picked twice in this match type here)
}
namespace {
uint32_t g_editor_left[30] = {};  // (the list as the entrant editor left it: 0 none)
void RumbleNoRepeats(uint8_t* base, uint32_t sel) {
  constexpr uint32_t kList = 13544, kCount = 13664, kWhich = 13520, kSelSize = 1352, kPicks = 120, kPickSize = 204;
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260;
  constexpr uint32_t kOwnId = 32, kName = 34, kGender = 208, kSelectable = 221, kSamePerson = 228, kDlc = 257;
  const uint32_t count = Rd32(base + sel + kCount);
  if (count < 10 || count > 30) return;  // (a Royal Rumble's 10-30; other rules have none)
  auto record = [&](uint32_t id) -> const uint8_t* {
    if (!id || id >= 1000) return nullptr;
    const uint32_t index = svr2011::RosterIndex(base, id);
    if (index >= 1000) return nullptr;
    const uint8_t* rec = base + svr2011::RosterEntry(kRecords, kRecordSize, index);
    return Rd16(rec + kOwnId) == id ? rec : nullptr;
  };
  auto same = [&](uint32_t a, uint32_t b) {
    if (a == b) return true;
    const uint8_t *ra = record(a), *rb = record(b);
    if (!ra || !rb) return false;
    const uint32_t pa = Rd16(ra + kSamePerson), pb = Rd16(rb + kSamePerson);
    // (names only when both have one: two empty names - a mod from a manifest "name=" line - aren't one superstar)
    return (pa && pa == pb) || pa == b || pb == a ||
           (ra[kName] && rb[kName] &&
            std::strncmp(reinterpret_cast<const char*>(ra + kName), reinterpret_cast<const char*>(rb + kName), 32) == 0);
  };
  uint32_t ids[30];
  bool picked[30] = {};
  for (uint32_t k = 0; k < count; ++k) ids[k] = Rd32(base + sel + kList + k * 4);
  const uint32_t picks = sel + Rd32(base + sel + kWhich) * kSelSize + kPicks;
  for (uint32_t s = 0; s < 6; ++s)
    if (const uint32_t pos = Rd32(base + picks + s * kPickSize + 44); pos < count) picked[pos] = true;
  uint32_t seen = 0;
  for (uint32_t k = 0; k < count; ++k)
    if (ids[k] && g_editor_left[k] == ids[k] && !picked[k]) picked[k] = true, ++seen;
  if (seen) REXLOG_INFO("rumble entrants: {} of {} as the entrant editor left them", seen, count);
  std::fill(std::begin(g_editor_left), std::end(g_editor_left), 0u);  // (one match: the next list is judged afresh)
  std::vector<std::pair<uint32_t, uint32_t>> repeats;  // (position, the one it repeats)
  for (uint32_t k = 0; k < count; ++k) {
    if (!record(ids[k])) continue;
    for (uint32_t j = 0; j < k; ++j) {
      if (!record(ids[j]) || !same(ids[j], ids[k])) continue;
      // (two of the player's own picks: kept with same_superstar_twice - roster.cpp; only the random fill's repeats go)
      if (picked[k] && picked[j] && svr2011::SameTwiceAllowed(Rd32(base + sel + Rd32(base + sel + kWhich) * kSelSize))) continue;
      repeats.emplace_back(picked[k] && !picked[j] ? j : k, picked[k] && !picked[j] ? k : j);
      break;
    }
  }
  if (repeats.empty()) return;
  // The swap is the same on every machine (no random_device, no std distribution - MSVC's STL and Android's libc++
  // differ): a hash of the list itself picks from the pool in id order. Two consoles in an online Rumble (none yet)
  // or a replay rebuilding this list get the same entrants.
  uint32_t hash = 2166136261u;
  for (uint32_t k = 0; k < count; ++k) hash = (hash ^ ids[k]) * 16777619u;
  for (const auto& [pos, of] : repeats) {
    const uint8_t* rec = record(ids[pos]);
    if (!rec || !same(ids[pos], ids[of])) continue;
    const uint8_t gender = rec[kGender];
    std::vector<uint32_t> pool;
    for (uint32_t id = 1; id < 1000; ++id) {
      const uint8_t* r = record(id);
      if (!r || r[kSelectable] != 1 || r[kDlc] || r[kGender] != gender) continue;
      bool in = false;
      for (uint32_t k = 0; k < count && !in; ++k) in = same(ids[k], id);
      if (!in) pool.push_back(id);
    }
    const uint32_t was = ids[pos];
    if (pool.empty()) {
      REXLOG_WARN("rumble entrants: {} at entry {} repeats entry {} - no one of that gender left to swap in", was,
                  pos + 1, of + 1);
      continue;
    }
    hash = (hash ^ pos) * 16777619u;
    ids[pos] = pool[hash % pool.size()];
    Wr32(base + sel + kList + pos * 4, ids[pos]);
    REXLOG_INFO("rumble entrants: {} at entry {} repeats entry {} - {} in its place", was, pos + 1, of + 1, ids[pos]);
  }
}
}  // namespace

REX_EXTERN(__imp__sub_82491298);
REX_HOOK_RAW(sub_82491298) {
  const uint32_t screen = ctx.r3.u32, count = std::min<uint32_t>(Rd32(base + screen + 996), 30);
  for (uint32_t k = 0; k < 30; ++k) g_editor_left[k] = k < count ? Rd32(base + screen + 636 + k * 12) : 0;
  REXLOG_INFO("rumble entrants: the entrant editor left {} entrants", count);
  __imp__sub_82491298(ctx, base);
}

// A superstar more than once in a Royal Rumble wears another attire each time (suggestion 397c76: "to switch
// attires"). An entrant comes in through sub_8224A908(person, entry): its match slot (sub_82573EC8(entry)) holds at
// +16 the pick, id * 100 + attire * 10 + kind (sub_828B8190 - superstar_mods.cpp), which the person is built from.
// Before that, a pick whose superstar an earlier entry already is gets his next attire that is there (sub_828B8190(id,
// a, 1) answers with a kind only when its file is), one the earlier copies don't wear; none left - unchanged. The 6
// picks' own attires stay (they come in the same way: a repeat of one of them moves on from it). Offline only: online
// both games build the people from the host's list, and an attire file one machine lacks would part them.
namespace svr2011 {
bool SameTwiceAllowed();
bool P2POnlineMode();
}
REX_EXTERN(__imp__sub_8224A908);
REX_HOOK_RAW(sub_8224A908) {
  const uint32_t entry = ctx.r4.u32;
  const uint32_t slot = entry < 30 && !svr2011::P2POnlineMode() && svr2011::SameTwiceAllowed()
                            ? Call(ctx, base, sub_82573EC8, entry) : 0;
  const uint32_t pick = slot ? Rd32(base + slot + 16) : 0, id = pick / 100;
  if (pick && id && id < 1000) {
    bool worn[10] = {};
    uint32_t copies = 0;
    for (uint32_t j = 0; j < entry; ++j) {
      const uint32_t other = Call(ctx, base, sub_82573EC8, j);
      const uint32_t p = other ? Rd32(base + other + 16) : 0;
      if (p / 100 != id) continue;
      worn[(p / 10) % 10] = true;
      ++copies;
    }
    const uint32_t own = (pick / 10) % 10;
    if (copies && worn[own]) {
      for (uint32_t step = 1; step < 10; ++step) {
        const uint32_t a = (own + step) % 10;
        if (worn[a]) continue;
        PPCContext c = ctx;
        c.r3.u64 = id, c.r4.u64 = a, c.r5.u64 = 1;
        sub_828B8190(c, base);
        const uint32_t next = c.r3.u32;
        if (next / 100 != id || (next / 10) % 10 != a || next % 10 == 0) continue;  // (no file for that attire)
        Wr32(base + slot + 16, next);
        REXLOG_INFO("rumble entrants: entry {} - superstar {} again (copy {}), attire {} -> {}", entry + 1, id,
                    copies + 1, own, a);
        break;
      }
    }
  }
  __imp__sub_8224A908(ctx, base);
}

// Test aid SVR2011_TEST_RUMBLE_ENTRANTS="<pos>:<id>,<pos>:<id>" (svrtest --rumble): the selection's entrant list
// (u32[30] at +13544, count +13664 - docs/MATCH_TYPES_RESEARCH.md) as sub_82736020(selection) copies it into the
// match: those positions (0-29; 0 and 1 start in the ring) get those superstar ids - a Royal Rumble's entrants are
// the game's own random ones otherwise (a mod's theme at a Rumble entry, 2.2.1 report 6dcc92). Logs the list.
REX_EXTERN(__imp__sub_82736020);
REX_HOOK_RAW(sub_82736020) {
  static const std::vector<std::pair<uint32_t, uint32_t>> forced = [] {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    if (const char* e = std::getenv("SVR2011_TEST_RUMBLE_ENTRANTS"))
      for (const char* p = e; *p;) {
        unsigned pos = 0, id = 0;
        int n = 0;
        if (std::sscanf(p, "%u:%u%n", &pos, &id, &n) != 2) break;
        if (pos < 30) v.emplace_back(pos, id);
        p += n;
        if (*p == ',') ++p;
      }
    return v;
  }();
  if (const uint32_t sel = ctx.r3.u32; sel && !forced.empty()) {
    const uint32_t count = Rd32(base + sel + 13664);
    const auto list = [&] {
      std::string s;
      for (uint32_t k = 0; k < 30 && k < std::max<uint32_t>(count, 2); ++k) s += fmt::format(" {}", Rd32(base + sel + 13544 + k * 4));
      return s;
    };
    REXLOG_INFO("rumble entrants: test - count {}, list{}", count, list());
    if (count >= 10) {
      for (const auto& [pos, id] : forced) Wr32(base + sel + 13544 + pos * 4, id);
      REXLOG_INFO("rumble entrants: test - forced, list{}", list());
    }
  }
  if (const uint32_t sel = ctx.r3.u32) RumbleNoRepeats(base, sel);
  __imp__sub_82736020(ctx, base);
}

// The Royal Rumble's manager, sub_8224C1B8(object): a state machine on +92 (0-16; 13, sub_8224BF08, unloads the
// eliminated one's slot at +112). Research aid (with SVR2011_TEST_PEOPLE_LOG): each change of its state.
//
// The eliminated one's walk out, sub_822F4628(action): +48 the character, +64 the waypoint he walks to (0-5, from
// the table at 0x82D3F850 by the side of the ring he left on); one reached (sub_8269EC10, the distance to it) is the
// next; past the last (6) he has left - +476 0, his person into the list at 0x82E3BE54, 0x82E3BE2C + 1 - and the
// manager unloads him and brings the next entrant. The waypoints are the Rumble arena's (22 and 9, the stage at
// (-5, 0, 311)). In another arena (the arena picked for a Rumble - match_types.cpp) one can't be reached - the RAW
// and WrestleMania 26 stages stopped them at (-3, -18, 288): no entrant came again and the last man stood alone, no
// winner (Rumble arena tests, 21 Nov). There, one who hasn't moved for 3 s on his way out has reached his waypoint.
// Test aid SVR2011_TEST_RUMBLE_LEFT_OLD=1: not.
namespace {
float RdFloat(const uint8_t* p) {
  uint32_t u;
  std::memcpy(&u, p, 4);
  u = __builtin_bswap32(u);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

bool RumbleInOtherArena(uint8_t* base) {
  const uint32_t rule = base[kLive];
  if (rule < 0x14 || rule > 0x18) return false;
  const uint32_t rules = Rd32(base + 0x82EDE954);
  return rules && Rd32(base + kLive + 0x40) != Rd32(base + rules + rule * 100 + 40);
}

struct WalkOut {
  uint32_t character = 0, step = ~0u, since = 0;
  float x = 0, z = 0;
};
std::mutex g_walk_mutex;
std::map<uint32_t, WalkOut> g_walk_outs;  // the action -> where its man was when his step began / last moved
}  // namespace

thread_local bool t_walk_reached = false;  // (sub_822F4628 below: its distance test answers "there")

REX_EXTERN(__imp__sub_822F4628);
REX_HOOK_RAW(sub_822F4628) {
  static const bool old = std::getenv("SVR2011_TEST_RUMBLE_LEFT_OLD") != nullptr;
  const uint32_t action = ctx.r3.u32;
  t_walk_reached = false;
  if (!old && action && RumbleInOtherArena(base)) {
    const uint32_t c = Rd32(base + action + 48), step = Rd32(base + action + 64), frames = Rd32(base + 0x82E3CD0C);
    if (c && step < 6) {
      const float x = RdFloat(base + c + 288), z = RdFloat(base + c + 296);
      std::lock_guard lock(g_walk_mutex);
      WalkOut& w = g_walk_outs[action];
      if (w.character != c || w.step != step || frames < w.since || std::fabs(x - w.x) + std::fabs(z - w.z) > 1.f) {
        w = {c, step, frames, x, z};
      } else if (frames - w.since >= 180) {
        t_walk_reached = true;
        w = {};
        REXLOG_INFO("rumble: person {} on his way out stood at ({:.0f}, {:.0f}, {:.0f}) for 3 s in arena {} - waypoint {} counted as reached",
                    Rd32(base + c + 1156), x, RdFloat(base + c + 292), z, Rd32(base + kLive + 0x40), step);
      }
    }
  }
  __imp__sub_822F4628(ctx, base);
  t_walk_reached = false;
}

// (the distance to the waypoint - sub_8269EC10, called from 0x822F4790: 0 for the one counted as there)
REX_EXTERN(__imp__sub_8269EC10);
REX_HOOK_RAW(sub_8269EC10) {
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_8269EC10(ctx, base);
  if (t_walk_reached && lr == 0x822F4790) ctx.f1.f64 = 0.0;
}

REX_EXTERN(__imp__sub_8224C1B8);
REX_HOOK_RAW(sub_8224C1B8) {
  static const bool log = std::getenv("SVR2011_TEST_PEOPLE_LOG") != nullptr;
  const uint32_t obj = ctx.r3.u32;
  const uint32_t before = log && obj ? Rd32(base + obj + 92) : 0;
  __imp__sub_8224C1B8(ctx, base);
  // (state 0's tests - sub_8224ADE0 / sub_8224AE80: the next entry's countdown 0x82E3BE50 < 0, 0x82E3BE48 and
  // 0x82E3BE2C not 0, 0x82D40D94 != +4, 0x82E3BE88 0; the watched slot 0x82E3BE54; +124 the next state)
  const auto globals = [&] {
    return fmt::format("BE50 {} BE48 {} BE2C {} D94 {}/{} BE88 {} slot {} +124 {}", int32_t(Rd32(base + 0x82E3BE50)),
                       int32_t(Rd32(base + 0x82E3BE48)), int32_t(Rd32(base + 0x82E3BE2C)), int32_t(Rd32(base + 0x82D40D94)),
                       int32_t(Rd32(base + 0x82D40D98)), int32_t(Rd32(base + 0x82E3BE88)), int32_t(Rd32(base + 0x82E3BE54)),
                       int32_t(Rd32(base + obj + 124)));
  };
  if (log && obj && Rd32(base + obj + 92) != before)
    REXLOG_INFO("rumble manager {:08X}: state {} -> {} (+80 {:08X} +84 {:08X} +116 {} +112 {:08X}), frame {} | {}", obj, before,
                Rd32(base + obj + 92), Rd32(base + obj + 80), Rd32(base + obj + 84), Rd32(base + obj + 116),
                Rd32(base + obj + 112), Rd32(base + 0x82E3CD0C), globals());
  // (and every 10 s while it waits in state 0)
  if (log && obj && Rd32(base + obj + 92) == 0) {
    static uint32_t last = 0;
    const uint32_t f = Rd32(base + 0x82E3CD0C);
    if (f < last || f - last >= 600) {
      last = f;
      REXLOG_INFO("rumble manager {:08X}: waits in state 0, frame {} | {}", obj, f, globals());
    }
  }
}

REX_EXTERN(__imp__sub_828061E8);
REX_HOOK_RAW(sub_828061E8) {
  const uint32_t pair = ctx.r3.u32;
  // Test aid SVR2011_TEST_PAIR_NULL=<s>: once, that many seconds into a match, the update's pick comes out empty
  // (+8, +12, +16, +20 NULL) as in the rumble - with SVR2011_TEST_PAIR_OLD=1 the old way, which crashes
  static const int null_at = [] { const char* v = std::getenv("SVR2011_TEST_PAIR_NULL"); return v ? std::atoi(v) : -1; }();
  if (static bool done = false; null_at >= 0 && !done && pair && pair == t_update_pair && Rd32(base + pair + 20) &&
                                int32_t(Rd32(base + 0x82E3CD0C)) > null_at * 60) {
    done = true;
    for (const uint32_t off : kLooksAt) Wr32(base + pair + off, 0);
    REXLOG_INFO("match types: test - the update's pick of {:08X} emptied", Rd32(base + pair));
  }
  if (pair && (!Rd32(base + pair) || !Rd32(base + pair + 20))) {
    Wr32(base + pair + 656, 0);
    Wr32(base + pair + 660, 0);
    static int count = 0;
    if (++count <= 10 || count % 1000 == 0)
      REXLOG_INFO("match types: a character pair missing one ({:08X} / {:08X}) - skipped ({} times)",
                  Rd32(base + pair), Rd32(base + pair + 20), count);
    // (every one of kLooksAt, +20 too: with +16 added to the list the loop still stopped at three, so +20 was left
    // NULL and the update read through it - guest 0x1BC, 2.1.9 report 93af87, an RTWM run-in after the pin)
    if (const uint32_t self = Rd32(base + pair); self && pair == t_update_pair && !std::getenv("SVR2011_TEST_PAIR_OLD"))
      for (const uint32_t off : kLooksAt)
        if (!Rd32(base + pair + off)) Wr32(base + pair + off, self), t_stand_in = true;
    return;
  }
  __imp__sub_828061E8(ctx, base);
}

// The same object's update, sub_8280CFD0(pair): +0 a character, +20 the one
// it's set on (a CPU's opponent). With +20 NULL (an elimination left it so;
// fatal-4-way ELIMINATION) it reads past NULL further on (guest 0x1BC, the
// character's +444, PC repro): +20 becomes another character still in the
// match (state 0, another team) before it runs; with none, it's skipped.
namespace {
std::mutex g_targets_mutex;
std::map<uint32_t, uint32_t> g_targets;  // character -> its AI pair's +20, last update
}  // namespace
REX_EXTERN(__imp__sub_8280CFD0);
REX_HOOK_RAW(sub_8280CFD0) {
  const uint32_t pair = ctx.r3.u32;
  // Test aid SVR2011_TEST_PEOPLE_LOG=<s>: in any match, every <s> seconds the six people's state, team and entry
  // (SVR2011_TEST_SK_LOG's line - a ROYAL RUMBLE's entrants coming in, or not)
  if (static const int every = [] { const char* v = std::getenv("SVR2011_TEST_PEOPLE_LOG"); return v ? std::atoi(v) : 0; }();
      every > 0) {
    static std::atomic<int32_t> last{-1};
    const int32_t f = int32_t(Rd32(base + 0x82E3CD0C)), slot = f / (every * 60);
    if (f > 0 && last.exchange(slot) != slot)
      REXLOG_INFO("people at frame {}:{} | live +0 {:02X}", f, Characters(base), base[kLive]);
  }
  // (not at a match's start - there +20 is empty until the game sets it - and
  // only for a competitor: not the referee or the commentators, teams 30+)
  const uint32_t self = pair ? Rd32(base + pair) : 0;
  // (GAUNTLET ELIMINATOR: one alone in the ring while the next entrant walks
  // down - the game's own pick of an opponent found none and read past NULL
  // in the same place: until someone is at ringside, the update is skipped)
  const auto at_ringside = [&](uint32_t c) {
    uint32_t x, z;
    std::memcpy(&x, base + c + 288, 4), std::memcpy(&z, base + c + 296, 4);
    x = __builtin_bswap32(x), z = __builtin_bswap32(z);
    float fx, fz;
    std::memcpy(&fx, &x, 4), std::memcpy(&fz, &z, 4);
    return std::fabs(fx) < 58.0f && std::fabs(fz) < 58.0f;  // (the ramp starts at about z 60)
  };
  // Test aid SVR2011_TEST_NO_OTHER=<from s>,<to s>: in that part of a match nobody passes valid_other below (a rumble
  // where nobody else is in the ring and up)
  static const std::pair<int, int> no_other = [] {
    int a = -1, b = -1;
    if (const char* v = std::getenv("SVR2011_TEST_NO_OTHER")) std::sscanf(v, "%d,%d", &a, &b);
    return std::make_pair(a, b);
  }();
  const int32_t now_frame = int32_t(Rd32(base + 0x82E3CD0C));
  const auto valid_other = [&] {
    if (no_other.first >= 0 && now_frame >= no_other.first * 60 && now_frame < no_other.second * 60) return 0u;
    for (uint32_t i = 0; i < 6; ++i) {
      const uint32_t c = Rd32(base + kChars + i * 4);
      if (c && c != self && base[c + kState] == 0 && !base[c + kLost] && Rd32(base + c + kTeam) < 30 &&
          Rd32(base + c + kTeam) != Rd32(base + self + kTeam) && at_ringside(c))
        return c;
    }
    return 0u;
  };
  if (self && svr2011::GauntletEliminatorMatch() && Rd32(base + self + kTeam) < 30 && !valid_other()) {
    static int alone = 0;
    if (++alone <= 10 || alone % 1000 == 0)
      REXLOG_INFO("match types: a character with no opponent in the ring ({:08X}) - skipped ({} times)", self, alone);
    return;
  }
  // (B13, Android: a Road to WrestleMania gauntlet froze 1-2 moves after the
  // next entrant came in - reads of guest 0x1BC over and over, as here; the
  // story match's clock may start again with each entrant, and the guard only
  // ran after match frame 300. Now also a pair that had an opponent earlier
  // in this match - the start, where the game fills +20 itself, stays as it
  // was. SVR2011_TEST_PAIR_OLD=1 the old way.)
  static const bool old_way = std::getenv("SVR2011_TEST_PAIR_OLD") != nullptr;
  bool had = false;
  {
    static std::mutex m;
    static std::set<uint32_t> pairs;  // (pairs that have had an opponent this match)
    static uint32_t first = 0;        // (person 0: a new one, a new match)
    static uint32_t placed = 0;       // (a match placed since: a new match too - person 0 is often made at the same
                                      // place: a second backstage brawl kept the quit one's pairs, the guard found
                                      // nobody "at ringside" there and skipped the AI's set-up, which then read a
                                      // null target: crash, 21 Oct report. Not the clock: a gauntlet's restarts.)
    std::lock_guard lock(m);
    const uint32_t now_placed = svr2011::MatchPlacements();
    if (const uint32_t c = Rd32(base + kChars); c != first || now_placed != placed) first = c, placed = now_placed, pairs.clear();
    if (pair && Rd32(base + pair + 20)) pairs.insert(pair);
    had = pair && pairs.count(pair) && !old_way;
  }
  // Test aids (report d67769, a CPU pair held in motion 7140 after a Leg Snap): SVR2011_TEST_DROP_TARGET=<motion>[,..]
  // - a CPU whose motion is one of those gets its +20 emptied once per such motion (the stand-in below then fires
  // in the middle of the move); SVR2011_TEST_STANDIN_OFF=1 - the replacement below is not made (the game's own
  // way with an empty +20 - what the hook was made for: it may crash)
  static const std::vector<uint32_t> drop_on = [] {
    std::vector<uint32_t> v;
    if (const char* e = std::getenv("SVR2011_TEST_DROP_TARGET"))
      for (const char* p = e; *p;) {
        char* end = nullptr;
        const unsigned long n = std::strtoul(p, &end, 10);
        if (end == p) break;
        v.push_back(uint32_t(n));
        for (p = end; *p == ',' || *p == ' ';) ++p;
      }
    return v;
  }();
  static const bool standin_off = std::getenv("SVR2011_TEST_STANDIN_OFF") != nullptr;
  if (!drop_on.empty() && self && pair) {
    static std::mutex dm;
    static std::map<uint32_t, uint32_t> dropped;  // (character -> the motion its +20 was emptied in)
    std::lock_guard lock(dm);
    const uint32_t m = Rd32(base + self + 212);
    if (std::find(drop_on.begin(), drop_on.end(), m) == drop_on.end()) dropped.erase(self);
    else if (dropped[self] != m && Rd32(base + pair + 20)) {
      dropped[self] = m;
      REXLOG_INFO("match types: test - {:08X} in motion {}: its target {:08X} emptied", self, m, Rd32(base + pair + 20));
      Wr32(base + pair + 20, 0);
    }
  }
  // (+20 the character himself: the stand-in above - someone else as soon as there's one)
  if (const uint32_t on = Rd32(base + pair + 20); !standin_off && self && (!on || on == self) && Rd32(base + self + kTeam) < 30 &&
      (had || int32_t(Rd32(base + 0x82E3CD0C)) > 300)) {
    uint32_t other = valid_other();
    // (nobody in the ring and up - a ROYAL RUMBLE: skipping every update left a CPU standing for the last 12 minutes,
    // 3 Nov: the nearest one in the match (state 0: not waiting to come in, 1, nor thrown out, 4) on another team,
    // wherever he is - on the floor, on the ramp; nobody at all - the
    // character himself, the update runs and the game's own pick inside it may find someone. SVR2011_TEST_IDLE_OLD=1:
    // skipped as before)
    static const bool idle_old = std::getenv("SVR2011_TEST_IDLE_OLD") != nullptr;
    const char* how = "now";
    if (!other && !idle_old) {
      const auto RdF = [](const uint8_t* p) {
        uint32_t u;
        std::memcpy(&u, p, 4);
        u = __builtin_bswap32(u);
        float f;
        std::memcpy(&f, &u, 4);
        return f;
      };
      float best = 1e30f;
      for (uint32_t i = 0; i < 6; ++i) {
        const uint32_t c = Rd32(base + kChars + i * 4);
        if (!c || c == self || base[c + kState] != 0 || base[c + kLost] || Rd32(base + c + kTeam) >= 30 ||
            Rd32(base + c + kTeam) == Rd32(base + self + kTeam))
          continue;
        const float dx = RdF(base + c + 288) - RdF(base + self + 288), dz = RdF(base + c + 296) - RdF(base + self + 296);
        if (dx * dx + dz * dz < best) best = dx * dx + dz * dz, other = c, how = "the nearest";
      }
      if (!other) other = self, how = "himself";
    }
    static int count = 0;
    if (++count <= 10 || count % 1000 == 0)
      REXLOG_INFO("match types: a character's opponent was gone ({:08X}) - {} ({} times)", self,
                  other ? fmt::format("{} {:08X}", how, other) : std::string("skipped"), count);
    if (!other) return;
    Wr32(base + pair + 20, other);
  }
  t_update_pair = pair, t_stand_in = false;
  if (self) svr2011::MatchRecordAiUpdate(self);  // (match.json: a "CPU" none ran for is no AI)
  __imp__sub_8280CFD0(ctx, base);
  t_update_pair = 0;
  if (t_stand_in) {
    static int count = 0;
    if (++count <= 10 || count % 1000 == 0)
      REXLOG_INFO("match types: a CPU's update found nobody to look at ({:08X}) - itself until there's someone ({} times)",
                  self, count);
    t_stand_in = false;
  }
  if (self) {  // (research aid: the stuck-wrestler log's AI target - match_types.h AiTargetOf)
    std::lock_guard lock(g_targets_mutex);
    g_targets[self] = Rd32(base + pair + 20);
  }
}

// The AI pair's set-up, sub_827FB798(pair) (from the update above and sub_827F0C20): +0 the character, whose +2224
// is the one he's set on. It reads +2224 twice and, when it's 0, clears the pair's +4..+20 and leaves; past that it
// reads it a third time and goes through it. 2.2.6 report 8a93e6 (a 4-person cell match, 11 minutes in, after "a
// character's opponent was gone" 2000 times): the third read found 0 - guest 0x8AC, lr 827FB7A0 - so +2224 was
// cleared in between, most likely on another thread. Potential guard: with +2224 0 (or no character) as it starts,
// the game's own way out here - the pair cleared, nothing run. It shortens the window; it can't close a race.
// 2.2.9 report 6ce2b1 had the same crash twice on one phone (a 6-man cell, a 4-man match), the guard having run for that pair just before: so the
// third read itself is caught too (AiPairTarget_827FB830, svr2011_config.toml): where it finds 0, the one the first read put at the pair's +20.
namespace {
std::atomic<uint8_t*> g_pair_base{nullptr};
}
void AiPairTarget_827FB830(PPCRegister& target, PPCRegister& pair) {  // (r10 = the character's +2224; r31 the pair)
  if (target.u32) return;
  uint8_t* base = g_pair_base.load(std::memory_order_acquire);
  if (!base) return;
  target.u64 = Rd32(base + pair.u32 + 20);
  static std::atomic<int> n{0};
  if (const int k = ++n; k <= 5 || k % 1000 == 0)
    REXLOG_INFO("match types: an AI pair's set-up lost the one it is set on half-way ({:08X}) - goes on with {:08X} ({} times)", pair.u32, target.u32, k);
}
REX_EXTERN(__imp__sub_827FB798);
REX_HOOK_RAW(sub_827FB798) {
  g_pair_base.store(base, std::memory_order_release);
  const uint32_t pair = ctx.r3.u32;
  const uint32_t c = pair ? Rd32(base + pair) : 0;
  if (pair && (!c || !Rd32(base + c + 2224))) {
    for (uint32_t off = 4; off <= 20; off += 4) Wr32(base + pair + off, 0);
    static std::atomic<int> n{0};
    if (const int k = ++n; k <= 5 || k % 1000 == 0)
      REXLOG_INFO("match types: an AI pair's set-up with nobody set on ({:08X}, character {:08X}) - cleared, as the "
                  "game does ({} times)", pair, c, k);
    return;
  }
  __imp__sub_827FB798(ctx, base);
}

namespace svr2011 {
uint32_t AiTargetOf(uint32_t character) {
  std::lock_guard lock(g_targets_mutex);
  const auto it = g_targets.find(character);
  return it == g_targets.end() ? 0 : it->second;
}
}  // namespace svr2011
