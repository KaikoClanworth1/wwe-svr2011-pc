// HCTP's Slobber Knocker ANYWHERE (audit ALL-75; tools/hctp/re/re_play_rules.md 12.1c [C code and data]): one player against 24 men through six
// rooms, four men a room, one after the other. The next one runs in 90 updates after the man before him is beaten; a gate works only when all
// four are beaten, and only onward. Lost when the player is beaten, won with the last man of the last room; his time is the result.
//
// Who, where and from where he is seen comes from the maker's disc: slobber.txt beside hctp.txt (tools/hctp/hctp_slobber.py). Without it there is
// no such row in the menu.
//
// How it is made here [C asm; all six rooms played by a script, the men beaten by the test]: each room is a match of its own, five people in the room's own backstage row, because 2011 can't
// change a character in mid-match (slobber_knocker.cpp).
// - The first room: the menu starts an ordinary one on one in it. As the game goes to load it (sub_82575250) all of it is set up anew here, as
//   the direct boot does (debug_suite/boot.cpp StartMatch).
// - The next ones: at the gate, under black, the match's flow (vtable 0x82008E28 for a match from the menus, or 0x82008BC8; the phases'
//   numbers are the same [C 0x822FF720, 0x822F8078]) goes down as the game's own QUIT has it, past the
//   results: phase 15, 18, the end (DownAsQuit below). The game then asks what comes next (sub_82165290): 2, the match again, and in the place of its own restart (sub_82197C98) the next room is set up
//   and loaded (sub_82197C40). No menus.
// The waiting men are there from the load, in the game's own state for one who waits (+446 1, role 3), unseen (+476 0), as backstage_access.cpp
// has them. A beaten one gets state 4, out, and stays down.
// Test aid SVR2011_TEST_ANYWHERE_BEAT=<n>: the man who is up is beaten n updates after he came, and the player is sent through each gate as
// soon as it opens: the whole course by itself.
#include "hctp/slobber_anywhere.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include <imgui.h>
#include <rex/input/input_system.h>
#include <rex/ui/imgui_dialog.h>

#include "backstage_access.h"
#include "big_roster.h"
#include "generated/default/svr2011_init.h"
#include "hctp/arena_gate.h"
#include "hctp/hctp.h"
#include "keyboard_typing.h"
#include "match_hud.h"
#include "match_record.h"
#include "match_tools.h"
#include "menu_panel.h"
#include "p2p.h"
#include "ring_rules.h"
#include "util.h"

