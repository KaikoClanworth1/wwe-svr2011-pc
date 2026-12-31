// WWE SmackDown vs. Raw 2011 - backstage access from ring matches: the proof's steps 1, 2 and 4 (docs/BACKSTAGE_ACCESS.md).
//
// The arena's file holds a room's models, textures and collision beside its own (tools/hctp/access_stage.py makes it):
// - models: the stage loader (sub_82187FB8) loads every model numbered 0-398 its file has. The room's have free numbers and
//   are hidden by their "shown" bit (stage + 1156 + 12 * number + 8, bit 7: what sub_8252FF40 writes), once the stage's draw lists are made.
// - collision: the loader (sub_82187258) loads 996 / 995 for a ring arena, into the first of eight places. It runs once more
//   for the room's 1004 / 1003, and what that made goes to the fifth place, the one the room has in a backstage match. Nothing
//   asks for that place here (sub_821874C8 answers with the first one in every arena but 78).
// - objects: packages have twelve slots (*0x82E3DBC8). A ring arena's own is in slot 1, a room's belongs in slot 2, which a
//   ring match leaves empty: the mod's package goes there as the match is placed, its elements neither drawn nor updated.
//
// A match has it by the match card (backstage_choice.cpp, which makes the file too). Test aid: SVR2011_TEST_BACKSTAGE_ACCESS=<arena>,<the room's package>,<its first model>,<its last model>, as 0,78WB,370,389,
// with SVR2011_TEST_ARENA_REDIRECT=<arena>=<the merged file> (SVR2011_TEST_BACKSTAGE_SYM=1: a file with SYM's room), offline only. Online: online_access.h. Its lines in the log begin "backstage access:".
//
// Step 2, the way there: Y at the top of the stage, black, everybody at gate 201 of room 30. Step 4, the way back: Y at that gate,
// black, everybody on the stage again. The ring's weapons and objects are never touched, so they are as they were left.
// "Are we backstage?" stays "no" for everything of the game's: the match is a ring match whose men are outside the ring (their
// area byte 1). What must differ is changed where it is, not by that answer:
// - collision: by where the man who asks stands (sub_821E5910's sphere), not by a switch. The room lies clear of all the arena has,
//   so whoever stands in it gets the room's collision and everybody else the arena's, whatever is going on.
// - what is seen: the arena's models, objects and crowd off, the room's on; as they were again when the match starts anew.
// - rules: no count-out and no disqualification while away, answered where the game asks. The match's own options are never written,
//   so nothing has to be put back on the way home, at the match's end or for a rematch.
// - the referee and the announcers are not shown, and who isn't shown isn't updated.
// Test aids: SVR2011_TEST_BACKSTAGE_GO=<match frame>: there at that frame, from wherever they are; SVR2011_TEST_BACKSTAGE_BACK=<updates>:
// back that many updates after the arrival.

#include "backstage_access.h"
#include "hctp/slobber_anywhere.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>

#include <fmt/format.h>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "arena_mods.h"
#include "backstage_normal.h"
#include "hctp/hctp.h"
#include "hctp/match_sum.h"
#include "match_types.h"
#include "online_access.h"
#include "p2p.h"
#include "sym/sym.h"
#include "sym/sym_effects.h"
#include "way_grid.h"

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"
#include "util.h"

namespace {

using svrfmt::Rd32, svrfmt::RdF, svrfmt::Wr32, svrfmt::WrF;
namespace room = svr2011::hctp;

constexpr uint32_t kLive = 0x82E3DE00;       // the match's settings (+64 its arena)
constexpr uint32_t kStage = 0x82E35530, kPackages = 0x82E3DBC8, kObjectMgr = 0x82E3DBCC;
constexpr uint32_t kMatchClock = 0x82E3CD0C;
constexpr uint32_t kLoaderFirst = 0x82187258, kLoaderEnd = 0x821874C8;  // sub_82187258
constexpr uint32_t kTrip = 22516, kCells = 22548, kLists = 22580;       // (stage + these + 4 * place)
constexpr uint32_t kRoomPlace = 4;                                      // (the backstage's parking lot, where the rooms are)
constexpr uint32_t kArenaSlot = 1, kRoomSlot = 2;                       // (object package slots)

// Where a way leads: the room and its gate to the ring arena, with the eight places inside it (as build_world.py's gate_line places the
// others), all as the game it is from has them; the point of the room its framing goes by (hctp.txt 'cam', zero=).
// A gate at the side of SYM's stage, its other side in the room: two of them, the one that leads to our x below 0 first (SYM's 142 to 117 at x -120, 143 to 134
// at x 120: our rooms are SYM's turned by half a turn, not mirrored). Numbers from the SYM rooms chat, by its game's own rule, as for gate 118.
struct SideGate {
  float gate[3];
  float spots[8][2];
  float yaw;
};
constexpr SideGate kSymSides[2] = {
    {{13.0f, 0.0f, -315.1f},
     {{-2.32f, -293.39f}, {-12.64f, -308.13f}, {-15.42f, -284.21f}, {-25.75f, -298.96f}, {-7.15f, -286.34f}, {-20.91f, -306.0f}, {-14.03f, -296.17f}, {-30.25f, -301.9f}},
     2.1817f},
    {{237.0f, 0.0f, -315.1f},
     {{262.64f, -308.13f}, {252.32f, -293.39f}, {275.75f, -298.96f}, {265.42f, -284.21f}, {270.91f, -306.0f}, {257.15f, -286.34f}, {264.03f, -296.17f}, {264.19f, -278.97f}},
     -2.1817f},
};

struct Way {
  const char* name;
  int room;
  int start;  // (the room the mod's own match starts in: its manifest's hctp=)
  float gate[3];
  float spots[8][2];
  float yaw;
  float zero[2];
  float grid[4];  // (the computer's way finding: x, z of its two corners - the room's area in hctp.txt and 15 more)
  bool sym;  // (SYM's own camera: the Corridor's goes round its zero point, at height 0; else HCTP's framing by that point)
  const SideGate* sides;  // (two more gates, or none)
  int men = 6;            // (for so many at most)
};
constexpr Way kWays[] = {
    {"HCTP", 30, 30, {92.0f, 0.0f, -435.5f},  // (gate 201)
     {{117.0f, -444.5f}, {117.0f, -426.5f}, {133.0f, -444.5f}, {133.0f, -426.5f}, {125.0f, -447.5f}, {125.0f, -423.5f}, {125.0f, -435.5f}, {135.0f, -421.5f}},
     -1.5708f, {180.0f, -440.0f}, {72.0f, -560.0f, 291.0f, -395.0f}, false, nullptr},
    {"SYM", 120, 120, {125.0f, 0.0f, -261.1f},  // (gate 118; by its game's own rule, worked out by the SYM rooms chat - its line in the docs)
     {{134.0f, -236.1f}, {116.0f, -236.1f}, {134.0f, -220.1f}, {116.0f, -220.1f}, {137.0f, -228.1f}, {113.0f, -228.1f}, {125.0f, -228.1f}, {111.0f, -218.1f}},
     -3.1416f, {125.0f, -391.1f}, {-88.0f, -603.0f, 338.0f, -180.0f}, true, kSymSides},
    // (the same Corridor in the winter rooms' own world: its doors lead to the Winter Plaza and on)
    {"SYM WINTER", 120, 134, {125.0f, 0.0f, -261.1f},
     {{134.0f, -236.1f}, {116.0f, -236.1f}, {134.0f, -220.1f}, {116.0f, -220.1f}, {137.0f, -228.1f}, {113.0f, -228.1f}, {125.0f, -228.1f}, {111.0f, -218.1f}},
     -3.1416f, {125.0f, -391.1f}, {-88.0f, -603.0f, 338.0f, -180.0f}, true, kSymSides},
    // (Plaza B. SYM has no gate into it: this one is ours, a spot at the kerb proposed by the SYM rooms chat, with no door to be seen. The room 400 to the right of
    // where its own set stood, past kAccessRoomSide: x 405 to 645, z -588 to 72.)
    {"SYM PLAZA (CARS)", 138, 138, {412.0f, 0.0f, -468.0f},
     {{434.0f, -459.0f}, {434.0f, -477.0f}, {450.0f, -459.0f}, {450.0f, -477.0f}, {442.0f, -456.0f}, {442.0f, -480.0f}, {442.0f, -468.0f}, {452.0f, -454.0f}},
     -1.5708f, {445.0f, -317.0f}, {390.0f, -603.0f, 660.0f, 87.0f}, true, nullptr, 2},
};

struct Setting {
  bool on = false;
  uint32_t arena = 0;
  std::array<int16_t, 399> model{};  // (for each of the stage's numbers: 0 the arena's own, else the room mod's own number + 1)
  bool Ours(uint32_t i) const { return i < model.size() && model[i]; }
  uint32_t Own(uint32_t i) const { return uint32_t(model[i] - 1); }
  std::string package, file;  // (file: the package's name as model_mem.cpp's RequestName writes it)
  const Way* way = &kWays[0];
  svr2011::AccessPlaces at;
};
// (replaced as a whole before a match loads anything, never changed: the loader's thread reads it too)
std::deque<Setting> g_settings;
std::atomic<const Setting*> g_access{nullptr};
std::atomic<int> g_code_row{-1};  // (the room mod's row, from the stage's load on, where the room's own code runs too)
const Setting* Install(Setting s) {
  s.file = s.on ? "'/GMGB/" + s.package + "'" : std::string();
  g_settings.push_back(std::move(s));
  g_access = &g_settings.back();
  g_code_row = -1;
  return g_access;
}
bool ByTestVariable() {
  static const bool by = [] {
    const char* v = std::getenv("SVR2011_TEST_BACKSTAGE_ACCESS");
    return v && *v;
  }();
  return by;
}
const Setting& Access() {
  static const Setting off;
  static const bool read = [] {
    if (!ByTestVariable()) return true;
    const char* v = std::getenv("SVR2011_TEST_BACKSTAGE_ACCESS");
    Setting r;
    char package[8] = {};
    uint32_t first = 0, last = 0;
    r.on = std::sscanf(v, "%u,%4[0-9A-Za-z],%u,%u", &r.arena, package, &first, &last) == 4 && std::strlen(package) == 4 &&
           r.arena < 100 && r.arena != 78 && first <= last && last < 399;
    for (uint32_t i = first; r.on && i <= last; ++i) r.model[i] = int16_t(i - first + 1);
    r.package = package;
    r.at.sides = r.arena < 20 && r.arena != 9;  // (the stage as the game has it: kSideBack)
    if (std::getenv("SVR2011_TEST_BACKSTAGE_SYM")) r.way = &kWays[1];
    if (r.on) Install(r);
    else REXLOG_WARN("backstage access: SVR2011_TEST_BACKSTAGE_ACCESS={} not understood - off", v);
    return true;
  }();
  (void)read;
  const Setting* s = g_access;
  return s ? *s : off;
}
bool Here(uint32_t arena) { return Access().on && arena == Access().arena && svr2011::g_active_row < 0 && (Access().at.online || !svr2011::P2PMatchLobby().in); }
bool IsOnline() { return Access().on && Access().at.online; }

bool g_room_pass = false;     // (the collision loader runs for the room: the stage loads on one thread, in this call only)
bool g_package_asked = false;  // (BackstageAccessPlaced loads the room's package: the one call that gets its name)
uint32_t g_package = 0;        // (the room's package as BackstageAccessPlaced loaded it: what slot 2 holds then)
bool g_seen = false;           // (its objects were there in this match)
int g_lost = 0;                // (a scene of the match took them: 1, then the updates since it was over - asked for again at kAskAgain)
constexpr int kAskAgain = 60;  // [ours]
struct Again {                 // (that load runs in the middle of the match: what it costs, for the log)
  int64_t at = 0, last = 0, slowest = 0;  // (ms: asked for, the last update, the longest time between two updates)
  uint32_t free_before = 0, free_least = ~0u;
};
Again g_again;
uint32_t g_stage = 0;         // the stage that holds the room (0: none)
bool g_told = false;          // (this match's first look is in the log)
uint32_t g_grid_squares = 0;  // (it has memory for so many: the largest room's)

// -- Step 2: the way there --
constexpr uint32_t kPeople = 0x82E3CC50, kJudge = 0x82E3BC84;  // (people 0-5, the referee 6, the announcers 7 and 8)
constexpr uint32_t kNumModels = 399;
// (the match camera's calls of sub_82227150: as it follows, and the one frame it builds as a big move's cut begins and ends (sub_822280B0);
// the same two of the camera a rumble has in its place (sub_82331980, sub_82331638))
constexpr uint32_t kMatchBuilds[] = {0x82228894, 0x822281B4, 0x82331AFC, 0x823316F4};
constexpr float kHighest = -20.0f;  // (y down: the ring's mat is -12, the stage -18; higher is on a ladder or a turnbuckle)
constexpr uint32_t kWeapons = 0x82DE0220, kLadderType = 6, kTableType = 11;  // (a weapon's +1156)
constexpr int kGateWait = 300;  // (a gate asks again only so many updates after the start or an arrival, as HCTP's do)

enum class Trip { kRing, kGoing, kArriving, kRoom, kLeaving, kReturning };
struct Away {
  Trip trip = Trip::kRing;
  int black = 0, waited = 0, fade_in = 0, gate_wait = kGateWait, there = 0;  // (there: updates in the room)
  int by = 0;                               // (the gate of the way under way: 0 the one at the top of the stage, 1 and 2 the sides')
  int coming = 0;                           // (updates a run-in has kept the way backstage shut)
  uint32_t frame = 0;                       // (the match's, the last update)
  int room_objects = 0;                     // (the room's own objects, shown)
  bool gone_by_test = false;
  bool pads_wait = false;  // (they stand on the other side and it is fading in: BackstageAccessPadsStopped)
  int still = 0;           // (updates the match's clock has stood still: the pause menu, the match's end)
  bool been = false;  // (they have been in the room in this match)
  std::array<uint8_t, kNumModels> shown{};  // (the stage's models as they were at the ring)
  std::array<uint8_t, 7> screens{};         // (its film screens and bands, models 800-808: seven records of their own)
  std::map<uint32_t, std::array<uint32_t, 4>> objects;  // (the arena's elements: draw word, two objects' show words, its record)
  struct Hidden {
    uint32_t man = 0, show = 0;
    float x = 0, y = 0, z = 0;  // (where he stood at the departure, and his area)
    uint8_t in = 0, area = 0;
  } hidden[9];               // (by his place in kPeople)
  std::array<bool, 6> been_in{};  // (a gauntlet: he has been in the ring since he was shown)
  std::array<bool, 6> held{};  // (partners, managers, the eliminated: left at the ring)
};
Away g_away;
enum class FromRoom { kNo, kWaits, kPlaced, kThere };
FromRoom g_from_room = FromRoom::kNo;  // (the match goes on from a room's own: BackstageAccessFromRoom)
int g_from_room_waited = 0;            // (updates since its stage is there)
std::atomic<bool> g_shut{false};   // (BackstageAccessShut: a menu lies over the scene)
std::atomic<bool> g_bring{false};  // (BackstageAccessBringBack: done at the next update, in the trip's own turn)
bool g_brought = false;            // (that way back goes on though the match's clock stands: a menu is open)
std::array<bool, kNumModels> g_room_model{};             // (the room's own, shown when the stage was loaded)
std::map<uint32_t, std::array<uint32_t, 4>> g_room_objects;  // (the room's elements as the game made them: draw, update, show, show)
std::mutex g_objects_mutex;                                  // (they are made on the loader's thread)
// The records of the package that room 30 shows (an element's +72). The package has all five rooms' objects: 160, of which 33 are its own.
// All of them switched on filled a part of the draw queue, and draws and a state were lost (27 Dec, BA23 on m17).
struct Records {
  int number = 0;
  uint32_t first = 0, last = 0;  // (last 0: not known, all are shown)
  std::set<uint32_t> off;        // (its own that a room starts without: the shutter's second one)
  std::set<uint32_t> behind;     // (its models that only its door scenes show: hctp.txt 'behind', by their own numbers)
  uint32_t model_first = 0, model_last = ~0u;  // (its models, by their own numbers)
  int tri_first = 0, tri_last = -1;            // (its triangles among the world's; none: all are its own)
  float grid[4] = {};                          // (its area and 15 more, for the computer's way finding: x, z of two corners; all 0: not known)
};
// All rooms of the world, as they were read at the stage's load, and the one that is shown: the way's, until a door leads on (step D). Never changed while a
// stage stands: the computer's thread reads them too.
std::deque<Records> g_world;
std::atomic<const Records*> g_records{nullptr};
const Records& Rec() {
  static const Records none;
  const Records* r = g_records;
  return r ? *r : none;
}
uint8_t* g_base = nullptr;    // (the console's memory, for BackstageRoomBehind, which is asked without it)
bool g_behind_shown = false;  // (a door scene or a fixed camera has the picture: with the near walls)
constexpr uint32_t kStoryContext = 0x82E3C1F4;  // (Road to WrestleMania: no access there)

// Run-ins, an ally's or a script's (the task of sub_822F6018, its update sub_822F6E10): up to two people. Each is loaded (step below 3),
// waits unseen for his cue (3), comes in (4 to 9) and is in the match for good (10 and up); from the first step on he has a place among
// the people. The task stands still while everybody is away: he comes when they are back.
constexpr int kCue = 4, kIsIn = 10, kComingLimit = 1200;  // (the limit: twenty seconds, then Y works again whatever he does)
struct RunIn {
  uint32_t task = 0, clock = 0;
  int who[2] = {-1, -1}, step[2] = {kIsIn, kIsIn};
};
std::array<RunIn, 4> g_run_ins{};
void NoteRunIn(const uint8_t* base, uint32_t task, bool held) {
  const uint32_t clock = Rd32(base + kMatchClock);
  RunIn* r = nullptr;
  for (RunIn& x : g_run_ins)
    if (x.task == task) r = &x;
  if (!r) {
    r = &g_run_ins[0];
    for (RunIn& x : g_run_ins)
      if (x.clock < r->clock) r = &x;
    *r = {task};
    held = false;
  }
  r->clock = clock;
  if (held) return;  // (as it was when they left)
  for (uint32_t i = 0; i < 2; ++i)
    r->who[i] = Rd32(base + task + 92 + 40 * i) == 512 ? -1 : int(Rd32(base + task + 108 + 40 * i)), r->step[i] = int(Rd32(base + task + 112 + 40 * i));
}
// Is there one whose step is from `first` up to before `end` (person i; -1: anybody)? A task not updated for a while is gone.
bool RunInAt(uint32_t clock, int person, int first, int end) {
  for (const RunIn& r : g_run_ins)
    for (int i = 0; i < 2; ++i)
      if (r.task && r.clock <= clock && clock - r.clock <= 2 && r.who[i] >= 0 && (person < 0 || r.who[i] == person) && r.step[i] >= first &&
          r.step[i] < end)
        return true;
  return false;
}
// He is loaded and waits for his cue, unseen: he stays where he is.
bool WaitsUnseen(const uint8_t* base, uint32_t person) { return RunInAt(Rd32(base + kMatchClock), int(person), 0, kCue); }

// A scene of the match itself (the scenario object 0x82EC4B54, phase 0x82EC4B50 +16 = 2): the game picks one for some matches, loads its cast
// a second or two after the bell (sub_825BDFD8: hidden, in the middle of the ring, no motion), and sub_825B4730 waits for a quiet moment, then
// fades out, shows them and plays it at the ring. +380 is its step: 0 to 2 waiting, 3 to 10 the fade and the setting up, 11 played.
constexpr uint32_t kScenario = 0x82EC4B54, kScenarioState = 0x82EC4B50;
constexpr uint32_t kSceneFades = 3, kScenePlayed = 11;
uint32_t MatchSceneStep(const uint8_t* base) {  // (kScenePlayed too where there is none)
  const uint32_t s = Rd32(base + kScenario), state = Rd32(base + kScenarioState);
  if (!s || !state || Rd32(base + state + 16) != 2 || !Rd32(base + s + 36)) return kScenePlayed;
  return std::min(Rd32(base + s + 380), kScenePlayed);
}

bool IsAway() { return g_away.trip == Trip::kArriving || g_away.trip == Trip::kRoom || g_away.trip == Trip::kLeaving; }

// A tag match with men on the apron (option +58). A man's tag state is his +446: 0 the one in the match, 1 the partner outside, 8 a partner who
// came in without a tag, 4 and 5 out of the match. The game lets nobody tag while either of the two is outside the ring (sub_822A9C88: +444), so
// there is no tag backstage.
constexpr uint8_t kNotIn = 1, kRunInIn = 3;  // (tag states, +446: a partner outside and at the start whoever has a role, sub_822A5048; a run-in who came in, sub_82249588)
bool IsPartner(const uint8_t* base, uint32_t f) { return (base[kLive + 58] & 0x7F) && base[f + 446] != 0 && base[f + 446] != kRunInIn; }
// (his role, +2624: 0 a wrestler, 1 the special referee, 2 a manager, 3 a gauntlet's next man, a run-in, or a second, who is
// loaded with the match, walks up the ramp by himself and is taken out at its top)
constexpr uint32_t kSpecialReferee = 1, kManager = 2, kEntrant = 3;
bool InGauntlet(const uint8_t* base) { return base[kLive] == 0x52 || base[kLive] == 0x58; }  // (Slobber Knocker, Gauntlet Eliminator too)
bool IsOut(const uint8_t* base, uint32_t f) { return base[f + 446] == 4 || base[f + 446] == 5; }  // (eliminated: he may still be walking away)
// He is leaving (+1520, set by sub_822681F0): he walks up the ramp by himself, and at its top the computer's script takes him away for good and clears
// the mark (sub_82803800, sub_82800800: unseen, at 200 0 0).
bool SentOut(const uint8_t* base, uint32_t f) { return base[f + 1520] != 0; }
// Role 3 is one of the match in a gauntlet, or once his tag state isn't 1 any more: a run-in who came in has 0 or 3 (sub_82249588). The second keeps 1.
bool InTheMatch(const uint8_t* base, uint32_t f) { return InGauntlet(base) || base[f + 446] != kNotIn; }
bool OnTheSide(const uint8_t* base, uint32_t f) {
  const uint32_t role = Rd32(base + f + 2624);
  return IsPartner(base, f) || IsOut(base, f) || (role && !(role == kEntrant && InTheMatch(base, f))) || SentOut(base, f);
}
// (his controller, +2592: +64 is set where the computer plays him. The port alone doesn't tell: the game gives a computer man a player's number too)
bool HasAi(const uint8_t* base, uint32_t f) {
  const uint32_t control = Rd32(base + f + 2592);
  return control >= 0x10000u && control < 0xF0000000u && Rd32(base + control + 64) != 0;
}
// (online only this PC's own player is sure to have a pad here: who has a word in the lockstep is a player, the same in every game)
bool ByPlayer(const uint8_t* base, uint32_t f) {
  if (IsOnline()) {
    uint32_t word = 0;
    for (uint32_t i = 0; i < 6; ++i)
      if (Rd32(base + kPeople + 4 * i) == f) return svr2011::OnlineAccessWord(i, &word) && !HasAi(base, f);
    return false;
  }
  return Rd32(base + f + 2584) && !room::ComputerMan(base, f) && !HasAi(base, f);
}
// The two in the match go, and the special referee, a player's or the computer's (the user, 28 Dec: he should follow; the computer's stayed until then). A partner, a manager
// or one who is eliminated keeps his place at the ring, unseen and still, and nothing of it has to be given up or taken again: of them only a player's goes along,
// when he stands on the floor (a partner: he left the apron himself). A referee in the room counts nothing: a cover is good inside the ring only (sub_82243E38), or in
// falls count anywhere, and there his own slaps count, as at the ring.
bool WaitsAtRing(const uint8_t* base, uint32_t f) {
  if (!OnTheSide(base, f)) return false;
  if (SentOut(base, f)) return true;
  const uint32_t role = Rd32(base + f + 2624);
  const bool own = role < kEntrant && (base[f + 446] == kNotIn || (role && !base[f + 446]));  // (not one who is out of the match)
  return !(own && (role == kSpecialReferee || (ByPlayer(base, f) && base[f + 444] == 1)));
}

// Is he left out of a trip? At the ring: one who is loaded and not in the match yet. The run-ins' task isn't the only one that loads somebody
// (27 Dec, BA21 on m16: a man of another one's in the middle of the ring, motion 0 from frame 125 on, came along and stood in the room for
// 27 s). The game's own word for him: not shown (+476). On the way back: whoever isn't in the room. (That other one is most likely a scene of the match: MatchSceneStep.)
bool StaysOut(const uint8_t* base, uint32_t person) {
  const uint32_t f = Rd32(base + kPeople + 4 * person);
  if (!f || WaitsUnseen(base, person)) return true;
  if (IsAway()) return !svr2011::BackstageAccessRoomAt(base, RdF(base + f + 288), RdF(base + f + 296));
  if (WaitsAtRing(base, f)) return true;
  if (InGauntlet(base) && Rd32(base + f + 2624) == kEntrant && !Rd32(base + f + 476)) return true;  // (he waits for his turn, whatever motion he has left)
  return !Rd32(base + f + 476) && !(Rd32(base + f + 212) & 0x7FFF);
}

// Is a gauntlet's next man on his way: shown by the entry task (sub_82328AA0) and not in the ring yet? The way backstage is shut until he is in, as
// for a run-in.
bool EntrantComes(const uint8_t* base) {
  if (!InGauntlet(base)) return false;
  bool comes = false;
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kPeople + 4 * i);
    const bool shown = f && Rd32(base + f + 304) && Rd32(base + f + 476);
    g_away.been_in[i] = shown && (g_away.been_in[i] || !base[f + 444]);
    comes |= shown && !g_away.been_in[i] && Rd32(base + f + 2624) == kEntrant && !base[f + 446];
  }
  return comes;
}

