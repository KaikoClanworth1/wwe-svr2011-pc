// SYM's Slobber Knocker ANYWHERE (rule 60; re_sym_world.md 3.4, scope_match_types.md 3): one man against pairs along a road of five rooms, two at once and one
// alone in the last. A gate opens when the room's men are beaten, and only onward. Won with the last man, lost with the player's own fall; ten minutes in all.
//
// How it is made is HCTP's (hctp/slobber_anywhere.cpp, whose header has the reasons): each room is a match of its own, loaded under the gate's black, and what the
// player has goes along: health, special meter and stock, not the weapon in his hand (SetAny 0x13f0b0 deletes them all [C]). That file has the hooks of the game
// and asks this one first while SYM's course is on (AnywhereOther). What differs is here: both men stand in the room from its start, so nobody waits unseen; the
// pairs, the road and the clock.
//
// Who, where and by which gates: slobber.txt beside the hctp.txt the row that starts in Parking uses, from the maker's disc. Without it, or with
// SVR2011_TEST_SYM_ANYWHERE=0, there is no such match. (On for players since 31 Dec 2026: played to its end twice on fc68553f, the men beaten by the aid below.)
// Test aids: SVR2011_TEST_SYM_ANYWHERE_BEAT=<n>: every n updates one of the room's men is beaten, and the player is sent through each gate as soon as it opens.
// SVR2011_TEST_SYM_ANYWHERE_KO=1: the first special move that hits a man knocks him out, whatever the chance.
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include "backstage_access.h"
#include "backstage_rows.h"
#include "big_roster.h"
#include "generated/default/svr2011_init.h"
#include "hctp/slobber_anywhere.h"
#include "match_record.h"
#include "p2p.h"
#include "ring_rules.h"
#include "sym/sym.h"
#include "util.h"