namespace svr2011::hctp {
namespace {
AnywhereOther* g_other = nullptr;  // (slobber_anywhere.h)
AnywhereOther* OtherOn() { return g_other && g_other->Match() ? g_other : nullptr; }
constexpr uint32_t kSetup = 0x82EDEB48, kGame = 0x82E3DDFC, kLive = 0x82E3DE00, kStory = 0x82E3C1F4;
constexpr uint32_t kSlots = 432, kSlotSize = 2116;
constexpr uint32_t kRule = 0x70;  // (the rooms' rule for more than two: each room's row has area 0)
constexpr uint32_t kFlowMenus = 0x82008E28, kFlowOther = 0x82008BC8, kPhaseRestart = 30, kPhaseEnd = 15, kPhaseResults = 17;
constexpr uint32_t kState = 446, kLost = 447, kBeatenBy = 448, kRole = 2624, kShown = 476, kDown = 1760, kStats = 2572;
constexpr uint32_t kDifficulty = kLive + 10342;
constexpr int kRooms = 6, kMen = 4, kPeople = 1 + kMen, kTables = kMen + 1;
constexpr int kNextIn = 90;     // (updates from a man's defeat to the next one's coming)
constexpr int kNoPad = 40;      // (updates without buttons as one comes)
constexpr int kSeen = 61;       // (updates the fixed camera shows him)
constexpr float kBefore = 20;   // (how far in front of the player the first man stands)
constexpr uint32_t kRunAct = 50;
constexpr uint32_t kCard = 0x82EC4B50;  // (-> the Universe's show: +20 a count of matches, one more at each scene's end [C sub_825B5A98])
constexpr uint32_t kWeaponObjects = 0x82DE0220;  // (72 pointers)

uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
void Say(const std::string& s) {
  REXLOG_INFO("anywhere: {}", s);
  UpdateLogNote("anywhere: " + s);
}

// -- What the package says ---------------------------------------------------------------------------------------------------------------------
struct Place {
  float x = 0, y = 0, z = 0, yaw = 0, eye[3] = {};
  bool there = false;
};
struct Stop {  // (one room of the course)
  int room = 0, row = -1;
  int who[kTables] = {-1, -1, -1, -1, -1};  // (HCTP's numbers; the fifth stands in)
  Place at[kMen];                           // (men 2 to 4 at 1 to 3)
  int out = 0;                              // (its gate onward)
  // (the player's place as he comes in; the first room: none, its row's own start)
  bool gate = false;
  float x = 0, y = 0, z = 0, yaw = 0;
};
struct Tables {
  bool read = false, good = false;
  Stop stop[kRooms];
  struct First {
    int man = 0, minutes = 0, seconds = 0;
    std::string initials;
  };
  std::vector<First> best;  // (the times HCTP starts with)
};

int RowOfRoom(int room) {
  const auto& rows = BackstageRows();
  for (size_t i = 0; i < rows.size(); ++i)
    if (rows[i].hctp == room && !rows[i].starts.empty()) return int(i);
  return -1;
}

// The gates of the way: HCTP's numbers [C 12.1b]. Out of 35 the course goes to 33, where no gate leads in any other match: he comes in at 33's own.
constexpr struct {
  int room, out, in;
} kWay[] = {{35, 208, 0}, {33, 210, 210}, {34, 207, 209}, {31, 205, 206}, {30, 202, 204}, {32, 0, 203}};

bool ReadGate(const std::string& dir, int id, Stop* s) {
  std::ifstream in(std::filesystem::path(dir) / "hctp.txt");
  for (std::string line; std::getline(in, line);) {
    if (line.rfind("door ", 0) != 0) continue;
    std::istringstream ls(line);
    std::string what, spots;
    int door = 0, to = 0;
    float x = 0, z = 0, oyaw = 0;
    uint32_t act = 0;
    if (!(ls >> what >> door >> to >> x >> s->y >> z >> act >> oyaw >> spots >> s->yaw) || door != id) continue;
    return std::sscanf(spots.c_str(), "%f,%f", &s->x, &s->z) == 2;
  }
  return false;
}

const Tables& Table() {
  static Tables t;
  static std::mutex m;
  std::lock_guard<std::mutex> lock(m);
  if (t.read || BackstageRows().empty()) return t;
  t.read = true;
  const int first = RowOfRoom(35);
  if (first < 0) return t;
  std::ifstream in(std::filesystem::path(BackstageRows()[size_t(first)].dir) / "slobber.txt");
  if (!in) return t;  // (a package made before it)
  const auto of = [&](int room) -> Stop* {
    for (Stop& s : t.stop)
      if (s.room == room) return &s;
    return nullptr;
  };
  for (std::string line; std::getline(in, line);) {
    std::istringstream ls(line);
    std::string what;
    int room = 0, man = 0;
    ls >> what;
    if (what == "course") {
      for (Stop& s : t.stop) ls >> s.room;
    } else if (what == "man" && ls >> room >> man && man >= 1 && man <= kTables) {
      if (Stop* s = of(room)) ls >> s->who[man - 1];
    } else if (what == "best" && ls >> room) {
      Tables::First b;
      if (ls >> b.man >> b.minutes >> b.seconds) ls >> b.initials, t.best.push_back(b);
    } else if (what == "place" && ls >> room >> man && man >= 2 && man <= kMen) {
      if (Stop* s = of(room)) {
        Place& p = s->at[man - 1];
        p.there = bool(ls >> p.x >> p.y >> p.z >> p.yaw >> p.eye[0] >> p.eye[1] >> p.eye[2]);
      }
    }
  }
  std::string bad;
  for (int i = 0; i < kRooms; ++i) {
    Stop& s = t.stop[i];
    s.row = RowOfRoom(s.room);
    if (s.row < 0) bad += fmt::format(" room {} isn't installed;", s.room);
    for (int k = 0; k < kTables; ++k)
      if (s.who[k] < 0) bad += fmt::format(" room {}: man {} missing;", s.room, k + 1);
    for (int k = 1; k < kMen; ++k)
      if (!s.at[k].there) bad += fmt::format(" room {}: place {} missing;", s.room, k + 1);
    for (const auto& w : kWay)
      if (w.room == s.room) {
        s.out = i + 1 < kRooms ? w.out : 0;
        if (i && s.row >= 0) s.gate = ReadGate(BackstageRows()[size_t(s.row)].dir, w.in, &s);
      }
    if (i && !s.gate) bad += fmt::format(" room {}: its way in is missing;", s.room);
    if (i + 1 < kRooms && !s.out) bad += fmt::format(" room {}: its way out is missing;", s.room);
  }
  t.good = bad.empty();
  if (t.good) REXLOG_INFO("anywhere: the course is there: {} {} {} {} {} {}", t.stop[0].room, t.stop[1].room, t.stop[2].room, t.stop[3].room, t.stop[4].room, t.stop[5].room);
  else REXLOG_WARN("anywhere: not offered -{}", bad);
  return t;
}

// -- Who they are ------------------------------------------------------------------------------------------------------------------------------
// HCTP's numbers and the names 2011's roster, or an installed superstar, may have for them.
constexpr struct {
  int number;
  const char* names;
  const char* shown;
} kNames[] = {
    {0, "ROCK", "THE ROCK"}, {1, "STEVEAUSTIN STONECOLD STONECOLDSTEVEAUSTIN AUSTIN", "STEVE AUSTIN"}, {2, "TRIPLEH HHH", "TRIPLE H"}, {3, "UNDERTAKER", "UNDERTAKER"}, {4, "ROBVANDAM RVD", "ROB VAN DAM"},
    {5, "KURTANGLE", "KURT ANGLE"}, {6, "CHRISJERICHO JERICHO", "CHRIS JERICHO"}, {7, "KANE", "KANE"}, {8, "BOOKERT", "BOOKER T"}, {9, "CHRISBENOIT BENOIT", "CHRIS BENOIT"}, {10, "EDGE", "EDGE"}, {12, "MATTHARDY", "MATT HARDY"},
    {19, "SCOTTSTEINER", "SCOTT STEINER"}, {21, "VINCEMCMAHON MCMAHON", "VINCE McMAHON"}, {22, "ERICBISCHOFF", "ERIC BISCHOFF"}, {23, "REYMYSTERIO", "REY MYSTERIO"}, {25, "TEST", "TEST"}, {26, "BIGSHOW", "BIG SHOW"}, {28, "TAJIRI YOSHIHIROTAJIRI", "TAJIRI"},
    {29, "RIKISHI", "RIKISHI"}, {30, "RICFLAIR", "RIC FLAIR"}, {39, "JOHNCENA", "JOHN CENA"}, {44, "BROCKLESNAR", "BROCK LESNAR"}, {45, "SHAWNMICHAELS HBK", "SHAWN MICHAELS"}, {47, "GOLDBERG BILLGOLDBERG", "GOLDBERG"},
    {56, "EDDIEGUERRERO", "EDDIE GUERRERO"}, {64, "ATRAIN ALBERT", "A-TRAIN"}, {66, "KEVINNASH", "KEVIN NASH"}, {83, "RHYNO RHINO", "RHYNO"}, {85, "ULTIMODRAGON", "ULTIMO DRAGON"}};

// (letters only, no THE and no MR in front, no year or number behind)
std::string Plain(const std::string& name) {
  std::string words = " ", out;
  for (const char c : name) words += std::isalpha(static_cast<unsigned char>(c)) ? std::string(1, char(std::toupper(static_cast<unsigned char>(c)))) : c == ' ' || c == '-' ? " " : "";
  for (const char* skip : {" THE ", " MR "})
    if (const size_t at = words.find(skip); at == 0) words.erase(0, std::strlen(skip) - 1);
  for (const char c : words)
    if (c >= 'A' && c <= 'Z') out += c;
  return out;
}

const uint8_t* Record(const uint8_t* base, uint32_t id) {
  constexpr uint32_t kRecords = 0x82E407C0, kRecordSize = 260;
  if (id >= 1000) return nullptr;
  const uint32_t index = RosterIndex(base, id);
  if (index >= 1000) return nullptr;
  const uint8_t* rec = base + RosterEntry(kRecords, kRecordSize, index);
  return Rd16(rec + 32) == id ? rec : nullptr;
}
std::string NameOf(const uint8_t* base, uint32_t id) {
  const uint8_t* rec = Record(base, id);
  if (!rec) return fmt::format("{}", id);
  const char* n = reinterpret_cast<const char*>(rec + 34);
  return std::string(n, strnlen(n, 32));
}
bool Usable(const uint8_t* rec) { return rec && rec[221] == 1 && !rec[257]; }  // (on the select screen, no download he may not have)

struct Course {
  bool on = false;       // (its match is loading, on, or its results are up)
  bool leaving = false;  // (this room is over: down with the scene, the next one)
  bool again = false;    // (the course from its first room again)
  bool down = false;     // (the flow has been told)
  int stage = 0;
  uint32_t player = 0, attire = 0, pad = 0;
  uint32_t men[kRooms][kMen] = {};
  uint32_t updates = 0;  // (his time in the rooms behind him)
  uint32_t counted = 0;  // (the Universe's matches, before this room)
  // What goes along through a gate:
  bool kept = false;
  int health[4] = {};
  MeterKept meter;
  int weapon = -1;
};
Course g_course;
std::atomic<bool> g_wanted{false}, g_on{false};

// The 24: HCTP's own by name where the player has them, the rest from his roster; nobody twice, never himself.
void ChooseMen(const uint8_t* base) {
  std::set<uint32_t> taken;
  std::set<std::string> names;
  const auto take = [&](uint32_t id) {
    taken.insert(id), names.insert(Plain(NameOf(base, id)));
    if (const uint8_t* rec = Record(base, id); rec && Rd16(rec + 228)) taken.insert(Rd16(rec + 228));
  };
  const auto free = [&](uint32_t id) {
    const uint8_t* rec = Record(base, id);
    return Usable(rec) && !taken.count(id) && !taken.count(Rd16(rec + 228)) && !names.count(Plain(NameOf(base, id)));
  };
  const auto find = [&](int number, bool any) -> uint32_t {
    std::set<std::string> want;
    for (const auto& n : kNames)
      if (n.number == number) {
        std::istringstream ls(n.names);
        for (std::string w; ls >> w;) want.insert(w);
      }
    for (uint32_t id = 1; id < 1000; ++id)
      if (const uint8_t* rec = Record(base, id); Usable(rec) && want.count(Plain(NameOf(base, id))) && (any || free(id))) return id;
    return 0;
  };
  take(g_course.player);
  // (the player under each name he may be there with: Mr. McMahon doesn't meet Vince McMahon)
  std::set<std::string> own = {Plain(NameOf(base, g_course.player))};
  for (const auto& n : kNames) {
    std::set<std::string> all;
    std::istringstream ls(n.names);
    for (std::string w; ls >> w;) all.insert(w);
    if (!all.count(Plain(NameOf(base, g_course.player)))) continue;
    own.insert(all.begin(), all.end());
    Say(fmt::format("the player is number {} of HCTP's men, {}: he doesn't meet himself", n.number, n.shown));
  }
  names.insert(own.begin(), own.end());
  int found = 0;
  for (int r = 0; r < kRooms; ++r) {
    const Stop& s = Table().stop[r];
    for (int k = 0; k < kMen; ++k) {
      uint32_t id = find(s.who[k], false);
      // (he is the player's own man: HCTP has a fifth for that)
      if (!id)
        if (const uint32_t same = find(s.who[k], true); same && (same == g_course.player || own.count(Plain(NameOf(base, same))))) id = find(s.who[kMen], false);
      g_course.men[r][k] = id;
      if (id) take(id), ++found;
    }
  }
  const uint8_t* me = Record(base, g_course.player);
  std::vector<uint32_t> pool;
  for (int pass = 0; pass < 2 && pool.size() < size_t(kRooms * kMen - found); ++pass) {  // (men for a man; should there be too few, anybody)
    pool.clear();
    for (uint32_t id = 1; id < 1000; ++id)
      if (free(id) && (pass || Record(base, id)[208] == (me ? me[208] : 0))) pool.push_back(id);
  }
  std::mt19937 rng{std::random_device{}()};
  std::shuffle(pool.begin(), pool.end(), rng);
  size_t next = 0;
  int filled = 0, left = 0;
  for (auto& room : g_course.men)
    for (uint32_t& id : room) {
      if (id) continue;
      while (next < pool.size() && !free(pool[next])) ++next;
      if (next < pool.size()) id = pool[next++], take(id), ++filled;
      else ++left;
    }
  // (a roster that small: those there are come again)
  for (int r = 0; r < kRooms && left; ++r)
    for (int k = 0; k < kMen; ++k)
      if (!g_course.men[r][k])
        for (int n = 1; n < kRooms * kMen && !g_course.men[r][k]; ++n) {
          const int o = (r * kMen + k + kRooms * kMen - n) % (kRooms * kMen);
          if (o / kMen != r) g_course.men[r][k] = g_course.men[o / kMen][o % kMen];
        }
  std::string all;
  for (int r = 0; r < kRooms; ++r) {
    all += fmt::format("; {}:", Table().stop[r].room);
    for (int k = 0; k < kMen; ++k) all += fmt::format("{} {}", k ? "," : "", NameOf(base, g_course.men[r][k]));
  }
  Say(fmt::format("{} against 24: {} of HCTP's own, {} others{}{}", NameOf(base, g_course.player), found, filled, left ? fmt::format(", {} twice", left) : "", all));
}

// -- The room as a match -----------------------------------------------------------------------------------------------------------------------
template <typename F>
uint32_t Call(PPCContext& ctx, uint8_t* base, F fn, std::initializer_list<int64_t> args) {
  PPCRegister* r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  size_t i = 0;
  for (const int64_t a : args) r[i++]->s64 = a;
  fn(ctx, base);
  return ctx.r3.u32;
}

// How this room goes. Written by the match's updates only.
enum class Man : uint8_t { Waits, Comes, Up, Beaten };
struct Now {
  bool ready = false;         // (everybody is there, the waiting ones hidden)
  bool begun = false;         // (health and what he brought are set)
  uint32_t frame = 0;
  uint32_t who[kPeople] = {};
  Man man[kPeople] = {};
  uint32_t since[kPeople] = {};  // (the match frame of his last change)
  int up = 1;                    // (whose turn it is, 1 to 4)
  int seen = 0;                  // (updates the camera still shows the one who comes)
  uint32_t ticks = 0;            // (updates in this room, also after the decision, when the match clock stands)
  uint32_t falls[kPeople] = {};  // (beaten on his feet: when he may be made to fall again, in ticks)
  bool open = false;             // (all four beaten: the gate)
  bool sent = false;             // (the test aid has sent him)
  int ko[kPeople] = {};          // (knocked out: by whom, + 1; he is beaten as soon as no pair holds him)
  bool over = false;             // (its end is shown)
  uint32_t count = 0;
};
Now g_now;

// As the direct boot sets one up (debug_suite/boot.cpp StartMatch, whose order and comments these calls follow).
bool SetUpRoom(PPCContext& ctx, uint8_t* base) {
  const Stop& s = Table().stop[g_course.stage];
  const uint32_t setup = Rd32(base + kSetup);
  if (!setup || s.row < 0) return false;
  const PPCContext saved = ctx;
  g_now = {};
  UseBackstageRow(s.row);
  AnywhereShapeRule(base, kRule, kPeople);
  Call(ctx, base, sub_82594990, {setup, 0});
  Call(ctx, base, sub_828BD278, {setup, kRule, 0});
  Call(ctx, base, sub_828BD1F0, {setup, 78, 0});
  for (int i = 0; i < kPeople; ++i) {
    const uint32_t id = i ? g_course.men[g_course.stage][i - 1] : g_course.player;
    Call(ctx, base, sub_828BB290, {setup, i, id, i ? -1 : int(g_course.pad), i ? 0 : int(g_course.attire), 2, 1, 1});
    Call(ctx, base, sub_828B9D70, {setup, i, 0});
    Call(ctx, base, sub_828B9D80, {setup, i, i ? 1 : 0});
    Call(ctx, base, sub_828B9E30, {setup, i, 0});
    Call(ctx, base, sub_828B9E40, {setup, i, -1});
  }
  Call(ctx, base, sub_828BB418, {setup});
  if (const uint32_t game = Rd32(base + kGame)) Wr32(base + game + 16, 1);
  Call(ctx, base, sub_828BC5E8, {setup});
  // (the live rules as the menus build them, in scratch under the stack pointer)
  const uint32_t sp = ctx.r1.u32, unpacked = (sp - 0x300) & ~15u, live = unpacked + 0x80;
  ctx.r1.u64 = sp - 0x800;
  std::memset(base + unpacked, 0, 0x100);
  if (const uint32_t profile = Call(ctx, base, sub_8257A4A8, {})) {
    Call(ctx, base, sub_828C4748, {unpacked, profile + 0x40000 + 3350 + kRule * 28});
    Call(ctx, base, sub_828C48E8, {kRule, live, unpacked});
    std::memcpy(base + kLive, base + live, 64);
  }
  ctx.r1.u64 = sp;
  Call(ctx, base, sub_828C3EA8, {});
  Call(ctx, base, sub_82574050, {kLive + 288});
  base[kDifficulty] = 0;  // (the lowest, whatever is chosen [C])
  ctx = saved;
  // (test: a Created Superstar's own data must still be there in the second room)
  const uint32_t id = Rd32(base + kLive + 64);
  Say(fmt::format("room {} ({} of {}) is set up: rule {:02X}, arena {}, {} against {}, {}, {}, {}; {} MB of memory free", s.room, g_course.stage + 1, kRooms, base[kLive], id,
                  NameOf(base, g_course.player), NameOf(base, g_course.men[g_course.stage][0]), NameOf(base, g_course.men[g_course.stage][1]),
                  NameOf(base, g_course.men[g_course.stage][2]), NameOf(base, g_course.men[g_course.stage][3]), ConsoleMemoryFree()));
  return true;
}

// The course from its first room: who the player is, from the menus' set-up.
bool StartCourse(uint8_t* base) {
  const uint32_t setup = Rd32(base + kSetup);
  if (!setup) return false;
  const uint8_t* slot = base + setup + kSlots;
  const uint32_t code = Rd32(slot + 8);  // (superstar x 100 + attire x 10 + kind)
  g_course = {};
  g_course.player = code / 100, g_course.attire = code % 100 / 10, g_course.pad = (slot[-4] & 7) < 4 ? slot[-4] & 7 : 0;
  ChooseMen(base);
  return true;
}

// -- In the room -------------------------------------------------------------------------------------------------------------------------------
int Which(const uint8_t* base, uint32_t man) {
  if (!g_on || !man || !g_now.ready) return -1;
  for (int i = 0; i < kPeople; ++i)
    if (g_now.who[i] == man) return Rd32(base + kChars + 4 * uint32_t(i)) == man ? i : -1;
  return -1;
}
int Health(const uint8_t* base, uint32_t a) { return int16_t(uint16_t(base[a]) << 8 | base[a + 1]); }
void SetHealth(uint8_t* base, uint32_t a, int v) { base[a] = uint8_t(uint32_t(v) >> 8), base[a + 1] = uint8_t(v); }
uint32_t Stats(const uint8_t* base, uint32_t man) {
  const uint32_t s = Rd32(base + man + kStats);
  return s >= 0x10000u && s < 0xF0000000u ? s : 0;
}
std::string HealthText(const uint8_t* base, uint32_t man) {
  const uint32_t s = Stats(base, man);
  if (!s) return "?";
  return fmt::format("{} / {} / {} / {} of {}", Health(base, s + 56), Health(base, s + 58), Health(base, s + 60), Health(base, s + 62), Health(base, s + 64));
}

int TestBeat() {
  static const int n = [] { const char* v = std::getenv("SVR2011_TEST_ANYWHERE_BEAT"); return v ? std::atoi(v) : 0; }();
  return n;
}

// Where everybody is, and the room's box: its middle as the row has it, and as it is now (it can move along with a man).
std::string Places(PPCContext& ctx, uint8_t* base) {
  const auto& row = BackstageRows()[size_t(Table().stop[g_course.stage].row)];
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u32 - 0x100;
  sub_8224F630(c, base);
  const float x = c.r3.u32 ? RdF(base + c.r3.u32) : 0, z = c.r3.u32 ? RdF(base + c.r3.u32 + 8) : 0;
  std::string t, out;
  for (int i = 0; i < kPeople; ++i) {
    const uint32_t f = g_now.who[i];
    static const char* const kWord[] = {"waits", "comes", "up", "beaten"};
    const float mx = RdF(base + f + 288), mz = RdF(base + f + 296);
    t += fmt::format("; {}: {} act {} state {} shown {} at ({:.0f} {:.0f} {:.0f})", i, i ? kWord[int(g_now.man[i])] : "player", Rd32(base + f + 212) & 0x7FFF, base[f + kState],
                     Rd32(base + f + kShown) != 0, mx, RdF(base + f + 292), mz);
    if ((!i || g_now.man[i] != Man::Waits) && (std::fabs(mx - row.box[0]) > row.box[2] + 15 || std::fabs(mz - row.box[1]) > row.box[3] + 15)) out += fmt::format(" {}", i);
  }
  return fmt::format("the box about ({:.0f}, {:.0f}), half {:.0f} by {:.0f}, now about ({:.0f}, {:.0f}); {}{}", row.box[0], row.box[1], row.box[2], row.box[3], x, z,
                     out.empty() ? "all inside" : "OUTSIDE:" + out, t);
}

// The bell: men 1 to 3 have two thirds of their health, man 4 four thirds [C]; the player what he brought.
void Begin(PPCContext& ctx, uint8_t* base) {
  for (int i = 1; i < kPeople; ++i)
    if (const uint32_t s = Stats(base, g_now.who[i]))
      for (uint32_t k = 56; k < 72; k += 2) SetHealth(base, s + k, Health(base, s + k) * (i < kMen ? 2 : 4) / 3);
  const uint32_t me = g_now.who[0];
  // (the course begins with a full stock of specials: the select screen gives a Slobber Knocker's player 5 of 5 [C ChangeDecision 0x24e7a4, SetCommon
  // 0x130f58]; the men who come in have none [C SetupAnySlobber 0x230018])
  if (!g_course.kept) MeterPut(base, me, {0, 5, 0});
  if (g_course.kept) {
    if (const uint32_t s = Stats(base, me))
      for (uint32_t k = 0; k < 4; ++k) SetHealth(base, s + 56 + 2 * k, g_course.health[k]);
    MeterPut(base, me, g_course.meter);
    if (g_course.weapon >= 0) {
      const float yaw = RdF(base + me + 276), x = RdF(base + me + 288) + 6.0f * FacingX(yaw), z = RdF(base + me + 296) + 6.0f * FacingZ(yaw);
      const bool made = SpawnWeapon(ctx, base, g_course.weapon, x, RdF(base + me + 292), z);
      const bool hand = made && TakeInHand(ctx, base, me, g_course.weapon);
      Say(fmt::format("the weapon he brought (model {}): {}", g_course.weapon, hand ? "in his hands" : made ? "it lies before him" : "it could not be made"));
    }
  }
  Say(fmt::format("the bell in room {}: the player has {} and {} specials in stock, the first man {}, the fourth {}; {} MB of memory free", Table().stop[g_course.stage].room, HealthText(base, me),
                  MeterTake(base, me).stock, HealthText(base, g_now.who[1]), HealthText(base, g_now.who[4]), ConsoleMemoryFree()));
  Say("places at the bell: " + Places(ctx, base));
}

void Comes(PPCContext& ctx, uint8_t* base, int i) {
  const uint32_t f = g_now.who[i];
  const Place& p = Table().stop[g_course.stage].at[i - 1];
  const float yaw = p.yaw * kPi / 180.0f;
  base[f + kState] = 0, base[f + kLost] = 0;
  Wr32(base + f + kRole, 0);
  Wr32(base + f + kShown, 1);
  base[f + 444] = base[g_now.who[0] + 444], base[f + 441] = base[g_now.who[0] + 441];  // (his area: the player's)
  PlaceFighterHeld(base, f, p.x, p.y, p.z, yaw);
  const bool runs = StartAct(ctx, base, f, {.key = kRunAct, .end = End::Hold, .limit = kNoPad + 20}, "he runs in");
  if (!runs) Stand(ctx, base, f, true, "he comes, no run in the bank");
  PlaceFighterHeld(base, f, p.x, p.y, p.z, yaw);
  g_now.man[i] = Man::Comes, g_now.since[i] = g_now.frame, g_now.seen = kSeen;
  Say(fmt::format("man {} comes at ({:.1f} {:.1f} {:.1f}), {} (match frame {})", i, p.x, p.y, p.z, runs ? "running" : "on his feet", g_now.frame));
}

void Shot(uint8_t* base) {
  if (g_now.seen <= 0) return;
  if (--g_now.seen == 0 || DoorSceneActive()) {
    g_now.seen = 0;
    return FixedShotOver();
  }
  const Place& p = Table().stop[g_course.stage].at[g_now.up - 1];
  const uint32_t f = g_now.who[g_now.up], body = Rd32(base + f + 304);
  const float to[3] = {body ? RdF(base + body) : p.x, RdF(base + f + 292) - 9.0f, body ? RdF(base + body + 8) : p.z};
  float dir[3] = {to[0] - p.eye[0], to[1] - p.eye[1], to[2] - p.eye[2]};
  const float away = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
  if (away < 1.0f) return;
  for (float& d : dir) d /= away;
  FixedShot(p.eye, dir, away, 1.0f);
}

// One, two, three at 10, 80 and 150 in the place of 10, 100 and 190 [C]: 90 ticks of 2011's count in 70 updates. Twenty of each ninety are
// passed over, one at a time and well between the numbers, which the game asks for by their exact tick.
void Count(uint8_t* base) {
  const uint32_t judge = Rd32(base + 0x82E3BC84);
  if (!judge) return;
  const uint32_t tick = Rd32(base + judge + 96);
  if (tick != g_now.count && tick > 10 && tick < 190 && (tick - 10) % 90 >= 20 && (tick - 10) % 90 < 60) Wr32(base + judge + 96, tick + 1);
  g_now.count = Rd32(base + judge + 96);
}

uint32_t Time(const uint8_t* base) {
  const uint32_t frame = Rd32(base + kMatchFrames), stood = ClockStood();
  return g_course.updates + (frame > stood ? frame - stood : 0);
}
std::atomic<uint32_t> g_time{0};
std::atomic<int64_t> g_seen_ms{0};

// -- The ten best times: a file of ours beside the save, never the save itself. HCTP's own ten until the player's take their places.
// After the match as HCTP's SloberEndSequence has it [C 0x39ac80, 0x39ae10, 0x2af310]: a win among the ten asks for a name of up to 21
// characters, out of four sets of them that L / R change, and takes no empty one; then the table. A win outside the ten and a lost match show the
// table alone. Where they stand is our own: over the match's end.
struct Best {
  uint32_t updates = 0;  // (60 a second)
  std::string name, who;
};
constexpr size_t kBest = 10, kLetters = 21;
std::mutex g_best_lock;  // (g_times, g_after: the game's and the drawing thread)
// HCTP's ten, and the other course's (AnywhereShowAfter): each a file and first ten of its own.
struct TenBest {
  std::filesystem::path file;
  std::string banner;
  std::vector<Best> times;
  bool read = false;
};
TenBest g_ten, g_other_ten{{}, "", {}, false};

std::string Clock(uint32_t updates) { return fmt::format("{}:{:02}", updates / 3600, updates / 60 % 60); }

// (with g_best_lock. A line: updates, tab, the superstar, tab, the name)
void ReadTimes(TenBest& ten) {
  if (ten.read) return;
  ten.read = true;
  auto& g_times = ten.times;
  if (std::ifstream in(ten.file); in)
    for (std::string line; std::getline(in, line) && g_times.size() < kBest;) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
      if (b == std::string::npos) continue;
      if (const long n = std::atol(line.c_str()); n > 0) g_times.push_back({uint32_t(n), line.substr(b + 1), line.substr(a + 1, b - a - 1)});
    }
  if (g_times.empty() && &ten == &g_other_ten && g_other)
    for (const AnywhereTime& t : g_other->First()) g_times.push_back({t.updates, t.initials, t.who});
  else if (g_times.empty())
    for (const Tables::First& f : Table().best) {
      Best b{uint32_t(f.minutes * 60 + f.seconds) * 60, f.initials == "-" ? "" : f.initials, ""};
      for (const auto& n : kNames)
        if (n.number == f.man) b.who = n.shown;
      g_times.push_back(b);
    }
  std::stable_sort(g_times.begin(), g_times.end(), [](const Best& a, const Best& b) { return a.updates < b.updates; });
  if (g_times.size() > kBest) g_times.resize(kBest);
}
void WriteTimes(const TenBest& ten) {
  const auto& g_times_file = ten.file;
  const auto& g_times = ten.times;
  if (g_times_file.empty()) return;
  std::error_code ec;
  std::filesystem::create_directories(g_times_file.parent_path(), ec);
  std::filesystem::path fresh = g_times_file;
  fresh += ".new";
  {
    std::ofstream out(fresh, std::ios::trunc);
    for (const Best& b : g_times) out << b.updates << '\t' << b.who << '\t' << b.name << '\n';
    if (!out.flush()) {
      REXLOG_WARN("anywhere: the best times can't be written");
      return;
    }
  }
  std::filesystem::rename(fresh, g_times_file, ec);
  if (ec) REXLOG_WARN("anywhere: the best times can't be written ({})", ec.message());
}

// (the four sets, one letter a string: the third isn't ASCII)
const std::vector<std::string>& Letters(int set) {
  static const std::vector<std::string> kSets[4] = {
      [] { std::vector<std::string> v; for (char c = 'A'; c <= 'Z'; ++c) v.emplace_back(1, c); v.emplace_back(" "); v.emplace_back("."); return v; }(),
      [] { std::vector<std::string> v; for (char c = 'a'; c <= 'z'; ++c) v.emplace_back(1, c); v.emplace_back(" "); v.emplace_back("."); return v; }(),
      [] {
        std::vector<std::string> v;
        for (int c = 0xC0; c <= 0xDC; ++c)
          if (c != 0xC3 && c != 0xC5 && c != 0xD0 && c != 0xD5 && c != 0xD7 && c != 0xD8) v.push_back({char(0xC3), char(c - 0x40)});
        return v;
      }(),
      [] { std::vector<std::string> v; for (const char c : std::string("0123456789!?&'()+-*/:,.@#$%=")) v.emplace_back(1, c); return v; }()};
  return kSets[set & 3];
}

struct After {
  enum class Page { kNone, kEnd, kName, kTable } page = Page::kNone;
  bool won = false;
  int64_t since = 0, touched = 0;
  int set = 0, at = 0, place = -1;  // (place: his among the ten, -1 none)
  std::vector<std::string> name;
  Best best;
  TenBest* ten = &g_ten;
};
After g_after;
std::atomic<bool> g_after_holds{false};
rex::input::InputSystem* g_input = nullptr;
constexpr int64_t kEndShown = 4500, kLostShown = 2500, kIdle = 60000, kTableIdle = 20000;  // ms

void ShowAfter(uint8_t* base, bool won, uint32_t updates, uint32_t player, TenBest& ten) {
  std::lock_guard<std::mutex> lock(g_best_lock);
  ReadTimes(ten);
  const auto& g_times = ten.times;
  g_after = {};
  g_after.ten = &ten;
  g_after.won = won;
  g_after.best = {updates, "", NameOf(base, player)};
  if (won) {
    const auto at = std::upper_bound(g_times.begin(), g_times.end(), g_after.best, [](const Best& x, const Best& y) { return x.updates < y.updates; });
    if (at != g_times.end() || g_times.size() < kBest) g_after.place = int(at - g_times.begin());
  }
  g_after.since = g_after.touched = NowMs();
  g_after.page = After::Page::kEnd;
  Say(!won ? "lost" : g_after.place < 0 ? "not among the ten best" : fmt::format("number {} of the ten best", g_after.place + 1));
}

class AfterPages final : public rex::ui::ImGuiDialog {
 public:
  explicit AfterPages(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    using Page = After::Page;
    std::lock_guard<std::mutex> lock(g_best_lock);
    const int64_t now = NowMs();
    if (g_after.page == Page::kEnd) {
      const int64_t t = now - g_after.since, all = g_after.won || g_after.ten == &g_other_ten ? kEndShown : kLostShown;
      if (g_after.ten == &g_other_ten) {  // (SYM: the word for the last fall alone, after a loss too; "": the course shows it itself)
        if (t < all && !g_after.ten->banner.empty()) DrawHudBanner(io.DisplaySize.x, io.DisplaySize.y, g_after.ten->banner.c_str(), "", float(t) / float(all));
      } else if (g_after.won && t < all) DrawHudBanner(io.DisplaySize.x, io.DisplaySize.y, g_after.ten->banner.c_str(), "YOUR TIME: " + Clock(g_after.best.updates), float(t) / float(all));
      if (t < all) return;
      g_after.page = g_after.place >= 0 ? Page::kName : Page::kTable, g_after.touched = now;
      g_after_holds = true, was_ = Buttons(), typed_ = now + 400, calm_ = now + 3000;
    }
#if !defined(__ANDROID__) && !defined(__SWITCH__)
    if (const bool on = g_after.page == Page::kName; std::exchange(typing_, on) != on) SetOverlayTyping(on);  // (a computer's keyboard; a phone's own would lie over the letters, which are tapped there)
#endif
    if (g_after.page == Page::kNone) {
      // (the button, key or finger that ended it isn't the game's)
      if (Buttons() || ImGui::IsMouseDown(0)) g_after.touched = now;
      else if (g_after_holds && now - g_after.touched > 200) g_after_holds = false;
      return;
    }
    // (typed on a keyboard: its keys are a controller's too, so those don't count for a moment)
    bool typed = false;
    done_ = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
    if (g_after.page == Page::kName) {
      for (const ImWchar c : io.InputQueueCharacters)
        if (c >= 32 && c < 127) Add(std::string(1, char(c))), typed = true;
      if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) Back(), typed = true;
    }
    if (typed) typed_ = now + 700, g_after.touched = now;
    const uint16_t raw = Buttons();
    if (raw && now < typed_ && now < calm_) typed_ = now + 400;  // (still tapping from the match: no letters of his name)
    const uint16_t held = now < typed_ ? 0 : raw;
    const uint16_t pressed = held & ~was_;
    was_ = raw;
    if (pressed) repeat_ = now + 350;
    const bool again = held && now >= repeat_;
    if (again) repeat_ = now + 90;
    const uint16_t moves = again ? held : pressed;
    if (held) g_after.touched = now;