thread_local int t_place = -1;  // (the collision asked for: -1 the game's own answer)

uint32_t ShownByte(uint32_t stage, uint32_t model) { return stage + 1156 + 12 * model + 8; }
uint32_t ScreenByte(uint32_t stage, uint32_t i) { return stage + 5944 + 12 * i + 8; }  // (sub_821828D0: 800-808)

// The room's light. Its walls have their light in their colours and want a flat fill of 2 in light set 100 (hctp_light.py), which the room's
// own bank has. The arena's file brings its own two: 30000, and from the bell on 31010 (sub_82250C58), whose set 100 is brown. While
// everybody is away nothing else is drawn with that set: written over in the copy that is drawn, put back at the ring.
constexpr uint32_t kLightBank = 0x82EC1A84;
constexpr uint32_t kSetColours[6] = {128, 144, 160, 176, 304, 320};  // (four lights, two fills)
constexpr float kRoomFill = svr2011::kAccessRoomFill;
struct Fill {
  uint32_t set = 0;
  float was[18] = {}, wrote[18] = {};
} g_fill;
// again: the game has just made its copies anew.
void LightRoom(uint8_t* base, bool away, bool again = false) {
  if (!away && !g_fill.set) return;
  const uint32_t set = svr2011::sym::StageLightSet(base);
  if (set != g_fill.set) g_fill = {};  // (another bank: nothing of ours in it)
  if (!set) return;
  const auto at = [&](size_t k) { return set + kSetColours[k / 3] + 4 * uint32_t(k % 3); };
  bool ours = g_fill.set != 0;
  for (size_t k = 0; k < 18 && ours; ++k) ours = RdF(base + at(k)) == g_fill.wrote[k];
  if (!away) {
    for (size_t k = 0; k < 18 && ours; ++k) WrF(base + at(k), g_fill.was[k]);
    g_fill = {};
    return;
  }
  if (!ours && !again && g_fill.set && room::g_woken && Access().way->sym) return;  // (the alarm's red, sym_effects.cpp: the bank's own comes with 'again')
  if (!ours && !again && g_fill.set && room::RoomLit()) return;  // (one of the room's objects changes it: not the ring's own, nor ours to write over)
  const float strength = RdF(base + Rd32(base + kLightBank) + 352);  // (the bank's own factor on every colour)
  for (size_t k = 0; k < 18; ++k) {
    if (!ours) g_fill.was[k] = RdF(base + at(k));  // (the game has made it again)
    g_fill.wrote[k] = k < 12 ? 0.0f : kRoomFill * strength;
    WrF(base + at(k), g_fill.wrote[k]);
  }
  if (!g_fill.set) REXLOG_INFO("backstage access: the room's light - set 100's fill {:.2f} {:.2f} {:.2f} made flat {:.2f}", g_fill.was[12],
                               g_fill.was[13], g_fill.was[14], g_fill.wrote[12]);
  g_fill.set = set;
}

// The room's models off; how many were on.
int HideModels(uint8_t* base, uint32_t stage) {
  int n = 0;
  for (uint32_t i = 0; i < kNumModels; ++i) {
    if (!Access().Ours(i)) continue;
    uint8_t& b = base[ShownByte(stage, i)];
    n += b >> 7;
    b &= 0x7F;
  }
  return n;
}

// An element of an object package: `e`'s draw word and its two objects' show words (sub_824B4198 writes those).
uint32_t ShowWord(uint8_t* base, uint32_t e, uint32_t at) {
  const uint32_t obj = Rd32(base + e + at);
  return obj ? Rd32(base + obj + 1124) : 0;
}
void SetShowWord(uint8_t* base, uint32_t e, uint32_t at, uint32_t show) {
  if (const uint32_t obj = Rd32(base + e + at)) Wr32(base + obj + 1124, show);
}

template <class F>
void EachElement(uint8_t* base, F&& f) {
  const uint32_t mgr = Rd32(base + kObjectMgr), n = mgr ? Rd32(base + mgr + 16) : 0;
  for (uint32_t i = 0; i < n && i < 400; ++i)
    if (const uint32_t e = Rd32(base + mgr + 20 + 4 * i)) f(e, Rd32(base + e + 76));
}

// The rooms' records out of the room mod's hctp.txt (dir; empty: no mod). Its line: number, first and last model, first and last object: a record
// is an object's number less 900. A mod with one room has no such line: all in it is the room's.
void ReadRecords(const std::string& dir) {
  const int want = Access().way->room;
  constexpr float kPad = 15.0f;
  g_records = nullptr;
  g_world.clear();
  Records plain;
  plain.number = want;
  if (!dir.empty()) {
    std::ifstream in(std::filesystem::path(dir) / "hctp.txt");
    for (std::string l; std::getline(in, l);) {
      std::istringstream ls(l);
      std::string what, kind, skip;
      ls >> what;
      if (what == "room") {
        int lo = 0, hi = 0;
        uint32_t first = 0, last = 0;
        Records r;
        if (!(ls >> r.number >> lo >> hi >> first >> last)) continue;
        if (hi >= lo) r.model_first = uint32_t(lo), r.model_last = uint32_t(hi);
        ls >> what;
        float box[4] = {};
        for (float& v : box) ls >> v;
        if (ls && box[0] < box[1] && box[2] < box[3]) r.grid[0] = box[0] - kPad, r.grid[1] = box[2] - kPad, r.grid[2] = box[1] + kPad, r.grid[3] = box[3] + kPad;
        if (int a = 0, b = -1; ls >> a >> b && a >= 0) r.tri_first = a, r.tri_last = b;
        if (first >= 1000 && last >= first) r.first = first - 900, r.last = last - 900;
        g_world.push_back(std::move(r));
        continue;
      }
      Records& r = g_world.empty() ? plain : g_world.back();
      if (what == "behind") {
        for (int m = 0; ls >> m;)
          if (m >= 0) r.behind.insert(uint32_t(m));
      } else if (what == "prop" && ls >> skip >> skip >> kind && kind == "shutter") {
        uint32_t a = 0, b = 0;
        if (const size_t at = l.find("recs="); at != std::string::npos && std::sscanf(l.c_str() + at, "recs=%u,%u", &a, &b) == 2) r.off.insert(b);
      }
    }
  }
  auto it = std::find_if(g_world.begin(), g_world.end(), [&](const Records& r) { return r.number == want; });
  if (it == g_world.end()) g_world.push_front(std::move(plain)), it = g_world.begin();
  const Records& r = *it;
  g_records = &r;
  if (r.last) REXLOG_INFO("backstage access: room {} has the records {}-{}, {} of them off at its start; {} models stay hidden", want, r.first, r.last, r.off.size(), r.behind.size());
  else if (g_world.size() == 1) REXLOG_INFO("backstage access: {} has room {} alone - every object of its package is the room's", dir, want);
  else REXLOG_WARN("backstage access: no records of room {} in {} - every object of the package will be shown", want, dir);
}
// The room they are in: a door may have led on (hctp/world.cpp, SwitchRoom).
int RoomNow() { return room::g_woken && room::Cur().number ? room::Cur().number : Access().way->room; }
void FollowRoom() {
  if (Rec().number == RoomNow()) return;
  for (const Records& r : g_world)
    if (r.number == RoomNow()) {
      REXLOG_INFO("backstage access: room {} is shown now, records {}-{}, triangles {}-{}", r.number, r.first, r.last, r.tri_first, r.tri_last);
      g_records = &r;
      return;
    }
}
bool OfTheRoom(uint32_t record) { return !Rec().last || (record >= Rec().first && record <= Rec().last && !Rec().off.count(record)); }

// All rooms of a world lie one over the other, and in the arena's file they have one collision together: the others' triangles out of it, as
// RoomCollision (hctp/world.cpp) does it in the rooms' own matches.
void OnlyThisRoom(uint8_t* base, uint32_t stage) {
  const uint32_t trip = Rd32(base + stage + kTrip + 4 * kRoomPlace);
  room::NewRingStage();
  if (!trip || Rec().tri_last < Rec().tri_first) return;  // (one room alone too: the winter Corridor is the last of its file, those before it come along)
  const uint32_t n = Rd32(base + trip + 176), list = Rd32(base + trip + 180);
  uint32_t out = 0;
  for (uint32_t i = 0; i < n; ++i) {
    if (int(i) >= Rec().tri_first && int(i) <= Rec().tri_last) continue;
    if (const uint32_t t = Rd32(base + list + 4 * i)) {
      room::g_lifted[t] = {RdF(base + t + 12), RdF(base + t + 28)};  // (the room's code may ask for them whole: RoomCollision)
      WrF(base + t + 12, 1.0e6f), WrF(base + t + 28, 1.0e6f), ++out;
    }
  }
  REXLOG_INFO("backstage access: the collision of all rooms is there, {} triangles; {} of the other rooms' taken out", n, out);
}

