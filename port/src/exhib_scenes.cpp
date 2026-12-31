// Story Designer scenes around an exhibition match (docs/CUTSCENE_PORTING.md 11) - stage 1, the probe.
//
// Everything here is behind the test variable SVR2011_TEST_EXHIB_SCENE. Without it each hook calls the game's own
// function at once and nothing else runs.
//
// SVR2011_TEST_EXHIB_SCENE=log - log only, what the game does by itself when a story plays (Story Designer -> LIST ->
// PLAY): the story player's states (sub_822FCE50, +72; +64 its kind, +40 the play object), the tasks it makes
// (sub_822FC5E0(task, kind, .., ..): kind 29 seen in its state 4) and their end, the play object's making
// (sub_8262B270 / sub_8262B2E0) and freeing (sub_8262B078, sub_822FC588), the one-scene builder sub_82761198 and its
// caller sub_82761530 (no caller found in the code: is it reached at all?), a moment added (sub_8262A6A0), and
// sub_8271B310(n) (called with 7 at the player's end, sub_822FB9F8). The match's own lines ("match starts", the
// result) come from menu_hooks.cpp / match_record.cpp as ever.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/runtime.h>
#include <rex/memory.h>
#include <rex/cvar.h>

#include "generated/default/svr2011_init.h"
#include "exhib_story.h"
#include "menu_hooks.h"
#include "match_types.h"
#include "backstage_access.h"
#include "graphics_page.h"
#include "big_roster.h"