    const float w = std::min(io.DisplaySize.x, io.DisplaySize.y * 16.0f / 9.0f), h = w * 9.0f / 16.0f;
    ox_ = (io.DisplaySize.x - w) * 0.5f, oy_ = (io.DisplaySize.y - h) * 0.5f, s_ = h / 720.0f;
    click_ = ImGui::IsMouseClicked(0), mx_ = (io.MousePos.x - ox_) / s_, my_ = (io.MousePos.y - oy_) / s_;
    if (click_) g_after.touched = now;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled({ox_ + 290 * s_, oy_ + 110 * s_}, {ox_ + 990 * s_, oy_ + 620 * s_}, IM_COL32(8, 8, 12, 238), 4 * s_);
    dl->AddRect({ox_ + 290 * s_, oy_ + 110 * s_}, {ox_ + 990 * s_, oy_ + 620 * s_}, kWhite, 4 * s_, 0, 2 * s_);
    Text(640, 122, 34, kGold, "SLOBBER KNOCKER: ANYWHERE");
    if (g_after.page == Page::kName) NamePage(dl, moves, pressed, now);
    else TablePage(dl, pressed, now);
  }

 private:
  static constexpr uint32_t kGold = IM_COL32(255, 200, 60, 255), kWhite = IM_COL32(255, 255, 255, 255), kRed = IM_COL32(200, 30, 32, 255);
  static constexpr int kColumns = 7;