// The least memory left since the stage was loaded, for the log at its end.
uint32_t g_least_free = ~0u;
void NoteMemory() {
  if (const uint32_t mb = svr2011::ConsoleMemoryFree()) g_least_free = std::min(g_least_free, mb);
}

// An element of the room's package off, and kept as the game has it for when the room is shown. Was it on? (g_objects_mutex held)
bool HoldElement(uint8_t* base, uint32_t e) {
  const std::array<uint32_t, 4> has = {Rd32(base + e + 16), Rd32(base + e + 20), ShowWord(base, e, 100), ShowWord(base, e, 104)};
  auto& kept = g_room_objects[e];
  for (size_t k = 0; k < 4; ++k)
    if (has[k]) kept[k] = has[k];
  Wr32(base + e + 16, 0), Wr32(base + e + 20, 0);
  SetShowWord(base, e, 100, 0), SetShowWord(base, e, 104, 0);
  return has[0] || has[1];
}

// Log only, once a match, with the room's objects there: what the room's own code would find (step B). It asks for an object by its record and gets the first
// of all packages (sub_824B0DC8), so a record the arena has as well would be the arena's; and it plays motions 12500 to 13999 from the banks listed at
// 0x82E3CC40 (68 places; a bank's motions at +276, 16 bytes each, the number in the first half word, their count at +272).
void LogFinds(uint8_t* base) {
  std::map<uint32_t, uint32_t> first;            // (record -> the slot the search ends in)
  std::map<uint32_t, int> kinds;                 // (+68 of the room's)
  std::set<uint32_t> room, twice;
  std::string both;
  EachElement(base, [&](uint32_t e, uint32_t slot) {
    const uint32_t rec = Rd32(base + e + 72);
    first.try_emplace(rec, slot);
    if (slot != kRoomSlot) return;
    if (!room.insert(rec).second) twice.insert(rec);
    ++kinds[Rd32(base + e + 68)];
  });
  int wrong = 0, own = 0, missing = 0;
  for (const uint32_t rec : room)
    if (first[rec] != kRoomSlot && ++wrong <= 12) both += fmt::format(" {}", rec);
  for (uint32_t rec = Rec().first; Rec().last && rec <= Rec().last; ++rec) ++(room.count(rec) ? own : missing);
  std::string kind;
  for (const auto& [k, n] : kinds) kind += fmt::format(" {}: {}", k, n);
  REXLOG_INFO("backstage access: finds - {} records of the room's package, by kind{}; {} of them are the arena's by the game's search{}{}; {} twice; of this room's "
              "{} there, {} not", room.size(), kind, wrong, wrong ? ":" : "", both, twice.size(), own, missing);
  const auto ok = [](uint32_t p) { return p >= 0x10000u && p < 0xFFF00000u; };
  const auto at = [&](uint32_t a) { return base + a + REX_PHYS_HOST_OFFSET(a); };
  const uint32_t list = Rd32(base + 0x82E3CC40u);
  std::string banks;
  int with = 0;
  for (uint32_t k = 0; ok(list) && k < 68; ++k) {
    uint32_t b = Rd32(at(list + 4 * k));
    if (!ok(b)) continue;
    if (Rd32(at(b)) != 0x734B4D59 && Rd32(at(b)) != 0x73424D59) b -= 16;
    const uint32_t n = Rd32(at(b + 272));
    if (!n || n > 65536) continue;
    uint32_t in = 0, lo = 0, hi = 0;
    for (uint32_t i = 0; i < n; ++i)
      if (const uint32_t id = Rd32(at(b + 276 + 16 * i)) >> 16; id >= 12500 && id < 14000) lo = in++ ? lo : id, hi = id;
    if (in) ++with, banks += fmt::format(" place {}: {} of {} ({}-{})", k, in, n, lo, hi);
  }
  if (with) REXLOG_INFO("backstage access: finds - motions 12500 to 13999 in the banks:{}", banks);
  else REXLOG_WARN("backstage access: finds - no motion 12500 to 13999 in any bank of {:08X}: nothing of the room's could play", list);
}

// The near walls of the room they are in. Their letter in the stage list is w: play's pictures leave such a model out, whatever its shown bit says. A room's own match
// takes the letter off for a fixed camera or a door scene (hctp/doorscene.cpp, BehindDoors); so here too (bit 2 of the flag byte, sub_8252FED8 [C asm]).
void ShowBehind(uint8_t* base, uint32_t stage) {
  for (const uint32_t own : Rec().behind) {
    const int i = svr2011::BackstageRoomModel(int(own));
    if (i < 0 || !g_room_model[size_t(i)] || own < Rec().model_first || own > Rec().model_last) continue;
    uint8_t &shown = base[ShownByte(stage, uint32_t(i))], &letters = base[ShownByte(stage, uint32_t(i)) - 2];
    if (g_behind_shown) shown |= 0x80, letters &= 0xFD;
    else shown &= 0x7F, letters |= 2;
  }
}

// The arena not seen, the room seen. Each update while away: what the game shows again goes off again.
void ShowRoom(uint8_t* base, uint32_t stage) {
  FollowRoom();
  for (uint32_t i = 0; i < kNumModels; ++i) {
    uint8_t& b = base[ShownByte(stage, i)];
    if (Access().Ours(i)) {
      const uint32_t own = Access().Own(i);
      if (g_room_model[i] && own >= Rec().model_first && own <= Rec().model_last && !Rec().behind.count(own)) b |= 0x80;
      else b &= 0x7F;
    } else {
      g_away.shown[i] |= b & 0x80;
      b &= 0x7F;
    }
  }
  ShowBehind(base, stage);
  for (uint32_t i = 0; i < g_away.screens.size(); ++i) {
    uint8_t& b = base[ScreenByte(stage, i)];
    g_away.screens[i] |= b & 0x80;
    b &= 0x7F;
  }
  LightRoom(base, true);
  room::AccessLightMen(base);  // (nothing in the update of the arrival: they aren't away yet, it is black)
  int on = 0;
  std::lock_guard lock(g_objects_mutex);
  EachElement(base, [&](uint32_t e, uint32_t slot) {
    if (slot == kRoomSlot) {
      // (with the room's own code awake it knows what is there and what of it is seen: broken pieces, what waits hidden)
      bool shown = true;
      if (!(room::g_woken && room::RoomRecord(int(Rd32(base + e + 72)), &shown)) && !OfTheRoom(Rd32(base + e + 72))) return void(HoldElement(base, e));
      ++on;
      const auto it = g_room_objects.find(e);
      if (it == g_room_objects.end()) return;
      Wr32(base + e + 16, it->second[0]), Wr32(base + e + 20, it->second[1]);
      SetShowWord(base, e, 100, shown ? it->second[2] : 0), SetShowWord(base, e, 104, shown ? it->second[3] : 0);
    } else if (slot == kArenaSlot) {
      const uint32_t draw = Rd32(base + e + 16), a = ShowWord(base, e, 100), b = ShowWord(base, e, 104);
      if (!draw && !a && !b) return;
      auto& was = g_away.objects[e];
      if (draw) was[0] = draw;
      if (a) was[1] = a;
      if (b) was[2] = b;
      was[3] = Rd32(base + e + 72);
      Wr32(base + e + 16, 0), SetShowWord(base, e, 100, 0), SetShowWord(base, e, 104, 0);
    }
  });
  g_away.room_objects = on;
}

// The arena as it was. (The room goes off by BackstageAccessUpdate.)
void ShowArena(const PPCContext& ctx, uint8_t* base, uint32_t stage) {
  for (uint32_t i = 0; i < kNumModels; ++i)
    if (g_away.shown[i]) base[ShownByte(stage, i)] |= 0x80;
  for (uint32_t i = 0; i < g_away.screens.size(); ++i)
    if (g_away.screens[i]) base[ScreenByte(stage, i)] |= 0x80;
  LightRoom(base, false);
  room::AccessLightBack(ctx, base);
  EachElement(base, [&](uint32_t e, uint32_t slot) {
    const auto it = slot == kArenaSlot ? g_away.objects.find(e) : g_away.objects.end();
    if (it == g_away.objects.end() || it->second[3] != Rd32(base + e + 72)) return;  // (loaded anew since: another one in the same place)
    if (it->second[0]) Wr32(base + e + 16, it->second[0]);
    if (it->second[1]) SetShowWord(base, e, 100, it->second[1]);
    if (it->second[2]) SetShowWord(base, e, 104, it->second[2]);
  });
}

// Is a referee among those who are shown? (away: the special referee, who is in the room too)
bool RefereeThere(const uint8_t* base) {
  for (uint32_t i = 0; i < 9; ++i)
    if (const uint32_t f = Rd32(base + kPeople + 4 * i); f && Rd32(base + f + 2624) == kSpecialReferee && Rd32(base + f + 476)) return true;
  return false;
}

// Who isn't in the trip but would go on at the ring: the referee, the announcers, partners and managers. His show word (+476) is 0, and the
// middle of his update (sub_82214790: place, area, the match's rules for him) is left out by the game itself. The 116 things a man can begin
// (sub_822EE2E0) are not: BackstageAccessHolds.
void HideOthers(uint8_t* base) {
  for (uint32_t i = 0; i < 9; ++i) {
    if (i < 6 && !g_away.held[i]) continue;
    const uint32_t man = Rd32(base + kPeople + 4 * i);
    Away::Hidden& h = g_away.hidden[i];
    if (h.man != man) {
      h = {man, 0};
      if (man) h.x = RdF(base + man + 288), h.y = RdF(base + man + 292), h.z = RdF(base + man + 296), h.in = base[man + 441], h.area = base[man + 444];
    }
    if (!man) continue;
    if (const uint32_t show = Rd32(base + man + 476)) h.show = show, Wr32(base + man + 476, 0);
  }
}
void ShowOthers(uint8_t* base) {
  for (uint32_t i = 0; i < 9; ++i) {
    if (const Away::Hidden& h = g_away.hidden[i]; h.man && h.man == Rd32(base + kPeople + 4 * i) && h.show) Wr32(base + h.man + 476, h.show);
    g_away.hidden[i] = {};  // (the next trip notes it anew: the game may hide him itself until then)
  }
  g_away.held.fill(false);
}

// The referee where he stood at the departure, if something in the rooms has moved him, unseen as he was: SYM's train seated him with everybody aboard, and
// after the way back he walked about behind the stage (tm23_e7city). A second safety; after PlaceAll, whose arrival holds him too.
void RefereeBack(PPCContext& ctx, uint8_t* base, const Away::Hidden& was) {
  const uint32_t f = Rd32(base + kPeople + 4 * 6);
  if (!f || f != was.man || !was.show || !Rd32(base + f + 304)) return;
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
  if (std::hypot(x - was.x, z - was.z) < 1.0f) return;
  REXLOG_WARN("backstage access: the referee was moved while they were away, to ({:.1f} {:.1f} {:.1f}); back to ({:.1f} {:.1f} {:.1f})", x, y, z, was.x, was.y, was.z);
  base[f + 441] = was.in, base[f + 444] = was.area;
  room::ArriveAt(ctx, base, f, was.x, was.y, was.z, room::YawToward(-was.x, -was.z), "the referee's place");
}

// Can everybody be taken along now: nobody in a move with another, in a pin or up on something? why: who not.
bool AllFree(uint8_t* base, std::string* why) {
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kPeople + 4 * i);
    if (!f || !Rd32(base + f + 304) || StaysOut(base, i)) continue;
    const room::FState s = room::ReadState(base, f);
    if (!s.paired && Rd32(base + f + 516) != 2 && (s.py > kHighest || (room::g_woken && IsAway()))) continue;  // (in the room its own code stands him up: RoomSleep)
    *why = fmt::format("fighter {} is {} (act {}, y {:.1f})", i, s.paired ? "in a move" : s.py > kHighest ? "in a pin" : "up on something", s.act, s.py);
    return false;
  }
  return true;
}

// The room's camera, as its 'cam' line has it.
room::CamParams RoomCamera() {
  // (the room the doors led to, by the mod's own 'cam' line; a set without one for it: the way's numbers)
  if (room::g_woken)
    if (const room::CamParams own = room::SymParams(RoomNow()); own.has_zero && (own.fit || Access().way->sym)) return own;
  const Way& way = *Access().way;
  room::CamParams cam;
  cam.fit = !way.sym, cam.has_zero = true, cam.zero[0] = way.zero[0], cam.zero[1] = way.zero[1];
  cam.turns = way.sym, cam.pivot[0] = way.zero[0], cam.pivot[2] = way.zero[1];
  return cam;
}

// The men in the room, and their hips.
int MenThere(const uint8_t* base, uint32_t who[8], float hips[8][3]) {
  int men = 0;
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kPeople + 4 * i), body = f ? Rd32(base + f + 304) : 0;
    if (!body || StaysOut(base, i)) continue;
    for (uint32_t k = 0; k < 3; ++k) hips[men][k] = RdF(base + body + 4 * k);
    const float feet = RdF(base + f + 292);
    if (std::fabs(hips[men][1] - feet) < 0.05f) hips[men][1] = feet - 8.0f;  // (just placed: his body is at his feet)
    who[men++] = f;
  }
  return men;
}

// SYM's camera goes on by the match's updates. (Decided, the match's clock stands and the men go on: one step each time.)
void StepCamera(uint8_t* base, uint32_t steps, bool over) {
  if (!Access().way->sym || room::g_woken) return;  // (awake the room's own code steps it: UpdateSymCamera)
  uint32_t who[8] = {};
  float hips[8][3];
  const int men = MenThere(base, who, hips);
  room::AccessSymStep(base, RoomCamera(), Access().way->room, who, hips, men, over ? 1 : int(std::min(steps, 4u)));
}

struct Gate {
  float at[3], reach;
};
bool SidesAtRing() { return Access().way->sides && Access().at.sides; }
std::vector<Gate> GatesAtRing() {
  const auto& at = Access().at;
  std::vector<Gate> g = {{{at.gate[0], at.gate[1], at.gate[2]}, at.reach}};
  if (SidesAtRing()) g.push_back({{-svr2011::kSideX, at.gate[1], at.gate[2]}, at.reach}), g.push_back({{svr2011::kSideX, at.gate[1], at.gate[2]}, at.reach});
  return g;
}
std::vector<Gate> GatesInRoom() {
  const Way& way = *Access().way;
  std::vector<Gate> g = {{{way.gate[0], way.gate[1], way.gate[2]}, 10.0f}};
  for (int k = 0; way.sides && k < 2; ++k) g.push_back({{way.sides[k].gate[0], way.sides[k].gate[1], way.sides[k].gate[2]}, 10.0f});
  return g;
}

// Can a trip start: is everything of the room there? Online: in every game, from an agreed step on.
bool RoomReady() { return IsOnline() ? svr2011::OnlineAccessOpen() : g_seen; }

uint32_t g_gate_held[6] = {};  // (each player's buttons at the last look: AtGate)
// The player at one of the gates (-1: none), which one, and whether he pressed Y just now.
int AtGate(uint8_t* base, const std::vector<Gate>& gates, int* which, bool* pressed) {
  uint32_t (&held)[6] = g_gate_held;
  const bool online = IsOnline();
  int who = -1;
  *pressed = false;
  // One of those in the match decides; a partner, a manager or a referee only where no player wrestles.
  bool wrestles = false;
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t f = Rd32(base + kPeople + 4 * i)) wrestles |= Rd32(base + f + 304) && ByPlayer(base, f) && !OnTheSide(base, f);
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kPeople + 4 * i), pad = f ? Rd32(base + f + 2584) : 0;
    uint32_t word = 0;
    const bool has = online ? f && svr2011::OnlineAccessWord(i, &word) : pad != 0;
    const uint32_t down = online ? word & 0xFFFF : pad ? uint32_t(base[pad + 50]) << 8 | base[pad + 51] : 0, now = down & ~held[i];
    held[i] = down;
    if (!has || who >= 0 || !ByPlayer(base, f) || (wrestles && OnTheSide(base, f))) continue;
    const room::FState s = room::ReadState(base, f);
    if (!room::OnFeet(s.pose)) continue;
    const auto at = std::find_if(gates.begin(), gates.end(), [&](const Gate& g) {
      return std::fabs(s.px - g.at[0]) <= g.reach && std::fabs(s.py - g.at[1]) <= g.reach && std::fabs(s.pz - g.at[2]) <= g.reach;
    });
    if (at == gates.end()) continue;
    who = int(i), *which = int(at - gates.begin()), *pressed = now & room::kButtonY;
  }
  return who;
}