namespace {

constexpr uint32_t kPlayer = 0x82EC4C84;  // -> the story being played (cutscene_mods.cpp): +3048 its moments, +3052 how many

uint32_t Rd32(const uint8_t* base, uint32_t a) {
  const uint8_t* p = base + a;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
uint16_t Rd16(const uint8_t* base, uint32_t a) { return uint16_t(base[a] << 8 | base[a + 1]); }

// The variable's values: log (only watch), 1-3 a scene before an exhibition one on one, the three differing only in what is
// put back at the story's end - 1 exhib_story.cpp's ExhibPutBack (the plain values of the launch block's parts and the match's
// bytes, pointers only named; one differing: not on into the match), 2 the whole launch block (23,824 bytes) and the mode
// number, 3 nothing (to see what the runner leaves).
enum class Mode { kOff, kLog, kTry1, kTry2, kTry3 };
Mode TestMode() {
  static const Mode m = [] {
    const char* v = std::getenv("SVR2011_TEST_EXHIB_SCENE");
    if (!v || !*v) return Mode::kOff;
    if (std::strcmp(v, "log") == 0) return Mode::kLog;
    if (std::strcmp(v, "1") == 0) return Mode::kTry1;
    if (std::strcmp(v, "2") == 0) return Mode::kTry2;
    if (std::strcmp(v, "3") == 0) return Mode::kTry3;
    return Mode::kOff;
  }();
  return m;
}
bool Active() { return TestMode() != Mode::kOff; }
bool Tests() { return TestMode() == Mode::kTry1 || TestMode() == Mode::kTry2 || TestMode() == Mode::kTry3; }
int SettingRate();  // (below: the player's setting, 0 until its row is shown)
// A scene can be tried: a test value, or the player's setting above 0 - which then acts as value 1 (exhib_story's put back). Once one is
// wanted, on or on its way back, it goes on by that alone (InFlight): a setting turned OFF in the middle never leaves its put back or the
// net undone (Cutscene chat, 29 Dec).
bool InFlight();  // (below, with g_scene)
bool Trying() { return Tests() || InFlight() || SettingRate() > 0; }
Mode TryMode() { return Tests() ? TestMode() : Mode::kTry1; }
// (a budget of lines: some of these run often - 400 in a run)
std::atomic<int> g_lines{0};
bool Logging() { return Active() && g_lines.fetch_add(1) < 400; }

// The play object, as far as it is known: its moments and their numbers.
std::string PlayText(const uint8_t* base) {
  const uint32_t play = Rd32(base, kPlayer);
  if (play < 0x40000000u || play >= 0xC0000000u) return play ? "play object at an odd address" : "no play object";
  const uint32_t moments = Rd32(base, play + 3048), count = Rd32(base, play + 3052);
  std::string s = "play object " + std::to_string(play) + ", " + std::to_string(count) + " moment(s)";
  if (moments >= 0x40000000u && moments < 0xC0000000u && !(moments & 3) && count && count < 600)
    for (uint32_t i = 0; i < count && i < 6; ++i) s += " [" + std::to_string(Rd16(base, moments + i * 4056 + 8)) + "]";  // (+8 the body: its scene first)
  return s;
}

std::mutex g_mutex;
std::map<uint32_t, uint32_t> g_states;  // (story player object -> its last state)
std::string OurMomentNow(const uint8_t* base);  // (below: our moment's scene / people while our scene is on, else "")

}  // namespace

// The story player's state machine (its state at +72).
REX_EXTERN(__imp__sub_822FCE50);
REX_HOOK_RAW(sub_822FCE50) {
  if (!Active()) {
    __imp__sub_822FCE50(ctx, base);
    return;
  }
  const uint32_t self = ctx.r3.u32, lr = uint32_t(ctx.lr);
  const uint32_t before = Rd32(base, self + 72);
  __imp__sub_822FCE50(ctx, base);
  const uint32_t after = Rd32(base, self + 72);
  std::lock_guard lock(g_mutex);
  auto [it, fresh] = g_states.try_emplace(self, ~0u);
  if ((fresh || after != before || it->second != after) && Logging()) {
    REXLOG_INFO("[svr2011] exhib scenes: test - story player {:08X} state {} -> {} (kind +64 {}, +68 {}, play +40 {:08X}, task +60 {:08X}; "
                "lr {:08X}) - {}{}", self, before, after, Rd32(base, self + 64), Rd32(base, self + 68), Rd32(base, self + 40),
                Rd32(base, self + 60), lr, PlayText(base), OurMomentNow(base));
    it->second = after;
  }
}

// A task made (kind in r4; the story player's state 4 makes kind 29).
REX_EXTERN(__imp__sub_822FC5E0);
REX_HOOK_RAW(sub_822FC5E0) {
  const uint32_t self = ctx.r3.u32, kind = ctx.r4.u32, a5 = ctx.r5.u32, a6 = ctx.r6.u32, lr = uint32_t(ctx.lr);
  __imp__sub_822FC5E0(ctx, base);
  if (Logging())
    REXLOG_INFO("[svr2011] exhib scenes: test - task {:08X} made, kind {} ({:08X}, {}; lr {:08X})", self, kind, a5, a6, lr);
}

// The play object freed (sub_822FC588) and deleted (sub_8262B078).
REX_EXTERN(__imp__sub_822FC588);
REX_HOOK_RAW(sub_822FC588) {
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_822FC588({:08X}) (lr {:08X}) - {}", ctx.r3.u32, uint32_t(ctx.lr), PlayText(base));
  __imp__sub_822FC588(ctx, base);
}
REX_EXTERN(__imp__sub_8262B078);
REX_HOOK_RAW(sub_8262B078) {
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - play object deleted ({:08X}; lr {:08X}) - {}", ctx.r3.u32, uint32_t(ctx.lr), PlayText(base));
  __imp__sub_8262B078(ctx, base);
}

// The play object made: for a story (sub_8262B270) or the other way (sub_8262B2E0, the story player's +64 == 1).
REX_EXTERN(__imp__sub_8262B270);
REX_HOOK_RAW(sub_8262B270) {
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_8262B270(ctx, base);
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - play object made (sub_8262B270 -> {:08X}; lr {:08X}) - {}", ctx.r3.u32, lr, PlayText(base));
}
REX_EXTERN(__imp__sub_8262B2E0);
REX_HOOK_RAW(sub_8262B2E0) {
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_8262B2E0(ctx, base);
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - play object made (sub_8262B2E0 -> {:08X}; lr {:08X}) - {}", ctx.r3.u32, lr, PlayText(base));
}

// The one-scene builder and its caller: reached at all?
REX_EXTERN(__imp__sub_82761198);
REX_HOOK_RAW(sub_82761198) {
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_82761198 (the one-scene builder) entered ({:08X}; lr {:08X})", ctx.r3.u32, uint32_t(ctx.lr));
  __imp__sub_82761198(ctx, base);
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_82761198 done -> {} - {}", ctx.r3.u32, PlayText(base));
}
REX_EXTERN(__imp__sub_82761530);
REX_HOOK_RAW(sub_82761530) {
  static std::atomic<int> told{0};
  if (Active() && told.fetch_add(1) < 20 && Logging())
    REXLOG_INFO("[svr2011] exhib scenes: test - sub_82761530 entered ({:08X}; lr {:08X})", ctx.r3.u32, uint32_t(ctx.lr));
  __imp__sub_82761530(ctx, base);
}

// ---- the tries (SVR2011_TEST_EXHIB_SCENE=1 / 2 / 3): scene 4107 before an exhibition one on one
//
// The way (CUTSCENE_PORTING.md 12, read): the menus' show ends in sub_82250340, which leaves the factory 0x820059DC at the mode
// object's +8 for every ordinary way on. Taken there - an offline match committed and coming, two people, the gates - the launch
// block gets a built-in story (+76 = 100, +80 = FFFF the start, +108 = 0 a start) and the factory becomes the story runner's
// (0x820059E0). The runner then takes OUR header and one moment (sub_8262A1E8 / sub_8262A6A0, our own guest memory, r4, r5 = 1),
// plays the scene as a show of its own, and at its end (sub_822FD0B0 in with +72 == 2, out with +68 == 9) goes on to 0x820059DC by
// itself. There what the value says is put back, the scene's teardown runs the match's load work (menu_hooks.cpp), and the clean-up builds the
// match from the setup. Anything missing (memory, the scene, a person): no scene, the match as ever.
REX_EXTERN(sub_825740C8);  // (-> the match screen object: +10416 the game's mode number)
namespace svr2011::hctp {
bool HctpRoomLoaded();
}
namespace svr2011 {
bool ExhibSceneOn();           // (scene_glare.cpp asks: a scene of ours is under way)
bool TakeOfflineMatchNow();    // (menu_hooks.cpp: the teardown just before this show's end was an offline match's - once)
uint32_t MatchCommits();       // (menu_hooks.cpp: how many commits so far)
bool ExhibSceneAtSetUp(PPCContext& ctx, uint8_t* base);  // (extra_universe.cpp's sub_825AAE08: this match gets a scene of ours - draw none)
bool ExhibUniverseSceneFilled();                              // (extra_universe.cpp: the last set-up's pickers filled a slot)
void ExhibScenesLeft(const char* way);  // (the net, below: menu_hooks.cpp calls it too)
void ExhibScenesRestart();             // (slobber_anywhere.cpp's sub_82197C98: a line only)
void ExhibScenesNote(const char* way);  // (menu_hooks.cpp: the menus coming up, a commit - a line only)
uint32_t ScriptMenuSelects(uint32_t* group, uint32_t* row);  // (menu_hooks.cpp: how many menu selects so far)
bool ExhibScenesWayBack();                                    // (slobber_anywhere.cpp's sub_82165290: ours to answer?)
void ExhibScenesAnswer(PPCContext& ctx, uint8_t* base);       // (... after the original: 2)
bool ExhibScenesFreshHolder(PPCContext& ctx, uint8_t* base);  // (its sub_82197C98: a fresh match holder in the restart's place)
void ExhibScenesAfterMatch(PPCContext& ctx, uint8_t* base);   // (its sub_82165290, the last word: a scene after this match?)
uint32_t ConsoleMemoryFree();
void ExhibSceneSeen(uint32_t* page, bool* pressed);  // (exhib_story.cpp: the page the scene was last on, a press on any pad in it)
void ExhibScenesPersonBlock(PPCContext& ctx);  // (match_types.cpp's sub_828B5E28: a created superstar of our story)
}
namespace {
constexpr uint32_t kLaunchPtr = 0x82E3DDFC, kLaunchSize = 23824;
constexpr uint32_t kModePtr = 0x82E35464, kShowFactory = 0x820059DC, kRunnerFactory = 0x820059E0;
constexpr uint32_t kMatchScreen = 0x82EDEB48, kSlots = 432, kSlotSize = 2116, kNoPick = 51200, kScreenArena = 244;
constexpr int kProofScene = 4107;
// Test aid SVR2011_TEST_EXHIB_SCENES=4107,4111,... : the scene a test value takes, one number a match in turn (round), through ExhibFind
// in the place of 4107 - to aim pictures at a scene. Unset or nothing readable: 4107.
size_t g_test_scene_index = 0;
int TestScene() {
  static const std::vector<int> list = [] {
    std::vector<int> v;
    if (const char* e = std::getenv("SVR2011_TEST_EXHIB_SCENES"))
      for (const char* p = e; *p;) {
        char* end = nullptr;
        const long n = std::strtol(p, &end, 10);
        if (end == p) { ++p; continue; }
        if (n >= 4000 && n <= 5999) v.push_back(int(n));
        p = end;
      }
    return v;
  }();
  return list.empty() ? kProofScene : list[g_test_scene_index % list.size()];
}

bool Guest(uint32_t a) { return a >= 0x40000000u && a < 0xC0000000u; }
// (our own memory: SystemHeapAlloc gives a low address, which Guest() turns away - ex1f38c's "people 0" was that, Cutscene chat 29 Dec)
bool Readable(uint32_t a) { return a >= 0x10000u && a < 0xC0000000u; }
void Wr32(uint8_t* base, uint32_t a, uint32_t v) {
  base[a] = uint8_t(v >> 24), base[a + 1] = uint8_t(v >> 16), base[a + 2] = uint8_t(v >> 8), base[a + 3] = uint8_t(v);
}
void Wr16(uint8_t* base, uint32_t a, uint32_t v) { base[a] = uint8_t(v >> 8), base[a + 1] = uint8_t(v); }

constexpr uint32_t kUniverseG = 0x82EC4B50, kScenario = 0x82EC4B54, kUniverseFlag = 128 + 5556, kOfflineWord = 0x82E3CD00, kHolderWord = 0x82E3CCF8;
struct GWords {
  uint32_t g = 0, w20 = 0, w24 = 0, w28 = 0;
};
GWords ReadG(const uint8_t* base) {
  GWords w;
  w.g = Rd32(base, kUniverseG);
  if (Guest(w.g)) w.w20 = Rd32(base, w.g + 20), w.w24 = Rd32(base, w.g + 24), w.w28 = Rd32(base, w.g + 28);
  return w;
}
struct Scene {
  bool on = false;                 // a story of ours is running (from the take until its end)
  uint32_t header = 0, moment = 0;  // our guest memory (once)
  std::vector<uint8_t> launch;     // the launch block as it was at the take
  uint32_t mode_number = 0;        // the mode number then
  uint32_t screen = 0;             // the match screen object it was read from
  bool header_given = false, moment_given = false;
  svr2011::ExhibKept kept;         // (try 1: exhib_story.cpp's keep, compare, put back)
  uint32_t universe_flag = 0;      // the mode block's +5556 at the take (off while our scene runs)
  uint32_t saved_flag = 0;         // its saved copy +5560 then (the menus' destructor sub_8243C240 copies the flag there)
  uint32_t scenario = 0;           // *0x82EC4B54, the Universe scenario object, then
  GWords g;                        // G's +20 / +24 / +28 at the take
  bool at_end = false;             // inside the runner's end (step 2) with our scene: its normal course, PutBack does the work
  uint32_t selects = 0;            // the menus' select count at the take (a story the player starts takes selects: never ours)
  bool wanted = false;             // the gates passed at the menus' show end: taken in the match holder's first state (sub_82198048)
  svr2011::ExhibPerson want_a, want_b;
  uint16_t want_arena = 0;
  svr2011::ExhibScene want_scene;
  uint32_t cd00 = 0;               // 0x82E3CD00 at the take (the offline commit's 1)
  // A scene after the match (CUTSCENE_PORTING.md "After a match"): planned before the match, by the same gates, for that commit only.
  bool after = false;              // the scene wanted or on is one after the match: its end always goes to the menus
                                   // (stays true after it until the next scene before a match: only asked with a scene wanted or on)
  uint32_t plan_commit = ~0u;      // the commit it is planned for, ~0: none
  svr2011::ExhibScene plan;
  uint32_t over = 0;               // the match's result as the game had it before clearing it (live +288), 0: none seen
  uint8_t won = 0xFF, lost = 0xFF;  // ... and its winner's and loser's slots (+9968 / +9969)
  int way_back = 0;                // after PutBack: 1 sub_82165290 to answer 2 (the match), 2 sub_82197C98 to make a fresh match holder
} g_scene;
bool InFlight() { return g_scene.on || g_scene.wanted || g_scene.way_back != 0; }

uint32_t MatchScreen(PPCContext& ctx, uint8_t* base) {
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u64 - 1024;
  sub_825740C8(c, base);
  return c.r3.u32;
}

// The two people of the committed match (the match screen's slots: +8 = id x 100 + (attire - 1) x 10 + 2, 51200 none). false: not a
// pair the rule is for (below).
// (Slots 0 and 1 are the two; a pick in slots 2-5 - a manager or ringside person the set-up put in, exlog 29 Dec: person 2 id 265 - only when
// the rule itself is for two: sub_828B4AC8(rule) = signed 16-bit at [0x82EDE954] + rule x 100. Rule 0 is taken with its two whatever the
// count says (the table is filled at run time, not checked yet): the log line tells the count.)
bool TwoPeople(uint8_t* base, svr2011::ExhibPerson* a, svr2011::ExhibPerson* b, uint16_t* arena) {
  const uint32_t match = Rd32(base, kMatchScreen);
  if (!Guest(match)) return false;
  uint32_t picks[6];
  for (uint32_t i = 0; i < 6; ++i) picks[i] = Rd32(base, match + kSlots + i * kSlotSize + 8);
  const uint32_t rule = Rd32(base, match + 8);
  const uint32_t table = Rd32(base, 0x82EDE954);
  const int count = Guest(table) && rule < 200 ? int(int16_t(Rd16(base, table + rule * 100))) : -1;
  bool extra = false;
  for (uint32_t i = 2; i < 6; ++i) extra |= picks[i] != kNoPick;
  const bool two = picks[0] != kNoPick && picks[1] != kNoPick && picks[0] / 100 < 512 && picks[1] / 100 < 512;
  const bool ok = two && (!extra || count == 2 || rule == 0);
  if (Logging())
    REXLOG_INFO("[svr2011] exhib scenes: test - people: rule {}, its count {}, picks {} {} {} {} {} {} - {}", rule, count, picks[0], picks[1], picks[2],
                picks[3], picks[4], picks[5], ok ? "two" : "not two");
  if (!ok) return false;
  for (int k = 0; k < 2; ++k) {
    svr2011::ExhibPerson& p = k ? *b : *a;
    // (a created superstar, id < 50 (sub_828B6CB0): the story runner (sub_822FDCD8) makes his pick of the cast's +2 and +3 by sub_828B72B8 =
    // who x 100 + (+2) x 10 + (+3) - the match screen's own pick when +3 is its last digit. A stock superstar: +3 -1, his attire by
    // sub_828B72E0 from +2 alone.)
    p.who = uint16_t(picks[k] / 100), p.attire = uint8_t(picks[k] % 100 / 10), p.slot = p.who < 50 ? int8_t(picks[k] % 10) : int8_t(-1);
  }
  *arena = uint16_t(Rd32(base, match + kScreenArena));
  return true;
}

// A superstar's gender as mystery_opponent.cpp reads it: 0 a man, 1 a woman, -1 unknown (the roster record's +208; a created one's in
// the save, 0x82E407B4 + 0x13F9C + id x 1724 + 208).
int GenderOf(const uint8_t* base, uint32_t id) {
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260, kOwnId = 32, kGender = 208;
  if (id < 50) {
    const uint32_t save = Rd32(base, 0x82E407B4);
    return Guest(save) ? base[save + 0x13F9C + id * 1724 + kGender] : -1;
  }
  if (id >= 1000) return -1;
  const uint32_t index = svr2011::RosterIndex(base, id);
  if (index >= 1000) return -1;
  const uint32_t rec = svr2011::RosterEntry(kRecords, kRecordSize, index);
  return Rd16(base, rec + kOwnId) == id ? base[rec + kGender] : -1;
}

// Is this the place for a scene: a committed offline one on one, nothing that keeps a third person or a room. Every check is asked
// and all the answers go into one log line ("gates: ..."), then the ones further on that can be read without acting (the people, a
// created superstar, the scene in the pool, our guest memory, the factory).
//
// Universe against exhibition, from two sides that must agree (a disagreement: no scene):
// - the main menu's last choice (menu_hooks.cpp MainMenuRow: 0 PLAY, 1 UNIVERSE);
// - the game's own: the mode block's +5556 (launch +128 +5556) is the select mode, set after a plain exhibition too (ex1m38, 29 Dec);
//   with it on, G+28 (G = *0x82EC4B50) tells: the select screen's set-up sub_8245B948 writes 1 for PLAY, 0 for a match from the
//   Universe list (sub_825B3A40 builds its card; sub_8245AF28 the hub's other way writes 0 too). Its next writer is sub_825B2D78, the
//   Universe show's destructor after the match: still right at the show's end. +5556 off: no Universe match on the game's side.
//
// SVR2011_TEST_EXHIB_FORCE=1 (tests only, never for players): a no of the gates is let through, so the scene itself is tried in the same
// run - never online, never in an HCTP / SYM room, never in a story (mode number 8 / 9: its progress), never a second scene for one match (that would come round again), and nothing it can't
// do without (no launch block, not two people, the scene not in the pool, no guest memory).
uint32_t g_used_commit = ~0u;  // (the commit a scene was taken for: once a match - the same function sees its show end too)
bool Forced() {
  static const bool on = [] {
    const char* v = std::getenv("SVR2011_TEST_EXHIB_FORCE");
    return v && std::strcmp(v, "1") == 0;
  }();
  return on;
}
bool Gates(PPCContext& ctx, uint8_t* base, bool offline_match, uint32_t commit, const char** why) {
  const uint32_t launch = Rd32(base, kLaunchPtr);
  const bool has_launch = Guest(launch);
  const bool used = commit == g_used_commit;
  const uint32_t screen = MatchScreen(ctx, base);
  const uint32_t number = Guest(screen) ? Rd32(base, screen + 10416) : 0;
  const bool story = number == 8 || number == 9;
  const uint32_t session = has_launch ? Rd32(base, launch + 8696) : 0;
  const uint32_t flag = has_launch ? Rd32(base, launch + kUniverseFlag) : 0;
  const GWords g = ReadG(base);
  const uint32_t row = svr2011::MainMenuRow();
  // (each side: 1 exhibition, 2 Universe, 0 not known)
  const int menu_side = row == 0 ? 1 : row == 1 ? 2 : 0;
  const int game_side = !flag ? 1 : !Guest(g.g) ? 0 : g.w28 == 1 ? 1 : g.w28 == 0 ? 2 : 0;
  const bool exhibition = menu_side == 1 && game_side == 1;
  const char* universe = exhibition ? "exhibition" : menu_side == 2 && game_side == 2 ? "a WWE Universe match" : "menu and game disagree";
  const bool room = svr2011::hctp::HctpRoomLoaded();
  const bool access = svr2011::BackstageAccessOn();
  const bool own_rule = svr2011::SlobberKnockerMatch() || svr2011::SpecialRefereeMatch() || svr2011::NoAlliesMatch();
  // (the first no, in the old order: the reason given)
  *why = !has_launch ? "no launch block"
       : !offline_match ? "no offline match committed"
       : used ? "this match had its scene"
       : story ? "Story Designer (mode number 8 / 9)"
       : session ? "online"
       : !exhibition ? universe
       : room ? "an HCTP / SYM room"
       : access ? "backstage access"
       : own_rule ? "a rule of its own"
       : "";
  const bool pass = !**why;
  // (every no, by name: what a force lets through)
  std::string noes;
  for (const auto& [no, name] : {std::pair{!offline_match, "offline match"}, {!exhibition, "universe"},
                                 {access, "backstage access"}, {own_rule, "rule of its own"}})
    if (no) noes += noes.empty() ? name : std::string(", ") + name;
  // (forced: only what is safe to let through; never online, a room, a story (its progress), a second scene, or no launch block)
  const bool forced = !pass && Forced() && has_launch && !used && !story && !session && !room;
  if (Logging())
    REXLOG_INFO("[svr2011] exhib scenes: test - gates: launch block {}, offline match {}, commit {}, mode number {}{}, online {}, universe: menu "
                "row {} / +5556 {} / G {:08X} +20 {} +24 {} +28 {} -> {}, room {}, backstage access {}, rule of its own {} - {}{}",
                has_launch ? "yes" : "NO", offline_match ? "yes" : "NO", used ? "ALREADY USED" : "new", number, story ? " (STORY)" : "",
                session ? "YES" : "no", int32_t(row), flag, g.g, g.w20, g.w24, g.w28, universe, room ? "YES" : "no", access ? "YES" : "no",
                own_rule ? "YES" : "no", pass ? "all pass" : *why,
                forced ? " - FORCED on (SVR2011_TEST_EXHIB_FORCE), past: " + noes : std::string());
  return pass || forced;
}

// A moment as the log tells it (ex1f38c, 29 Dec: ours read "the first number 0, people 0" at the hand-out - lost after the build, or never
// built?): its address, type, the body's scene, arena, people count and the first two cast records (who, attire, the script's person).
std::string MomentText(const uint8_t* base, uint32_t m) {
  if (!Readable(m)) return "no moment";
  const uint32_t body = m + 8;
  return fmt::format("at {:08X}, type {}, scene {}, arena {}, people {}, cast {} (attire {}, plays {}) / {} (attire {}, plays {})", m, Rd32(base, m),
                     Rd16(base, body), Rd16(base, body + 2), base[body + 5], Rd16(base, body + 16), base[body + 18], base[body + 20],
                     Rd16(base, body + 24), base[body + 26], base[body + 28]);
}

std::string OurMomentNow(const uint8_t* base) {
  if (!Trying() || !g_scene.on || !Readable(g_scene.moment)) return "";
  return fmt::format("; our moment: scene {}, people {}", Rd16(base, g_scene.moment + 8), base[g_scene.moment + 13]);
}

// One roll of the player's setting (a test value: always).
bool RollSetting() {
  static std::mt19937 rng{std::random_device{}()};
  return Tests() || int(rng() % 100) < SettingRate();
}

// Two people the setting gives a scene: two men, no created superstar (his pick's last digit is in the cast's +3, TwoPeople; the pool was
// measured with men). Unknown counts as not a man. The test values take everybody.
const char* PeopleNo(uint8_t* base, const svr2011::ExhibPerson& a, const svr2011::ExhibPerson& b) {
  if (Tests()) return "";
  if (a.who < 50 || b.who < 50) return "a created superstar";
  if (GenderOf(base, a.who) != 0 || GenderOf(base, b.who) != 0) return "not two men (women and mixed pairs: test values only so far)";
  return "";
}

// One scene a match (Main, 30 Dec). With WWE Universe on, an exhibition's set-up (sub_825AAE08) draws one of Universe's own scenes about one
// time in four, and that is BEFORE the take below: sub_82736020 copies the picks into the match (sub_828B9D90), calls the set-ups (its ten
// callbacks at +14344, sub_825AB120 one of them), then commits (sub_828BC5E8) [C asm; x_c1's log: set-up .471, take .136 of the next second].
// So the setting's roll is made there, for the commit about to come, and the take goes by it. A set-up that never ran (Universe off): the take
// rolls itself.
struct SetUpRoll {
  uint32_t commit = ~0u;  // the commit it was made for
  bool rolled = false, scene = false;
} g_set_up;

// The player's setting picks scenes after a match too (half of its scenes), since 30 Dec. SVR2011_TEST_EXHIB_SCENES names one: 4151, 4156, ...
// Universe draws nothing for such a match either, before or after it: ExhibSceneAtSetUp says yes to both kinds, and that skips the whole draw.
constexpr bool kSettingAfter = true;

// The endings (the match's result, live +288) a player's scene after a match may follow: only those seen in the game with a scene after them
// (Main, 30 Dec). 1 = a pin (x_b1's log: count 3), 2 = a knockout (TEST_LOSE: "BY WAY OF KO"; a1, a2, a4). All others get no scene: count-out,
// disqualification, submission (4) and what else there is weren't seen; a quit (13) and a draw have no winner's scene at all. A test value
// goes past this (that is how an ending gets seen).
bool SeenEnding(uint32_t result) { return result == 1 || result == 2; }

// The take, right after the menus' show has ended with the ordinary way on. The checks after the gates are all read (and logged) before
// anything is changed; the first one that fails ends it.
void Take(PPCContext& ctx, uint8_t* base, uint32_t factory_obj, bool offline_match) {
  const char* why = "";
  const bool gates = Gates(ctx, base, offline_match, svr2011::MatchCommits(), &why);
  svr2011::ExhibPerson a, b;
  uint16_t arena = 0;
  const bool two = TwoPeople(base, &a, &b, &arena);  // (logs its own line: rule, count, picks)
  const bool created = two && (a.who < 50 || b.who < 50);
  const char* people = two ? PeopleNo(base, a, b) : "";
  const bool set_up = g_set_up.commit == svr2011::MatchCommits();  // (this match's set-up ran with the setting on: its roll)
  // (the net: Universe's set-up took a scene for this match all the same)
  const bool universe_scene = set_up && svr2011::ExhibUniverseSceneFilled();
  // (a test: the proof scene 4107 every time; the player's setting: one roll of its rate a match, then one from the pool)
  static std::mt19937 rng{std::random_device{}()};
  const bool rolled = set_up ? g_set_up.rolled : RollSetting();
  const svr2011::ExhibScene scene = Tests() ? svr2011::ExhibFind(TestScene(), false)
                                    : svr2011::ExhibPick(kSettingAfter && (rng() & 1), false, uint32_t(rng()));
  const bool memory_ready = g_scene.header && g_scene.moment;
  const uint32_t factory = Guest(factory_obj) ? Rd32(base, factory_obj) : 0;
  const char* after = !rolled ? "not this match (the setting's roll)" : !two ? "not two people" : *people ? people
                    : universe_scene ? "WWE Universe's own set-up took one for this match" : !scene.number ? "the scene not in the pool" : "";
  if (Logging())
    REXLOG_INFO("[svr2011] exhib scenes: test - further on: people {} ({} attire {} / {} attire {}, arena {}), created superstar {}, scene {} {}, "
                "guest memory {}, factory {:08X} - {}", two ? "two" : "NOT TWO", a.who, int(a.attire), b.who, int(b.attire), arena,
                created ? "YES" : "no", Tests() ? TestScene() : scene.number, scene.number ? "in the pool" : "NOT IN THE POOL", memory_ready ? "ready" : "to be made",
                factory, !*after ? (gates ? "a scene" : "no scene (gates)") : after);
  if (!gates) {
    if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - no scene: {}", why);
    return;
  }
  if (*after) {
    if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - no scene: {}{}", after, created ? fmt::format(" ({} / {})", a.who, b.who) : "");
    return;
  }
  // (the menus' holder is still up here (0x82E3CCF8 == 6, ex1f38c; a Story Designer PLAY starts its runner with 1, sdref38c): the scene is
  // only wanted now and taken in the match holder's first state, sub_82198048 - Cutscene chat's a), 29 Dec. Nothing is changed here.)
  ++g_test_scene_index;  // (SVR2011_TEST_EXHIB_SCENES: the next number for the next match)
  if (scene.after) {  // (one scene a match: this one gets none before it)
    g_used_commit = g_scene.plan_commit = svr2011::MatchCommits();
    g_scene.plan = scene, g_scene.over = 0, g_scene.won = g_scene.lost = 0xFF;
    REXLOG_INFO("[svr2011] exhib scenes: test - scene {} planned for after this match (commit {})", scene.number, g_scene.plan_commit);
    return;
  }
  g_scene.after = false;
  g_scene.wanted = true, g_scene.want_a = a, g_scene.want_b = b, g_scene.want_arena = arena, g_scene.want_scene = scene;
  g_used_commit = svr2011::MatchCommits();  // (once a match: the gates are not asked again for it)
  REXLOG_INFO("[svr2011] exhib scenes: test - scene {} wanted for the match: {} (attire {}) and {} (attire {}), arena {} - taken in the match "
              "holder's first state (sub_82198048); 0x82E3CCF8 {:08X} now; {} MB free", scene.number, a.who, int(a.attire), b.who, int(b.attire), arena,
              Rd32(base, 0x82E3CCF8), svr2011::ConsoleMemoryFree());
}

// Our own guest memory for the header and the moment, made once.
bool OurMemory() {
  if (!g_scene.header) {
    auto* memory = rex::Runtime::instance()->memory();
    g_scene.header = memory->SystemHeapAlloc(svr2011::kExhibHeaderSize);
    g_scene.moment = memory->SystemHeapAlloc(svr2011::kExhibMomentSize);
  }
  return g_scene.header && g_scene.moment;
}

// The take, in the match holder's first state (sub_82198048, after it: 0x82E3CCF8 == 1 and the show factory 0x820031A0 stored at the mode
// object's +8 - Cutscene chat's b)). The runner's step 16 (sub_822FD560) tears down what that state built; it tests each pointer for 0.
void TakeNow(PPCContext& ctx, uint8_t* base, uint32_t factory_obj) {
  const svr2011::ExhibPerson a = g_scene.want_a, b = g_scene.want_b;
  const uint16_t arena = g_scene.want_arena;
  const svr2011::ExhibScene scene = g_scene.want_scene;
  if (!OurMemory()) {
    if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - no scene: no guest memory");
    return;
  }
  std::memset(base + g_scene.header, 0, svr2011::kExhibHeaderSize);
  std::memset(base + g_scene.moment, 0, svr2011::kExhibMomentSize);
  svr2011::ExhibBuildStory(ctx, base, g_scene.header, g_scene.moment, scene, a, b, arena);
  {
    // (the moment's 8 camera entries, body +64, 28 bytes each: first byte 255 = none. One with a page hands that page to the ring's camera -
    // the white page 2 of copied test stories, Limit Breaking 30 Dec. sub_82627FB0 sets all 8 to 255; said at every scene, test or not)
    const uint32_t cams = g_scene.moment + 8 + 64;
    int set = 0;
    for (uint32_t k = 0; k < 8; ++k) set += base[cams + 28 * k] != 0xFF;
    if (set) REXLOG_WARN("[svr2011] exhib scenes: our moment has {} camera entr{} set (page {}...) - a page would show the ring's camera", set,
                         set == 1 ? "y" : "ies", int(base[cams + 1]));
    else if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - our moment's camera entries: all 8 empty (255)");
  }
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - our moment built: {} (our header at {:08X}, {} bytes)", MomentText(base, g_scene.moment), g_scene.header, svr2011::kExhibHeaderSize);
  const uint32_t launch = Rd32(base, kLaunchPtr);
  g_scene.kept = svr2011::ExhibKeep(base, rex::Runtime::instance()->memory());  // (before anything of the block is changed)
  g_scene.launch.assign(base + launch, base + launch + kLaunchSize);
  // The mode block's +5556 off while our scene runs (Cutscene chat, 29 Dec): with it on, the show's constructor sub_822500E8 takes the
  // UNIVERSE show class (sub_825A6CD0() == 1, 0x82E3CCF8 == 1, 0x82E3CD00 == 0 - the show load sets those two), whose after-match pass
  // writes a result for the first unplayed Universe match and whose destructor sets G+28 = 0. Put back first thing at the story's end.
  g_scene.universe_flag = Rd32(base, launch + kUniverseFlag);
  g_scene.saved_flag = Rd32(base, launch + kUniverseFlag + 4);  // (kept, not changed: put back too - the menus' destructor may copy our 0 there)
  g_scene.scenario = Rd32(base, kScenario);
  g_scene.cd00 = Rd32(base, kOfflineWord);  // (the offline commit's 1: sub_82197BD0 on the way back writes 0 - put back after it, d))
  Wr32(base, launch + kUniverseFlag, 0);
  g_scene.g = ReadG(base);
  if (Logging())
    REXLOG_INFO("[svr2011] exhib scenes: test - at the take: +5556 {} -> {} (+5560 {}), scenario object {:08X}, G {:08X} +20 {} +24 {} +28 {}, "
                "0x82E3CCF8 {:08X}, 0x82E3CD00 {:08X}, +96 {} (left as it is), {} MB free",
                g_scene.universe_flag, Rd32(base, launch + kUniverseFlag), g_scene.saved_flag, g_scene.scenario, g_scene.g.g, g_scene.g.w20, g_scene.g.w24,
                g_scene.g.w28, Rd32(base, 0x82E3CCF8), g_scene.cd00, Rd32(base, launch + 96), svr2011::ConsoleMemoryFree());
  g_scene.screen = MatchScreen(ctx, base);
  g_scene.mode_number = Guest(g_scene.screen) ? Rd32(base, g_scene.screen + 10416) : 0;
  Wr32(base, launch + 76, 100), Wr16(base, launch + 80, 0xFFFF), Wr32(base, launch + 108, 0);
  Wr32(base, factory_obj, kRunnerFactory);
  g_scene.on = true, g_scene.header_given = g_scene.moment_given = false, g_scene.at_end = false;
  {
    uint32_t group = 0, row = 0;
    g_scene.selects = svr2011::ScriptMenuSelects(&group, &row);
  }
  REXLOG_INFO("[svr2011] exhib scenes: test - scene {} {} the match: {} (attire {}) and {} (attire {}), arena {}, mode number {} - the story "
              "runner next", scene.number, g_scene.after ? "after" : "before", a.who, int(a.attire), b.who, int(b.attire), arena, g_scene.mode_number);
}

// What differs in the launch block now from the take (a count, and the first few places).
std::string Differs(const uint8_t* base) {
  const uint32_t launch = Rd32(base, kLaunchPtr);
  if (!Guest(launch) || g_scene.launch.size() != kLaunchSize) return "not comparable";
  int n = 0;
  std::string first;
  for (uint32_t o = 0; o < kLaunchSize; ++o)
    if (base[launch + o] != g_scene.launch[o]) {
      if (++n <= 12) first += " +" + std::to_string(o);
    }
  return std::to_string(n) + " byte(s) differ" + (n ? ":" + first : std::string());
}

// The story's end: put back what the value says, the match coming again.
void PutBack(PPCContext& ctx, uint8_t* base) {
  const uint32_t launch = Rd32(base, kLaunchPtr);
  // (first, for all three values: the mode block's +5556 as it was at the take - value 3 puts nothing else back)
  if (Guest(launch)) {
    const uint32_t flag_now = Rd32(base, launch + kUniverseFlag), saved_now = Rd32(base, launch + kUniverseFlag + 4);
    Wr32(base, launch + kUniverseFlag, g_scene.universe_flag);
    Wr32(base, launch + kUniverseFlag + 4, g_scene.saved_flag);
    const uint32_t scenario = Rd32(base, kScenario);
    const GWords g = ReadG(base);
    const bool same = g.g == g_scene.g.g && g.w20 == g_scene.g.w20 && g.w24 == g_scene.g.w24 && g.w28 == g_scene.g.w28;
    REXLOG_INFO("[svr2011] exhib scenes: test - at the put back: +5556 {} -> {}, +5560 {} -> {}, scenario object {:08X} ({}), "
                "G {:08X} +20 {} +24 {} +28 {} - {}", flag_now, Rd32(base, launch + kUniverseFlag), saved_now, Rd32(base, launch + kUniverseFlag + 4),
                scenario, scenario == g_scene.scenario ? "the same" : "DIFFERS", g.g, g.w20, g.w24, g.w28, same ? "G the same as at the take" : "G DIFFERS from the take");
  }
  const std::string was = Differs(base);
  const Mode m = TryMode();
  const uint32_t screen = MatchScreen(ctx, base);
  const uint32_t number_now = Guest(screen) ? Rd32(base, screen + 10416) : 0;
  bool match_may = true;
  if (m == Mode::kTry1) {
    // (exhib_story.cpp: the plain values back, a pointer only named - false then: not into the match until it is known)
    match_may = svr2011::ExhibPutBack(base, rex::Runtime::instance()->memory(), g_scene.kept);
  } else if (m == Mode::kTry2) {
    // (the block word by word, a word that is a pointer before or now left as it is: never an old pointer back)
    if (Guest(launch) && g_scene.launch.size() == kLaunchSize)
      for (uint32_t o = 0; o + 4 <= kLaunchSize; o += 4) {
        const uint8_t* w = g_scene.launch.data() + o;
        const uint32_t was_word = uint32_t(w[0]) << 24 | uint32_t(w[1]) << 16 | uint32_t(w[2]) << 8 | w[3];
        if (!Guest(was_word) && !Guest(Rd32(base, launch + o))) std::memcpy(base + launch + o, w, 4);
      }
    if (Guest(screen)) Wr32(base, screen + 10416, g_scene.mode_number);
  }
  if (m != Mode::kTry3 && match_may) {
    // (no commit again: the scene show's own teardown (sub_823EEB98, nothing pending) runs the match's load work, and its people, rule
    // and arena stayed in 0x82E3DE00 - sub_822FDCD8 writes only the launch block. A commit here would make the match's own end "committed".)
    g_used_commit = svr2011::MatchCommits();  // (and no second scene for it)
  }
  if (!match_may)
    REXLOG_WARN("[svr2011] exhib scenes: test - FAIL: the setup could not be put back after the scene's story (no launch block or no match set-up); the game goes on with the setup "
                "as the runner left it - this run is a FAIL, stop it");
  REXLOG_INFO("[svr2011] exhib scenes: test - the scene's story ended: at its end {} (mode number {}); put back: {} -> {} (mode number {}){}", was,
              number_now, m == Mode::kTry1 ? "exhib_story's put back" : m == Mode::kTry2 ? "the whole launch block and the mode number" : "nothing",
              Differs(base), Guest(screen) ? Rd32(base, screen + 10416) : 0, match_may ? "" : " - NOT PUT BACK");
  g_scene.on = false;
  g_scene.launch.clear();
  g_scene.kept = {};
  // (the way back, Cutscene chat's c): the holder ends after this, and sub_82165290 would answer 4, the menus - it answers 2 once, and
  // sub_82197C98 makes a fresh match holder with sub_82197BD0 alone; slobber_anywhere.cpp asks below)
  g_scene.way_back = 1;
  REXLOG_INFO("[svr2011] exhib scenes: test - after the put back: 0x82E3CCF8 {:08X}, 0x82E3CD00 {:08X}, {} MB free - the way back next",
              Rd32(base, kHolderWord), Rd32(base, kOfflineWord), svr2011::ConsoleMemoryFree());
}
}  // namespace

// The net: PutBack runs only at the runner's end (sub_822FD0B0 step 2 -> stage 9). A scene of ours left any other way (a QUIT inside it,
// back to the menus, a sign-out, a new match) would keep g_scene.on - no later take - and the mode block's +5556 / +5560 at 0 in the
// player's menus. Then: +5556 / +5560 and the launch block's +76 / +80 / +108 (our story 100 and its start) back as they were at the
// take, the scene's state cleared, one WARN line with the way. The mode number is left: the way to the menus (case 8) clears it itself.
// The ways, first to come first (each a no-op once the first has run):
// - sub_825759E0's entry (Cutscene chat): with the mode number 8 every way out of the show but a restart passes it, before the menus
//   exist (sub_8243C428 hands +5560 to +5556 as the menus are built - after this, too late);
// - the main menu's select (menu_hooks.cpp): a sign-out to the title.
// Only a line, nothing changed (Cutscene chat, 29 Dec - each could end a good scene): a new match committed and the menus coming up
// (menu_hooks.cpp; the menus' table read may come while a scene is up, every way to a new match passes sub_825759E0 first), a restart
// (sub_82197C98, slobber_anywhere.cpp: our scene stays on - flag off and progress skip stay right for its second play). Not a net: a show
// end while ours runs - the scene's own show end comes before PutBack (mode number 8, +108 = 2, the runner again), and +282 != 0 there is
// the restart.
void svr2011::ExhibScenesLeft(const char* way) {
  if (Trying() && g_scene.way_back) {  // (the way back left by another road: nothing more of ours on it)
    REXLOG_WARN("[svr2011] exhib scenes: test - {} while the way back to the match was at its step {}: the way back dropped", way, g_scene.way_back);
    g_scene.way_back = 0;
  }
  if (Trying() && g_scene.wanted) {
    REXLOG_WARN("[svr2011] exhib scenes: test - {} with a scene wanted and not taken yet: no scene", way);
    g_scene.wanted = false;
  }
  if (!Trying() || !g_scene.on) return;
  if (g_scene.at_end) {  // (the runner's end has been entered: the normal way - PutBack puts back, the net only tells)
    REXLOG_INFO("[svr2011] exhib scenes: test - {} with our scene at the runner's end: the normal way, left to the put back", way);
    return;
  }
  uint8_t* base = rex::Runtime::instance()->memory()->virtual_membase();
  const uint32_t launch = Rd32(base, kLaunchPtr);
  std::string words = "no launch block";
  if (Guest(launch)) {
    const uint32_t flag = Rd32(base, launch + kUniverseFlag), saved = Rd32(base, launch + kUniverseFlag + 4);
    const uint32_t story = Rd32(base, launch + 76), start = Rd16(base, launch + 80), kind = Rd32(base, launch + 108);
    Wr32(base, launch + kUniverseFlag, g_scene.universe_flag);
    Wr32(base, launch + kUniverseFlag + 4, g_scene.saved_flag);
    if (g_scene.launch.size() == kLaunchSize) {
      std::memcpy(base + launch + 76, g_scene.launch.data() + 76, 4);
      std::memcpy(base + launch + 80, g_scene.launch.data() + 80, 2);
      std::memcpy(base + launch + 108, g_scene.launch.data() + 108, 4);
    }
    words = fmt::format("+5556 {} -> {}, +5560 {} -> {}, +76 {} -> {}, +80 {:04X} -> {:04X}, +108 {} -> {}", flag, Rd32(base, launch + kUniverseFlag),
                        saved, Rd32(base, launch + kUniverseFlag + 4), int32_t(story), int32_t(Rd32(base, launch + 76)), start,
                        Rd16(base, launch + 80), kind, Rd32(base, launch + 108));
  }
  g_scene.on = false;
  g_scene.launch.clear();
  g_scene.kept = {};
  REXLOG_WARN("[svr2011] exhib scenes: test - the scene was left without its end ({}): {}; our scene ended here", way, words);
}
void svr2011::ExhibScenesNote(const char* way) {
  if (Trying() && g_scene.on) REXLOG_WARN("[svr2011] exhib scenes: test - {} while our scene is on: nothing changed", way);
}
void svr2011::ExhibScenesRestart() {
  if (Trying() && g_scene.on) REXLOG_WARN("[svr2011] exhib scenes: test - the show again (sub_82197C98) while our scene is on: nothing changed");
}

// The way out of a show that ends (sub_821653C0 -> sub_82165290 answer 4; one caller): the net first (above), then the game's own.
REX_EXTERN(__imp__sub_825759E0);
REX_HOOK_RAW(sub_825759E0) {
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_825759E0 entered (our scene {})", g_scene.on ? "on" : "off");
  svr2011::ExhibScenesLeft("the way to the menus, sub_825759E0");
  __imp__sub_825759E0(ctx, base);
}

// Is the story starting now the one we took: our scene on, the launch block still our story 100 from its start, and no menu select since
// the take (a player's own Story Designer story is chosen with selects). The header and moment hooks hand out ours only then - even if
// the net above misses a way out, a player's story never gets ours.
namespace {
bool OurStory(const uint8_t* base) {
  if (!Trying() || !g_scene.on) return false;
  const uint32_t launch = Rd32(base, kLaunchPtr);
  uint32_t group = 0, row = 0;
  const bool ours = Guest(launch) && Rd32(base, launch + 76) == 100 && Rd16(base, launch + 80) == 0xFFFF &&
                    svr2011::ScriptMenuSelects(&group, &row) == g_scene.selects;
  if (!ours && Logging())
    REXLOG_WARN("[svr2011] exhib scenes: test - a story starts that is not the one we took: ours not handed out (+76 {}, +80 {:04X}, selects {} "
                "now / {} at the take)", Guest(launch) ? int32_t(Rd32(base, launch + 76)) : 0, Guest(launch) ? Rd16(base, launch + 80) : 0,
                svr2011::ScriptMenuSelects(&group, &row), g_scene.selects);
  return ours;
}
}  // namespace

// A story's header handed to the play object (sub_8262A1E8(play, header)): ours while our story runs.
REX_EXTERN(__imp__sub_8262A1E8);
REX_HOOK_RAW(sub_8262A1E8) {
  if (Trying() && g_scene.on && !g_scene.header_given && OurStory(base)) {
    if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - our header given (for {:08X}; lr {:08X})", ctx.r4.u32, uint32_t(ctx.lr));
    ctx.r4.u64 = g_scene.header;
    g_scene.header_given = true;
  }
  __imp__sub_8262A1E8(ctx, base);
}

// The moments handed to the play object (sub_8262A6A0(play, moments, count)): our one while our story runs.
REX_EXTERN(__imp__sub_8262A6A0);
REX_HOOK_RAW(sub_8262A6A0) {
  if (Trying() && g_scene.on && !g_scene.moment_given && OurStory(base)) {
    if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - our moment given (for {:08X} x {}; lr {:08X}): {}", ctx.r4.u32, ctx.r5.u32, uint32_t(ctx.lr),
                               MomentText(base, g_scene.moment));
    ctx.r4.u64 = g_scene.moment, ctx.r5.u64 = 1;
    g_scene.moment_given = true;
  }
  if (Logging()) {
    const uint32_t m = ctx.r4.u32;
    REXLOG_INFO("[svr2011] exhib scenes: test - moment(s) added to {:08X}: the first number {}, people {} (count {}; lr {:08X})", ctx.r3.u32,
                Readable(m) ? Rd16(base, m + 8) : 0, Readable(m) ? base[m + 13] : 0, ctx.r5.u32, uint32_t(ctx.lr));
  }
  __imp__sub_8262A6A0(ctx, base);
}