  static void Add(const std::string& letter) {
    if (g_after.name.size() < kLetters) g_after.name.push_back(letter);
  }
  static void Back() {
    if (!g_after.name.empty()) g_after.name.pop_back();
  }

  // side: -1 from x on, 0 about it
  void Text(float x, float y, float size, uint32_t colour, const std::string& t, int side = 0) const {
    ImFont* font = MatchHudFont() ? MatchHudFont() : ImGui::GetFont();
    const ImVec2 z = font->CalcTextSizeA(size * s_, FLT_MAX, 0, t.c_str());
    ImGui::GetForegroundDrawList()->AddText(font, size * s_, ImVec2(ox_ + x * s_ - (side ? 0 : z.x * 0.5f), oy_ + y * s_), colour, t.c_str());
  }
  bool Tapped(float x0, float y0, float x1, float y1) const { return click_ && mx_ >= x0 && mx_ < x1 && my_ >= y0 && my_ < y1; }

  void NamePage(ImDrawList* dl, uint16_t moves, uint16_t pressed, int64_t now) {
    if (pressed & 0x0100) g_after.set = (g_after.set + 3) % 4, g_after.at = 0;
    if (pressed & 0x0200) g_after.set = (g_after.set + 1) % 4, g_after.at = 0;
    const auto& set = Letters(g_after.set);
    const int n = int(set.size());
    if (moves & 0x0001) g_after.at = g_after.at >= kColumns ? g_after.at - kColumns : g_after.at;
    if (moves & 0x0002) g_after.at = std::min(g_after.at + kColumns, n - 1);
    if (moves & 0x0004) g_after.at = (g_after.at + n - 1) % n;
    if (moves & 0x0008) g_after.at = (g_after.at + 1) % n;
    if (pressed & 0x1000) Add(set[size_t(g_after.at)]);
    if (moves & 0x6000) Back();  // (X, B)
    Text(640, 164, 26, kWhite, fmt::format("{}  -  NUMBER {} OF THE TEN BEST", Clock(g_after.best.updates), g_after.place + 1));
    std::string name;
    for (const std::string& l : g_after.name) name += l;
    dl->AddRectFilled({ox_ + 340 * s_, oy_ + 206 * s_}, {ox_ + 940 * s_, oy_ + 252 * s_}, IM_COL32(40, 40, 48, 255));
    Text(640, 212, 32, kGold, name.empty() ? "YOUR NAME" : name + (g_after.name.size() < kLetters && now / 400 % 2 ? "_" : " "));
    for (int k = 0; k < n; ++k) {
      const float x = 640.0f + 78.0f * float(k % kColumns - kColumns / 2), y = 276.0f + 58.0f * float(k / kColumns);
      if (k == g_after.at) dl->AddRectFilled({ox_ + (x - 34) * s_, oy_ + (y - 6) * s_}, {ox_ + (x + 34) * s_, oy_ + (y + 44) * s_}, kRed, 3 * s_);
      Text(x, y, 36, kWhite, set[size_t(k)] == " " ? "SPC" : set[size_t(k)]);
      if (Tapped(x - 38, y - 8, x + 38, y + 48)) g_after.at = k, Add(set[size_t(k)]);
    }
    if (Tapped(300, 515, 640, 560)) g_after.set = (g_after.set + 1) % 4, g_after.at = 0;
    if (Tapped(640, 515, 980, 560)) Back();
    Text(470, 522, 24, kWhite, "LB / RB: LETTERS");
    Text(810, 522, 24, kWhite, ButtonName(0, 'X') + ": DELETE");
    Text(640, 572, 28, kGold, "START: DONE");
    const bool good = std::any_of(g_after.name.begin(), g_after.name.end(), [](const std::string& l) { return l != " "; });
    const bool alone = now - g_after.touched > kIdle;  // (nobody there: kept without a name)
    HudShot("anywhere: the name for a time among the ten best");
    if (!alone && !(good && ((pressed & 0x0010) || done_ || Tapped(500, 562, 780, 612)))) return;
    g_after.best.name = good ? name : "";
    auto& g_times = g_after.ten->times;
    g_times.insert(g_times.begin() + std::min(g_after.place, int(g_times.size())), g_after.best);
    if (g_times.size() > kBest) g_times.resize(kBest);
    WriteTimes(*g_after.ten);
    REXLOG_INFO("anywhere: {} is number {} of the ten best now", Clock(g_after.best.updates), g_after.place + 1);
    g_after.page = After::Page::kTable, g_after.touched = now, click_ = done_ = false;
  }