// Everybody to `spots` by his place in the match, each turned to the other of his pair of places (HCTP's way), alone `yaw`. In the black.
int PlaceAll(PPCContext& ctx, uint8_t* base, const float (*spots)[2], float y, float yaw, const char* why) {
  room::NoteRoots(ctx, base);
  bool out[6];  // (asked before anybody is moved: it goes by where he stands)
  for (uint32_t i = 0; i < 6; ++i) out[i] = StaysOut(base, i);
  // (his place is his number in the match; with partners, managers or a special referee about, those in the match take the first pair, so that they face each other)
  int seat[6] = {-1, -1, -1, -1, -1, -1};
  bool taken[6] = {};
  bool sides = false;
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t f = Rd32(base + kPeople + 4 * i)) sides |= Rd32(base + f + 304) && OnTheSide(base, f);
  for (int pass = 0, next = 0; pass < 2; ++pass)
    for (uint32_t i = 0; i < 6; ++i) {
      const uint32_t f = Rd32(base + kPeople + 4 * i);
      if (!f || !Rd32(base + f + 304) || out[i] || OnTheSide(base, f) != (pass == 1)) continue;
      seat[i] = sides ? next++ : int(i), taken[seat[i]] = true;
    }
  int men = 0;
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kPeople + 4 * i);
    if (!f || !Rd32(base + f + 304)) continue;
    if (out[i]) {
      REXLOG_INFO("backstage access: fighter {} (person {}) isn't taken along - tag state {}, shown {}, act {}, at ({:.1f} {:.1f} {:.1f})", i, Rd32(base + f + 80),
                  base[f + 446], Rd32(base + f + 476), Rd32(base + f + 212) & 0x7FFF, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296));
      continue;
    }
    // (a weapon in his hands goes with him on HCTP's way, as through its doors; on SYM's ways no weapon goes through the gate, either way: SYM's own rule, the user's
    // yes of 28 Dec. Let go here, before he is moved: it lies on the side it belongs to, so the ring keeps its own and the room lays its own out anew at the next arrival.
    // A ladder or a table stays behind on every way)
    if (const uint32_t held = Rd32(base + f + 1828), w = held < 72 ? Rd32(base + kWeapons + 4 * held) : 0; w) {
      const uint32_t type = Rd32(base + w + 1156);
      const bool stays = Access().way->sym || type == kLadderType || type == kTableType;
      REXLOG_INFO("backstage access: fighter {}'s weapon {} (type {}) {}", i, held, type, stays ? "is put down here" : "goes with him");
      if (stays) room::LetGoOfWeapon(ctx, base, f);
    }
    const uint32_t at = uint32_t(seat[i]), to = at ^ 1u;
    const float x = spots[at][0], z = spots[at][1];
    base[f + 441] = 1, base[f + 444] = 1;  // (outside the ring: the walk test by the stage's collision)
    room::ArriveAt(ctx, base, f, x, y, z, taken[to] ? room::YawToward(spots[to][0] - x, spots[to][1] - z) : yaw, why);
    ++men;
  }
  room::ArriveFade(true), room::g_fade.store(1.0f);
  return men;
}

// Where each of them stood at the ring as they left. A RESTART sets a man's state and height anew but not his x and z (sub_822A5930, sub_822A5048): who has no place
// of his own at the start - an ally who had come in - would stand in the room (F2 on m22: the second at 130.9 -415.5). He is put back where he had been.
struct LeftFrom {
  uint32_t man = 0;
  float x = 0, y = 0, z = 0;
  uint8_t in = 0, area = 0;  // (+441, +444)
  bool aboard = false;       // (shut in on SYM's train at the last update: it leaves past the room's line, up to the ring)
  float ride[2] = {};        // (where: x, z)
};
std::array<LeftFrom, 6> g_left_from{};
bool g_look_for_left = false;  // (a new start from the room: looked at once, at its first update)
void NoteRide(const uint8_t* base) {
  for (uint32_t i = 0; i < 6; ++i) {
    LeftFrom& l = g_left_from[i];
    const uint32_t f = Rd32(base + kPeople + 4 * i);
    l.aboard = f && f == l.man && !g_away.held[i] && svr2011::sym::OnTrain(f);
    if (l.aboard) l.ride[0] = RdF(base + f + 288), l.ride[1] = RdF(base + f + 296);
  }
}
void BringBackLeft(PPCContext& ctx, uint8_t* base, uint32_t clock) {
  g_look_for_left = false;
  bool seen = false, any = false;
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kPeople + 4 * i);
    const LeftFrom& l = g_left_from[i];
    if (!f || f != l.man || !Rd32(base + f + 304)) continue;
    constexpr float kNear = 6.0f;  // (the train goes on by 2 at most between the last look and the new start)
    const bool rode = l.aboard && std::fabs(RdF(base + f + 288) - l.ride[0]) < kNear && std::fabs(RdF(base + f + 296) - l.ride[1]) < kNear;
    if (!svr2011::AccessRoomPlace(RdF(base + f + 288), RdF(base + f + 296)) && !rode) continue;
    const bool shown = Rd32(base + f + 476) != 0;
    REXLOG_INFO("backstage access: a new start, fighter {} was still in the room's place at frame {} ({:.1f} {:.1f} {:.1f}) - role {}, tag state {}, {}; to ({:.1f} {:.1f} {:.1f})", i, clock,
                RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296), Rd32(base + f + 2624), base[f + 446], shown ? "shown" : "unseen", l.x, l.y, l.z);
    if (!any) room::ForgetArrival(), room::NoteRoots(ctx, base);
    base[f + 441] = l.in, base[f + 444] = l.area;
    room::ArriveAt(ctx, base, f, l.x, l.y, l.z, room::YawToward(-l.x, -l.z), "a new start");
    any = true, seen |= shown;
  }
  if (!any) return;
  if (seen) g_away.trip = Trip::kReturning;  // (held there until he stands, as on the way back)
  else room::ForgetArrival();
}

void Arrive(PPCContext& ctx, uint8_t* base, uint32_t stage) {
  g_away.shown.fill(0), g_away.screens.fill(0), g_away.objects.clear();
  ShowRoom(base, stage);
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t f = Rd32(base + kPeople + 4 * i)) {
      g_away.held[i] = Rd32(base + f + 304) && WaitsAtRing(base, f);
      g_left_from[i] = {f, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296), base[f + 441], base[f + 444]};
      REXLOG_INFO("backstage access: fighter {} at the departure - team {}, role {}, tag state {}, port {}, {}, leaving {}, told {}, act {}, at ({:.1f} {:.1f} {:.1f}){}", i,
                  Rd32(base + f + 1800), Rd32(base + f + 2624), base[f + 446], Rd32(base + f + 1152), HasAi(base, f) ? "the computer's" : "no AI",
                  base[f + 1520], base[f + 1523], Rd32(base + f + 212) & 0x7FFF, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296),
                  g_away.held[i] ? " - waits at the ring" : "");
    }
  const Way& way = *Access().way;
  const SideGate* side = g_away.by > 0 && way.sides ? &way.sides[g_away.by - 1] : nullptr;
  const int men = PlaceAll(ctx, base, side ? side->spots : way.spots, side ? side->gate[1] : way.gate[1], side ? side->yaw : way.yaw, "backstage from the ring");
  room::RestartSymCamera(), room::g_stick_way = 3.14159274f;
  HideOthers(base);  // (after the lines about who stays: they say whether he is shown)
  g_away.trip = Trip::kArriving, g_away.there = g_away.waited = 0;
  if (svr2011::BackstageRoomAwake()) {  // (from here on the room's own code: hctp.h, RoomWake)
    svr2011::KeepFightBox(base);
    const auto saved = ctx;
    // (a mod of one room, SYM's Plaza B, says in its manifest alone what lies there and how far the room goes: no `spawn` and no `room` line. In its own match the game
    // makes the weapons and the box from it; here it has to be done)
    const svr2011::BackstageRow& row = svr2011::BackstageRows()[size_t(svr2011::BackstageRoomRow())];
    const bool alone = !room::World();
    if (alone && room::Cur().spawns.empty() && !row.no_weapons)
      for (const auto& w : row.weapons)
        room::Cur().spawns.push_back({float(w.model), w.x, w.y, w.z, std::remainder(w.yaw * 0.0174532925f, 6.28318531f)});
    room::RoomWake(ctx, base, !g_away.been);
    ctx = saved;
    if (alone && row.has_box) svr2011::SetFightBox(base, row.box[0], row.box[1], row.box[2], row.box[3]);
    g_away.been = true;
    ShowRoom(base, stage);
  }
  REXLOG_INFO("backstage access: {} men to room {} at frame {} - {} arena objects hidden, {} of the room's shown", men, Access().way->room,
              Rd32(base + kMatchClock), g_away.objects.size(), g_away.room_objects);
}

// Back on the stage: the arena as it was left. (The room goes off by BackstageAccessUpdate.)
void RoomToSleep(PPCContext& ctx, uint8_t* base) {
  if (!room::g_woken) return;
  const auto saved = ctx;
  room::RoomSleep(ctx, base);
  g_behind_shown = false;
  ctx = saved;
  svr2011::PutBackFightBox(base);
}

void Return(PPCContext& ctx, uint8_t* base, uint32_t stage) {
  RoomToSleep(ctx, base);
  const Away::Hidden referee = g_away.hidden[6];
  ShowArena(ctx, base, stage), ShowOthers(base);
  room::ForgetFit();
  float back[6][2];
  std::copy(&Access().at.back[0][0], &Access().at.back[0][0] + 12, &back[0][0]);
  if (g_away.by > 0 && SidesAtRing())  // (else the arena has one place to come back to)
    for (int k = 0; k < 6; ++k) back[k][0] = (g_away.by == 1 ? -1.0f : 1.0f) * svr2011::kSideBack[k][0], back[k][1] = svr2011::kSideBack[k][1];
  const int men = PlaceAll(ctx, base, back, Access().at.back_y, room::YawToward(0.0f, -1.0f) + Access().at.facing, "the ring from backstage");
  RefereeBack(ctx, base, referee);
  g_away.trip = Trip::kReturning;
  NoteMemory();
  REXLOG_INFO("backstage access: {} men back on the stage at frame {}, {} updates away - {} arena objects shown again; the least memory free since the stage's load {} MB", men,
              Rd32(base + kMatchClock), g_away.there, g_away.objects.size(), g_least_free == ~0u ? 0 : g_least_free);
}

// The match goes on without the trip: a new start on the same stage.
void BackToRing(PPCContext& ctx, uint8_t* base, uint32_t stage, const char* why) {
  RoomToSleep(ctx, base);
  if (IsAway()) ShowArena(ctx, base, stage), ShowOthers(base);
  room::ForgetArrival(), room::ForgetFit(), room::g_fade.store(0.0f);
  g_away = {};
  REXLOG_INFO("backstage access: at the ring again ({})", why);
}

// Goes `on` at the gate a player is at: Y pressed there, or a test's turn (SVR2011_TEST_BACKSTAGE_GATE=1|2: by that side gate). text: the prompt.
bool Leaves(uint8_t* base, const std::vector<Gate>& gates, const char* text, bool over, bool moves, bool test) {
  static const int test_gate = [] { const char* v = std::getenv("SVR2011_TEST_BACKSTAGE_GATE"); return v ? std::atoi(v) : 0; }();
  if (IsOnline() && !moves) return false;  // (a frame that waits for the other game's buttons: another number of them on each PC, so nothing may be read in them)
  bool pressed = false;
  int which = 0;
  const int who = AtGate(base, gates, &which, &pressed);
  if (moves && g_away.gate_wait > 0) --g_away.gate_wait;
  const bool open = !over && g_away.gate_wait == 0 && !g_shut && RoomReady();  // (g_seen: the room's objects are there - not yet at the bell, no more in a scene)
  room::PublishAccessPrompt(who >= 0 && open ? int(Rd32(base + Rd32(base + kPeople + 4 * uint32_t(who)) + 1152)) : -1, text);
  // (a test's turn waits without a press: said at its first update, then every ten seconds)
  static uint32_t waits = 0, last = 0;
  const uint32_t clock = Rd32(base + kMatchClock);
  if (test && moves) waits = clock - last <= 10 ? waits + 1 : 0, last = clock;
  const auto not_now = [&](const std::string& why) {
    if (pressed || (test && waits % 600 == 0)) REXLOG_INFO("backstage access: not now - {}{}", why, pressed ? "" : fmt::format(" (the test waits, frame {})", clock));
    return false;
  };
  if (test && moves && over) return not_now("the match is over, somebody is coming in, or a door scene or a ride is under way");
  if (!moves || over || !((pressed && open) || test)) return false;
  if (!RoomReady()) return not_now("the room's objects are still loading");
  if (std::string why; !AllFree(base, &why)) return not_now(why);
  if (test && !(pressed && open)) which = test_gate > 0 && test_gate < int(gates.size()) ? test_gate : 0;
  g_away.black = g_away.waited = 0, g_away.by = which;
  REXLOG_INFO("backstage access: fighter {}: {} at frame {}{}{}", who, text, Rd32(base + kMatchClock), which ? fmt::format(", side gate {}", which) : "", test ? " (test)" : "");
  return true;
}

enum class Black { kNotYet, kNow, kNever };
// It gets black; they fight on meanwhile, so whoever began something ends it first (three seconds at most). why: why it doesn't go on.
Black GetBlack(uint8_t* base, bool over, std::string* why) {
  if (g_away.black < room::kFadeFrames) {
    room::g_fade.store(float(++g_away.black) / float(room::kFadeFrames));
    return Black::kNotYet;
  }
  if (over) *why = "the match is over";
  else if (AllFree(base, why)) return Black::kNow;
  else if (++g_away.waited < 180) return Black::kNotYet;
  return Black::kNever;
}

constexpr int kBlackAfterCamera = 4;  // (updates more of full black once they stand and the camera is made anew: its first pictures, as at HCTP's own doors)
void FadeIn() {
  if (g_away.fade_in <= 0) g_away.pads_wait = false;
  if (g_away.fade_in > 0) room::g_fade.store(std::min(1.0f, float(--g_away.fade_in) / float(room::kFadeFrames)));
}

// Who is where, once a second: the first 40 seconds of the match's first trips.
void LogRoom(uint8_t* base, uint32_t clock) {
  static uint32_t told = 0;
  static int lines = 0;
  if (clock % 60 || clock == told || lines >= 40) return;
  told = clock, ++lines;
  std::string t;
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t f = Rd32(base + kPeople + 4 * i); f && Rd32(base + f + 304))
      t += fmt::format(" {}: ({:.1f} {:.1f} {:.1f}) act {} area {}{}", i, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296),
                       Rd32(base + f + 212) & 0x7FFF, base[f + 444], Rd32(base + f + 476) ? "" : " not shown");
  const uint32_t judge = Rd32(base + kJudge);
  REXLOG_INFO("backstage access: frame {} backstage -{}; the judge's mode {}", clock, t, judge ? Rd32(base + judge + 92) : 0);
}

// Somebody comes into the match at the ring while everybody is away: nothing should start one now, so say when it happens, once a man.
void LogLeftBehind(const uint8_t* base, uint32_t clock) {
  static uint32_t told[6] = {};
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = Rd32(base + kPeople + 4 * i);
    const uint32_t act = f ? Rd32(base + f + 212) & 0x7FFF : 0;
    const bool in = f && !g_away.held[i] && Rd32(base + f + 304) && StaysOut(base, i) && (Rd32(base + f + 476) || act);
    if (in && told[i] != f)
      REXLOG_WARN("backstage access: fighter {} (person {}) is in the match at the ring at frame {}, while the others are away - shown {}, act {}, at "
                  "({:.1f} {:.1f} {:.1f})", i, Rd32(base + f + 80), clock, Rd32(base + f + 476), act, RdF(base + f + 288), RdF(base + f + 292),
                  RdF(base + f + 296));
    told[i] = in ? f : 0;
  }
}

int TestAid(const char* name) {
  const char* v = std::getenv(name);
  return v ? std::atoi(v) : 0;
}

// Come through HCTP's gate 201 (BackstageAccessFromRoom): the arena's match has begun in the ring. In the black, at the first update its clock runs, everybody goes to
// the top of the stage; from there on it is a way back like any other. True: nothing else is to be done yet.
bool ComesFromRoom(PPCContext& ctx, uint8_t* base, bool moves) {
  constexpr int kDark = 900;  // (should the clock never run, the picture comes back)
  if (g_from_room != FromRoom::kWaits) return false;
  if (++g_from_room_waited == kDark) REXLOG_WARN("backstage access: from the room - the match's clock doesn't run after {} updates, the picture comes back", kDark);
  room::g_fade.store(g_from_room_waited < kDark ? 1.0f : 0.0f);
  if (!moves) return true;
  std::string why;
  if (!AllFree(base, &why) && ++g_away.waited < 180) return true;
  room::ForgetFit();
  const int men = PlaceAll(ctx, base, Access().at.back, Access().at.back_y, room::YawToward(0.0f, -1.0f) + Access().at.facing, "the arena from the room");
  g_away.trip = Trip::kReturning, g_from_room = FromRoom::kPlaced;
  REXLOG_INFO("backstage access: {} men come from the room to the top of the stage at frame {}{}", men, Rd32(base + kMatchClock), why.empty() ? "" : " (" + why + ")");
  return true;
}