// The current 3D camera, one per picture thread (0x82EDC090[thread block +24], sub_826D85D8; core's reading, 29 Dec): ex1f38c crashed in
// sub_822B1928 with that entry 0 (it reads the camera's +436 near, +440 far, +448 field of view). sub_821DE5E0(frustum object) comes before
// each picture of a match (sub_82186468). From the hand-out on, while our scene is on: the four words and our moment's scene / people,
// said when any of them changes - the picture where the entry goes 0 names the step. Its own budget (40 lines), a line only.
REX_EXTERN(__imp__sub_821DE5E0);
namespace {
// Test aid (any test value, log too - the plain run of a pair): once a second of match clock from 1800 (30 s), the two men's "lost" (+447),
// state (+444 / +446) and motion, and the match structure's +0 / +4 / +44 / +288 (k2m38d, 29 Dec: after a scene Kane stood from clock
// 2142 and won though the loser aid had marked him; the plain run ended 7 s after the aid). 240 lines at most.
void IdleMatchLine(const uint8_t* base) {
  constexpr uint32_t kClock = 0x82E3CD0C, kChars = 0x82E3CC50, kLive = 0x82E3DE00;
  static uint32_t last_second = ~0u;
  static std::atomic<int> told{0};
  const uint32_t clock = Rd32(base, kClock);
  if (!svr2011::MatchCommits() || clock < 1800 || clock / 60 == last_second || told.load() >= 240) return;  // (not the title's own demo match)
  last_second = clock / 60, ++told;
  // (every full 10 s of the match clock: the match set-up's words that the put-back writes and the structure's +276 / +10412 / +10416 - a
  // plain match's own against one after a scene, the long hold; Main 30 Dec. Any test value, log too, so the plain twin has the line.)
  static uint32_t setup_ten = ~0u;
  if (clock / 600 != setup_ten) {
    setup_ten = clock / 600;
    const uint32_t setup = Rd32(base, 0x82EDEB48);  // (read fresh: 0 or odd = no set-up, said so)
    std::string w;
    if (Guest(setup)) {
      for (uint32_t o : {64920u, 64924u, 64928u, 64932u, 64936u, 65292u}) w += fmt::format(" +{} {:08X}", o, Rd32(base, setup + o));
      for (uint32_t r : {65660u, 66016u, 66372u, 66728u}) w += fmt::format(" | +{}: +0 {:08X} +20 {:08X}", r, Rd32(base, setup + r), Rd32(base, setup + r + 20));
    } else {
      w = fmt::format(" no set-up ({:08X})", setup);
    }
    REXLOG_INFO("[svr2011] exhib scenes: test - match set-up at clock {}:{}; match +276 {:08X} +10412 {:08X} +10416 {:08X}", clock, w,
                Rd32(base, kLive + 276), Rd32(base, kLive + 10412), Rd32(base, kLive + 10416));
  }
  std::string men;
  for (uint32_t i = 0; i < 2; ++i) {
    const uint32_t f = Rd32(base, kChars + 4 * i);
    if (!Guest(f)) { men += fmt::format(" | person {} none", i); continue; }
    // (+216 the act a hold object works in, 102-105 / 109; +1974 ends its wait early, +1976 / +2016 set at its end (+2016 the give-up branch, by
    // reading); +1618 and +1380 asked by sub_821F24A8 with the rules' +1 / +7 - Cutscene chat, 30 Dec, read only)
    men += fmt::format(" | person {}: lost {} by {}, state +444 {} +446 {}, +96 {:08X}, act {}, +216 {}, +1974 {} +1976 {} +2016 {} +1618 {} +1380 {:08X}", i,
                       base[f + 447], base[f + 448], base[f + 444], base[f + 446], Rd32(base, f + 96), Rd32(base, f + 212) & 0x7FFF, Rd32(base, f + 216),
                       base[f + 1974], base[f + 1976], base[f + 2016], base[f + 1618], Rd32(base, f + 1380));
  }
  REXLOG_INFO("[svr2011] exhib scenes: test - match clock {}{}; match +0 {:08X} +4 {:08X} +44 {:08X} +288 {:08X}", clock, men, Rd32(base, kLive),
              Rd32(base, kLive + 4), Rd32(base, kLive + 44), Rd32(base, kLive + 288));
}
}  // namespace
REX_HOOK_RAW(sub_821DE5E0) {
  if (Active()) IdleMatchLine(base);
  if (Trying() && g_scene.on && g_scene.moment_given) {
    static std::atomic<int> told{0};
    static uint32_t last[6] = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u};
    static uint32_t pictures = 0;
    ++pictures;
    const uint32_t m = g_scene.moment;
    const uint32_t now[6] = {Rd32(base, 0x82EDC090), Rd32(base, 0x82EDC094), Rd32(base, 0x82EDC098), Rd32(base, 0x82EDC09C),
                             Readable(m) ? Rd16(base, m + 8) : 0u, Readable(m) ? base[m + 13] : 0u};
    if (std::memcmp(now, last, sizeof now) != 0 && told.fetch_add(1) < 40) {
      REXLOG_INFO("[svr2011] exhib scenes: test - cameras {:08X} {:08X} {:08X} {:08X}, our moment: scene {}, people {} (picture {} since the "
                  "hand-out; frustum object {:08X} -> {:08X})", now[0], now[1], now[2], now[3], now[4], now[5], pictures, ctx.r3.u32,
                  Guest(ctx.r3.u32) ? Rd32(base, ctx.r3.u32) : 0u);
      std::memcpy(last, now, sizeof now);
    }
  }
  __imp__sub_821DE5E0(ctx, base);
}