  void TablePage(ImDrawList* dl, uint16_t pressed, int64_t now) {
    const auto& g_times = g_after.ten->times;
    Text(640, 164, 26, kWhite, g_after.won ? "YOUR TIME: " + Clock(g_after.best.updates) : "THE TEN BEST");
    for (size_t i = 0; i < g_times.size(); ++i) {
      const float y = 206.0f + 35.0f * float(i);
      const bool his = int(i) == g_after.place;
      if (his) dl->AddRectFilled({ox_ + 310 * s_, oy_ + (y - 3) * s_}, {ox_ + 970 * s_, oy_ + (y + 31) * s_}, kRed);
      const uint32_t colour = his ? kWhite : IM_COL32(220, 220, 226, 255);
      Text(325, y, 26, colour, fmt::format("{}", i + 1), -1);
      Text(370, y, 26, his ? kWhite : kGold, Clock(g_times[i].updates), -1);
      Text(460, y, 26, colour, g_times[i].who, -1);
      Text(700, y, 26, colour, g_times[i].name, -1);
    }
    Text(640, 575, 26, kGold, ButtonName(0, 'A') + ": OK");
    HudShot("anywhere: the ten best times");
    if ((pressed & 0x1010) || done_ || Tapped(500, 562, 780, 612) || now - g_after.touched > kTableIdle) g_after.page = After::Page::kNone;
  }

  static uint16_t Buttons() {
    rex::input::X_INPUT_STATE st = {};
    if (!g_input || !g_input->HeldState(0, &st)) return 0;
    uint16_t b = st.gamepad.buttons;
    constexpr int kFar = 16000;
    if (st.gamepad.thumb_ly > kFar) b |= 0x0001;
    if (st.gamepad.thumb_ly < -kFar) b |= 0x0002;
    if (st.gamepad.thumb_lx < -kFar) b |= 0x0004;
    if (st.gamepad.thumb_lx > kFar) b |= 0x0008;
    return b;
  }
  uint16_t was_ = 0;
  int64_t repeat_ = 0, typed_ = 0, calm_ = 0;
  float ox_ = 0, oy_ = 0, s_ = 1, mx_ = 0, my_ = 0;
  bool click_ = false, done_ = false, typing_ = false;
};

// On its row in the menu: the ten, one at a time.
class TimesPanel final : public svr2011::MenuPanel {
 public:
  bool For(uint32_t label) override { return label == kAnywhereLabel || label == kAnywhereOtherLabel ? other_ = label == kAnywhereOtherLabel, true : false; }
  int Lines() override { return 1; }
  std::string Name(int) override { return "BEST TIMES"; }
  std::string Value(int) override {
    std::lock_guard<std::mutex> lock(g_best_lock);
    TenBest& ten = other_ ? g_other_ten : g_ten;
    ReadTimes(ten);
    const auto& g_times = ten.times;
    if (g_times.empty()) return "NONE YET";
    const size_t i = size_t(at_) % g_times.size();
    const Best& b = g_times[i];
    return fmt::format("{}.  {}  {}{}", i + 1, Clock(b.updates), b.who, b.name.empty() ? "" : "  " + b.name);
  }
  void Step(int, int by) override { at_ = (at_ + by + int(kBest)) % int(kBest); }
  void Gone() override { at_ = 0; }