void Travel(PPCContext& ctx, uint8_t* base, uint32_t stage, uint32_t clock) {
  static const int test_go = TestAid("SVR2011_TEST_BACKSTAGE_GO"), test_back = TestAid("SVR2011_TEST_BACKSTAGE_BACK");
  if (clock < g_away.frame) {
    if (g_away.trip != Trip::kRing) BackToRing(ctx, base, stage, "a new start"), g_look_for_left = true;
    g_away = {}, g_brought = false, g_again = {};
  }
  if (g_again.at) {
    const int64_t now = svr2011::NowMs();
    g_again.slowest = std::max(g_again.slowest, now - g_again.last), g_again.last = now;
    g_again.free_least = std::min(g_again.free_least, svr2011::ConsoleMemoryFree());
  }
  const bool moves = clock != g_away.frame;  // (not in the pause menu, nor before the bell)
  const uint32_t steps = clock - g_away.frame;
  g_away.frame = clock;
  g_away.still = moves ? 0 : g_away.still + 1;
  if (moves && g_look_for_left && g_away.trip == Trip::kRing) BringBackLeft(ctx, base, clock);
  if (moves && !room::g_woken) room::PoseUpdate(base);  // (awake the room's own update does it: UpdateActs)
  if (g_bring.exchange(false) && g_away.trip != Trip::kRing) {
    REXLOG_INFO("backstage access: everybody is brought back to the ring at frame {} (the clock {})", clock, moves ? "runs" : "stands");
    g_brought = true;
    if (g_away.trip == Trip::kGoing) g_away.trip = Trip::kRing, g_away.fade_in = 1;  // (nobody has been moved yet)
    else if (g_away.trip != Trip::kReturning) return Return(ctx, base, stage);
  }
  if (ComesFromRoom(ctx, base, moves)) return;
  if (IsAway()) ShowRoom(base, stage), HideOthers(base);
  const bool over = Rd32(base + 0x82E3DF20) != 0;
  if (g_away.trip == Trip::kRoom || g_away.trip == Trip::kLeaving) StepCamera(base, steps, over);
  if (moves && g_away.trip == Trip::kRoom) NoteRide(base);
  std::string why;
  switch (g_away.trip) {
    case Trip::kRing: {
      if (moves || g_brought) FadeIn();
      if (g_away.fade_in <= 0) g_brought = false;
      if (Rd32(base + kStoryContext)) return;
      const uint32_t scene = MatchSceneStep(base);
      const bool plays = scene >= kSceneFades && scene < kScenePlayed;
      const bool coming = EntrantComes(base) || plays || RunInAt(clock, -1, kCue, kIsIn);
      if (!coming) g_away.coming = 0;
      else if (moves) {
        if (++g_away.coming == 1) REXLOG_INFO("backstage access: {} at frame {} - no way backstage until {}", plays ? "a scene of the match" : "a run-in or a gauntlet's next man", clock,
                                              plays ? "it is set up" : "he is in");
        if (g_away.coming == kComingLimit) REXLOG_WARN("backstage access: the run-in or scene isn't over at frame {} - the way is open again", clock);
      }
      const bool shut = coming && g_away.coming < kComingLimit;
      // (a scene in the middle of the match has taken the room's objects: once it is over they are read again, with the room's own code, whose objects they were.
      // Online the way stays shut: the games agreed on that)
      if (g_lost && moves && !IsOnline() && !over && !coming && ++g_lost > kAskAgain) {
        g_lost = 0;
        REXLOG_INFO("backstage access: a scene of the match took the room's objects - asked for again at frame {}", clock);
        const uint32_t free = svr2011::ConsoleMemoryFree();
        const int64_t now = svr2011::NowMs();
        svr2011::BackstageAccessPlaced(ctx, base);
        g_again = {now, now, 0, free, free};
        return;
      }
      const bool test = test_go > 0 && clock >= uint32_t(test_go) && !g_away.gone_by_test;
      if (!Leaves(base, GatesAtRing(), "GO BACKSTAGE", over || shut, moves, test)) return;
      g_away.gone_by_test |= test;
      g_away.trip = Trip::kGoing;
      return;
    }
    case Trip::kGoing:
      room::PublishAccessPrompt(-1, "");
      if (!moves) return;
      if (IsOnline() && !RoomReady()) {  // (the room's objects went in one of the games: OnlineAccessGone)
        REXLOG_WARN("backstage access: they stay at the ring - the room's objects are gone");
        g_away.trip = Trip::kRing, g_away.fade_in = room::kFadeFrames;
        return;
      }
      if (const Black b = GetBlack(base, over, &why); b == Black::kNow) Arrive(ctx, base, stage);
      else if (b == Black::kNever) {
        REXLOG_INFO("backstage access: they stay at the ring - {}", why);
        g_away.trip = Trip::kRing, g_away.fade_in = room::kFadeFrames;
      }
      return;
    case Trip::kArriving:
    case Trip::kReturning:
      if (!moves && !g_brought) return;
      room::NoteRoots(ctx, base);
      if (room::ArrivalUpdate(ctx, base)) return;
      room::g_fade_in = 0;  // (HCTP's rooms' own counter: it runs in their update only)
      if (g_away.trip == Trip::kArriving && room::g_woken && room::Cur().set_up_frames < 30) {  // (its objects are being set up)
        if (++g_away.waited < 180) return room::g_fade.store(1.0f);
        REXLOG_ERROR("backstage access: the room isn't set up after 180 updates ({} of 30) - going on", room::Cur().set_up_frames);
      }
      g_away.trip = g_away.trip == Trip::kArriving ? Trip::kRoom : Trip::kRing, g_away.pads_wait = true;
      if (g_from_room == FromRoom::kPlaced) g_from_room = FromRoom::kThere;
      g_away.fade_in = room::g_fade.load() > 0.0f ? room::kFadeFrames + kBlackAfterCamera : 0, g_away.gate_wait = kGateWait;  // (not black: a new start, BringBackLeft)
      return;
    case Trip::kRoom:
      if (moves) FadeIn(), ++g_away.there;
      LogRoom(base, clock), LogLeftBehind(base, clock);
    {
      // (the gate is in the way's own room; and nobody goes while a door scene, a ride through a way or an arrival behind a door is under way)
      const bool test = test_back > 0 && g_away.there >= test_back;
      const auto rides = [&] {  // (shut in on SYM's train: it has to bring him back first)
        for (uint32_t i = 0; i < 6; ++i)
          if (const uint32_t f = Rd32(base + kPeople + 4 * i); f && !g_away.held[i] && svr2011::sym::OnTrain(f)) return true;
        return false;
      };
      const bool busy = room::g_woken && (rides() || room::DoorSceneActive() || room::ArrivalActive() || room::g_going.door || room::g_fade_in > 0);
      const bool elsewhere = RoomNow() != Access().way->room;
      if (Leaves(base, GatesInRoom(), "BACK TO THE RING", over || busy || (elsewhere && !test), moves, test)) g_away.trip = Trip::kLeaving;
    }
      return;
    case Trip::kLeaving:
      room::PublishAccessPrompt(-1, "");
      if (!moves) return;
      if (const Black b = GetBlack(base, over, &why); b == Black::kNow) Return(ctx, base, stage);
      else if (b == Black::kNever) {
        REXLOG_INFO("backstage access: they stay backstage - {}", why);
        g_away.trip = Trip::kRoom, g_away.fade_in = room::kFadeFrames;
      }
      return;
  }
}

uint32_t Triangles(uint8_t* base, uint32_t trip) { return trip ? Rd32(base + trip + 176) : 0; }

// Online: all that both games must have loaded alike for a trip. (The room mod's own files are the lobby's to compare, online_rooms.cpp; the arena can be another mod's here
// than there, and the memory free decides whether all rooms came.)
std::string Has(uint8_t* base, uint32_t stage) {
  const auto& at = Access().at;
  room::Sum s;
  for (const float v : at.gate) s.Add(v);
  for (const auto& b : at.back) s.Add(b[0]), s.Add(b[1]);
  s.Add(at.reach), s.Add(at.back_y), s.Add(at.facing);
  return fmt::format("arena {}, room {}, {}{}{}{}, places {:08X}, triangles {} and {}, objects {}, grid {}", Access().arena, Access().way->start,
                     at.all_rooms ? "all rooms" : "one room", at.sides ? ", side gates" : "", svr2011::BackstageAccessWantsTable() ? ", table" : "",
                     svr2011::BackstageRoomRow() >= 0 ? ", its own code" : "", s.v, Triangles(base, Rd32(base + stage + kTrip)),
                     Triangles(base, Rd32(base + stage + kTrip + 4 * kRoomPlace)), g_room_objects.size(), g_grid_squares);
}

}  // namespace

namespace svr2011 {

bool BackstageAccessSum(const uint8_t* base, uint32_t* sum) {
  if (!IsOnline() || !g_stage || Rd32(base + kStage) != g_stage) return false;
  room::Sum s;
  s.All(int(g_away.trip), g_away.black, g_away.waited, g_away.fade_in, g_away.gate_wait, g_away.there, g_away.by, g_away.coming, g_away.pads_wait);
  s.All(OnlineAccessOpen(), g_away.been, RoomNow());
  for (const bool h : g_away.held) s.Add(h);
  *sum = s.v;
  return true;
}

uint32_t AccessCollisionId(uint32_t lr, uint32_t id) {
  if (!g_room_pass || lr < kLoaderFirst || lr >= kLoaderEnd) return id;
  return id == 996 ? 1004 : id == 995 ? 1003 : id;
}

bool AccessPackageName(uint32_t kind, uint32_t arena, char* out) {
  if (kind != kRoomSlot || !g_package_asked || !Here(arena)) return false;
  std::snprintf(out, 32, "/GMGB/%s", Access().package.c_str());
  return true;
}

const std::string& AccessRoomFile() {
  return Access().file;
}

void BackstageAccessUpdate(PPCContext& ctx, uint8_t* base) {
  g_base = base;
  if (!Access().on) return;
  const uint32_t stage = Rd32(base + kStage), clock = Rd32(base + kMatchClock);
  if (!stage || stage != g_stage || Rd32(base + kLive + 64) != Access().arena) {
    g_told = false;
    return;
  }
  Travel(ctx, base, stage, clock);
  if (IsAway()) return;
  const int models = HideModels(base, stage);
  int elements = 0, back = 0;
  if (clock % 60 == 0) NoteMemory();
  std::map<uint32_t, int> slots;
  if (const uint32_t mgr = Rd32(base + kObjectMgr)) {
    const uint32_t n = Rd32(base + mgr + 16);
    for (uint32_t i = 0; i < n && i < 400; ++i) {
      const uint32_t e = Rd32(base + mgr + 20 + 4 * i);
      if (!e) continue;
      const uint32_t slot = Rd32(base + e + 76);
      ++slots[slot];
      if (slot != kRoomSlot) continue;
      ++elements;
      std::lock_guard lock(g_objects_mutex);
      back += HoldElement(base, e);
    }
  }
  // All there? The loader's thread makes them one by one (BA1b's 48 were a part of the 160). The game's own word (sub_824B6F10: package +52 and
  // +2088) comes just BEFORE the first one (sub_824B8398: +2088, then sub_824B6D78 makes them, then sub_824B12A8 readies the new ones). So: that
  // word, and then half a second without another one.
  constexpr int kQuiet = 30;
  static int last = 0, quiet = 0;
  quiet = elements && elements == last ? quiet + 1 : 0;
  last = elements;
  const uint32_t packages = Rd32(base + kPackages), package = packages ? Rd32(base + packages + 4 * kRoomSlot) : 0;
  if (quiet >= kQuiet && !g_seen && package && Rd32(base + package + 52) && Rd32(base + package + 2088)) {
    g_seen = true;
    REXLOG_INFO("backstage access: the room's objects are there, {}, at frame {}; {} MB of memory free", elements, clock, svr2011::ConsoleMemoryFree());
    if (g_again.at) {
      REXLOG_INFO("backstage access: read again in the middle of the match in {} ms; the longest time between two updates {} ms; memory free {} MB before, {} MB at the least",
                  svr2011::NowMs() - g_again.at, g_again.slowest, g_again.free_before, g_again.free_least);
      g_again = {};
    }
    LogFinds(base);
  } else if (!elements && g_seen) {
    g_seen = false;
    svr2011::OnlineAccessGone();
    REXLOG_WARN("backstage access: the room's objects are gone at frame {}", clock);
  }
  if (clock < 60) g_told = false;
  if (!g_told && (clock >= 600 || (clock >= 60 && g_seen))) {  // (the objects can come a few seconds after the bell)
    g_told = true;
    std::string by;
    for (const auto& [slot, k] : slots) by += fmt::format(" slot {}: {}", slot, k);
    int shown = 0;  // (the arena's own, to compare a match with its rematch)
    for (uint32_t i = 0; i < kNumModels; ++i)
      if (!Access().Ours(i)) shown += base[ShownByte(stage, i)] >> 7;
    REXLOG_INFO("backstage access: at the ring, frame {} - {} models of the arena shown; objects by package{}; {} of the room's held; collision: "
                "the arena {} triangles, the room {}", clock, shown, by, elements, Triangles(base, Rd32(base + stage + kTrip)),
                Triangles(base, Rd32(base + stage + kTrip + 4 * kRoomPlace)));
  }
  if (IsOnline() && g_seen) svr2011::OnlineAccessTell(Has(base, stage));
  // (something else switched them on again: at most a few lines, they say who has to be asked in the next steps)
  static int lines = 0;
  if ((models || back) && clock >= 60 && lines++ < 20)
    REXLOG_INFO("backstage access: frame {} - {} models and {} objects of the room were switched on, off again", clock, models, back);
}

bool BackstageAccessAway() { return IsAway(); }
void BackstageAccessBringBack() { g_bring = true; }
void BackstageAccessShut(bool shut) { g_shut = shut; }
bool BackstageAccessRingWeapon(const uint8_t* base, uint32_t weapon) {
  if (!weapon || !IsAway()) return false;
  // (in a man's hands it is where he is, and its draw goes by him: who waits at the ring isn't shown)
  if (const uint32_t man = Rd32(base + weapon + 96); man >= 0x10000u && man < 0xF0000000u && Rd32(base + man + 1828) == Rd32(base + weapon + 1152)) return false;
  return !BackstageAccessRoomAt(base, RdF(base + weapon + 288), RdF(base + weapon + 296));
}
// (not while the clock stands: neither the arrival nor the fade goes on then, and a menu would be left without its pad)
bool BackstageAccessPadsStopped() {
  constexpr int kStands = 10;
  return (g_away.trip == Trip::kArriving || g_away.trip == Trip::kReturning || g_away.pads_wait || g_from_room == FromRoom::kWaits) &&
         (IsOnline() || g_away.still < kStands);  // (online it stands for as long as this PC waits for the other: that may not decide)
}

bool BackstageAccessHolds(const uint8_t* base, uint32_t fighter) {
  if (!IsAway() || !fighter) return false;
  for (uint32_t i = 0; i < 6; ++i)
    if (g_away.held[i] && Rd32(base + kPeople + 4 * i) == fighter) return true;
  return false;
}

// The judge's update (sub_822478F0) looks for a man with role 1 each time and puts him down at +116, shown or not: then only his slaps count
// (his motion 190, sub_822EB8D8), and he isn't there to slap. 0: +96 runs with the clock. +132: who says the numbers.
bool BackstageAccessCounts(uint8_t* base, uint32_t judge) {
  if (!IsAway() || !judge || RefereeThere(base)) return false;
  static int lines = 0;
  if (Rd32(base + judge + 116) && Rd32(base + judge + 96) == 0 && lines++ < 40)
    REXLOG_INFO("backstage access: frame {} - the judge counts by itself in the room (mode {}, man {})", g_away.frame, Rd32(base + judge + 92),
                Rd32(base + judge + 112));
  Wr32(base + judge + 116, 0);
  Wr32(base + judge + 132, 0);
  return true;
}

bool BackstageAccessOn() { return Access().on; }
bool BackstageAccessStageThere() { return g_stage != 0; }

bool BackstageRoomCode() {
  static const bool off = [] { const char* v = std::getenv("SVR2011_TEST_BACKSTAGE_ROOM"); return v && *v == '0'; }();
  return !off;
}
int BackstageRoomRow() {
  const int row = g_code_row.load(std::memory_order_relaxed);
  return row >= 0 && Access().on && size_t(row) < BackstageRows().size() ? row : -1;
}
bool BackstageRoomAwake() { return IsAway() && BackstageRoomRow() >= 0; }
bool BackstageRoomWays() { return g_away.trip == Trip::kRoom && Access().at.all_rooms && BackstageRoomRow() >= 0; }
// (at once: the room's code comes after BackstageAccessUpdate, and the first picture of a cut would be without them)
void BackstageRoomBehind(bool shown) {
  g_behind_shown = shown;
  if (uint8_t* const base = g_base; base && g_stage && IsAway() && Rd32(base + kStage) == g_stage)
    ShowBehind(base, g_stage);
}
int BackstageRoomModel(int own) {
  for (uint32_t i = 0; own >= 0 && i < kNumModels; ++i)
    if (Access().Ours(i) && Access().Own(i) == uint32_t(own)) return int(i);
  return -1;
}

int BackstageAccessWayRoom(int way) { return way >= 0 && size_t(way) < std::size(kWays) ? kWays[way].room : -1; }
int BackstageAccessWayStart(int way) { return way >= 0 && size_t(way) < std::size(kWays) ? kWays[way].start : -1; }
bool BackstageAccessWayAside(int way) { return way >= 0 && size_t(way) < std::size(kWays) && kWays[way].gate[0] > kAccessRoomSide; }
int BackstageAccessWayMen(int way) { return way >= 0 && size_t(way) < std::size(kWays) ? kWays[way].men : 6; }
int BackstageRoomFirst() { return Access().way->room; }

bool BackstageAccessByTestVariable() { return ByTestVariable(); }

void SetBackstageAccess(int way, uint32_t arena, const std::string& package, const AccessPlaces& places) {
  if (ByTestVariable() || (way < 0 && !Access().on)) return;
  Setting s;
  if (way >= 0 && size_t(way) < std::size(kWays))
    s.on = true, s.arena = arena, s.package = package, s.way = &kWays[way], s.at = places;
  for (const auto& [own, now] : places.models)
    if (s.on && now < s.model.size()) s.model[now] = int16_t(own + 1);
  Install(std::move(s));
  g_from_room = FromRoom::kNo, g_from_room_waited = 0;
}

void BackstageAccessFromRoom() { g_from_room = FromRoom::kWaits, g_from_room_waited = 0; }
bool BackstageArenaArrived() {
  if (g_from_room != FromRoom::kThere) return false;
  g_from_room = FromRoom::kNo;
  return true;
}

int BackstageAccessRow(const uint8_t* base) {
  if (!Access().on || !Here(Rd32(base + kLive + 64)) || Rd32(base + kStoryContext)) return -1;
  const auto& rows = BackstageRows();
  for (size_t i = 0; i < rows.size(); ++i)
    if (rows[i].hctp > 0 && rows[i].gimmick == Access().package) return int(i);
  return -1;
}

bool BackstageAccessWantsTable() {
  // (test aid for row A, with and without: SVR2011_TEST_BACKSTAGE_TABLE=on|off, whatever the memory says)
  static const std::string test = [] {
    const char* v = std::getenv("SVR2011_TEST_BACKSTAGE_TABLE");
    return std::string(v ? v : "");
  }();
  if (!Access().on || test == "off") return false;
  return test == "on" || Access().at.table;
}

bool BackstageAccessTableMotions(PPCContext& ctx, uint8_t* base) {
  // (2110, a man put through it, type 11: in the tables' set of the rule's motions, in no weapon's set)
  return room::HctpRoomMatch() || room::HasKey(ctx, base, 2110, 11, 0);
}

bool BackstageAccessRoomAt(const uint8_t* base, float x, float z) {
  if (AccessRoomPlace(x, z)) return true;
  if (!BackstageRoomAwake() || !Access().way->sym) return false;
  constexpr float kNear = 20.0f;  // (his limbs, what he carries)
  const auto near_to = [&](uint32_t at, uint32_t step) { return std::fabs(RdF(base + at) - x) < kNear && std::fabs(RdF(base + at + step) - z) < kNear; };
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t f = g_away.held[i] ? 0 : Rd32(base + kPeople + 4 * i);
    if (!f || !(AccessRoomPlace(RdF(base + f + 288), RdF(base + f + 296)) || sym::OnTrain(f))) continue;
    if (near_to(f + 288, 8)) return true;
    // (the Parking's gate act 12912: his place stays at z -296, his body walks out to -111)
    if (const uint32_t body = Rd32(base + f + 304); body >= 0x10000u && body < 0xF0000000u && near_to(body, 8)) return true;
  }
  for (uint32_t k = 0; k < 72; ++k)  // (one lying aboard SYM's train, with nobody beside it)
    if (sym::WeaponAboard(k))
      if (const uint32_t w = Rd32(base + kWeapons + 4 * k); w && near_to(w + 288, 8)) return true;
  return false;
}