// ---- the player's setting: OPTIONS -> GAME -> EXHIBITION SCENES (exhibition_scene_rate), how often an exhibition one on one gets a
// Story Designer scene, 0 (never, the default) to 100, in steps of 10. For players since 30 Dec (2.3.0): a scene before
// or after it (kSettingAfter, SeenEnding), two men, no created superstars (Take's gates). With a test value set (SVR2011_TEST_EXHIB_SCENE) the test decides
// and the setting isn't asked.
REXCVAR_DEFINE_INT32(exhibition_scene_rate, 0, "Gameplay",
                     "Exhibition: how often a one on one gets a Story Designer scene before or after it, 0-100 (OPTIONS -> GAME -> EXHIBITION SCENES)");
namespace svr2011 {
bool ExhibSceneAtSetUp(PPCContext& ctx, uint8_t* base) {
  if (!Tests() && SettingRate() <= 0) return false;
  g_set_up = {MatchCommits() + 1, RollSetting(), false};  // (its commit comes right after the set-ups)
  const char* why = "";
  svr2011::ExhibPerson a, b;
  uint16_t arena = 0;
  if (!g_set_up.rolled) why = "the setting's roll";
  else if (Gates(ctx, base, true, g_set_up.commit, &why)) {  // (online matches never reach the set-up: sub_825AB040)
    if (!TwoPeople(base, &a, &b, &arena)) why = "not two people";
    else why = PeopleNo(base, a, b);
    g_set_up.scene = !*why;
  }
  REXLOG_INFO("[svr2011] exhib scenes: at the match's set-up - {}{}", g_set_up.scene ? "a scene of ours comes (before or after the match), WWE Universe draws none" : "no scene of ours: ", why);
  return g_set_up.scene;
}
bool ExhibSceneRow() { return true; }  // (graphics_page.cpp asks)
int ExhibSceneRate() {
  const int v = REXCVAR_GET(exhibition_scene_rate);
  return v < 0 ? 0 : std::min(v, 100);
}
void StepExhibSceneRate(int dir) {  // (OFF, 10 ... 100, round)
  const int now = std::clamp(REXCVAR_GET(exhibition_scene_rate), 0, 100) / 10;
  const int step = (now + (dir < 0 ? 10 : 1)) % 11;
  const std::string next = std::to_string(step * 10);
  rex::cvar::SetFlagByName("exhibition_scene_rate", next);
  SaveConfigSetting("exhibition_scene_rate", next);
  REXLOG_INFO("[svr2011] options: EXHIBITION SCENES {}", step ? next : std::string("OFF"));
}
std::string ExhibSceneRateText() {
  const int v = std::clamp(REXCVAR_GET(exhibition_scene_rate), 0, 100);
  return v ? std::to_string(v) : std::string("OFF");
}
}  // namespace svr2011
namespace {
int SettingRate() { return svr2011::ExhibSceneRate(); }
}  // namespace