 private:
  int at_ = 0;
  bool other_ = false;  // (the other course's row)
};

class Panel final : public rex::ui::ImGuiDialog {
 public:
  explicit Panel(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (g_other) g_other->DrawEnd(io.DisplaySize.x, io.DisplaySize.y);
    if (NowMs() - g_seen_ms.load() > 500 || !MatchHudVisible()) return;
    const uint32_t s = g_time.load() / 60;
    DrawHudPanel(io.DisplaySize.x, io.DisplaySize.y, "SLOBBER KNOCKER: ANYWHERE", fmt::format("{}:{:02}", s / 60, s % 60));
  }
};
}  // namespace

void InstallAnywhere(rex::ui::ImGuiDrawer* drawer, rex::input::InputSystem* input, const std::filesystem::path& saves) {
  g_input = input;
  g_ten.file = saves / ".info" / "anywhere_times.txt", g_ten.banner = "ALL 24 BEATEN";
  g_other_ten.file = saves / ".info" / "sym_anywhere_times.txt";
  new Panel(drawer);
  new AfterPages(drawer);
  new TimesPanel;
}
void AnywhereShowAfter(uint8_t* base, bool won, uint32_t updates, uint32_t player) {
  if (g_other) g_other_ten.banner = g_other->Banner();
  ShowAfter(base, won, updates, player, g_other_ten);
}
bool AnywhereHoldsInput() { return g_after_holds; }
int AnywhereWeapon() {
  if (AnywhereOther* o = OtherOn()) return o->Weapon();
  return g_on && g_course.kept ? g_course.weapon : -1;
}

bool AnywhereAvailable() { return Table().good; }
int AnywhereFirstRow() { return Table().good ? Table().stop[0].row : -1; }
void AnywhereWanted(bool wanted) {
  g_wanted = wanted && Table().good;
  if (g_wanted) REXLOG_INFO("anywhere: chosen");
}
void AnywhereOtherIs(AnywhereOther* other) { g_other = other; }
AnywhereOther* AnywhereOtherCourse() { return g_other; }
bool AnywhereOwn() { return g_on; }
bool AnywhereMatch() { return g_on || OtherOn(); }
bool AnywhereLeaving() {
  if (AnywhereOther* o = OtherOn()) return o->Leaving();
  return g_on && g_course.leaving;
}

bool AnywhereStart(int i, float* x, float* y, float* z, float* facing) {
  if (AnywhereOther* o = OtherOn()) return o->Start(i, x, y, z, facing);
  if (!g_on || i < 0 || i >= kPeople) return false;
  const Stop& s = Table().stop[g_course.stage];
  float px = s.x, py = s.y, pz = s.z, yaw = s.yaw;
  if (!s.gate) {
    const auto& at = BackstageRows()[size_t(s.row)].starts[0];
    px = at.x, py = at.y, pz = at.z, yaw = at.facing * kPi / 180.0f;
  }
  if (i > 1) {
    const Place& p = s.at[i - 1];
    return *x = p.x, *y = p.y, *z = p.z, *facing = p.yaw, true;
  }
  if (i == 1) px += kBefore * FacingX(yaw), pz += kBefore * FacingZ(yaw), yaw += kPi;
  *x = px, *y = py, *z = pz, *facing = std::remainder(yaw * 180.0f / kPi, 360.0f);
  return true;
}

bool AnywhereUnseen(const uint8_t* base, uint32_t man) {
  if (AnywhereOther* o = OtherOn()) return o->Unseen(base, man);
  const int i = Which(base, man);
  return i > 0 && g_now.man[i] == Man::Waits;
}
// The match's box goes along with whoever stands past its edge, and takes everybody else with it (sub_821E5408: the clamp also moves the box's
// middle, sub_8224EE38 / EE70 [C]; seen: the player 1000 units outside room 35). Not with one who waits far off. parts: a man's components.
bool AnywhereNotBoxed(PPCContext& ctx, uint8_t* base, uint32_t parts) {
  if (AnywhereOther* o = OtherOn()) return o->NotBoxed(ctx, base, parts);
  if (!g_on || !g_now.ready || !parts) return false;
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u32 - 0x100;
  c.r3.u64 = parts, c.r4.u64 = 0x43484152;  // ('CHAR')
  sub_8269DFB0(c, base);
  return c.r3.u32 && AnywhereUnseen(base, Rd32(base + c.r3.u32 + 24));
}
bool AnywhereBeaten(const uint8_t* base, uint32_t man) {
  if (AnywhereOther* o = OtherOn()) return o->Beaten(base, man);
  const int i = Which(base, man);
  return i > 0 && g_now.man[i] == Man::Beaten;
}
bool AnywhereHolds(const uint8_t* base, uint32_t man) {
  if (AnywhereOther* o = OtherOn()) return o->Holds(base, man);
  const int i = Which(base, man);
  return i > 0 && g_now.man[i] != Man::Up;
}

// A fall that isn't the last: he is out, and lies; the match goes on. The player's own, and man 4's in the last room, are the judge's.
void AnywhereBeforeJudge(uint8_t* base) {
  if (AnywhereOther* o = OtherOn()) return o->BeforeJudge(base);
  if (!g_on || !g_now.ready || g_course.leaving || Rd32(base + kLive + 288)) return;
  for (int i = 1; i < kPeople; ++i) {
    const uint32_t f = g_now.who[i];
    if (Rd32(base + kChars + 4 * uint32_t(i)) != f || !base[f + kLost]) continue;
    const int how = base[f + kLost], by = base[f + kBeatenBy];
    if (g_now.man[i] == Man::Beaten || g_now.man[i] == Man::Waits) {
      base[f + kLost] = 0;  // (somebody covers one who is out)
      continue;
    }
    g_now.man[i] = Man::Beaten, g_now.since[i] = Rd32(base + kMatchFrames);
    Say(fmt::format("man {} of room {} is beaten ({}, by {}) at match frame {}", i, Table().stop[g_course.stage].room, how, by, g_now.since[i]));
    if (i == kMen && g_course.stage + 1 == kRooms) {
      g_time = Time(base);
      if (!std::exchange(g_now.over, true)) ShowAfter(base, true, g_time, g_course.player, g_ten);
      Say(fmt::format("WON: all 24 beaten in {} updates ({}:{:02})", g_time.load(), g_time / 3600, g_time / 60 % 60));
      continue;
    }
    base[f + kState] = 4, base[f + kLost] = 0;
    if (i < kMen) g_now.up = i + 1;
    else g_now.open = true, Say("all four are beaten: the way on is open");
  }
}

void AnywhereHide(uint8_t* base) {
  if (AnywhereOther* o = OtherOn()) return o->Hide(base);
  if (!g_on) return;
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (frame < g_now.frame && !g_course.leaving) g_now = {};  // (the same room from its start)
  g_now.frame = frame;
  if (!g_now.ready) {
    for (int i = 0; i < kPeople; ++i) {
      const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i));
      if (!f || !Rd32(base + f + 304)) return;
      g_now.who[i] = f;
    }
    g_now.ready = true;
    for (int i = 2; i < kPeople; ++i) base[g_now.who[i] + kState] = 1, Wr32(base + g_now.who[i] + kRole, 3);
    g_now.man[1] = Man::Comes;
    // (the box from the room's own middle, wherever it went while they were put in their places)
    if (const auto& row = BackstageRows()[size_t(Table().stop[g_course.stage].row)]; row.has_box) SetFightBox(base, row.box[0], row.box[1], row.box[2], row.box[3]);
  }
  for (int i = 1; i < kPeople; ++i) {
    const uint32_t f = g_now.who[i];
    if (Rd32(base + kChars + 4 * uint32_t(i)) != f) continue;
    if (g_now.man[i] == Man::Waits) {  // (and far off, so that nobody runs into him or aims at him)
      Wr32(base + f + kShown, 0);
      const Place& p = Table().stop[g_course.stage].at[i - 1];
      PlaceBody(base, f, p.x + 1500.0f, p.y, p.z + 100.0f * float(i), 0);
    }
    if (g_now.man[i] == Man::Beaten) WrF(base + f + kDown, 800.0f);  // (he stays down [C])
  }
}

// (act 340 is no fall: he staggered and stood again every two seconds [L m36, the Fold's run]. A blow that knocks out: 360, x 0 to 3 [C re_play_rules.md])
void AnywhereFalls(PPCContext& ctx, uint8_t* base, uint32_t man, bool again) {
  if (again || !React(ctx, base, man, 360, uint32_t(RoomRand()) & 3, 0).act) TestJumpAct(ctx, base, man, 443);
}

// HCTP's are always beaten lying, and none gets up again [C]. One who is on his feet here, nobody having him: he falls. After the decision too: the
// last man of the course can give up in a standing hold.
void FallsBeaten(PPCContext& ctx, uint8_t* base) {
  for (int i = 1; i < kPeople; ++i) {
    const uint32_t f = g_now.who[i];
    if (g_now.man[i] != Man::Beaten || Rd32(base + kChars + 4 * uint32_t(i)) != f || g_now.ticks < g_now.falls[i]) continue;
    if (Rd32(base + f + 96) || HasRide(f) || !OnFeet(ReadState(base, f).pose)) continue;
    AnywhereFalls(ctx, base, f, g_now.falls[i] != 0);
    Say(fmt::format("man {} was beaten on his feet: he falls (act {})", i, Rd32(base + f + 212) & 0x7FFF));
    g_now.falls[i] = g_now.ticks + 120;
  }
}