AccessPlace::AccessPlace(const uint8_t* base, uint32_t sphere) : was(t_place) {
  t_place = g_stage && sphere && BackstageAccessRoomAt(base, RdF(base + sphere + 16), RdF(base + sphere + 24)) ? int(kRoomPlace) : -1;
}
AccessPlace::~AccessPlace() { t_place = was; }

void BackstageAccessLight(uint8_t* base, uint32_t bank) {
  if (IsAway() && bank == Rd32(base + kLightBank)) LightRoom(base, true, true);
}

void BackstageAccessCamera(uint8_t* base, uint32_t lr, uint32_t eye, uint32_t dir) {
  if (!IsAway() || !eye || !dir) return;
  if (room::g_woken && lr == kMatchBuilds[0]) return;  // (the room's own camera has made it: HctpCamera)
  if (std::find(std::begin(kMatchBuilds), std::end(kMatchBuilds), lr) == std::end(kMatchBuilds)) {
    static uint32_t seen[16] = {};
    static int n = 0;
    for (int i = 0; i < n; ++i)
      if (seen[i] == lr) return;
    if (n == 16) return;
    seen[n++] = lr;
    REXLOG_INFO("backstage access: a view built from {:08X} left as the game made it", lr);
    return;
  }
  uint32_t who[8] = {};
  float hips[8][3], e[3], a[3];
  const int men = MenThere(base, who, hips), number = RoomNow();
  const room::CamParams cam = RoomCamera();
  if (!(Access().way->sym ? room::AccessSymPicture(base, cam, number, who, hips, men, e, a) : room::FitCamera(base, cam, number, who, hips, men, e, a))) return;
  for (uint32_t k = 0; k < 3; ++k) WrF(base + eye + 4 * k, e[k]), WrF(base + dir + 4 * k, (a[k] - e[k]) / 100.0f);
}

}  // namespace svr2011

// The match camera has told the shadow (0x82EC1A88) its range. Test aid SVR2011_TEST_SHADOW_LOG=1, any match, nothing changed by it: every
// 300th time its state goes to the log - its switches, its range, its light's matrices, the view - to compare a trip with a match in the
// room (27 Dec: no shadow under the men in a trip; by reading the cause wasn't found: docs/BACKSTAGE_ACCESS.md).
REX_EXTERN(__imp__sub_82227E38);
REX_HOOK_RAW(sub_82227E38) {
  static const bool log = std::getenv("SVR2011_TEST_SHADOW_LOG") != nullptr;
  __imp__sub_82227E38(ctx, base);
  static uint32_t calls = 0;
  if (!log || calls++ % 300) return;
  const uint32_t s = Rd32(base + 0x82EC1A88), cam = Rd32(base + 0x82E3CD4C);
  if (!s || !cam) return;
  const auto floats = [&](uint32_t at, int n) {
    std::string t;
    for (int i = 0; i < n; ++i) t += fmt::format("{}{:.5g}", i ? " " : "", RdF(base + at + 4 * uint32_t(i)));
    return t;
  };
  REXLOG_INFO("shadow: arena {}, match clock {}, falls {}, flags {:X}, switches {} {} {} {} {}, camera's hold {}", Rd32(base + kLive + 64),
              Rd32(base + 0x82E3CD0C), Rd32(base + s + 12), Rd32(base + s + 52), Rd32(base + s + 160), Rd32(base + s + 168), Rd32(base + s + 172),
              Rd32(base + s + 176), Rd32(base + s + 180), Rd32(base + cam + 664));
  REXLOG_INFO("shadow: 64: {}", floats(s + 64, 23));  // (+80 its middle, +96 heading and pitch, +116 strength, +132 / +136 far and near)
  REXLOG_INFO("shadow: light {} / {} / {}", floats(s + 816, 16), floats(s + 880, 16), floats(s + 944, 16));
  REXLOG_INFO("shadow: view {}", floats(cam + 272, 16));
  for (uint32_t i = 0; i < 9; ++i)
    if (const uint32_t f = Rd32(base + kPeople + 4 * i); f && Rd32(base + f + 304))
      REXLOG_INFO("shadow: person {} at {}, shown {}", i, floats(Rd32(base + f + 304), 3), Rd32(base + f + 476));
}

// The stage's end: nothing of it is touched any more. (It gives every place's collision back itself: docs/BACKSTAGE_ACCESS.md.)
REX_EXTERN(__imp__sub_82189858);
REX_HOOK_RAW(sub_82189858) {
  if (g_stage && ctx.r3.u32 == g_stage) {
    NoteMemory();
    REXLOG_INFO("backstage access: the stage with the room is unloaded; the least memory free since its load was {} MB", g_least_free == ~0u ? 0 : g_least_free);
    if (g_away.trip != Trip::kRing) {
      REXLOG_INFO("backstage access: they were backstage or on the way as it went");
      room::ForgetArrival(), room::ForgetFit(), room::g_fade.store(0.0f);
      LightRoom(base, false);
    }
    // (quit or started anew from the room, RoomSleep hasn't run, and there is nothing left for it to touch. Without its stage the room code takes the room as
    // unloaded at its next update, HctpRoomUpdate; a new stage in the same place in memory was taken for this one.)
    room::g_ring_stage = 0, room::g_woken = room::g_trip_places = false;
    room::PublishAccessPrompt(-1, "");  // (left at a gate it would come up in the next match, in any arena)
    g_fill = {}, g_behind_shown = false;
    g_stage = 0, g_away = {};
    svr2011::OnlineAccessTell("");
    std::lock_guard lock(g_objects_mutex);
    g_room_objects.clear();
  }
  __imp__sub_82189858(ctx, base);
}

// A scene loads its objects (its task; +20: they are loaded). The one after a match plays on the match's own stage - nothing loads a stage for
// it (26 Dec, BA1's log) - so a match won in the room gives the arena, its objects and the referee back here, before the load frees the
// match's objects. Until then the match's end and its highlights show the room, where the men are.
REX_EXTERN(__imp__sub_82771750);
REX_HOOK_RAW(sub_82771750) {
  if (g_stage && g_away.trip != Trip::kRing && !Rd32(base + ctx.r3.u32 + 20) && Rd32(base + kStage) == g_stage)
    BackToRing(ctx, base, g_stage, Rd32(base + 0x82E3DF20) ? "a scene after the match" : "a scene, the match not over");
  __imp__sub_82771750(ctx, base);
}

// A man's part of a tag match (its task, +36 him): climbing down, coming in, clapping for his partner, which fills their meter. It runs whether he
// is shown or not. Not for a partner left at the ring: he would begin things that can't go on.
REX_EXTERN(__imp__sub_822416B0);
REX_HOOK_RAW(sub_822416B0) {
  if (const uint32_t man = Rd32(base + ctx.r3.u32 + 36); svr2011::BackstageAccessHolds(base, man) || svr2011::hctp::AnywhereHolds(base, man)) return;
  __imp__sub_822416B0(ctx, base);
}

// A gauntlet's entry task: it shows a man whose time has come and sends him to the ring. Not while everybody is away; he comes when they are back.
REX_EXTERN(__imp__sub_82328AA0);
REX_HOOK_RAW(sub_82328AA0) {
  if (g_away.trip == Trip::kRing) __imp__sub_82328AA0(ctx, base);
}

// May an ally run in for him (sub_82242A00)? Not while everybody is away: nobody is at the ring. The game asks again by itself; in its own
// backstage matches it says no too (sub_82241978: there is no ring).
REX_EXTERN(__imp__sub_82242A00);
REX_HOOK_RAW(sub_82242A00) {
  // Nor in KING OF THE RING, I QUIT, DEFEAT THE CLOCK and PICK THE FALLS. (28 Dec: Mr. McMahon came for Triple H and kept the referee busy
  // for as long as he was pinned, the ally's own doing; between two CPUs nobody counted and the pin stood for 28 s. A gauntlet gets none:
  // the game allows four people at most, sub_82241978, and it has six.)
  const bool none = svr2011::NoAlliesMatch();
  if (g_away.trip == Trip::kRing && !none) return __imp__sub_82242A00(ctx, base);
  if (static bool told = false; none != told) {
    told = none;
    if (none) REXLOG_INFO("match types: an ally would run in - not in this match (match clock {})", Rd32(base + kMatchClock));
  }
  ctx.r3.u64 = 0;
}

// A run-in's update (its task). While everybody is away it stands still, a script's too: he comes when they are back.
REX_EXTERN(__imp__sub_822F6E10);
REX_HOOK_RAW(sub_822F6E10) {
  const uint32_t task = ctx.r3.u32;
  if (!g_stage) return __imp__sub_822F6E10(ctx, base);
  const bool held = g_away.trip != Trip::kRing;
  if (!held) __imp__sub_822F6E10(ctx, base);
  NoteRunIn(base, task, held);
}

// A scene of the match waits for its moment and plays (sub_825B4730, once an update; MatchSceneStep). While everybody is away it stands still:
// it would fade the picture out and set everybody up at the ring. It comes when they are back.
REX_EXTERN(__imp__sub_825B4730);
REX_HOOK_RAW(sub_825B4730) {
  if (!g_stage) return __imp__sub_825B4730(ctx, base);
  const uint32_t before = MatchSceneStep(base);
  static bool told = false;
  if (g_away.trip != Trip::kRing && before < kScenePlayed) {
    if (!told) REXLOG_INFO("backstage access: a scene of the match (step {}) waits until everybody is back", before);
    told = true;
    return;
  }
  told = false;
  __imp__sub_825B4730(ctx, base);
  const uint32_t now = MatchSceneStep(base);
  if (now == before || (now != 1 && now != kSceneFades && now != kScenePlayed)) return;
  std::string cast;  // (the state's list: four of 40 bytes, the superstar first, 512 none)
  const uint32_t state = Rd32(base + kScenarioState);  // (0 when the scene's end took it along: "played" is said then too)
  for (uint32_t k = 0; k < 4; ++k)
    if (const uint32_t who = state ? Rd32(base + state + 2080 + 40 * k) : 512; who != 512) cast += fmt::format(" {}", who);
  REXLOG_INFO("backstage access: a scene of the match, step {} at frame {}, its cast:{}", now, Rd32(base + kMatchClock), cast.empty() ? " none" : cast);
}

// Does the camera for the only player among computer men take over from the match camera (sub_822AC450, asked before the next one)? It wants one
// man the computer doesn't play (its +16; his method +64 says so), outside the ring as everybody is in the room, and somebody in one of a list of
// motions (sub_822ABCD8). Not while away. Its +208 says its lists are made; 0 lets it make them anew when it is asked at the ring again.
REX_EXTERN(__imp__sub_822AC450);
REX_HOOK_RAW(sub_822AC450) {
  if (!IsAway()) return __imp__sub_822AC450(ctx, base);
  Wr32(base + ctx.r3.u32 + 208, 0);
  ctx.r3.u64 = 0;
}

// Does the camera for two men outside the ring take over from the match camera (its task)? Not while away: it keeps to the arena (27 Dec,
// BA9 on m16: it stood at 116, -116 and looked at the room from there). If it was on, it is switched off the game's own way.
REX_EXTERN(__imp__sub_822F1E60);
REX_EXTERN(sub_822EFED8);
REX_HOOK_RAW(sub_822F1E60) {
  if (!IsAway()) return __imp__sub_822F1E60(ctx, base);
  if (Rd32(base + ctx.r3.u32 + 16)) {
    REXLOG_INFO("backstage access: the camera for two men outside the ring is switched off");
    sub_822EFED8(ctx, base);
  }
  ctx.r3.u64 = 0;
}

// The count-out: is there anybody to count (the judge)? Asked before a count starts and at each of its updates; at "nobody" the game
// ends a count under way itself.
REX_EXTERN(__imp__sub_82244DF8);
REX_HOOK_RAW(sub_82244DF8) {
  if (!IsAway()) return __imp__sub_82244DF8(ctx, base);
  ctx.r3.u64 = 0;
}

// "Is there a referee?" (sub_82212278), asked when the game has decided that a result counts where it happened: a submission (in the ring, or where
// falls count anywhere), a table, first blood. With one it is only put down for him to call (0x82E3CCA8), and wiped after a while if he
// doesn't. Without one it counts at once, the same result.
REX_EXTERN(__imp__sub_82212278);
REX_HOOK_RAW(sub_82212278) {
  __imp__sub_82212278(ctx, base);
  if (!ctx.r3.u32 || !IsAway() || RefereeThere(base)) return;
  static int lines = 0;
  if (lines++ < 40) REXLOG_INFO("backstage access: frame {} - a result in the room counts without the referee", g_away.frame);
  ctx.r3.u64 = 0;
}

// The count of five that disqualifies (the judge, mode 3): it ends as the game ends it when nobody has to be counted any more.
REX_EXTERN(__imp__sub_822473B0);
REX_EXTERN(__imp__sub_82243BD0);
REX_HOOK_RAW(sub_822473B0) {
  if (!IsAway()) return __imp__sub_822473B0(ctx, base);
  const uint32_t judge = ctx.r3.u32;
  __imp__sub_82243BD0(ctx, base);
  Wr32(base + judge + 92, 0);
}

// A foul reported (who, against whom, ...): every one of the game's goes through here.
REX_EXTERN(__imp__sub_82212410);
REX_HOOK_RAW(sub_82212410) {
  if (!IsAway()) {
    svr2011::SpecialRefereeFoul(base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32 != 0, uint32_t(ctx.lr));  // (match_types.h: a player referee is asked)
    return __imp__sub_82212410(ctx, base);
  }
  static int lines = 0;
  if (++lines <= 10) REXLOG_INFO("backstage access: a foul backstage is not one (asked at {:08X})", uint32_t(ctx.lr));
}