// ---- the match holder (Cutscene chat's reading of ex1f38c, 29 Dec; sdref38c: a story's runner starts with 0x82E3CCF8 == 1)
// Two holders: the menus' (sub_8243F5C0, 0x82E3CCF8 = 6) and the match's (sub_82165840, 1 - from the match commit sub_8258F9E8, or
// sub_82197BD0). The match holder's first state (factory 0x82001CD4 -> sub_82198048) stores the show factory 0x820031A0: our take is
// there now, after it. Each call to sub_82165840 / sub_82197BD0 is counted in the log (Main's condition 1: one fresh match holder for
// each way out of a scene).
namespace {
std::atomic<int> g_holders{0}, g_fresh{0};
std::atomic<int> g_holder_lines{0};
bool HolderLog() { return Active() && g_holder_lines.fetch_add(1) < 60; }  // (test values only: a player's log stays quiet)
std::string Words(const uint8_t* base) {
  const uint32_t launch = Rd32(base, kLaunchPtr);
  return fmt::format("0x82E3CCF8 {:08X}, 0x82E3CD00 {:08X}, +5556 {}, +96 {}, +108 {}, cameras {:08X} {:08X}", Rd32(base, kHolderWord),
                     Rd32(base, kOfflineWord), Guest(launch) ? Rd32(base, launch + kUniverseFlag) : 0, Guest(launch) ? Rd32(base, launch + 96) : 0,
                     Guest(launch) ? Rd32(base, launch + 108) : 0, Rd32(base, 0x82EDC090), Rd32(base, 0x82EDC094));
}
}  // namespace