// OFF until its row has passed: SVR2011_TEST_HCTP_KO=1 on, 2 every special move that is no hold knocks out (0: only the log says what would be).
void AnywhereKnockOut(const uint8_t* base, uint32_t man, uint32_t by, const std::string& what, bool drawn) {
  static const int mode = [] { const char* v = std::getenv("SVR2011_TEST_HCTP_KO"); return v ? std::atoi(v) : 0; }();
  if (!g_on || !g_now.ready || g_course.leaving || man == by || Rd32(base + kLive + 288)) return;
  int i = -1, k = -1;
  for (int n = 0; n < kPeople; ++n) {
    if (g_now.who[n] == man) i = n;
    if (g_now.who[n] == by) k = n;
  }
  if (i < 0 || k < 0 || base[by + kLost]) return;
  const bool out = mode == 2 || (mode == 1 && drawn);
  Say(fmt::format("knock-out: person {} by person {}'s special move ({}; {} each part): {}{}", i, k, what, HealthText(base, man), drawn ? "drawn" : "not drawn",
                  out ? ", he is out" : drawn ? ", switched off" : ""));
  if (out) g_now.ko[i] = k + 1;
}

void AnywhereUpdate(PPCContext& ctx, uint8_t* base) {
  if (AnywhereOther* o = OtherOn()) return g_time = o->Updates(), g_seen_ms = NowMs(), o->Update(ctx, base);
  if (!g_on || !g_now.ready || g_course.leaving || !Cur().steps) return;
  g_time = Time(base), g_seen_ms = NowMs(), ++g_now.ticks;
  if (Rd32(base + kLive + 288)) {  // (decided)
    FallsBeaten(ctx, base);
    if (base[g_now.who[0] + kLost] && !std::exchange(g_now.over, true)) ShowAfter(base, false, g_time, g_course.player, g_ten);
    return FixedShotOver();
  }
  // (60 minutes for the whole course, fixed: rule 0x3C byte 8 = 0xBC, CRef::Action 0x1f8d44; the clock isn't set back at a gate [C]. HCTP writes no
  // winner then; here the player has lost, and the table comes alone. Test aid SVR2011_TEST_ANYWHERE_LIMIT=<updates>)
  static const uint32_t limit = [] { const char* v = std::getenv("SVR2011_TEST_ANYWHERE_LIMIT"); return v && std::atoi(v) > 0 ? uint32_t(std::atoi(v)) : 60u * 3600u; }();
  if (const uint32_t me = g_now.who[0]; g_time >= limit && !base[me + kLost]) {
    base[me + kLost] = 1, base[me + kBeatenBy] = uint8_t(g_now.up);
    Say(fmt::format("the time is up after {} updates: lost", g_time.load()));
  }
  for (int i = 0; i < kPeople; ++i) {
    const uint32_t f = g_now.who[i];
    if (!g_now.ko[i] || Rd32(base + f + 96)) continue;
    const int by = std::exchange(g_now.ko[i], 0) - 1;
    if (Rd32(base + kChars + 4 * uint32_t(i)) != f || base[f + kLost] || (i && g_now.man[i] != Man::Up)) continue;
    base[f + kLost] = 1, base[f + kBeatenBy] = uint8_t(by);
    if (OnFeet(ReadState(base, f).pose) && !HasRide(f)) AnywhereFalls(ctx, base, f, false), g_now.falls[i] = g_now.ticks + 120;
    Say(fmt::format("knock-out: person {} is out, by person {} (act {})", i, by, Rd32(base + f + 212) & 0x7FFF));
  }
  if (!g_now.begun) {
    g_now.begun = true, g_now.since[1] = g_now.frame;
    Begin(ctx, base);
  }
  const int up = g_now.up;
  if (g_now.man[up] == Man::Waits && up > 1 && g_now.frame - g_now.since[up - 1] >= kNextIn && !DoorSceneActive()) Comes(ctx, base, up);
  if (g_now.man[up] == Man::Comes && g_now.frame - g_now.since[up] >= kNoPad) {
    // (in his stance now, whatever he is in, a down too [C]: not while the other man has him, that pair must end)
    if (up > 1 && !Rd32(base + g_now.who[up] + 96)) Stand(ctx, base, g_now.who[up], true, "he has come in");
    g_now.man[up] = Man::Up, g_now.since[up] = g_now.frame;
  }
  FallsBeaten(ctx, base);
  Shot(base);
  Count(base);
  if (g_now.frame % 300 == 0) Say(fmt::format("match frame {}: {}", g_now.frame, Places(ctx, base)));
  if (const int n = TestBeat(); n > 0 && g_now.man[up] == Man::Up && g_now.frame - g_now.since[up] >= uint32_t(n) && !Rd32(base + g_now.who[up] + 96)) {
    const uint32_t f = g_now.who[up];
    base[f + kLost] = 1, base[f + kBeatenBy] = 0;
    Say(fmt::format("test - man {} is beaten", up));
  }
}

bool AnywhereGate(int door) {
  if (AnywhereOther* o = OtherOn()) return o->Gate(door);
  return !g_on || (g_now.open && door == Table().stop[g_course.stage].out);
}
int AnywhereNextRoom() {
  if (AnywhereOther* o = OtherOn()) return o->NextRoom();
  return g_on && g_course.stage + 1 < kRooms ? Table().stop[g_course.stage + 1].room : 0;
}
bool AnywhereTestGo() {
  if (AnywhereOther* o = OtherOn()) return o->TestGo();
  return g_on && TestBeat() > 0 && g_now.open && !std::exchange(g_now.sent, true);
}

bool AnywhereThrough(uint8_t* base) {
  if (AnywhereOther* o = OtherOn()) return o->Through(base);
  if (!g_on || g_course.stage + 1 >= kRooms) return false;
  if (g_course.leaving) return true;
  const uint32_t me = g_now.who[0];
  g_course.leaving = g_course.kept = true;
  g_course.updates = Time(base);
  if (const uint32_t s = Stats(base, me))
    for (uint32_t k = 0; k < 4; ++k) g_course.health[k] = Health(base, s + 56 + 2 * k);
  g_course.meter = MeterTake(base, me);
  constexpr uint32_t kWeaponTable = 72;
  const uint32_t slot = Rd32(base + me + 1828), w = slot < kWeaponTable ? Rd32(base + kWeaponObjects + 4 * slot) : 0;
  g_course.weapon = w ? int(Rd32(base + w + 80)) : -1;
  Say(fmt::format("through the gate of room {} after {} updates: he takes along {}, {} specials in stock, weapon {}; {} MB of memory free", Table().stop[g_course.stage].room,
                  g_course.updates, HealthText(base, me), g_course.meter.stock, g_course.weapon, ConsoleMemoryFree()));
  svr2011::NoteStageHeap("anywhere: a gate");
  return true;
}

}  // namespace svr2011::hctp

// -- The game's own way from one match to the next ---------------------------------------------------------------------------------------------
// sub_82575250(): "load the match that is set up", from the menus.
REX_EXTERN(__imp__sub_82575250);
REX_HOOK_RAW(sub_82575250) {
  using namespace svr2011::hctp;
  ArenaMatchLoads(base);  // (a course is no match of its: it asks AnywhereMatch)
  if (g_other && g_other->Load(ctx, base)) {
    g_on = false;
    __imp__sub_82575250(ctx, base);
    return;
  }
  const bool ours = g_wanted && !Rd32(base + kStory) && !svr2011::P2POnlineMode() && svr2011::g_active_row == AnywhereFirstRow() && Rd32(base + kLive + 64) == 78;
  g_on = false;
  if (ours && StartCourse(base)) {
    g_on = true;
    if (!SetUpRoom(ctx, base)) {
      g_on = false;
      REXLOG_WARN("anywhere: the first room could not be set up");
    }
  }
  __imp__sub_82575250(ctx, base);
}

// sub_8224F7B0(box): each update the box's middle goes towards the half between the smallest and the largest place of all nine men (sub_8224F338 x,
// sub_8224F4C8 z [C]): with three who wait 1500 units off it ran out of the room, and the player with it. A man of role 1 doesn't count [C]: so be it
// with those who wait, for the time of this call.
REX_EXTERN(__imp__sub_8224F7B0);
REX_HOOK_RAW(sub_8224F7B0) {
  using namespace svr2011::hctp;
  uint32_t man[kPeople] = {}, role[kPeople] = {};
  if (g_on && g_now.ready)
    for (int i = 1; i < kPeople; ++i) {
      const uint32_t f = g_now.who[i];
      if (g_now.man[i] != Man::Waits || Rd32(base + kChars + 4 * uint32_t(i)) != f) continue;
      man[i] = f, role[i] = Rd32(base + f + kRole);
      Wr32(base + f + kRole, 1);
    }
  __imp__sub_8224F7B0(ctx, base);
  for (int i = 1; i < kPeople; ++i)
    if (man[i]) Wr32(base + man[i] + kRole, role[i]);
}

namespace svr2011::hctp {
namespace {
void ToPhase(PPCContext& ctx, uint8_t* base, uint32_t flow, uint32_t id) {
  ctx.r3.u64 = flow, ctx.r4.u64 = id;
  if (Rd32(base + flow) == kFlowMenus) sub_822FF260(ctx, base);
  else sub_82320D40(ctx, base);
}
// Down with the scene as the game's own QUIT does it [C]: sub_82322628 (the match has no winner: 13; a fade; 0x82E3BCC0 = 2; it also writes two
// words of the phase it is called for, here scratch), then phase 15 (sounds, crowd, people), which then goes to 18 and to the end, past the results
// and their menu. Phase 13 is no way down: it starts the match again in the scene there is (seen: 13, 9, 10, 11).
void DownAsQuit(PPCContext& ctx, uint8_t* base, uint32_t flow) {
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32;
  ctx.r1.u64 = sp - 0x200;
  ctx.r3.u64 = sp - 0x100;
  sub_82322628(ctx, base);
  ToPhase(ctx, base, flow, kPhaseEnd);
  ctx = saved;
}
}  // namespace
void AnywhereDown(PPCContext& ctx, uint8_t* base, uint32_t flow) { DownAsQuit(ctx, base, flow); }
}  // namespace svr2011::hctp