namespace svr2011::sym {
namespace {
constexpr uint32_t kSetup = 0x82EDEB48, kGame = 0x82E3DDFC, kLive = 0x82E3DE00, kStory = 0x82E3C1F4;
constexpr uint32_t kSlots = 432, kDifficulty = kLive + 10342, kDecided = kLive + 288;
constexpr uint32_t kRule = 0x70;  // (as HCTP's: the rooms' rule for more than two)
constexpr uint32_t kFlowMenus = 0x82008E28, kFlowOther = 0x82008BC8, kPhaseRestart = 30, kPhaseEnd = 15;
constexpr uint32_t kState = 446, kLost = 447, kBeatenBy = 448, kDown = 1760, kStats = 2572;
constexpr uint32_t kCard = 0x82EC4B50;
constexpr int kRooms = 5, kPair = 2;
constexpr uint32_t kTimeUp = 10 * 60 * 60;  // (ten minutes, over all rooms)

uint32_t Rd16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
void Tell(const std::string& s) {
  REXLOG_INFO("sym anywhere: {}", s);
  UpdateLogNote("sym anywhere: " + s);
}

// -- What the package says
struct Place {
  float x = 0, y = 0, z = 0, yaw = 0;
  bool there = false;
};
struct Stop {
  int room = 0, row = -1, out = 0, in = 0;
  int who[kPair] = {-1, -1}, other = -1;  // (SYM's numbers; other: the last room's man may be this one)
  Place at[kPair], player;                // (the player's in the first room: "start", or its row's own)
  int Men() const { return who[1] < 0 ? 1 : 2; }
};
struct Road {
  bool read = false, good = false;
  Stop stop[kRooms];
  std::vector<AnywhereTime> best;  // (the ten times it starts with)
  int instead[kPair] = {-1, -1};  // (for a pair the player belongs to)
};

// The men of the first best times, by SYM's numbers [C 0x39dc50].
constexpr struct {
  int number;
  const char* name;
} kBestMen[] = {{0, "THE ROCK"}, {1, "STEVE AUSTIN"}, {2, "TRIPLE H"}, {3, "UNDERTAKER"}, {5, "KURT ANGLE"},
                {6, "CHRIS JERICHO"}, {8, "BOOKER T"}, {9, "CHRIS BENOIT"}, {26, "BIG SHOW"}, {32, "HOLLYWOOD HULK HOGAN"}};

// Where the player stands who comes in by gate `id`: in the middle, 12 before it, and not where its line has the spots of other matches [C 0x13faec].
constexpr float kBefore = 12;
bool ReadGate(const std::string& dir, int id, Place* p) {
  std::ifstream in(BackstageDataDir(dir) / "hctp.txt");  // (a light row's rooms lie in another's folder: world=)
  for (std::string line; std::getline(in, line);) {
    if (line.rfind("door ", 0) != 0) continue;
    std::istringstream ls(line);
    std::string what, spots;
    int door = 0, to = 0;
    float x = 0, z = 0, oyaw = 0;
    uint32_t act = 0;
    if (!(ls >> what >> door >> to >> x >> p->y >> z >> act >> oyaw >> spots >> p->yaw) || door != id) continue;
    p->x = x + kBefore * FacingX(p->yaw), p->z = z + kBefore * FacingZ(p->yaw);
    return p->there = true;
  }
  return false;
}
// The row that starts in this room and has the gate (a room's single row has none).
int RowOf(int room, int gate) {
  const auto& rows = BackstageRows();
  Place p;
  for (size_t i = 0; i < rows.size(); ++i)
    if (rows[i].hctp == room && !rows[i].starts.empty() && ReadGate(rows[i].dir, gate, &p)) return int(i);
  return -1;
}

const Road& TheRoad() {
  static Road r;
  static std::mutex m;
  std::lock_guard<std::mutex> lock(m);
  if (r.read || BackstageRows().empty()) return r;
  r.read = true;
  if (svr2011::Env("SVR2011_TEST_SYM_ANYWHERE") == "0") return r;
  std::ifstream in;
  for (const auto& row : BackstageRows())
    if (row.hctp == 126 && !in.is_open()) {
      in.clear();
      in.open(BackstageDataDir(row.dir) / "slobber.txt");
    }
  if (!in.is_open()) {
    REXLOG_INFO("sym anywhere: not offered - no slobber.txt beside a row of room 126");
    return r;
  }
  const auto of = [&](int room) -> Stop* {
    for (Stop& s : r.stop)
      if (s.room == room) return &s;
    return nullptr;
  };
  for (std::string line; std::getline(in, line);) {
    std::istringstream ls(line);
    std::string what;
    int room = 0, n = 0;
    ls >> what;
    if (what == "course") {
      for (Stop& s : r.stop) ls >> s.room;
    } else if (what == "best" && ls >> n) {
      int man = 0, minutes = 0, seconds = 0;
      std::string initials;
      if (!(ls >> man >> minutes >> seconds >> initials)) continue;
      const auto who = std::find_if(std::begin(kBestMen), std::end(kBestMen), [&](const auto& b) { return b.number == man; });
      r.best.push_back({uint32_t(minutes * 60 + seconds) * 60, initials == "-" ? "" : initials, who != std::end(kBestMen) ? who->name : ""});
    } else if (what == "instead" && ls >> n && n >= 1 && n <= kPair) {
      ls >> r.instead[n - 1];
    } else if (what == "start" && ls >> room) {  // (the player's in the first room; none: its row's own)
      if (Stop* s = of(room); s && ls >> s->player.x >> s->player.y >> s->player.z >> s->player.yaw) s->player.yaw *= kPi / 180.0f, s->player.there = true;
    } else if (Stop* s = what == "way" || what == "man" || what == "or" || what == "place" ? (ls >> room, of(room)) : nullptr) {
      if (what == "way") ls >> s->out >> s->in;
      else if (!(ls >> n) || n < 1 || n > kPair) continue;
      else if (what == "man") ls >> s->who[n - 1];
      else if (what == "or") ls >> s->other;
      else if (Place& p = s->at[n - 1]; ls >> p.x >> p.y >> p.z >> p.yaw) p.there = true;
    }
  }
  std::string bad;
  for (int i = 0; i < kRooms; ++i) {
    Stop& s = r.stop[i];
    if (i + 1 < kRooms && !s.out) bad += fmt::format(" room {}: its way out is missing;", s.room);
    if (i && !s.in) bad += fmt::format(" room {}: its way in is missing;", s.room);
    if ((s.row = RowOf(s.room, i ? s.in : s.out)) < 0) bad += fmt::format(" room {}: no row that starts there with its gates;", s.room);
    else if (i) ReadGate(BackstageRows()[size_t(s.row)].dir, s.in, &s.player);
    if (s.who[0] < 0 || (i + 1 < kRooms && s.who[1] < 0)) bad += fmt::format(" room {}: a man is missing;", s.room);
    for (int k = 0; k < s.Men(); ++k)
      if (!s.at[k].there) bad += fmt::format(" room {}: place {} is missing;", s.room, k + 1);
  }
  r.good = bad.empty();
  if (r.good) REXLOG_INFO("sym anywhere: the road is there: {} {} {} {} {}", r.stop[0].room, r.stop[1].room, r.stop[2].room, r.stop[3].room, r.stop[4].room);
  else REXLOG_WARN("sym anywhere: not offered -{}", bad);
  return r;
}

// -- Who they are. SYM's own slip is not carried over (Main, 29 Dec): the table's line for the VIP Room holds 30 and 70, which are never used there, but
// MakeAnySlobberChar 0x13e370 still asks them, so a player who is SYM's number 3 or 7 meets Bubba Ray alone and not Flair or McMahon.
// SYM's numbers and the names 2011's roster, or an installed superstar, may have for them
constexpr struct {
  int number;
  const char* names;
} kNames[] = {{12, "MATTHARDY"}, {13, "JEFFHARDY"}, {15, "BUBBARAYDUDLEY BUBBARAY BUBBADUDLEY BULLYRAY"}, {16, "DVONDUDLEY DVON"}, {21, "VINCEMCMAHON MCMAHON"},
              {23, "FAAROOQ RONSIMMONS"}, {24, "BRADSHAW JBL JOHNBRADSHAWLAYFIELD"}, {26, "BIGSHOW"}, {30, "RICFLAIR"}, {35, "CHUCK CHUCKPALUMBO"},
              {36, "BILLY BILLYGUNN"}, {48, "XPAC SEANWALTMAN"}};

// (letters only, no THE and no MR in front)
std::string Plain(const std::string& name) {
  std::string words = " ", out;
  for (const char c : name) words += std::isalpha(static_cast<unsigned char>(c)) ? std::string(1, char(std::toupper(static_cast<unsigned char>(c)))) : c == ' ' ? " " : "";
  for (const char* skip : {" THE ", " MR "})
    if (words.rfind(skip, 0) == 0) words.erase(0, std::strlen(skip) - 1);
  for (const char c : words)
    if (c != ' ') out += c;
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
  bool on = false, leaving = false, again = false, down = false;  // (its match loads or is on; this room is over; from the first room anew; the flow has been told)
  int stage = 0;
  uint32_t player = 0, attire = 0, pad = 0;
  uint32_t men[kRooms][kPair] = {};
  uint32_t updates = 0, counted = 0;  // (the time in the rooms behind him; the Universe's matches before this room)
  bool kept = false;
  int health[4] = {};
  MeterKept meter;
};
Course g_course;
std::atomic<bool> g_wanted{false}, g_on{false};

const Stop& Here() { return TheRoad().stop[g_course.stage]; }
int People() { return 1 + Here().Men(); }

// The pairs: SYM's own by name where the player has them, the rest from his roster; nobody twice, never himself.
void ChooseMen(const uint8_t* base) {
  const Road& road = TheRoad();
  std::set<uint32_t> taken;
  std::set<std::string> names;
  std::mt19937 rng{std::random_device{}()};
  const auto take = [&](uint32_t id) {
    const std::string name = Plain(NameOf(base, id));
    taken.insert(id), names.insert(name);
    for (const auto& n : kNames) {  // (and under each other name he may be there with: Mr. McMahon doesn't meet Vince McMahon)
      std::set<std::string> all;
      std::istringstream ls(n.names);
      for (std::string w; ls >> w;) all.insert(w);
      if (all.count(name)) names.insert(all.begin(), all.end());
    }
    if (const uint8_t* rec = Record(base, id); rec && Rd16(rec + 228)) taken.insert(Rd16(rec + 228));
  };
  const auto free = [&](uint32_t id) {
    const uint8_t* rec = Record(base, id);
    return Usable(rec) && !taken.count(id) && !taken.count(Rd16(rec + 228)) && !names.count(Plain(NameOf(base, id)));
  };
  const auto called = [&](int number, const std::string& name) {
    for (const auto& n : kNames)
      if (n.number == number) {
        std::istringstream ls(n.names);
        for (std::string w; ls >> w;)
          if (w == name) return true;
      }
    return false;
  };
  const std::string own = Plain(NameOf(base, g_course.player));
  take(g_course.player);
  int found = 0;
  for (int r = 0; r < kRooms; ++r) {
    const Stop& s = road.stop[r];
    int who[kPair] = {s.who[0], s.who[1]};
    if (s.Men() == 1) {  // (one of two by luck, never the player himself)
      if (s.other >= 0 && !called(s.other, own) && (called(who[0], own) || rng() & 1)) who[0] = s.other;
    } else if (called(who[0], own) || called(who[1], own)) {
      who[0] = road.instead[0], who[1] = road.instead[1];
    }
    for (int k = 0; k < s.Men(); ++k)
      for (uint32_t id = 1; id < 1000 && !g_course.men[r][k]; ++id)
        if (free(id) && called(who[k], Plain(NameOf(base, id)))) g_course.men[r][k] = id, take(id), ++found;
  }
  const uint8_t* me = Record(base, g_course.player);
  std::vector<uint32_t> pool;
  for (int pass = 0; pass < 2 && pool.size() < size_t(kRooms * kPair); ++pass) {  // (men for a man; should there be too few, anybody)
    pool.clear();
    for (uint32_t id = 1; id < 1000; ++id)
      if (free(id) && (pass || Record(base, id)[208] == (me ? me[208] : 0))) pool.push_back(id);
  }
  std::shuffle(pool.begin(), pool.end(), rng);
  size_t next = 0;
  int filled = 0;
  std::string all;
  for (int r = 0; r < kRooms; ++r) {
    all += fmt::format("; {}:", road.stop[r].room);
    for (int k = 0; k < road.stop[r].Men(); ++k) {
      uint32_t& id = g_course.men[r][k];
      while (!id && next < pool.size())
        if (const uint32_t p = pool[next++]; free(p)) id = p, take(p), ++filled;
      for (int n = 0; !id && n < kRooms * kPair; ++n)  // (a roster that small: one of another room comes again, never the player)
        if (n / kPair != r) id = g_course.men[n / kPair][n % kPair];
      all += fmt::format("{} {}", k ? "," : "", NameOf(base, id));
    }
  }
  Tell(fmt::format("{} against pairs: {} of SYM's own, {} others{}", NameOf(base, g_course.player), found, filled, all));
}

// -- The room as a match
template <typename F>
uint32_t Call(PPCContext& ctx, uint8_t* base, F fn, std::initializer_list<int64_t> args) {
  PPCRegister* r[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  size_t i = 0;
  for (const int64_t a : args) r[i++]->s64 = a;
  fn(ctx, base);
  return ctx.r3.u32;
}

struct Now {
  bool ready = false, begun = false, open = false, sent = false, over = false;  // (all are there; health is set; the gate; the test has sent him; its end is shown)
  uint32_t frame = 0, count = 0, tested = 0, ticks = 0;  // (ticks: our own updates, they go on after the decision)
  uint32_t who[1 + kPair] = {};
  bool beaten[1 + kPair] = {};
  uint32_t hit[1 + kPair] = {}, drawn[1 + kPair] = {}, ko[1 + kPair] = {};  // (the frames of his last hit looked at and of the last draw; knocked out by whom, as soon as no move holds him)
  uint32_t falls[1 + kPair] = {};  // (beaten on his feet: when he may be made to fall again)
};
Now g_now;

// (the calls and their order: hctp/slobber_anywhere.cpp SetUpRoom)
bool SetUpRoom(PPCContext& ctx, uint8_t* base) {
  const Stop& s = Here();
  const uint32_t setup = Rd32(base + kSetup);
  if (!setup || s.row < 0) return false;
  const PPCContext saved = ctx;
  const int people = People();
  g_now = {};
  UseBackstageRow(s.row);
  AnywhereShapeRule(base, kRule, uint32_t(people));
  Call(ctx, base, sub_82594990, {setup, 0});
  Call(ctx, base, sub_828BD278, {setup, kRule, 0});
  Call(ctx, base, sub_828BD1F0, {setup, 78, 0});
  for (int i = 0; i < people; ++i) {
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
  Call(ctx, base, sub_82574050, {kDecided});
  base[kDifficulty] = 2;  // (HARD, in both games, whatever is chosen [C 0x3993e0; cpu_difficulty.cpp])
  ctx = saved;
  std::string men;
  for (int i = 1; i < people; ++i) men += (i > 1 ? ", " : "") + NameOf(base, g_course.men[g_course.stage][i - 1]);
  Tell(fmt::format("room {} ({} of {}) is set up: rule {:02X}, {} against {}; {} MB of memory free", s.room, g_course.stage + 1, kRooms, base[kLive], NameOf(base, g_course.player), men,
                   svr2011::ConsoleMemoryFree()));
  return true;
}

int Health(const uint8_t* base, uint32_t a) { return int16_t(uint16_t(base[a]) << 8 | base[a + 1]); }
void SetHealth(uint8_t* base, uint32_t a, int v) { base[a] = uint8_t(uint32_t(v) >> 8), base[a + 1] = uint8_t(v); }
uint32_t Stats(const uint8_t* base, uint32_t man) {
  const uint32_t s = Rd32(base + man + kStats);
  return s >= 0x10000u && s < 0xF0000000u ? s : 0;
}
std::string HealthText(const uint8_t* base, uint32_t man) {
  const uint32_t s = Stats(base, man);
  return s ? fmt::format("{} / {} / {} / {}", Health(base, s + 56), Health(base, s + 58), Health(base, s + 60), Health(base, s + 62)) : "?";
}
bool There(const uint8_t* base, int i) { return Rd32(base + kChars + 4 * uint32_t(i)) == g_now.who[i]; }
int Which(const uint8_t* base, uint32_t man) {
  if (!g_on || !man || !g_now.ready) return -1;
  for (int i = 0; i < People(); ++i)
    if (g_now.who[i] == man) return There(base, i) ? i : -1;
  return -1;
}
uint32_t Time(const uint8_t* base) {
  const uint32_t frame = Rd32(base + kMatchFrames), stood = ClockStood();
  return std::min(kTimeUp, g_course.updates + (frame > stood ? frame - stood : 0));
}
std::string Clock(uint32_t updates) { return fmt::format("{}:{:02}", updates / 3600, updates / 60 % 60); }
int TestBeat() {
  static const int n = std::atoi(svr2011::Env("SVR2011_TEST_SYM_ANYWHERE_BEAT").c_str());
  return n;
}

// The bell: the pairs have 80 a part, the last man 180, of 120 [C re_sym_world.md]; the player what he brought.
void Begin(uint8_t* base) {
  const bool last = g_course.stage + 1 == kRooms;
  for (int i = 1; i < People(); ++i)
    if (const uint32_t s = Stats(base, g_now.who[i]))
      for (uint32_t k = 56; k < 72; k += 2) SetHealth(base, s + k, last ? Health(base, s + k) * 3 / 2 : Health(base, s + k) * 2 / 3);
  const uint32_t me = g_now.who[0];
  if (g_course.kept) {
    if (const uint32_t s = Stats(base, me))
      for (uint32_t k = 0; k < 4; ++k) SetHealth(base, s + 56 + 2 * k, g_course.health[k]);
    MeterPut(base, me, g_course.meter);
  } else {
    MeterPut(base, me, {0, 5, 0});  // (the course begins with 5 specials of 5 in stock, his opponents with 0 of 2 [C SetRuleAndCharaInfoFirst 0x2cf9ac, MakeAnySlobberChar 0x13e544])
  }
  std::string men;
  for (int i = 1; i < People(); ++i) men += fmt::format("; man {} has {} at ({:.0f} {:.0f} {:.0f})", i, HealthText(base, g_now.who[i]), RdF(base + g_now.who[i] + 288),
                                                        RdF(base + g_now.who[i] + 292), RdF(base + g_now.who[i] + 296));
  Tell(fmt::format("the bell in room {}: the player has {} and {} specials in stock at ({:.0f} {:.0f} {:.0f}){}", Here().room, HealthText(base, me), MeterTake(base, me).stock, RdF(base + me + 288), RdF(base + me + 292), RdF(base + me + 296), men));
}

// One, two, three at 10, 80 and 150 (hctp/slobber_anywhere.cpp Count).
void Count(uint8_t* base) {
  const uint32_t judge = Rd32(base + 0x82E3BC84);
  if (!judge) return;
  const uint32_t tick = Rd32(base + judge + 96);
  if (tick != g_now.count && tick > 10 && tick < 190 && (tick - 10) % 90 >= 20 && (tick - 10) % 90 < 60) Wr32(base + judge + 96, tick + 1);
  g_now.count = Rd32(base + judge + 96);
}

// Beaten on his feet, nobody having him: he falls, the course's last man too, after the decision (hctp/slobber_anywhere.cpp FallsBeaten).
void FallsBeaten(PPCContext& ctx, uint8_t* base) {
  for (int i = 1; i < People(); ++i) {
    const uint32_t f = g_now.who[i];
    if (!g_now.beaten[i] || !There(base, i) || g_now.ticks < g_now.falls[i] || Rd32(base + f + 96) || HasRide(f) || !OnFeet(ReadState(base, f).pose)) continue;
    AnywhereFalls(ctx, base, f, g_now.falls[i] != 0);  // (core's: act 360; still up after it, he is laid down)
    g_now.falls[i] = g_now.ticks + 120;
    Tell(fmt::format("man {} was beaten on his feet: he falls (act {})", i, Rd32(base + f + 212) & 0x7FFF));
  }
}

// The knock-out, which wins in this rule only (its byte 1 is on and fixed) [C ChkKo 0x2308d0, CCharExSetAtk 0x17f0f0-0x17f150; not played]: one draw as a special
// move that is no hold lands, no count, no way out. c in 100 = its strength (3/2 on an opponent) x (3 + his parts at 0) - his weakest part, its own damage off;
// then 3 in 4, in the fourth he lies twice as long; then the ranks. The hit is read from its record, which 2011 keeps beside his health (+84, sub_821F3A88):
// +2 the part of the move, +3 the strength, +21 0x02 a hold, +23 0x20 a special (cleared at each act, sub_821FC330: 2011's own K.O. mark, 0x40, is not, so it is
// not asked). Left out: a special that hurts in a later part (whether SYM's mark lasts that long is not read; few of 2011's moves do), which leaves out weapons too.
// Core has drawn that fourth already and doubled the strength (lying.cpp): so no knock-out there, and else (3/4 c) / (1 - c/4), together 3/4 c.
void KnockOuts(uint8_t* base) {
  static const bool sure = svr2011::Env("SVR2011_TEST_SYM_ANYWHERE_KO") == "1";
  for (int i = 0; i < People(); ++i) {
    const uint32_t man = g_now.who[i], hp = Stats(base, man);
    if (!hp || !There(base, i) || g_now.beaten[i] || base[man + kLost] || base[man + kState]) continue;
    if (const uint32_t by = g_now.ko[i]) {
      if (Rd32(base + man + 96) || Rd32(base + by + 96)) continue;  // (still in the move)
      base[man + kLost] = 1, base[man + kBeatenBy] = uint8_t(Rd32(base + by + 1156));
      g_now.ko[i] = 0;
      continue;
    }
    const LastHit hit = LastHitOn(base, man);
    if (!hit.by || !hit.frame || hit.frame == g_now.hit[i]) continue;
    g_now.hit[i] = hit.frame;
    const int by = Which(base, hit.by);
    const uint32_t rec = hp + 84;
    if (by < 0 || (by == 0) == (i == 0) || !(base[rec + 23] & 0x20)) continue;  // (his own fall, a mate's blow, no special)
    const char* const never = base[rec + 21] & 2 ? "a hold" : base[rec + 2] ? "a later part" : g_now.drawn[i] && hit.frame - g_now.drawn[i] < 300 ? "drawn already" : nullptr;
    if (never) {
      Tell(fmt::format("knock-out: person {} by person {}'s special {}: none, {}", i, by, hit.act, never));
      continue;
    }
    g_now.drawn[i] = hit.frame;  // (one draw a special: it can hit more than once here)
    const int plain = base[rec + 3] & 0x3F, reach = (i ? hit.power * 3 / 2 : hit.power) * (3 + EmptyParts(base, hp));
    const bool doubled = plain && hit.power == 2 * plain;
    int worst = 0x7FFF;
    for (uint32_t k = 56; k < 64; k += 2) worst = std::min(worst, Health(base, hp + k));
    const int c = std::clamp(reach - std::max(worst, 0), 0, 100), chance = 256 * 3 * c / (400 - c);  // (of 256)
    const int luck = RoomRand() & 0xFF;
    const bool yes = sure || (!doubled && luck < chance && RankAllows(base, hit.by, man));
    if (yes) g_now.ko[i] = hit.by;
    Tell(fmt::format("knock-out: person {} by person {}'s special {}: strength {} ({} in its record), weakest part {}, {} in 100, the draw {} below {} of 256{}: {}", i, by, hit.act, hit.power, plain, worst, c, luck, chance,
                     doubled ? ", he lies twice as long instead" : "", yes ? "YES" : "no"));
  }
}

// Down with the scene as the game's own QUIT does it (hctp/slobber_anywhere.cpp DownAsQuit).
void DownAsQuit(PPCContext& ctx, uint8_t* base, uint32_t flow) {
  const PPCContext saved = ctx;
  const uint32_t sp = ctx.r1.u32;
  ctx.r1.u64 = sp - 0x200, ctx.r3.u64 = sp - 0x100;
  sub_82322628(ctx, base);
  ctx.r3.u64 = flow, ctx.r4.u64 = kPhaseEnd;
  if (Rd32(base + flow) == kFlowMenus) sub_822FF260(ctx, base);
  else sub_82320D40(ctx, base);
  ctx = saved;
}
void FromTheFirst() {
  g_course.again = g_course.leaving = g_course.down = true;
  Tell("restart: the course from its first room");
}

// What hctp/slobber_anywhere.cpp asks while SYM's is on.
class SymAnywhere final : public AnywhereOther {
 public:
  SymAnywhere() { AnywhereOtherIs(this); }
  bool Available() override { return TheRoad().good; }
  int FirstRow() override { return TheRoad().good ? TheRoad().stop[0].row : -1; }
  void Wanted(bool wanted) override {
    g_wanted = wanted && TheRoad().good;
    if (g_wanted) REXLOG_INFO("sym anywhere: chosen");
  }
  uint32_t Updates() override { return time_; }
  std::vector<AnywhereTime> First() override { return TheRoad().best; }
  const char* Banner() override { return pictured_ ? "" : EndText(); }  // (the words as pictures are ours: no banner)
  void DrawEnd(float, float) override {}  // (its end is on the pages of the best times)
  bool Match() override { return g_on; }
  bool Leaving() override { return g_on && g_course.leaving; }
  int Weapon() override { return -1; }

  bool Start(int i, float* x, float* y, float* z, float* facing) override {
    if (i < 0 || i >= People()) return false;
    const Stop& s = Here();
    if (i) {
      const Place& p = s.at[i - 1];
      return *x = p.x, *y = p.y, *z = p.z, *facing = p.yaw, true;
    }
    if (s.player.there) return *x = s.player.x, *y = s.player.y, *z = s.player.z, *facing = std::remainder(s.player.yaw * 180.0f / kPi, 360.0f), true;
    const auto& at = BackstageRows()[size_t(s.row)].starts[0];
    return *x = at.x, *y = at.y, *z = at.z, *facing = at.facing, true;
  }
  bool Holds(const uint8_t* base, uint32_t man) override { return Beaten(base, man); }
  bool Unseen(const uint8_t*, uint32_t) override { return false; }  // (nobody waits)
  bool NotBoxed(PPCContext&, uint8_t*, uint32_t) override { return false; }
  bool Beaten(const uint8_t* base, uint32_t man) override {
    const int i = Which(base, man);
    return i > 0 && g_now.beaten[i];
  }

  // A fall that isn't the last: he is out, and lies; the match goes on. The player's own and the last room's are the judge's.
  void BeforeJudge(uint8_t* base) override {
    if (!g_now.ready || g_course.leaving || Rd32(base + kDecided)) return;
    for (int i = 1; i < People(); ++i) {
      const uint32_t f = g_now.who[i];
      if (!There(base, i) || !base[f + kLost]) continue;
      if (g_now.over) continue;  // (time up: his fall ends the match)
      if (g_now.beaten[i]) {
        base[f + kLost] = 0;  // (somebody covers one who is out)
        continue;
      }
      g_now.beaten[i] = true, g_now.tested = g_now.frame;
      Tell(fmt::format("man {} of room {} is beaten ({}, by {}) at match frame {}", i, Here().room, base[f + kLost], base[f + kBeatenBy], Rd32(base + kMatchFrames)));
      if (g_course.stage + 1 == kRooms) {
        time_ = Time(base), g_now.over = true;
        ShowEnd(base, true, base[f + kLost]);
        Tell(fmt::format("WON: the road is done in {} updates ({})", time_.load(), Clock(time_)));
        continue;
      }
      base[f + kState] = 4, base[f + kLost] = 0;
      if (std::all_of(g_now.beaten + 1, g_now.beaten + People(), [](bool b) { return b; })) g_now.open = true, Tell("the room's men are beaten: the way on is open");
    }
  }

  void Hide(uint8_t* base) override {
    const uint32_t frame = Rd32(base + kMatchFrames);
    if (frame < g_now.frame && !g_course.leaving) g_now = {};  // (the same room from its start)
    g_now.frame = frame;
    if (!g_now.ready) {
      for (int i = 0; i < People(); ++i) {
        const uint32_t f = Rd32(base + kChars + 4 * uint32_t(i));
        if (!f || !Rd32(base + f + 304)) return;
        g_now.who[i] = f;
      }
      g_now.ready = true;
    }
    for (int i = 1; i < People(); ++i)
      if (g_now.beaten[i] && There(base, i)) WrF(base + g_now.who[i] + kDown, 800.0f);  // (he stays down)
  }

  void Update(PPCContext& ctx, uint8_t* base) override {
    if (word_in_ > 0 && !--word_in_) ShowSymWord(word_.first, word_.second);
    if (!g_now.ready || g_course.leaving || !Cur().steps) return;
    time_ = Time(base), ++g_now.ticks;
    if (Rd32(base + kDecided)) {
      if (base[g_now.who[0] + kLost] && !std::exchange(g_now.over, true)) ShowEnd(base, false, base[g_now.who[0] + kLost]);
      FallsBeaten(ctx, base);
      return;
    }
    if (!std::exchange(g_now.begun, true)) g_now.tested = g_now.frame, Begin(base);
    FallsBeaten(ctx, base);
    Count(base);
    if (!g_now.over) KnockOuts(base);
    int up = 0;
    for (int i = People() - 1; i > 0; --i)
      if (!g_now.beaten[i] && There(base, i)) up = i;
    // Ten minutes gone: the end, and SYM books a win of 10:00, too slow for any place among the best times [C]. Our end is a fall of a man who is still up (SYM: its own
    // picture and no winner). A room whose men are all beaten has nobody to lose: there the time stands until he is in the next one.
    if (time_ >= kTimeUp && up && !std::exchange(g_now.over, true)) {
      base[g_now.who[up] + kLost] = 1, base[g_now.who[up] + kBeatenBy] = 0;
      ShowEnd(base, true, 0);
      Tell("time up: ten minutes, taken as a win");
      return;
    }
    if (const int n = TestBeat(); n > 0 && up && g_now.frame - g_now.tested >= uint32_t(n) && !Rd32(base + g_now.who[up] + 96)) {
      base[g_now.who[up] + kLost] = 1, base[g_now.who[up] + kBeatenBy] = 0;
      Tell(fmt::format("test - man {} is beaten", up));
    }
  }

  bool Gate(int door) override { return g_now.open && g_now.frame >= 300 && door == Here().out; }
  int NextRoom() override { return g_course.stage + 1 < kRooms ? TheRoad().stop[g_course.stage + 1].room : 0; }
  bool TestGo() override { return TestBeat() > 0 && g_now.open && !std::exchange(g_now.sent, true); }
  bool Through(uint8_t* base) override {
    if (g_course.stage + 1 >= kRooms) return false;
    if (g_course.leaving) return true;
    const uint32_t me = g_now.who[0];
    g_course.leaving = g_course.kept = true;
    g_course.updates = Time(base);
    if (const uint32_t s = Stats(base, me))
      for (uint32_t k = 0; k < 4; ++k) g_course.health[k] = Health(base, s + 56 + 2 * k);
    g_course.meter = MeterTake(base, me);
    Tell(fmt::format("through the gate of room {} after {}: he takes along {}, {} specials in stock", Here().room, Clock(g_course.updates), HealthText(base, me),
                     g_course.meter.stock));
    return true;
  }

  // -- The game's own way from one match to the next (its reasons: hctp/slobber_anywhere.cpp, where the hooks are)
  // "Load the match that is set up", from the menus.
  bool Load(PPCContext& ctx, uint8_t* base) override {
    g_on = false;
    const uint32_t setup = Rd32(base + kSetup);
    if (!g_wanted || !setup || Rd32(base + kStory) || svr2011::P2POnlineMode() || svr2011::g_active_row != FirstRow() || Rd32(base + kLive + 64) != 78) return false;
    const uint8_t* slot = base + setup + kSlots;
    const uint32_t code = Rd32(slot + 8);  // (superstar x 100 + attire x 10 + kind)
    g_course = {};
    g_course.player = code / 100, g_course.attire = code % 100 / 10, g_course.pad = (slot[-4] & 7) < 4 ? slot[-4] & 7 : 0;
    time_ = 0;
    ChooseMen(base);
    for (int r = 0; r < kRooms; ++r)
      for (int k = 0; k < TheRoad().stop[r].Men(); ++k)
        if (!g_course.men[r][k]) {
          REXLOG_WARN("sym anywhere: not started - the roster has nobody else");
          return false;
        }
    g_on = SetUpRoom(ctx, base);
    if (!g_on) REXLOG_WARN("sym anywhere: the first room could not be set up");
    return g_on;
  }
  void Flow(PPCContext& ctx, uint8_t* base, uint32_t flow) override {
    if (!flow) return;
    if (!g_course.leaving) {
      if (const uint32_t card = Rd32(base + kCard)) g_course.counted = Rd32(base + card + 20);
      return;
    }
    const uint32_t kind = Rd32(base + flow);
    if (g_course.down || !Rd32(base + flow + 4) || (kind != kFlowMenus && kind != kFlowOther)) return;
    g_course.down = true;
    Tell("the scene goes down as QUIT does");
    DownAsQuit(ctx, base, flow);
  }
  // In the place of a flow's own "start again".
  void Again(PPCContext& ctx, uint8_t* base) override { FromTheFirst(), DownAsQuit(ctx, base, ctx.r3.u32); }
  // A phase of the other flow is made: 30, the same stage again, is ours.
  void Phase(PPCContext& ctx, uint8_t*) override {
    if (ctx.r4.u32 == kPhaseRestart) FromTheFirst(), ctx.r4.u64 = 0;
  }
  // What comes next (r3: 1 nothing, 2 the match again, 4 the menus).
  void Next(PPCContext& ctx, uint8_t*) override {
    Tell(fmt::format("the scene is gone, next: {}{}", ctx.r3.u32, g_course.leaving ? ", ours: 2, the next room" : ""));
    if (g_course.leaving) ctx.r3.u64 = 2;
    else if (ctx.r3.u32 == 2) g_course.again = true;  // (REMATCH)
    else if (ctx.r3.u32 != 1) g_on = false;
  }
  // In the place of "the same match again". False: it could not be, the game's own goes on.
  bool Restart(PPCContext& ctx, uint8_t* base) override {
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
      REXLOG_WARN("sym anywhere: the next room could not be set up");
      return false;
    }
    base[kLive + 282] = base[kLive + 283] = 0;  // (again, the winner's scene: nothing chosen yet)
    sub_82197C40(ctx, base);
    return true;
  }

 private:
  // How it ends: SYM has only the word for the last fall, no count and no time [C LoopResult 0x138ab0]. Main, 29 Dec: SYM's way.
  // false: ours, as HCTP's course has it, should the kinds of fall turn out wrong in play. 2011's lost byte: 3 a pin (sub_822446E0), 2 a hold (sub_822127E8) [C]; else a knock-out, 1 (KnockOuts).
  static constexpr bool kSymWord = true;
  const char* EndText() const {
    if (time_ >= kTimeUp) return "TIME OUT";
    if (!kSymWord) return won_ ? "ALL 9 BEATEN" : "BEATEN";
    return how_ == 2 ? "GIVE UP" : how_ == 3 ? "PIN FALL" : "KO";
  }
  // SYM's pictures of the word where the set has them (sym_words.cpp): a pin's and the time's 70 updates after the end, the others at once [C LoopResult].
  void ShowEnd(uint8_t* base, bool won, int how) {
    won_ = won, how_ = how, pictured_ = false, word_in_ = 0;
    if (kSymWord) {
      const bool time = time_ >= kTimeUp;
      word_ = time ? Word{"time", "out"} : how == 3 ? Word{"pin", "fall"} : how == 2 ? Word{"give", "up"} : Word{"ko", nullptr};
      if (time || how == 3) pictured_ = HasSymWord(word_.first, word_.second), word_in_ = pictured_ ? 70 : 0;
      else pictured_ = ShowSymWord(word_.first, word_.second);
    }
    AnywhereShowAfter(base, won, time_, g_course.player);
  }
  struct Word {
    const char *first = nullptr, *second = nullptr;
  };
  Word word_;
  int word_in_ = 0;
  std::atomic<bool> pictured_{false};
  std::atomic<int> how_{0};
  std::atomic<uint32_t> time_{0};
  std::atomic<bool> won_{false};
};
SymAnywhere g_sym_anywhere;
}  // namespace
}  // namespace svr2011::sym