// The stage's collision, its cells and its lists (the stage): the room's for who stands in it (AccessPlace).
// The computer's way finding. Its manager (sub_827F1A48: four slots, +8 the ring, +12 round it, +16 the chamber, +20 backstage) makes at a match's load
// only the grids that arena has, and the one place that chooses (sub_827F1C18) goes by the man's area. Every place asked for is first pulled into the
// grid's rectangle, the arena's: from the room both ends of a way became one point at its edge, towards the ring. So a computer man fought while
// the other stood within reach, and walked at a wall and stood there once he didn't (27 Dec, m18 BA26's ally, m19 BC17's two). Here the game's
// own backstage grid is made beside the arena's, with the room's rectangle and walls; the manager steps it and frees it with the others.
constexpr uint32_t kRoomGrid = 0x82069A9C, kGridSlot = 20;  // (that grid's vtable; its slot)
std::string RoomModDir(const uint8_t* base) {
  const int row = svr2011::BackstageAccessRow(base);
  return row >= 0 ? svr2011::BackstageRows()[size_t(row)].dir : std::string();
}
bool g_grid_walled = false;
int g_grid_room = 0;          // (the room it lies over)
// (test aid SVR2011_TEST_BACKSTAGE_GRID_OFF=1: the computer as it was before 27 Dec - no grid of the room, and the ring still a goal)
bool AsBefore() {
  static const bool off = std::getenv("SVR2011_TEST_BACKSTAGE_GRID_OFF") != nullptr;
  return off;
}
REX_EXTERN(sub_82150000);
REX_EXTERN(sub_8269B2D0);
REX_EXTERN(sub_8281AAC8);
REX_EXTERN(sub_8281E398);
REX_EXTERN(__imp__sub_827F1A48);
REX_HOOK_RAW(sub_827F1A48) {
  const uint32_t mgr = ctx.r3.u32, heap = ctx.r4.u32;
  __imp__sub_827F1A48(ctx, base);
  g_grid_walled = false;
  if (AsBefore() || !Access().on || !Here(Rd32(base + kLive + 64)) || Rd32(base + kStoryContext) || !mgr || Rd32(base + mgr + kGridSlot)) return;
  const auto saved = ctx;
  const Way& way = *Access().way;
  const int w = svr2011::WaySquares(way.grid[0], way.grid[2]), h = svr2011::WaySquares(way.grid[1], way.grid[3]);
  int most_w = w, most_h = h;
  g_grid_room = way.room, g_grid_squares = 0;
  if (svr2011::BackstageRoomCode() && Access().at.all_rooms)  // (the doors in there lead on: step D)
    for (const auto& a : svr2011::WayGridAreas(RoomModDir(base)))
      if (const int aw = svr2011::WaySquares(a.at[0], a.at[2]), ah = svr2011::WaySquares(a.at[1], a.at[3]); aw * ah > most_w * most_h) most_w = aw, most_h = ah;
  sub_8269A478(ctx, base);
  const uint32_t heap_before = ctx.r3.u32;
  ctx.r3.u64 = heap;
  sub_8269AC60(ctx, base);
  // (the game doesn't look whether its squares got their memory: so first, is there room for all of it?)
  ctx.r3.u64 = uint32_t(most_w * most_h * 14 + 1024);
  sub_82150000(ctx, base);
  uint32_t grid = ctx.r3.u32;
  if (!grid && most_w * most_h > w * h) {
    REXLOG_WARN("backstage access: no memory in heap {} for a grid of {} squares - only room {} gets one", heap, most_w * most_h, way.room);
    most_w = w, most_h = h;
    ctx.r3.u64 = uint32_t(w * h * 14 + 1024);
    sub_82150000(ctx, base);
    grid = ctx.r3.u32;
  }
  if (grid) {
    ctx.r4.u64 = 1;
    sub_8269B2D0(ctx, base);
    ctx.r3.u64 = 160;
    sub_82150000(ctx, base);
    grid = ctx.r3.u32;
  }
  if (grid) {
    ctx.r3.u64 = grid, ctx.r4.u64 = heap;
    sub_8281AAC8(ctx, base);
    ctx.r1.u64 = (saved.r1.u32 - 0x200) & ~15u;
    const uint32_t desc = ctx.r1.u32 + 0x100;
    for (uint32_t i = 0; i < 40; i += 4) Wr32(base + desc + i, 0);
    base[desc + 4] = uint8_t(most_w), base[desc + 5] = uint8_t(most_h);
    for (uint32_t i = 0; i < 4; ++i) WrF(base + desc + 16 + 4 * i, way.grid[i]);
    WrF(base + desc + 32, -18.0f), WrF(base + desc + 36, 0.5f);  // (who stands from here to here is in the way: arena 78's own)
    ctx.r3.u64 = grid, ctx.r4.u64 = desc;
    sub_8281E398(ctx, base);
    ctx.r1 = saved.r1;
    Wr32(base + mgr + kGridSlot, grid);
    g_grid_squares = Rd32(base + grid + 32) ? uint32_t(most_w * most_h) : 0;
    if (most_w * most_h > w * h) svr2011::WayGridOver(ctx, base, grid, g_grid_squares, way.grid);  // (its walls come when the stage is there)
  }
  ctx.r3.u64 = heap_before;
  sub_8269AC60(ctx, base);
  ctx = saved;
  if (grid) REXLOG_INFO("backstage access: the computer's grid for room {} made, {} x {} squares, in heap {}", way.room, w, h, heap);
  else REXLOG_WARN("backstage access: no memory in heap {} for the computer's grid of room {} - it won't find its way there", heap, way.room);
}

REX_EXTERN(sub_8281B5D0);
REX_EXTERN(sub_8281E9D0);
REX_EXTERN(sub_8281C018);
REX_EXTERN(sub_8281C3E8);
bool svr2011::BackstageAccessWalls(PPCContext& ctx, uint8_t* base) {
  const uint32_t grid = ctx.r3.u32;
  if (!Access().on || !grid || Rd32(base + grid) != kRoomGrid || !Here(Rd32(base + kLive + 64))) return false;
  if (!Rd32(base + grid + 32)) return true;
  const auto saved = ctx;
  sub_8281B5D0(ctx, base);  // (walls away)
  const bool there = g_stage && Rd32(base + kStage) == g_stage;
  if (there) {
    const int was = t_place;
    t_place = int(kRoomPlace);
    ctx = saved;
    ctx.r1.u64 = (saved.r1.u32 - 0x200) & ~15u;
    const bool some = Access().at.all_rooms && Rec().tri_last >= Rec().tri_first;
    const svr2011::WayGridWalls own(base, some ? Rd32(base + g_stage + kTrip + 4 * kRoomPlace) : 0, uint32_t(Rec().tri_first),
                                    uint32_t(Rec().tri_last), ctx.r1.u32 + 0x100);
    sub_8281E9D0(ctx, base);  // (the collision's walls: sub_821874C8 answers with the room's)
    t_place = was;
  }
  // (between these two the game marks the ring's own boxes, sub_8281EBF8: they'd land on this grid's edge)
  ctx = saved;
  sub_8281C018(ctx, base);
  ctx = saved;
  sub_8281C3E8(ctx, base);
  ctx = saved;
  if (there) {
    const uint32_t cells = Rd32(base + grid + 36) * Rd32(base + grid + 40), first = Rd32(base + grid + 32);
    uint32_t walls = 0;
    for (uint32_t i = 0; i < cells; ++i) walls += base[first + 10 * i + 3] == 1;
    REXLOG_INFO("backstage access: the computer's grid has the room's walls, {} of {} squares", walls, cells);
  }
  g_grid_walled = there;
  return true;
}

// A door has led on: the grid over the room they are in now, with its walls. At the grids' own step (way_grid.cpp's hook of sub_827F1998), so nobody is
// looking for a way in it meanwhile.
void svr2011::BackstageAccessGridStep(PPCContext& ctx, uint8_t* base, uint32_t mgr) {
  if (!mgr || !IsAway() || !g_grid_squares || !g_stage || Rd32(base + kStage) != g_stage) return;
  const Records& now = Rec();
  if (now.number == g_grid_room) return;
  const uint32_t grid = Rd32(base + mgr + kGridSlot);
  if (!grid || Rd32(base + grid) != kRoomGrid || !Rd32(base + grid + 32)) return;
  g_grid_room = now.number;
  if (now.grid[0] >= now.grid[2] || !svr2011::WayGridOver(ctx, base, grid, g_grid_squares, now.grid)) {
    REXLOG_WARN("backstage access: the computer's grid can't lie over room {}: it won't find its way there", now.number);
    return;
  }
  const auto saved = ctx;
  ctx.r3.u64 = grid;
  svr2011::BackstageAccessWalls(ctx, base);
  ctx = saved;
}

// The grid for a man's way (manager, man).
REX_EXTERN(__imp__sub_827F1C18);
REX_HOOK_RAW(sub_827F1C18) {
  const uint32_t mgr = ctx.r3.u32, man = ctx.r4.u32, grid = IsAway() && mgr && man ? Rd32(base + mgr + kGridSlot) : 0;
  if (!grid || Rd32(base + grid) != kRoomGrid || !Rd32(base + grid + 32) || !svr2011::BackstageAccessRoomAt(base, RdF(base + man + 288), RdF(base + man + 296)))
    return __imp__sub_827F1C18(ctx, base);
  if (!g_grid_walled) {  // (made before the stage was there)
    const auto saved = ctx;
    ctx.r3.u64 = grid;
    svr2011::BackstageAccessWalls(ctx, base);
    ctx = saved;
  }
  ctx.r3.u64 = grid;
}

// "Is there a ring?" for the computer: a man who thinks while he stands in the room hears no, as in the rooms' own matches, so that going back into
// the ring or round it isn't something he can choose. One man's step, thinking and acting (sub_827EB728: +76 he, +80 his mind, its +0 what he
// knows, whose +2364 is that answer from the match's load), on this thread only; everybody else and all else in the game hear yes.
thread_local bool t_thinks = false;
bool svr2011::BackstageAccessThinks() { return t_thinks; }
REX_EXTERN(__imp__sub_821871B0);
REX_HOOK_RAW(sub_821871B0) {
  if (!t_thinks) return __imp__sub_821871B0(ctx, base);
  ctx.r3.u64 = 0;
}
REX_EXTERN(__imp__sub_827EB728);
REX_HOOK_RAW(sub_827EB728) {
  const uint32_t step = ctx.r3.u32, man = IsAway() && !AsBefore() && step ? Rd32(base + step + 76) : 0;
  const uint32_t mind = man && svr2011::BackstageAccessRoomAt(base, RdF(base + man + 288), RdF(base + man + 296)) ? Rd32(base + step + 80) : 0;
  const uint32_t knows = mind ? Rd32(base + mind) : 0;
  if (!knows) return __imp__sub_827EB728(ctx, base);
  const uint32_t ring = Rd32(base + knows + 2364);
  Wr32(base + knows + 2364, 0);
  t_thinks = true;
  __imp__sub_827EB728(ctx, base);
  t_thinks = false;
  Wr32(base + knows + 2364, ring);
}