// sub_82320DD0(a flow): its update. After it, not in it: the phase that runs is deleted by the change.
// (superstar_mods.cpp has its hook and calls this at the end of it)
void svr2011::hctp::AnywhereFlow(PPCContext& ctx, uint8_t* base, uint32_t flow) {
  if (AnywhereOther* o = OtherOn()) return o->Flow(ctx, base, flow);
  if (!g_on) return ArenaFlow(ctx, base, flow);
  if (!flow) return;
  const uint32_t kind = Rd32(base + flow);
  {  // (the log: each flow there is, and the phases it goes through)
    static std::map<uint32_t, std::pair<uint32_t, uint32_t>> seen;
    static uint32_t since = 0;
    const uint32_t p = Rd32(base + flow + 4), n = p ? Rd32(base + p + 4) : 0;
    const std::pair<uint32_t, uint32_t> now{kind, n};
    if (seen.size() > 16) seen.clear();
    if (std::exchange(seen[flow], now) != now) Say(fmt::format("flow {:08X} ({:08X}) is in phase {} (room {} of {}, {} MB of memory free)", flow, kind, n, g_course.stage + 1, kRooms, ConsoleMemoryFree())), since = 0;
    else if (g_course.leaving && ++since % 600 == 0) Say(fmt::format("on the way to the next room: flow {:08X} ({:08X}) still in phase {}", flow, kind, n));
  }
  if (!g_course.leaving) {
    if (const uint32_t card = Rd32(base + kCard)) g_course.counted = Rd32(base + card + 20);
    return;
  }
  if (kind != kFlowMenus && kind != kFlowOther) {
    static uint32_t told = 0;
    if (std::exchange(told, kind) != kind) Say(fmt::format("a flow of another kind ({:08X}) is left alone", kind));
    return;
  }
  const uint32_t phase = Rd32(base + flow + 4), id = phase ? Rd32(base + phase + 4) : 0;
  if (!phase || g_course.down) return;
  // The way down is QUIT's (seen, all six rooms): no results, and nothing is booked for a room [C sub_825B5A98: it stops at result 13].
  // Test aid SVR2011_TEST_ANYWHERE_WAY=<a digit for each gate, the last one for all that follow>: 1 - this; 2 - the room is won as the last one is, and
  // the game's own results take the scene down (A to go on; the Universe books every room); 3 - straight to the results' phase (17, then 18).
  // (RESTART can't be one: it keeps the stage [C 0x82329620].)
  static const std::string ways = [] { const char* v = std::getenv("SVR2011_TEST_ANYWHERE_WAY"); return std::string(v && *v ? v : "1"); }();
  const char way = g_course.again ? '1' : ways[std::min(size_t(g_course.stage), ways.size() - 1)];
  g_course.down = true;
  Say(fmt::format("the scene goes down (flow {:08X}, from phase {}, {})", kind, id, way == '1' ? "as QUIT does" : way == '3' ? "straight to 17" : "by way of the results"));
  if (way == '1') return DownAsQuit(ctx, base, flow);
  if (way == '3') {
    const PPCContext saved = ctx;
    ToPhase(ctx, base, flow, kPhaseResults);
    ctx = saved;
    return;
  }
  const uint32_t f = g_now.who[kMen];
  base[f + kState] = 0, base[f + kLost] = 1, base[f + kBeatenBy] = 0;
}

// sub_822FF280(flow): both flows' own "start again", phase 2. A course begins at its first room, on another stage: down with this one.
REX_EXTERN(__imp__sub_822FF280);
REX_HOOK_RAW(sub_822FF280) {
  using namespace svr2011::hctp;
  if (AnywhereOther* o = OtherOn()) return o->Again(ctx, base);
  if (!g_on) {
    if (!ArenaAgain(ctx, base, ctx.r3.u32)) __imp__sub_822FF280(ctx, base);
    return;
  }
  g_course.again = g_course.leaving = g_course.down = true;
  Say("restart: the course from its first room");
  DownAsQuit(ctx, base, ctx.r3.u32);
}

// sub_822F8078(flow, id): makes a phase of the other flow. 30, the same stage again (RESTART MATCH): a course begins at its first room, on another stage.
// This comes after the last phase (18): no phase at all is the end of the scene.
REX_EXTERN(__imp__sub_822F8078);
REX_HOOK_RAW(sub_822F8078) {
  using namespace svr2011::hctp;
  if (AnywhereOther* o = OtherOn()) {
    o->Phase(ctx, base);
    __imp__sub_822F8078(ctx, base);
    return;
  }
  if (g_on && ctx.r4.u32 == kPhaseRestart) {
    g_course.again = g_course.leaving = g_course.down = true;
    ctx.r4.u64 = 0;
    Say("restart: the course from its first room");
  } else if (ctx.r4.u32 == kPhaseRestart && ArenaAgain(ctx, base, 0)) {
    ctx.r4.u64 = 0;
  }
  __imp__sub_822F8078(ctx, base);
}

// sub_82165290(the scene that has gone) -> what comes next (sub_821653C0 [C]): 1 nothing at all, 2 the match again, 4 the menus.
REX_EXTERN(__imp__sub_82165290);
namespace svr2011 { bool ExhibScenesWayBack(); void ExhibScenesAnswer(PPCContext& ctx, uint8_t* base); bool ExhibScenesFreshHolder(PPCContext& ctx, uint8_t* base);
                    void ExhibScenesAfterMatch(PPCContext& ctx, uint8_t* base); }
REX_HOOK_RAW(sub_82165290) {
  if (svr2011::ExhibScenesWayBack()) {  // (exhib_scenes.cpp: after an exhibition scene of ours, 2 once - the match)
    __imp__sub_82165290(ctx, base);
    return svr2011::ExhibScenesAnswer(ctx, base);
  }
  using namespace svr2011::hctp;
  if (AnywhereOther* o = OtherOn()) {
    __imp__sub_82165290(ctx, base);
    return o->Next(ctx, base);
  }
  __imp__sub_82165290(ctx, base);
  if (!g_on) {
    ArenaNext(ctx, base);
    return svr2011::ExhibScenesAfterMatch(ctx, base);  // (exhib_scenes.cpp: a scene planned for after this match, in the place of the menus)
  }
  constexpr uint32_t kAnotherMatch = 2;
  Say(fmt::format("the scene is gone, next: {}{}; {} MB of memory free", ctx.r3.u32, g_course.leaving ? ", ours: 2, the next room" : "", svr2011::ConsoleMemoryFree()));
  svr2011::NoteStageHeap("anywhere: the scene is gone");
  if (g_course.leaving) ctx.r3.u64 = kAnotherMatch;
  else if (ctx.r3.u32 == 1) return;        // (the winner's scene, then this again)
  else if (ctx.r3.u32 != kAnotherMatch) g_on = false;  // (to the menus)
  else g_course.again = true;              // (REMATCH)
}

// sub_82197C98(): the same match again: it puts the people back as they were at the last start, and loads. A room has others: they are kept anew and loaded
// by sub_82197C40, what the menus' own start (sub_82575250) runs once its screen is shut [C].
REX_EXTERN(__imp__sub_82197C98);
namespace svr2011 { void ExhibScenesRestart(); }  // (exhib_scenes.cpp: a line if a scene of ours is on - nothing changed)
REX_HOOK_RAW(sub_82197C98) {
  if (svr2011::ExhibScenesFreshHolder(ctx, base)) return;  // (exhib_scenes.cpp: the way back after its scene - a fresh match holder, no restart)
  svr2011::ExhibScenesRestart();
  using namespace svr2011::hctp;
  if (AnywhereOther* o = OtherOn()) {
    if (!o->Restart(ctx, base)) __imp__sub_82197C98(ctx, base);
    return;
  }
  if (!g_on) {
    if (!ArenaRestart(ctx, base)) __imp__sub_82197C98(ctx, base);
    return;
  }
  Say(fmt::format("the match again (sub_82197C98): in, after room {} of {}{}; {} MB of memory free", g_course.stage + 1, kRooms, g_course.again ? ", from the first" : "",
                  svr2011::ConsoleMemoryFree()));
  // (the course is one match: only its last room counts. QUIT's way books nothing [C sub_825B5A98: result 13], but the count goes up, and a
  // recording is left without its end; a test keeps that one)
  if (g_course.leaving) {
    if (const uint32_t card = Rd32(base + kCard)) Wr32(base + card + 20, g_course.counted);
    if (!TestBeat()) svr2011::MatchRecordDrop();
  }
  if (g_course.again) {
    const Course was = g_course;
    g_course = {};
    g_course.player = was.player, g_course.attire = was.attire, g_course.pad = was.pad;
    std::memcpy(g_course.men, was.men, sizeof was.men);
  } else {
    ++g_course.stage;
  }
  g_course.leaving = g_course.again = g_course.down = false;
  if (!SetUpRoom(ctx, base)) {
    g_on = false;
    REXLOG_WARN("anywhere: the next room could not be set up");
    __imp__sub_82197C98(ctx, base);
    return;
  }
  base[kLive + 282] = base[kLive + 283] = 0;  // (again, the winner's scene: nothing chosen yet; the set-up leaves these two alone)
  sub_82197C40(ctx, base);
  Say(fmt::format("the match again: out, room {} of {} is loading; {} MB of memory free", g_course.stage + 1, kRooms, svr2011::ConsoleMemoryFree()));
}