REX_EXTERN(__imp__sub_82165840);
REX_HOOK_RAW(sub_82165840) {
  const int n = ++g_holders;
  if (HolderLog()) REXLOG_INFO("[svr2011] exhib scenes: test - the match holder made (sub_82165840, {} so far; lr {:08X}): {}", n, uint32_t(ctx.lr), Words(base));
  __imp__sub_82165840(ctx, base);
}

REX_EXTERN(__imp__sub_82197BD0);
REX_HOOK_RAW(sub_82197BD0) {
  const int n = ++g_fresh;
  if (HolderLog()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_82197BD0 ({} so far; lr {:08X}): in {}", n, uint32_t(ctx.lr), Words(base));
  __imp__sub_82197BD0(ctx, base);
  if (HolderLog()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_82197BD0 out: {}", Words(base));
}

// A scene after a match that could not be taken in its fresh holder: that holder would play the match again. Its clean-up at once instead,
// and the menus after it.
namespace {
void AfterMatchFailed(uint8_t* base, uint32_t factory_obj) {
  if (!g_scene.after || g_scene.on) return;
  REXLOG_WARN("[svr2011] exhib scenes: test - FAIL: the scene after the match was not taken: the holder's clean-up and the menus");
  if (Guest(factory_obj)) Wr32(base, factory_obj, kShowFactory);
  g_scene.way_back = 3;
}
}  // namespace

// The match holder's first state: the take, when a scene is wanted (once: "wanted" cleared before anything, e)).
REX_EXTERN(__imp__sub_82198048);
REX_HOOK_RAW(sub_82198048) {
  if (!Trying()) {
    __imp__sub_82198048(ctx, base);
    return;
  }
  const uint32_t lr = uint32_t(ctx.lr);
  const std::string in = Words(base);
  __imp__sub_82198048(ctx, base);
  const uint32_t mode = Rd32(base, kModePtr);
  const uint32_t obj = Guest(mode) ? Rd32(base, mode + 8) : 0;
  const uint32_t factory = Guest(obj) ? Rd32(base, obj) : 0;
  if (HolderLog())
    REXLOG_INFO("[svr2011] exhib scenes: test - the match holder's first state (sub_82198048; lr {:08X}): in {}; out {}, factory {:08X}; {} MB free{}", lr, in,
                Words(base), factory, svr2011::ConsoleMemoryFree(), g_scene.wanted ? " - a scene wanted" : "");
  if (!g_scene.wanted) return;
  g_scene.wanted = false;
  constexpr uint32_t kMatchShowFactory = 0x820031A0;
  if (g_scene.on || Rd32(base, kHolderWord) != 1 || factory != kMatchShowFactory) {
    REXLOG_WARN("[svr2011] exhib scenes: test - no scene: not the match holder's way ({}0x82E3CCF8 {:08X}, factory {:08X}) - the match as ever",
                g_scene.on ? "a scene still on, " : "", Rd32(base, kHolderWord), factory);
    AfterMatchFailed(base, obj);
    return;
  }
  TakeNow(ctx, base, obj);
  if (!g_scene.on) AfterMatchFailed(base, obj);
}

// The runner's constructor and the show's constructor: the words as they are then.
REX_EXTERN(__imp__sub_822FEA90);
REX_HOOK_RAW(sub_822FEA90) {
  if (HolderLog()) REXLOG_INFO("[svr2011] exhib scenes: test - the story runner made (sub_822FEA90; lr {:08X}): {}", uint32_t(ctx.lr), Words(base));
  __imp__sub_822FEA90(ctx, base);
}
REX_EXTERN(__imp__sub_822500E8);
REX_HOOK_RAW(sub_822500E8) {
  if (HolderLog()) REXLOG_INFO("[svr2011] exhib scenes: test - a show made (sub_822500E8; lr {:08X}): {}", uint32_t(ctx.lr), Words(base));
  __imp__sub_822500E8(ctx, base);
}

// The way back (slobber_anywhere.cpp's sub_82165290 and sub_82197C98 ask these first). After our put back the holder ends; its next is
// asked of sub_82165290, which with +282 == 0 answers 4 (sub_825759E0, the menus): 2 once (the match again). Then in sub_82197C98 only
// sub_82197BD0 (a fresh match holder) - the original is RESTART: it copies people back and clears results. 0x82E3CD00 back to the take's
// (sub_82197BD0 writes 0; with 0, 0x82E3CCF8 == 1 and +5556 back on, sub_822500E8 could take the UNIVERSE show class: d)).
bool svr2011::ExhibSceneOn() { return g_scene.on; }
bool svr2011::ExhibScenesWayBack() { return Trying() && (g_scene.way_back == 1 || g_scene.way_back == 3); }
void svr2011::ExhibScenesAnswer(PPCContext& ctx, uint8_t* base) {
  // (not a test of the game's answer: PutBack has put the mode number back, so sub_82165290 takes its ordinary branch, which reads +288,
  // +9968, +283 and +282 - 4 as a rule, but 1 (the winner's scene) or 2 (RESTART) if an earlier match left something there. Ours decides:
  // 2 after the scene's own end, 4 after a QUIT. Cutscene chat, 29 Dec.)
  const uint32_t screen = MatchScreen(ctx, base);
  const uint32_t had = ctx.r3.u32;
  const bool quit = g_scene.way_back == 3;
  ctx.r3.u64 = quit ? 4 : 2;
  g_scene.way_back = quit ? 0 : 2;
  REXLOG_INFO("[svr2011] exhib scenes: test - the way back: sub_82165290 answered {} (+282 {}; {}) - ours: {}", had,
              Guest(screen) ? base[screen + 282] : 0, Words(base), quit ? "4, the menus" : "2, the match");
}
bool svr2011::ExhibScenesFreshHolder(PPCContext& ctx, uint8_t* base) {
  if (!Trying() || g_scene.way_back != 2) return false;
  g_scene.way_back = 0;
  sub_82197BD0(ctx, base);
  Wr32(base, kOfflineWord, g_scene.cd00);
  REXLOG_INFO("[svr2011] exhib scenes: test - the way back: a fresh match holder (sub_82197BD0 in the place of the restart), 0x82E3CD00 back to {}; "
              "holders made {}, sub_82197BD0 calls {}; {} MB free", g_scene.cd00, g_holders.load(), g_fresh.load(), svr2011::ConsoleMemoryFree());
  return true;
}

// ---- a scene after the match (CUTSCENE_PORTING.md "After a match")
// The result, before the game clears it: a match end in the UNIVERSE show's class (+5556 on, a plain PLAY match too) clears it in its
// teardown sub_8232A048 (sub_82574050(live +288)); a show of the other class may leave it there: the show's end looks too.
namespace {
constexpr uint32_t kLiveMatch = 0x82E3DE00, kTeardownClears = 0x8232A07C;  // (after the bl at 0x8232A078)
void ResultNow(const uint8_t* base, const char* where) {
  if (!Trying() || g_scene.on || g_scene.plan_commit != svr2011::MatchCommits()) return;
  const uint32_t over = Rd32(base, kLiveMatch + 288);
  if (!over) return;
  g_scene.over = over, g_scene.won = base[kLiveMatch + 9968], g_scene.lost = base[kLiveMatch + 9969];
  REXLOG_INFO("[svr2011] exhib scenes: test - the match's result ({}): +288 {}, winner's slot {}, loser's {}", where, over, g_scene.won, g_scene.lost);
}
}  // namespace
REX_EXTERN(__imp__sub_82574050);
REX_HOOK_RAW(sub_82574050) {
  if (uint32_t(ctx.lr) == kTeardownClears && ctx.r3.u32 == kLiveMatch + 288) ResultNow(base, "its teardown");
  __imp__sub_82574050(ctx, base);
}

// The game's last word on what comes after a match (slobber_anywhere.cpp's sub_82165290, after everybody else): 4, the menus, is where a
// planned scene comes in - 2 in its place, and sub_82197C98 then makes a fresh match holder (ExhibScenesFreshHolder), in whose first
// state the scene is taken. A REMATCH (2) keeps the plan for its own end (no new commit [asm]). A quit match (result 13), a draw, no winner of the two, online
// or a room: no scene.
void svr2011::ExhibScenesAfterMatch(PPCContext& ctx, uint8_t* base) {
  if (!Trying() || g_scene.on || g_scene.wanted || g_scene.way_back || g_scene.plan_commit != svr2011::MatchCommits()) return;
  constexpr uint32_t kMenus = 4, kAgain = 2, kQuit = 13;
  const uint32_t next = ctx.r3.u32, over = std::exchange(g_scene.over, 0);
  const uint8_t won = g_scene.won, lost = g_scene.lost;
  if (next == kAgain) return;
  g_scene.plan_commit = ~0u;
  const uint32_t launch = Rd32(base, kLaunchPtr);
  svr2011::ExhibPerson p[2];
  uint16_t arena = 0;
  const char* why = next != kMenus ? "the game goes somewhere else"
                  : !over ? "no result seen"
                  : over == kQuit ? "the match was quit"
                  : !Tests() && !SeenEnding(over) ? "an ending no scene was seen after yet"
                  : !(won < 2 && lost < 2 && won != lost) ? "no winner and loser of the two"
                  : !Guest(launch) || Rd32(base, launch + 8696) ? "online, or no launch block"
                  : svr2011::hctp::HctpRoomLoaded() ? "an HCTP / SYM room"
                  : !TwoPeople(base, &p[0], &p[1], &arena) ? "not two people"
                  : !OurMemory() ? "no guest memory" : "";
  if (*why) {
    REXLOG_INFO("[svr2011] exhib scenes: test - no scene after the match: {} (next {}, result {}, slots {} / {})", why, next, over, won, lost);
    return;
  }
  g_scene.after = g_scene.wanted = true;
  g_scene.want_a = p[won], g_scene.want_b = p[lost], g_scene.want_arena = arena, g_scene.want_scene = g_scene.plan;
  g_scene.cd00 = Rd32(base, kOfflineWord);
  g_scene.way_back = 2;  // (sub_82197C98 next: ExhibScenesFreshHolder)
  ctx.r3.u64 = kAgain;
  REXLOG_INFO("[svr2011] exhib scenes: test - scene {} wanted after the match: winner {} (attire {}), loser {} (attire {}), arena {} - a fresh match "
              "holder for it; {} MB free", g_scene.plan.number, p[won].who, int(p[won].attire), p[lost].who, int(p[lost].attire), arena,
              svr2011::ConsoleMemoryFree());
}

// Created superstars in our story (CUTSCENE_PORTING.md "Created superstars in a scene of ours", Cutscene chat 29 Dec): the runner reads
// every created one from the story's OWN file - sub_822FAED0 marks them (a word each at runner +100's block +49620), sub_822FAF88 loads
// each marked one through runner +44, which a built-in story (ours: 100) doesn't have (0), and sub_8262E4A0 writes through it. While our
// story runs: sub_822FAED0 not called (the marks stay 0 from the runner's constructor sub_822FAD60), and sub_822FDCD8's sub_828B5E28
// for a created one gets r6 = 0 in place of the block's empty entry - what everybody else gets: the person's own data as the game has it
// now (match_types.cpp's hook of sub_828B5E28 asks ExhibScenesPersonBlock first).
REX_EXTERN(__imp__sub_822FAED0);
REX_HOOK_RAW(sub_822FAED0) {
  if (Trying() && g_scene.on) {
    if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_822FAED0 (the story's created superstars marked) not called for our story (lr {:08X})", uint32_t(ctx.lr));
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_822FAED0(ctx, base);
}
void svr2011::ExhibScenesPersonBlock(PPCContext& ctx) {
  constexpr uint32_t kFromCastCreated = 0x822FE1E8;  // (sub_822FDCD8's call for a created one: after bl 0x828b5e28 at 0x822FE1E4)
  if (!Trying() || !g_scene.on || uint32_t(ctx.lr) != kFromCastCreated) return;
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - a created superstar of our story ({}) built from his own data (r6 {:08X} -> 0)", ctx.r5.u32, ctx.r6.u32);
  ctx.r6.u64 = 0;
}

// sub_8271B310(n): what the story player's end calls (n = 7, sub_822FB9F8).
REX_EXTERN(__imp__sub_8271B310);
REX_HOOK_RAW(sub_8271B310) {
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - sub_8271B310({}) (lr {:08X})", ctx.r3.u32, uint32_t(ctx.lr));
  __imp__sub_8271B310(ctx, base);
}

// The show's end (sub_82250340): it decides what comes next - Story Designer's menus (mode number 9) with the launch block's +96 == 0
// go to the story runner, a story's scene or match (8) on, everything else (the exhibition's menus and its match) to 0x820059DC.
// Logged before and after: the mode object's factory, the mode number (+10416) and its byte +282, the launch block's +76 / +80 / +96 /
// +108 and 0x82E3CCF8. With 1-3, the take (above).
REX_EXTERN(__imp__sub_82250340);
REX_HOOK_RAW(sub_82250340) {
  const bool offline_match = svr2011::TakeOfflineMatchNow();  // (every show end takes it: the match's own end can't find it)
  ResultNow(base, "the show's end");
  if (!Active() && !Trying()) {  // (Trying: the player's setting alone, no test value)
    __imp__sub_82250340(ctx, base);
    return;
  }
  const uint32_t lr = uint32_t(ctx.lr), r3 = ctx.r3.u32;
  const uint32_t mode = Rd32(base, kModePtr);
  const uint32_t screen = MatchScreen(ctx, base);
  auto state = [&] {
    const uint32_t launch = Rd32(base, kLaunchPtr);
    const uint32_t obj = Guest(mode) ? Rd32(base, mode + 8) : 0;
    return fmt::format("factory {:08X}, mode number {} (+282 {}), launch +76 {} +80 {:04X} +96 {} +108 {}, 0x82E3CCF8 {:08X}, scenario object {:08X}",
                       Guest(obj) ? Rd32(base, obj) : 0, Guest(screen) ? Rd32(base, screen + 10416) : 0, Guest(screen) ? base[screen + 282] : 0,
                       Guest(launch) ? Rd32(base, launch + 76) : 0, Guest(launch) ? Rd16(base, launch + 80) : 0,
                       Guest(launch) ? Rd32(base, launch + 96) : 0, Guest(launch) ? Rd32(base, launch + 108) : 0, Rd32(base, 0x82E3CCF8), Rd32(base, kScenario));
  };
  const std::string before = Logging() ? state() : std::string();
  __imp__sub_82250340(ctx, base);
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - show ended (r3 {:08X}, lr {:08X}): before {}; after {} - {}", r3, lr, before, state(), PlayText(base));
  if (Trying() && g_scene.wanted) {  // (wanted at an earlier show end and no match holder's first state since: stale)
    REXLOG_WARN("[svr2011] exhib scenes: test - a show ended with a scene still wanted from before (no match holder came): no scene");
    g_scene.wanted = false;
  }
  if (Trying() && !g_scene.on && Guest(mode)) {
    const uint32_t obj = Rd32(base, mode + 8);
    if (Guest(obj) && Rd32(base, obj) == kShowFactory) Take(ctx, base, obj, offline_match);
  }
}

// The runner's progress write for a built-in story (sub_8262FA78(runner +48, next moment), its one caller sub_822FD800 step 4, story
// number >= 100): sub_8257A360 stores the moment as story 100's progress in the profile (u16 at [0x82E407B4] + 222580) and, with
// the launch block's +8 set, starts a save (+32 = 2). For a story of ours: not called - the player's own progress and the save stay.
REX_EXTERN(__imp__sub_8262FA78);
REX_HOOK_RAW(sub_8262FA78) {
  const uint32_t save = Rd32(base, 0x82E407B4);
  const uint32_t at = Guest(save) ? save + 222580 : 0;
  const uint32_t before = at ? Rd16(base, at) : 0, moment = ctx.r4.u32;
  if (Trying() && g_scene.on) {
    REXLOG_INFO("[svr2011] exhib scenes: test - the runner's progress write for story 100 skipped (moment {}; story 100's progress {} stays)", moment, before);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8262FA78(ctx, base);
  if (Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - the runner's progress write (moment {}): story 100's progress {} -> {}", moment, before,
                             at ? Rd16(base, at) : 0);
}

// The story runner's stage 5 (sub_822FD800: the result, the save question, the next moment) - does it ask to save?
REX_EXTERN(sub_82629D90);
REX_EXTERN(__imp__sub_822FD800);
REX_HOOK_RAW(sub_822FD800) {
  if (!Active()) {
    __imp__sub_822FD800(ctx, base);
    return;
  }
  const uint32_t self = ctx.r3.u32, lr = uint32_t(ctx.lr);
  auto fields = [&] { return fmt::format("+64 {} +68 {} +72 {}", Rd32(base, self + 64), Rd32(base, self + 68), Rd32(base, self + 72)); };
  const std::string in = fields();
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u64 - 1024;
  sub_82629D90(c, base);
  const uint32_t built_in = c.r3.u32;
  __imp__sub_822FD800(ctx, base);
  const std::string out = fields();
  // (it is entered every frame while it waits: a line only when its stage or step moved)
  if (out != in && Logging())
    REXLOG_INFO("[svr2011] exhib scenes: test - runner stage 5 (sub_822FD800 {:08X}; lr {:08X}): in {}, out {}; sub_82629D90 {}", self, lr, in, out, built_in);
}

// The story runner's end (sub_822FD0B0, its step at +72: 0, 1, 2). The end itself comes in with +72 == 2 and leaves with +68 == 9:
// then it has stored 0x820059DC and freed the play object. With 1-3 and a story of ours: put back (above).
REX_EXTERN(__imp__sub_822FD0B0);
REX_HOOK_RAW(sub_822FD0B0) {
  if (!Active() && !Trying()) {  // (Trying: the player's setting alone - without it the scene would never be put back)
    __imp__sub_822FD0B0(ctx, base);
    return;
  }
  const uint32_t self = ctx.r3.u32, lr = uint32_t(ctx.lr), step = Rd32(base, self + 72), stage_in = Rd32(base, self + 68);
  if (Trying() && g_scene.on && step == 2) g_scene.at_end = true;  // (the net only writes a line from here on: PutBack below)
  // (QUIT in the pause - sub_82406C68: the play object's +4 = 1, sub_82629840; START in a scene can set it too, sub_8276CDD0 - and YES to
  // "Are you sure you want to quit?" comes here the same way as the scene's end: read before the original, which frees the play object.
  // Then the way back is to the menus, not to the match. Cutscene chat, 29 Dec.)
  const uint32_t play = Trying() && g_scene.on && step == 2 ? Rd32(base, self + 40) : 0;
  const bool quit = Guest(play) && Rd32(base, play + 4) != 0;
  __imp__sub_822FD0B0(ctx, base);
  const uint32_t stage = Rd32(base, self + 68);
  // (entered every frame while it waits: a line only when its step or stage moved)
  if ((Rd32(base, self + 72) != step || stage != stage_in) && Logging()) REXLOG_INFO("[svr2011] exhib scenes: test - runner end step (sub_822FD0B0 {:08X}; lr {:08X}): +72 {} -> {}, +68 {} - {}", self, lr, step,
                             Rd32(base, self + 72), stage, PlayText(base));
  if (Trying() && g_scene.on && step == 2 && stage == 9) {
    PutBack(ctx, base);
    g_scene.way_back = quit || g_scene.after ? 3 : 1;  // (after a match there is only the way to the menus)
    // (START's skip leaves +4 at 0 as the scene's own end does - s1 and o1 were misread by that, 30 Dec: the page and the presses tell)
    uint32_t page = 0;
    bool pressed = false;
    svr2011::ExhibSceneSeen(&page, &pressed);
    const uint32_t last = g_scene.want_scene.last_page;
    const std::string how = quit ? fmt::format("a QUIT, on page {} of {}", page, last)
                          : page < last ? fmt::format("a SKIP (START), on page {} of {}", page, last)
                          : pressed ? fmt::format("on its last page, {}, with a press in the scene (START there, or A)", last)
                                    : fmt::format("its own end, page {} of {}, no press in the scene", page, last);
    REXLOG_INFO("[svr2011] exhib scenes: test - the scene's end was {} (play object {:08X} +4 {}): the way back to {}", how,
                play, Guest(play) ? Rd32(base, play + 4) : 0, g_scene.way_back == 3 ? "the menus" : "the match");
  }
  g_scene.at_end = false;  // (only for the time in the runner's end: a stage other than 9 isn't the normal end - the net acts again)
}