// Weapons for the computer while it thinks for a man in the room: only those on his side. Turning its chances down (cpu_smart.cpp) isn't enough, a script
// with a high chance or none still set out for the nearest of the whole arena (m20 BC22: again and again for the one at -51 -74 beside the ring, and
// he stood 5 to 7 s at the room's wall). All its searches ask "can this one be used?" (sub_8220C7F0, the computer's own; the act's end too, so one
// begun at the ring stops), but the three below. In HCTP's rooms with their own code a man picks his weapons himself (hctp/comchoice.cpp): none.
static bool NotForHim(uint8_t* base, uint32_t weapon) {
  return t_thinks && weapon && (svr2011::HctpComWeapons(base) || !svr2011::BackstageAccessRoomAt(base, RdF(base + weapon + 288), RdF(base + weapon + 296)));
}
static void NotThatOne(PPCContext& ctx, uint8_t* base) {
  if (const uint32_t slot = ctx.r3.u32; t_thinks && slot < 72 && NotForHim(base, Rd32(base + kWeapons + 4 * slot))) ctx.r3.s64 = -1;
}
REX_EXTERN(__imp__sub_8220C7F0);
REX_HOOK_RAW(sub_8220C7F0) {
  if (NotForHim(base, ctx.r3.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8220C7F0(ctx, base);
}
REX_EXTERN(__imp__sub_827FDDB0);  // (one of a kind in a certain state)
REX_HOOK_RAW(sub_827FDDB0) {
  __imp__sub_827FDDB0(ctx, base);
  NotThatOne(ctx, base);
}
REX_EXTERN(__imp__sub_827FDF38);  // (one in state 15013)
REX_HOOK_RAW(sub_827FDF38) {
  __imp__sub_827FDF38(ctx, base);
  NotThatOne(ctx, base);
}
REX_EXTERN(__imp__sub_827FDFE0);  // (one of kind 1)
REX_HOOK_RAW(sub_827FDFE0) {
  __imp__sub_827FDFE0(ctx, base);
  NotThatOne(ctx, base);
}

// Two that look at the ring only, and ask nothing of a weapon: is there a table or a ladder leaning in the ring's corner r3 (0 to 3; a script sends him to
// that corner, sub_82822598), and is there a damaged one in the ring? Not for a man who thinks in the room: a TLC has them most of the time.
REX_EXTERN(__imp__sub_8218D888);
REX_HOOK_RAW(sub_8218D888) {
  if (!t_thinks) return __imp__sub_8218D888(ctx, base);
  ctx.r3.u64 = 0;
}
REX_EXTERN(__imp__sub_82802CD0);
REX_HOOK_RAW(sub_82802CD0) {
  if (!t_thinks) return __imp__sub_82802CD0(ctx, base);
  ctx.r3.u64 = 0;
}

// A computer man asks for a way (manager, what he asks: +12 his place among the people, +16 from, +32 to). Test aid SVR2011_TEST_BACKSTAGE_WAYS=1,
// nothing changed by it: while away, once a second for each man, where he is, where he wants to go and what he was told.
REX_EXTERN(__imp__sub_827F1D60);
REX_HOOK_RAW(sub_827F1D60) {
  static const bool log = std::getenv("SVR2011_TEST_BACKSTAGE_WAYS") != nullptr;
  const uint32_t mgr = ctx.r3.u32, ask = ctx.r4.u32, who = log && IsAway() && ask ? Rd32(base + ask + 12) : 99;
  if (who >= 6) return __imp__sub_827F1D60(ctx, base);
  static uint32_t told[6] = {};
  const uint32_t clock = Rd32(base + kMatchClock);
  const bool say = clock < told[who] || clock - told[who] >= 60;
  const float from[2] = {RdF(base + ask + 16), RdF(base + ask + 24)}, to[2] = {RdF(base + ask + 32), RdF(base + ask + 40)};
  __imp__sub_827F1D60(ctx, base);
  if (!say) return;
  told[who] = clock;
  const uint32_t man = Rd32(base + kPeople + 4 * who), other = man ? Rd32(base + man + 2224) : 0;  // (+2224 whom he is after; +96 is only the hold's partner)
  REXLOG_INFO("backstage access: way - frame {} fighter {} from ({:.1f} {:.1f}) wants ({:.1f} {:.1f}), sent to ({:.1f} {:.1f}), answer {}, there {}, {}; his "
              "opponent at ({:.1f} {:.1f})", clock, who, from[0], from[1], to[0], to[1], RdF(base + ask + 32), RdF(base + ask + 40), ctx.r3.s32,
              Rd32(base + ask), Rd32(base + mgr + kGridSlot) ? "the room's grid" : "the arena's grid", other ? RdF(base + other + 288) : 0.0f,
              other ? RdF(base + other + 296) : 0.0f);
}

REX_EXTERN(__imp__sub_821874C8);
REX_HOOK_RAW(sub_821874C8) {
  if (const uint32_t walls = svr2011::WayGridWalls::Now()) {  // (one room's part of it: way_grid.h)
    ctx.r3.u64 = walls;
    return;
  }
  if (t_place < 0 || ctx.r3.u32 != g_stage) return __imp__sub_821874C8(ctx, base);
  ctx.r3.u64 = Rd32(base + g_stage + kTrip + 4 * uint32_t(t_place));
}
REX_EXTERN(__imp__sub_82187610);
REX_HOOK_RAW(sub_82187610) {
  if (t_place < 0 || ctx.r3.u32 != g_stage) return __imp__sub_82187610(ctx, base);
  ctx.r3.u64 = Rd32(base + g_stage + kCells + 4 * uint32_t(t_place));
}
REX_EXTERN(__imp__sub_82187758);
REX_HOOK_RAW(sub_82187758) {
  if (t_place < 0 || ctx.r3.u32 != g_stage) return __imp__sub_82187758(ctx, base);
  ctx.r3.u64 = Rd32(base + g_stage + kLists + 4 * uint32_t(t_place));
}

// The stage's collision (stage, its file).
REX_EXTERN(__imp__sub_82187258);
REX_HOOK_RAW(sub_82187258) {
  const auto saved = ctx;
  __imp__sub_82187258(ctx, base);
  if (!Here(Rd32(base + kLive + 64)) || !saved.r3.u32) return;
  const uint32_t stage = saved.r3.u32;
  const auto after = ctx;
  uint32_t own[3], made[3];
  const uint32_t at[3] = {stage + kTrip, stage + kCells, stage + kLists};
  for (int i = 0; i < 3; ++i) own[i] = Rd32(base + at[i]), Wr32(base + at[i], 0);
  ctx = saved;
  g_room_pass = true;
  __imp__sub_82187258(ctx, base);
  g_room_pass = false;
  for (int i = 0; i < 3; ++i) made[i] = Rd32(base + at[i]), Wr32(base + at[i], own[i]);
  ctx = after;
  if (made[0] && made[1])
    for (uint32_t i = 0; i < 3; ++i) Wr32(base + at[i] + 4 * kRoomPlace, made[i]);
  REXLOG_INFO("backstage access: the arena's collision {} triangles, the room's {}{}", Triangles(base, own[0]),
              Triangles(base, made[0]), made[0] && made[1] ? "" : " - this arena file has no room in it");
}

// The stage's load (stage, its file).
REX_EXTERN(__imp__sub_82187FB8);
REX_HOOK_RAW(sub_82187FB8) {
  const uint32_t stage = ctx.r3.u32;
  __imp__sub_82187FB8(ctx, base);
  if (!Access().on) return;
  g_stage = 0, g_told = false, g_away = {}, g_run_ins = {}, g_left_from = {}, g_look_for_left = false;
  std::fill(std::begin(g_gate_held), std::end(g_gate_held), 0);
  g_code_row = -1;
  {
    std::lock_guard lock(g_objects_mutex);
    g_room_objects.clear();
  }
  if (!stage || !Here(Rd32(base + kLive + 64)) || !Rd32(base + stage + kTrip + 4 * kRoomPlace)) return;
  g_stage = stage;
  // (In a ring arena sub_82186500 draws a model that isn't on its short list of picture names - sub_82182AD8, the answer in stage + 14008 -
  // only for some directions the match camera looks in; in arena 78 always. The room's are on no list, so its walls and floor were
  // not drawn: 27 Dec, BA9 on m16. The answer "on the list" for them makes it as in arena 78.)
  for (uint32_t i = 0; i < kNumModels; ++i) {
    if (Access().Ours(i)) Wr32(base + stage + 14008 + 4 * i, 1);
    g_room_model[i] = Access().Ours(i) && base[ShownByte(stage, i)] >> 7;
  }
  const int row = svr2011::BackstageAccessRow(base);
  g_code_row = svr2011::BackstageRoomCode() ? row : -1;
  ReadRecords(row >= 0 ? svr2011::BackstageRows()[size_t(row)].dir : std::string());
  OnlyThisRoom(base, stage);
}

// The stage's making (stage): the load above, and after it the stage's five draw lists (sub_821E0610 and the next four). A list takes the
// models that are shown at that moment, by number, and is never made again; "shown" only leaves out one that is in a list. Hidden before
// this, the room's models were in none and weren't drawn, whatever their "shown" said (27 Dec, BA23 on m17: no walls, no floor). So they are
// hidden here. Nothing draws the stage yet: sub_822B1CB8 makes it the match's stage after this.
REX_EXTERN(__imp__sub_82189470);
REX_HOOK_RAW(sub_82189470) {
  const uint32_t stage = ctx.r3.u32;
  __imp__sub_82189470(ctx, base);
  if (!Access().on || !stage || stage != g_stage) return;
  g_least_free = ~0u;
  NoteMemory();
  REXLOG_INFO("backstage access: the stage is loaded, {} models of {} in it, hidden; {} MB of memory free", HideModels(base, stage),
              Access().at.all_rooms ? "all rooms" : "the room", svr2011::ConsoleMemoryFree());
}

// The stage's crowd drawn, all of it: the signs (sub_82180EF8: 32 held ones, or 96 fixed), 52 people of their own, then the seats' sections
// (sub_82180BE0). Its stands reach through the place where the room is (z -267 to -697): off while away, as the game leaves it out itself
// for a stage without one. The sections alone weren't enough: BA23 on m18 had two black upright rectangles in the room, most likely signs.
// Not drawn, but its people move on (29 Dec, OA2 on m37: the crowd's random draws an update apart in the two games from the way back on). This draw also
// asks for the job (sub_82177258 -> sub_82177190) that moves the 52 people on and says when a motion is over, and the match's update draws a random
// number for the next one then (sub_821CABD8). Left out while away it depended on the moment the trip began and ended for the drawing: one job more or less.
// So it is asked for as ever, by the game's own two questions, and the draw ends there - as the game's own does while the people aren't ready (stage + 716).
REX_EXTERN(__imp__sub_82181320);
REX_EXTERN(sub_826D8590);
REX_EXTERN(sub_82177258);
REX_HOOK_RAW(sub_82181320) {
  if (!IsAway()) return __imp__sub_82181320(ctx, base);
  const auto saved = ctx;
  sub_826D8590(ctx, base);  // (which of the picture's passes this is: the first one only)
  const uint32_t pass = ctx.r3.u32, stage = Rd32(base + 0x82DE9CE0);
  if (pass == 0 && Rd32(base + saved.r3.u32 + 556) && stage) {
    static std::atomic<bool> told{false};
    if (!told.exchange(true)) REXLOG_INFO("backstage access: the crowd isn't drawn while away, its people move on");
    ctx = saved;
    ctx.r3.u64 = stage;
    sub_82177258(ctx, base);
  }
  ctx = saved;
}

// The ring's ropes, turnbuckles and corner pads are none of the stage's models: a draw of their own, which asks no "shown" (sub_8219D268, and
// sub_8219AB80 for one more pass of the ropes). Seen from the rooms they hung in the void (28 Dec, the user on m25). The ropes: ring_rules.cpp.
REX_EXTERN(__imp__sub_82199550);  // (turnbuckles and pads)
REX_HOOK_RAW(sub_82199550) {
  if (IsAway()) return;
  __imp__sub_82199550(ctx, base);
}
REX_EXTERN(__imp__sub_82199DD8);  // (what belongs to the ropes: four models of theirs)
REX_HOOK_RAW(sub_82199DD8) {
  if (IsAway()) return;
  __imp__sub_82199DD8(ctx, base);
}

// The stage's running pictures (the RAW and SMACKDOWN bands along the stands, models 320-329): a list of models shown one after the other, each for its
// time. sub_82187FB8 reads the lists and marks their models (+7: 0x80), so the usual draw leaves them out, and this one draws the model whose turn it is
// without asking whether it is shown (+8: 0x80) [C asm]. With the access on it asks. r3: +16 the models, +64 their number, +66 until when, +116 the time, +124 the stage.
REX_EXTERN(__imp__sub_823AB708);
REX_HOOK_RAW(sub_823AB708) {
  if (Access().on && g_stage) {
    const uint32_t o = ctx.r3.u32, n = base[o + 64], stage = Rd32(base + o + 124);
    const auto half = [&](uint32_t at) { return uint32_t(base[at]) << 8 | base[at + 1]; };
    uint32_t k = 0;
    while (k < n && half(o + 66 + 2 * k) <= half(o + 116)) ++k;
    if (const uint32_t model = n ? half(o + 16 + 2 * std::min(k, n - 1)) : kNumModels; stage && model < kNumModels && (IsAway() || Access().Ours(model)) &&
        !(base[ShownByte(stage, model)] & 0x80))
      return;
  }
  __imp__sub_823AB708(ctx, base);
}

// The new elements from ... to are made ready (the element list, from, to), on the loader's thread. The room's go off one by one as they are: ready
// all at once they were drawn until the next update, and filled a part of the draw queue at the ring.
REX_EXTERN(__imp__sub_824B12A8);
REX_HOOK_RAW(sub_824B12A8) {
  const uint32_t mgr = ctx.r3.u32, to = ctx.r5.u32;
  if (!g_stage || !g_package || mgr != Rd32(base + kObjectMgr) || to > 400) return __imp__sub_824B12A8(ctx, base);
  const auto saved = ctx;
  for (uint32_t i = saved.r4.u32; i < to; ++i) {
    ctx = saved;
    ctx.r4.u64 = i, ctx.r5.u64 = i + 1;
    __imp__sub_824B12A8(ctx, base);
    const uint32_t e = Rd32(base + mgr + 20 + 4 * i);
    if (!e || Rd32(base + e + 76) != kRoomSlot) continue;
    std::lock_guard lock(g_objects_mutex);
    HoldElement(base, e);
  }
}

// The room's objects are loaded once, as the match is placed: behind the loading screen, after the entrances. Not with the arena's own
// package: that is loaded for every scene (sub_82771750), and a package that goes takes all objects along (sub_824B7630 -> sub_824B0E68),
// so the room's were gone by the bell. In a victory scene they had no effects slot either (26 Dec, BA1 and BA1b: a read of 0xC68 in
// sub_821531B8). The game itself asks for the room slot in a ring match too (sub_822F9220), with arena 0 for "none": no answer of ours there.
REX_EXTERN(__imp__sub_824B03F0);
REX_EXTERN(sub_82152518);
REX_EXTERN(sub_82151D88);
REX_EXTERN(sub_8269A478);
REX_EXTERN(sub_8269AC60);
namespace {
// The room's own code for this match (step B): its files are read now, while the loading screen is up.
void LoadRoomCode(PPCContext& ctx, uint8_t* base) {
  if (!svr2011::BackstageRoomCode()) return;
  g_code_row = svr2011::BackstageAccessRow(base);
  if (svr2011::BackstageRoomRow() < 0) return;
  const auto saved = ctx;
  if (!room::RoomLoad(ctx, base)) {
    REXLOG_WARN("backstage access: the room's own code has not loaded: the room is only a place to fight in");
    g_code_row = -1;
  } else if (const room::RoomGame* game = room::Cur().game; game && !game->sleep) {
    REXLOG_WARN("backstage access: the code of '{}' has no way to go to sleep: its room is only a place to fight in", game->name);
    g_code_row = -1;  // (what was read goes at the room code's next update: HctpRoomUpdate)
  }
  ctx = saved;
}
}  // namespace
void svr2011::BackstageAccessPlaced(PPCContext& ctx, uint8_t* base) {
  if (!Access().on) return;
  const uint32_t arena = Rd32(base + kLive + 64), stage = Rd32(base + kStage);
  if (!stage || stage != g_stage || !Here(arena) || Rd32(base + kStoryContext)) return;
  // (started anew on the same stage: before the room's code is read again, which puts the room to sleep without the trip knowing - its fight box stayed)
  if (g_away.trip != Trip::kRing) BackToRing(ctx, base, stage, "the match is placed anew"), g_look_for_left = true;
  int there = 0;
  EachElement(base, [&](uint32_t, uint32_t slot) { there += slot == kRoomSlot; });
  if (there) {  // (the match again, without a load)
    REXLOG_INFO("backstage access: the match is placed, the room's objects are still there ({})", there);
    if (svr2011::BackstageRoomRow() < 0 || room::g_ring_stage != stage) LoadRoomCode(ctx, base);
    return;
  }
  // (The game places a match three times. The objects come seconds after the asking: "none there" didn't mean "not asked", so each placing threw
  // the package away and read it again, the game standing still 3 s for each - 26 Dec, BA1 on m15.)
  if (const uint32_t packages = Rd32(base + kPackages); packages && g_package && Rd32(base + packages + 4 * kRoomSlot) == g_package) {
    REXLOG_INFO("backstage access: the match is placed again, the room's objects are on their way");
    return;
  }
  const int row = BackstageAccessRow(base);
  const std::string dir = row >= 0 ? BackstageRows()[size_t(row)].dir : std::string();
  room::AccessLightRead(dir, Access().way->room);
  const auto saved = ctx;
  {
    std::lock_guard lock(g_objects_mutex);
    g_room_objects.clear();
  }
  LoadRoomCode(ctx, base);
  g_package_asked = true;
  ctx.r3.u64 = kRoomSlot, ctx.r4.u64 = arena;
  __imp__sub_824B03F0(ctx, base);
  g_package_asked = false, g_seen = false, g_lost = 0;
  g_package = Rd32(base + kPackages) ? Rd32(base + Rd32(base + kPackages) + 4 * kRoomSlot) : 0;
  // The slot its effects are read into, as sub_822F9220 makes it for the game's own rooms (the package's load has just removed the old one).
  constexpr uint32_t kFxMgr = 0x82DDBBC8, kFxSlot = 3, kFxHeap = 40;
  ctx = saved;
  ctx.r1.u64 = (saved.r1.u32 - 0x200) & ~15u;
  const uint32_t desc = ctx.r1.u32 + 0x100;
  bool made = false;
  if (const uint32_t mgr = Rd32(base + kFxMgr); mgr && !Rd32(base + mgr + 56 + 8 * kFxSlot)) {
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx.r3.u64 = kFxHeap;
    sub_8269AC60(ctx, base);
    ctx.r3.u64 = desc, ctx.r4.u64 = 6, ctx.r5.u64 = arena, ctx.r6.u64 = 0, ctx.r7.u64 = 31, ctx.r8.u64 = 37, ctx.r9.u64 = kFxHeap;
    sub_82152518(ctx, base);
    ctx.r3.u64 = desc, ctx.r4.u64 = kFxSlot;
    sub_82151D88(ctx, base);
    ctx.r3.u64 = heap;
    sub_8269AC60(ctx, base);
    made = Rd32(base + mgr + 56 + 8 * kFxSlot) != 0;
  }
  ctx = saved;
  const uint32_t packages = Rd32(base + kPackages);
  REXLOG_INFO("backstage access: the match is placed - the room's objects {} asked for: {:08X}, their effects slot {}", Access().package,
              packages ? Rd32(base + packages + 4 * kRoomSlot) : 0, made ? "made" : "was there already");
}

// An object package's load (slot, arena; 0 at a ring: none). Normally the end of the entrances and the end of a match free all twelve
// (sub_823215A8, sub_822FA930). Should the room's still be there, it goes first, before a scene or a new start fills any other slot: one package's
// end takes the one element list of all of them (0x82E3DBCC). A victory scene with a package of its own asks for that first (slot 0), then for the
// arena's (slot 1). The room's went only at the second: the list the scene's was being read into went with it, and an arena without a package
// makes no new one - a crash as the read came back (28 Dec, the user: rule 03, SYM WINTER, arena 3, scene 6702; sub_824B8398).
// And if the match's loader empties the room's slot after that, the arena's own objects went with it and are loaded again.
REX_HOOK_RAW(sub_824B03F0) {
  const uint32_t packages = g_package ? Rd32(base + kPackages) : 0, slot = ctx.r3.u32;
  if (!packages || Rd32(base + packages + 4 * kRoomSlot) != g_package) {
    g_package = 0;
    __imp__sub_824B03F0(ctx, base);
    return;
  }
  g_package = 0, g_lost = 1;
  svr2011::OnlineAccessGone();  // (a scene in the middle of a match: online the way shuts in every game at the same step)
  const auto saved = ctx;
  if (slot != kRoomSlot) {
    ctx.r3.u64 = kRoomSlot, ctx.r4.u64 = 0;
    __imp__sub_824B03F0(ctx, base);
    ctx = saved;
  }
  __imp__sub_824B03F0(ctx, base);
  const uint32_t arena = Rd32(base + kLive + 64);
  const bool again = slot == kRoomSlot && Here(arena) && Rd32(base + packages + 4 * kArenaSlot);
  if (again) {
    const auto after = ctx;
    ctx = saved;
    ctx.r3.u64 = kArenaSlot, ctx.r4.u64 = arena;
    __imp__sub_824B03F0(ctx, base);
    ctx = after;
  }
  REXLOG_INFO("backstage access: the last match's objects of the room are freed (slot {} is filled){}", slot,
              again ? ", the arena's own loaded again" : "");
}

// Step C, the narrow yeses (docs/BACKSTAGE_ACCESS.md): the three places where the game itself has to know that this man is in the room.
namespace {
thread_local bool t_in_room = false;  // (the man it is about is there: for the three below)
struct AskedFor {
  const bool was = t_in_room;
  AskedFor(const uint8_t* base, uint32_t man) { t_in_room = !room::HctpRoomMatch() && room::RoomMan(base, man); }
  ~AskedFor() { t_in_room = was; }
};
}  // namespace
bool svr2011::BackstageAccessYes(uint32_t lr) { return t_in_room && (lr == 0x82305A78 || lr == 0x8229F988 || lr == 0x82805EC8); }

// He ran into a wall of the kind 237 (sub_82306B10's switch; HCTP's room 34 has six, the rooms' others have cases of their own): backstage he stops at it
// (sub_823055A0), at the ring it is act 664.
REX_EXTERN(__imp__sub_82305A48);
REX_HOOK_RAW(sub_82305A48) {
  const AskedFor him(base, ctx.r3.u32);
  __imp__sub_82305A48(ctx, base);
}
// Room for a pair's move (r5: who does it): the game tries 61 places round him; backstage, when none is free, 61 round his opponent too.
REX_EXTERN(__imp__sub_8229F8F8);
REX_HOOK_RAW(sub_8229F8F8) {
  const AskedFor him(base, ctx.r5.u32);
  __imp__sub_8229F8F8(ctx, base);
}
// One of the things a computer man's AI (r3, its first word him) can set out to do: backstage a special referee never does this one. (He comes along since 28 Dec.)
REX_EXTERN(__imp__sub_82805DA8);
REX_HOOK_RAW(sub_82805DA8) {
  const AskedFor him(base, ctx.r3.u32 ? Rd32(base + ctx.r3.u32) : 0);
  __imp__sub_82805DA8(ctx, base);
}
