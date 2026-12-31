// SYM's rooms: registered with the core as the game 'sym', its lines of hctp.txt read, each callback handed to the parts.
// (Written, not built.)
#include "sym/sym.h"
#include "sym/sym_effects.h"
#include "backstage_normal.h"
#include "hctp/slobber_anywhere.h"
#include "infinite_finishers.h"
#include "match_types.h"

#include <set>

REX_EXTERN(__imp__sub_821CD8A0);

namespace svr2011::sym {

namespace {

struct Blow { uint32_t f = 0, was = 0; };
Blow g_blows[8];                 // (each man's last attack, H 4.1)

std::map<int, Room_> g_sym_read;  // (as the file gave them)
std::map<int, Room_> g_sym;  // (by the room's number: RoomNo)

template <typename T, size_t N>
void List(const std::string& v, T (&out)[N]) {
  std::istringstream in(v);
  std::string one;
  for (size_t k = 0; k < N && std::getline(in, one, ','); ++k) out[k] = T(std::atof(one.c_str()));
}

// cx cz hx hz y0 y1, along the room's axes
bool ReadBox(std::istringstream& in, Area* a) { return bool(in >> a->cx >> a->cz >> a->hx >> a->hz >> a->y0 >> a->y1); }

bool ReadGim(std::istringstream& in) {
  Gim g;
  float rx, rz;
  if (!(in >> g.name >> g.id >> g.type >> g.x >> g.y >> g.z >> g.a >> rx >> rz)) return false;
  std::string kv;
  while (in >> kv) {
    const size_t eq = kv.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
    if (k == "m") g.model = std::atoi(v.c_str());
    else if (k == "h") List(v, g.h);
    else if (k == "f") List(v, g.f);
    else if (k == "p") List(v, g.p);
    else if (k == "t") {
      int t[2] = {};
      List(v, t);
      g.on = t[0], g.off = t[1];
    } else if (k.size() > 1 && k[0] == 'b') {
      float b[8] = {};
      List(v, b);
      g.areas[std::atoi(k.c_str() + 1)] = {b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]};
    }
  }
  Here().gims.push_back(std::move(g));
  return true;
}

std::set<uint32_t> g_small_steps;  // (one list for all rooms, as the motions are)

// SYM's own steps are keys of its acts (op 192, re_sym_audio.md 5): a walk is silent as in HCTP, but with a weapon of class 3 (chair, lid,
// iron plate), 6 (ladder) or 11 (table) in hand it has SE 2 (acts 15030-15060); turns and stops often have SE 1. 2011's weapon
// types (+216) have the same three numbers.
int StepSound(uint8_t* base, uint32_t f, uint32_t act, bool walks, int se) {
  if (walks) {
    const uint32_t n = Rd32(base + f + 1828), w = n < 72 ? Rd32(base + 0x82DE0220 + 4 * n) : 0, type = w ? Rd32(base + w + 216) : 0;
    return type == 3 || type == 6 || type == 11 ? 2 : se;
  }
  return se == 2 && g_small_steps.count(act) ? 1 : se;
}

// Who runs on the Boiler Room's stairs is on metal, 9, where the faces name no floor (GameSE 0x1d5468: stage 29, Dash = acts 50 and 51, the
// rectangle 0x3974f0: x -60 to -10, z -60 to 30 in SYM's places; the port's rooms are SYM's turned half round, as ComWay).
int StairsFloor(uint8_t* base, uint32_t f) {
  const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
  float x = 0, z = 0;
  if ((Cur().number ? Cur().number : HctpRoom()) != 129 || (act != 50 && act != 51) || !SymZero(&x, &z)) return 0;
  x -= RdF(base + f + 288), z -= RdF(base + f + 296);
  return x > -60.0f && x < -10.0f && z > -60.0f && z < 30.0f ? 9 : 0;
}

bool Line(const std::string& what, std::istringstream& in) {
  Room_& r = Here();
  if (EffectsLine(what, in) || FixCameraLine(what, in)) return true;
  if (what == "gim") return ReadGim(in);
  if (what == "gimstack") {  // <gim> <prop> <model>:<storey> ..: after its gim's line
    std::string name, word;
    Gim::Stack s;
    if (!(in >> name >> s.prop)) return true;
    while (in >> word) {
      int model = 0;
      float storey = 0;
      if (std::sscanf(word.c_str(), "%d:%f", &model, &storey) == 2) s.storeys.emplace_back(model, storey);
    }
    const auto g = std::find_if(r.gims.begin(), r.gims.end(), [&](const Gim& o) { return o.name == name; });
    if (g != r.gims.end()) g->stacks.push_back(std::move(s));
    else Say(fmt::format("gimstack {}: no such gim before it", name));
    return true;
  }
  if (what == "symstep") {                            // <act> ..: the acts whose steps are all SE 1 on the disc, a small step's
    for (uint32_t act = 0; in >> act;) g_small_steps.insert(act);
    return true;
  }
  if (what == "gkey" || what == "tkey") {
    int m = 0;
    uint32_t key = 0;
    if (in >> m >> key) (what == "gkey" ? r.keys : r.train_keys)[m] = key;
    return true;
  }
  if (what == "gcar") {
    int variant = 0, part = 0;
    uint32_t key = 0;
    if (in >> variant >> part >> key) r.car_keys[variant * 10 + part] = key;
    return true;
  }
  if (what == "symspot") {
    std::string name;
    Spot s;
    if (in >> name >> s.x >> s.y >> s.z >> s.yaw) r.spots[name] = s;
    return true;
  }
  if (what == "sympost") {
    Post p;
    if (in >> p.x >> p.z >> p.r) r.posts.push_back(p);
    return true;
  }
  if (what == "solid") {
    Solid s;
    SolidBall b;
    if (in >> s.name) {
      while (in >> b.x >> b.y >> b.z >> b.r) s.balls.push_back(b);
      r.solids.push_back(std::move(s));
    }
    return true;
  }
  if (what == "symballs") {  // <vehicle> <x y z r> ..: vehicles.cpp
    int id = 0;
    SolidBall b;
    if (in >> id)
      while (in >> b.x >> b.y >> b.z >> b.r) r.vehicle_balls[id].push_back(b);
    return true;
  }
  if (what == "symfall") {
    FallBox b{};
    if (in >> b.x0 >> b.x1 >> b.z0 >> b.z1 >> b.y0 >> b.y1 >> b.cx >> b.cz) r.falls.push_back(b);
    return true;
  }
  if (what == "trainbox") {
    size_t n = 0;
    Area a;
    if (in >> n && n < 32 && ReadBox(in, &a)) {
      if (r.train_boxes.size() <= n) r.train_boxes.resize(n + 1);
      r.train_boxes[n] = a;
    }
    return true;
  }
  if (what == "trainarea") {
    TrainArea t;
    if (in >> t.what && ReadBox(in, &t.a)) r.train_areas.push_back(t);
    return true;
  }
  if (what == "trainwin") {
    TrainWindow w;
    int n = 0;
    if (in >> n >> w.type >> w.prop && ReadBox(in, &w.a)) r.train_windows.push_back(w);
    return true;
  }
  return false;
}

// The records tied to their props: 'gim' names its prop, <name>_m<model> is a model shown later.
void Bind(uint8_t* base, Room_& r) {
  r.bound = true;
  size_t drawn = 0;
  for (Gim& g : r.gims) {
    g.prop = g.shown = PropIndex(g.name);
    drawn += g.prop >= 0;
    const std::string head = g.name + "_m";
    for (size_t k = 0; k < Cur().props.size(); ++k)
      if (const std::string& n = Cur().props[k].name; n.rfind(head, 0) == 0) g.later[std::atoi(n.c_str() + head.size())] = int(k);
    for (Gim::Stack& s : g.stacks) {
      s.k = PropIndex(s.prop);
      Say(fmt::format("{}: {} models in one object {}{}", g.name, s.storeys.size(), s.prop, s.k < 0 ? " - not there" : ""));
    }
    for (const auto& [model, k] : g.later)  // (its collision waits with it)
      if (Prop& p = Cur().props[size_t(k)]; !p.tris.empty() && p.saved_y.empty()) DropCollision(base, p);
  }
  Say(fmt::format("room {}: {} objects of SYM's table ({} drawn), {} motions, {} drops, {} train pieces, {} solid things ({} without a prop)", HctpRoom(),
                  r.gims.size(), drawn, r.keys.size(), r.falls.size(), r.train_boxes.size(), r.solids.size(),
                  std::count_if(r.solids.begin(), r.solids.end(), [](const Solid& s) { return PropIndex(s.name) < 0; })));
}

// (+2180 is the record of the act he is in; 2011 clears it for acts without one, so it is kept here while he attacks)
void Blows(uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = RoomChar(base, uint32_t(i));
    Blow& b = g_blows[i];
    if (b.f != f) b = {f, 0};
    if (!f) continue;
    const Pose p = State(i).pose;
    if (p == Pose::Strike || p == Pose::RunStrike || p == Pose::WeaponStrike || p == Pose::PairDrive) b.was = Rd32(base + f + 2180) >> 12;
  }
}

void Posts(uint8_t* base) {
  for (const Post& p : Here().posts)
    for (int i = 0; i < 8; ++i) {
      const uint32_t f = Man(base, i);
      if (!f || OurAct(base, f)) continue;
      // (two in a move by their bodies and both together: a post is a CReflect like a man, and Han 0x2cc2c0 pushes through SetCharHan and SetLocTrn)
      float x = 0, z = 0;
      PushedAt(base, i, f, &x, &z);
      const float dx = x - p.x, dz = z - p.z, d = same::hypot(dx, dz), reach = p.r + 3.0f;
      if (d >= reach || d < 0.01f) continue;
      PushMan(base, i, f, dx / d * (reach - d), dz / d * (reach - d));
    }
}

// Test aid SVR2011_TEST_SYM_BREAK=<updates>[,<model>]: that long after each arrival (the match's start too) every such weapon lying in the
// room (5, the table, if none is named) is broken at once, as its last hit does it (sub_821CD8A0(object, 1): Limit Breaking's way). One
// line: how many, the weapon objects and both lists in use before and after, heap 38 (the weapons' memory).
std::string WeaponMemory(const uint8_t* base) {
  // (the heap table *0x82EC5F48, 36 bytes a heap: start, end. A block's header: +0 its end in 16-byte units, +8 the next free one)
  const uint32_t table = Rd32(base + 0x82EC5F48);
  if (!table) return "heap 38 not there";
  const uint32_t start = Rd32(base + table + 38 * 36), end = Rd32(base + table + 38 * 36 + 4);
  if (!start || end <= start) return "heap 38 not there";
  const uint32_t units = (end - start) >> 4;
  uint32_t free = 0, big = 0, blocks = 0;
  for (uint32_t at = Rd32(base + start + 8); at && at < units && blocks < 20000; ++blocks) {
    const uint32_t to = Rd32(base + start + at * 16) & 0x0FFFFFFF, next = Rd32(base + start + at * 16 + 8);
    if (to <= at || to > units) break;
    free += (to - at) * 16, big = std::max(big, (to - at) * 16);
    if (next <= at) break;
    at = next;
  }
  return fmt::format("heap 38: {} of {} KB used, the biggest free block {} KB", (end - start - free) / 1024, (end - start) / 1024, big / 1024);
}

void BreakTest(PPCContext& ctx, uint8_t* base) {
  static const char* const v = std::getenv("SVR2011_TEST_SYM_BREAK");
  if (!v) return;
  static int t = 0;
  if (Cur().set_up_frames < 30) t = 0;
  const int at = std::max(10, std::atoi(v));  // (after the room's weapons are noted: world.cpp FirstRoomWeapons)
  if (t > at || ++t <= at) return;
  const char* const comma = std::strchr(v, ',');
  const uint32_t model = comma ? uint32_t(std::atoi(comma + 1)) : 5;
  constexpr uint32_t kObjects = 0x82DE0220;
  const std::string before = WeaponsInUse(ctx, base).Text();
  int broken = 0;
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t o = Rd32(base + kObjects + 4 * i);
    // (not a hidden one, one in a man's hands, one parked with another room's or one broken already)
    if (!o || !RoomWeapon(base, o) || Rd32(base + o + 80) != model || Rd32(base + o + 2596) || Rd32(base + o + 96) || RdF(base + o + 292) > 500.0f || Rd32(base + o + 2584)) continue;
    PPCContext c = ctx;
    c.r3.u64 = o, c.r4.u64 = 1;
    __imp__sub_821CD8A0(c, base);
    ++broken;
  }
  Say(fmt::format("test: room {}: {} of weapon {} broken - before: {}; after: {}; {}", HctpRoom(), broken, model, before,
                  WeaponsInUse(ctx, base).Text(), WeaponMemory(base)));
}

// The match with a time limit (SYM's rule 22, re_sym_world.md 3.5 A): a computer man who stands with empty hands nearer than 14 to one who
// lies goes for the holder instead, 35 in 100 a decision (command 1/13). A decision here: each time he comes to stand so. OURS: 2011's own
// slot for whom he is to go for (his mind's +2728, set by sub_827F88F0, followed at each think, sub_827F0F70) and what ends it - he is
// there, is hit or grappled, or the title is another's.
struct Goes { uint32_t f = 0; int to = -1; bool beside = false; };  // (to: the holder's place among the men, 0 to 7, as 2011's slot has it)
Goes g_goes[8];
const AtMatchStart g_fresh_goes([] { std::fill(std::begin(g_goes), std::end(g_goes), Goes{}); });

uint32_t MindOf(const uint8_t* base, uint32_t f) {
  const auto at = [base](uint32_t a) { const uint32_t v = Rd32(base + a); return v >= 0x10000u && v < 0xF0000000u ? v : 0; };
  const uint32_t control = at(f + 2592), brain = control && Rd32(base + control + 64) ? at(control + 80) : 0, mind = brain ? at(brain) : 0;
  return mind && Rd32(base + mind) == f ? mind : 0;
}

void ForTheHolder(uint8_t* base) {
  const auto beside = [](float x, float z, float x2, float z2) { return (x - x2) * (x - x2) + (z - z2) * (z - z2) < 14.0f * 14.0f; };
  const int person = svr2011::HctpTitleHolder(base);
  uint32_t holder = 0;
  int place = -1;
  for (int k = 0; k < 8 && person >= 0 && !holder; ++k)
    if (const uint32_t m = Man(base, k); m && int(Rd32(base + m + 1156)) == person) holder = m, place = k;
  for (int i = 0; i < 8; ++i) {
    Goes& g = g_goes[i];
    const uint32_t f = Man(base, i), mind = f && Com(base, f) ? MindOf(base, f) : 0;
    if (!mind || g.f != f) {
      g = {f};
      if (!mind) continue;
    }
    const FState& st = State(i);
    const bool stands = !st.paired && OnFeet(st.pose);
    if (g.to >= 0) {
      const bool there = holder && beside(st.px, st.pz, RdF(base + holder + 288), RdF(base + holder + 296));
      if (g.to == place && f != holder && stands && !there && int(Rd32(base + mind + 2728)) == g.to) continue;
      if (int(Rd32(base + mind + 2728)) == g.to) Wr32(base + mind + 2728, 0xFFFFFFFFu);
      UpdateLogNote(fmt::format("sym: fighter {} no longer goes for the holder{}", i, there ? ": he is there" : ""));
      g.to = -1;
    }
    const uint32_t foe = Rd32(base + f + 2224);
    const int j = foe ? Slot(base, foe) : -1;
    const bool was = g.beside;
    g.beside = holder && f != holder && foe != holder && j >= 0 && stands && !st.weapon && Lying(State(j).pose) &&
               beside(st.px, st.pz, State(j).px, State(j).pz);
    if (!g.beside || was || int(Rd32(base + mind + 2728)) != -1 || (RoomRand() & 0xFF) * 100 >= 35 * 256) continue;
    g.to = place;
    Wr32(base + mind + 2728, uint32_t(place));
    UpdateLogNote(fmt::format("sym: fighter {} leaves fighter {} and goes for the holder, fighter {}", i, j, place));
  }
}

// A cover is broken up (UpdateTarget 0x1f6940 at 0x1f6d24, Falling 0x26fb30): at every update a computer man takes the man who covers somebody as his
// target, at any distance and with nothing drawn by luck; the first such in the men's order, and only if that one is of another team. In all matches of
// more than two (rule bytes 0x25, 0x26) but the time limit. Not he who covers himself nor he who lies under one (his +0x2b0, bits 32 and 64 of the upper
// word: GetKindBitSub 0x16d530). What he does there is 2011's AI's. OURS: he turns to him once he is on his feet and free, so that no move of two loses its other man.
// Nothing here is a PC's own: the men, their sides, the covers (hctp/cover.cpp) and who is run by the AI are the same on both sides online.
// Test switch SVR2011_TEST_SYM_NO_BREAKUP=1: off.
struct Breaks { uint32_t f = 0; int to = -1, t = 0, run = 0, idle = 0; bool away = false; };  // (to: the one who covers, for whom he was told; -1 none. ComBreaks: updates near him; his run ends 1 with a strike, 2 he stops; idle, away: armed
                   // and without teams, updates until he draws again, and whether he steps away in them)
Breaks g_breaks[8];
const AtMatchStart g_fresh_breaks([] { std::fill(std::begin(g_breaks), std::end(g_breaks), Breaks{}); });

void BreaksUp(uint8_t* base) {
  static const bool off = [] { const char* const v = std::getenv("SVR2011_TEST_SYM_NO_BREAKUP"); return v && *v == '1'; }();
  if (off || AnywhereMatch()) return;  // (SLOBBER KNOCKER: ANYWHERE, rule 60: a man who covers is nobody's new target)
  constexpr uint32_t kSide = 1800, kGone = 446;
  int men = 0, by = -1;
  for (int k = 0; k < 8; ++k)
    if (const uint32_t m = Man(base, k); m && Rd32(base + m + kSide) < 7 && !SpecialReferee(base, m)) {
      ++men;
      if (by < 0 && !base[m + kGone] && State(k).paired && Covered(base, State(k).partner)) by = k;
    }
  const uint32_t over = by >= 0 && men > 2 && base[0x82E3DE00 + 60] != 1 ? Man(base, by) : 0;  // (+60: the time limit's match, match_types.cpp)
  for (int i = 0; i < 8; ++i) {
    Breaks& b = g_breaks[i];
    const uint32_t f = Man(base, i);
    if (b.f != f) b = {f};
    if (!over) b.to = -1;
    if (!over || !f || i == by || base[f + kGone] || !Com(base, f) || SpecialReferee(base, f) || Rd32(base + f + kSide) == Rd32(base + over + kSide)) continue;
    const FState& st = State(i);
    if (st.paired || !OnFeet(st.pose) || OurAct(base, f) || OnVehicle(f) || GimHolds(f)) continue;
    const uint32_t was = Rd32(base + f + 2224);
    if (was != over)  // (as the game's own, sub_827FB668; its AI takes +2224 over at its next update, sub_827FB798)
      Wr32(base + f + 2220, uint32_t(by)), Wr32(base + f + 2224, over), Wr32(base + f + 2228, uint32_t(by)), Wr32(base + f + 2232, 0xFFFFFFFFu);
    if (b.to == by) continue;
    b.to = by, b.t = b.run = b.idle = 0;
    Say(fmt::format("breaking up a cover: fighter {} takes fighter {}, who covers fighter {}, as his target{}, {:.0f} away", i, by,
                    Slot(base, State(by).partner), was == over ? " (he was that already)" : "", same::hypot(st.px - State(by).px, st.pz - State(by).pz)));
  }
}

// What he does then, SYM's command tables [C sym-rules-mates-and-covers.md 1], all alike and without a draw: with empty hands he runs at him from any
// distance and strikes nearer than 14; at a run already and near, with teams 70 in 100 strike from the run, else he stops and then strikes. With a weapon
// near him: with teams he swings it; without he never strikes: 70 in 100 another target, which UpdateTarget (every update, 0x1f8020) undoes at once, so he
// draws again; 15 he steps back until he is 14 off, 30, 60 or 120 updates at most (0x23cb50); 15 a taunt (0x23cc80; here 2011's own, by its
// button). So one half each. A way that isn't clear is left to the core's steering.
bool ComBreaks(PPCContext& ctx, uint8_t* base, int i, uint32_t f, uint32_t* word) {
  static const bool off = [] { const char* const v = std::getenv("SVR2011_TEST_SYM_NO_PINRUN"); return v && *v == '1'; }();
  if (off || i < 0 || i > 7 || g_breaks[i].f != f || g_breaks[i].to < 0) return false;
  Breaks& b = g_breaks[i];
  const FState &st = State(i), &his = State(b.to);
  if (!his.f || !Covered(base, his.partner) || st.paired || !OnFeet(st.pose) || OurAct(base, f) || OnVehicle(f) || GimHolds(f)) return false;
  const float dx = his.px - st.px, dz = his.pz - st.pz, d = same::hypot(dx, dz);
  if (std::fabs(his.py - st.py) > 5.0f) return false;
  bool teams = false;
  for (int k = 0; k < 8; ++k)
    if (const uint32_t m = Man(base, k); m && k != i && !SpecialReferee(base, m) && Rd32(base + m + 1800) == Rd32(base + f + 1800)) teams = true;
  const bool armed = !Hands(base, f), run = st.pose == Pose::Run;
  if (d >= 14.0f) {
    if (armed || !ComClear(ctx, base, st.px, st.py, st.pz, his.px, his.py, his.pz)) return false;
    b.t = b.run = 0;
    *word = ComPush(ctx, base, dx, dz, true);
    return true;
  }
  if (armed && !teams) {
    // (what 2011's own AI presses for its taunt: action 13, sub_8285A8C8 -> code 24, sub_82834868. While he taunts he isn't on his feet here, so the
    // count stands still; the rest of it he stands: OURS)
    constexpr uint32_t kButtonTaunt = 4;
    constexpr int kTauntFor = 30;
    if (--b.idle <= 0) {
      static constexpr int kBacks[3] = {30, 60, 120};
      b.away = RoomRand() % 30 < 15;
      b.idle = b.away ? kBacks[RoomRand() % 3] : kTauntFor;
      UpdateLogNote(fmt::format("sym: fighter {} (the computer), armed beside a cover: {}", i, b.away ? "steps back" : "taunts"));
    }
    *word = b.away ? ComPush(ctx, base, -dx, -dz, false) : b.idle > kTauntFor - 4 ? kButtonTaunt : 0;
    return true;
  }
  if (run) {
    if (!b.run) b.run = teams && RoomRand() % 100 < 70 ? 1 : 2;
    *word = b.run == 1 ? ComPush(ctx, base, dx, dz, true) | kButtonX : 0;
    return true;
  }
  *word = (d > 6.0f ? ComPush(ctx, base, dx, dz, false) : 0) | (b.t++ % 24 < 4 ? kButtonX : 0);  // (pressed as comchoice.cpp does at a box)
  return true;
}

// RoomGame::com
bool ComWord(PPCContext& ctx, uint8_t* base, int i, uint32_t f, uint32_t* word) {
  return IQuitCom(ctx, base, i, f, word) || ComBreaks(ctx, base, i, f, word);
}

// A hurt leg or arm (CLegPain 0x17f540, CArmPain 0x17f730; begun by ActionLink__14CCharExActCase 0x17fc10). As he goes into the lying act a move at his leg
// ends in, that part under half, he is marked for 1200 updates: at his first update in the stance he holds it once, act 511 (the arm 512), and AGAIN each time
// he has lain (act 0, 1) or been on all fours (2) in between (0x17f6a0, 0x17f890). Nothing is drawn by luck, the place isn't asked (ring and rooms alike).
// SYM'S OWN, not faults of ours: the two share ONE mark (both have the tag 0x4c67506e), so a leg's blow only renews an arm's; and an arm's blow while
// there is one sets its time to 0 (0x17fdd0): the mark goes and nothing plays.
// He can be hit meanwhile: 511 and 512 have the hit acts' status word, without the immunity bit (GetDefStsBit 0x1538f0, Ateta 0x163550).
// SYM's acts 461, 481 (leg), 462, 482 (arm), face up and down, are 2011's 441 and 444, 471 and 474, 442 and 445, 472 and 475: the same moves end in them in
// HCTP, which has 2011's numbers. The motions are 2011's own, 58 and 38 frames as SYM's; how they look was not compared.
// Test switch SVR2011_TEST_SYM_NO_PAIN=1: off.
struct Pain {
  uint32_t f = 0;
  int left = 0;      // updates the mark still counts, 0: none
  bool due = false;  // he holds it at his next stance
  int act = 0;       // 511 or 512
  int plays = 0;     // updates since it began, 0: it doesn't play
};
Pain g_pains[8];
const AtMatchStart g_fresh_pains([] { std::fill(std::begin(g_pains), std::end(g_pains), Pain{}); });

void Pains(PPCContext& ctx, uint8_t* base) {
  static const bool off = [] { const char* const v = std::getenv("SVR2011_TEST_SYM_NO_PAIN"); return v && *v == '1'; }();
  if (off) return;
  constexpr int kLasts = 1200, kLimit = 200;  // (the longer motion is 116 updates)
  const bool over = Rd32(base + 0x82E3DF20) != 0;
  for (int i = 0; i < 8; ++i) {
    Pain& p = g_pains[i];
    const uint32_t f = Man(base, i), hp = f ? Rd32(base + f + 2572) : 0;
    if (p.f != f) p = {f};
    const FState& st = State(i);
    if (hp < 0x10000u || hp >= 0xF0000000u || st.f != f) continue;
    if (st.act != 511 && st.act != 512) p.plays = 0;
    else if (p.plays && (p.plays += Cur().steps) > kLimit) p.plays = 0, Stand(ctx, base, f, true, "his hurt part's motion didn't end");
    p.left = std::max(0, p.left - Cur().steps);
    if (st.act != st.prev_act) {
      const bool leg = st.act == 441 || st.act == 444 || st.act == 471 || st.act == 474, arm = st.act == 442 || st.act == 445 || st.act == 472 || st.act == 475;
      const int part = leg ? 3 : 2, full = int(int16_t(uint16_t(base[hp + 64 + 2 * part]) << 8 | base[hp + 65 + 2 * part]));
      if ((leg || arm) && full > 0 && PartsLeft(base, hp).left[part] * 128 / full < 64) {
        const bool had = p.left > 0;
        if (!had) p.act = leg ? 511 : 512;
        p.left = had && arm ? 0 : kLasts, p.due = true;
        UpdateLogNote(fmt::format("sym: hurt part: fighter {}, {} in act {}{}", i, leg ? "leg" : "arm", st.act,
                                  !had ? "" : arm ? ": SYM takes the mark he has away" : fmt::format(": his mark is renewed, act {}", p.act)));
      }
    }
    if (!p.left) continue;
    if (st.act <= 2) p.due = true;
    const bool stance = st.pose == Pose::Stance || st.pose == Pose::Idle;  // (Fight 0x16a5d0, 1700 to 1799: not walking, not armed)
    if (!p.due || !stance || over || st.paired || st.partner || !Hands(base, f) || OurAct(base, f) || OnVehicle(f) || GimHolds(f)) continue;
    p.due = false;
    const bool plays = TestJumpAct(ctx, base, f, uint32_t(p.act));
    p.plays = plays ? 1 : 0;
    Say(fmt::format("hurt part: fighter {} holds his {}, act {}, {} updates left{}", i, p.act == 511 ? "leg" : "arm", p.act, p.left, plays ? "" : " - NOT THERE"));
  }
}

void ComSpecials(uint8_t* base);
void ComThrows(PPCContext& ctx, uint8_t* base);
// The alarm and the sprinkler of a room that was left: SYM's stage set-up stops all sound. (Fresh sees only the room they come to, and only from the
// second visit on)
void QuietOthers() {
  for (auto& [no, r] : g_sym)
    if (no != RoomNo())
      for (Gim& g : r.gims)
        if (g.se >= 0) Say(fmt::format("the sound of {} stops: its room {} was left", g.name, no)), StopSe(g.se), g.se = -1;
}

// Bystanders who aren't there with many men ('prop person..', the third number of p=: SYM's letter 'h', MakeStgObj 0x14cbe0). Many [C 0x13da24 to
// 0x13db38]: six and more, or the Slobber Knocker with however few. Settled as a room is come to; its weapons with the letter are the core's (world.cpp).
struct Few { int room = -1; bool many = false, again = false; };
Few g_few;
const AtMatchStart g_fresh_few([] { g_few = {}; });

void LeavesOut(PPCContext& ctx, uint8_t* base) {
  const bool built = Cur().set_up_frames >= 30;  // (once more then: by that time every record has its element)
  if (g_few.room == RoomNo() && (g_few.again || !built)) return;
  if (g_few.room != RoomNo()) {
    int men = 0;
    for (int k = 0; k < 8; ++k) men += Man(base, k) != 0;
    g_few = {RoomNo(), men >= 6 || AnywhereMatch(), false};
  }
  g_few.again = built;
  int out = 0;
  for (const Prop& p : Cur().props)
    if (p.kind == "person" && p.params.size() > 2 && p.params[2] != 0.0f) ShowProp(ctx, base, p, !g_few.many), ++out;
  if (built && out) Say(fmt::format("{} bystanders of room {} are {}", out, HctpRoom(), g_few.many ? "left out: many men" : "there"));
}

void Update(PPCContext& ctx, uint8_t* base) {
  if (!Here().bound) Bind(base, Here());
  LeavesOut(ctx, base);
  QuietOthers();
  EndOfIQuit(base), UpdateWords();
  if (Cur().steps == 0) return;  // (the match stands still)
  Blows(base);
  Pains(ctx, base);
  ForTheHolder(base);
  BreaksUp(base);
  ComSpecials(base);
  ComThrows(ctx, base);
  UpdateIQuit(ctx, base);
  UpdateGims(ctx, base);
  UpdateCars(ctx, base);
  UpdateVehicles(ctx, base);
  UpdateTrain(ctx, base);
  UpdateSnow(ctx, base);
  UpdateEffects(ctx, base);
  BreakTest(ctx, base);
  Posts(base);
  UpdateFurniture(ctx, base);
  UpdateSymCamera(base);  // (last, as in SYM: the men and the weapons, the match's camera, the fixed one)
  UpdateFixCamera(ctx, base);
}

bool Fighter(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const FState& st) {
  if (OnVehicle(f) || GimHolds(f) || IQuitFighter(ctx, base, f, st)) return true;
  return GimFighter(ctx, base, f, i, st) || TrainFighter(ctx, base, f, i, st) || WallsFighter(ctx, base, f, i, st);
}

// (what find gave, so that use knows whose it was)
enum class Found { None, Spot, Vehicle };
Found g_found[8];

bool Find(PPCContext&, uint8_t* base, uint32_t f, int i, NearUse* n) {
  Found& found = g_found[i];
  found = Found::None;
  const auto nearer = [&](Found which, bool there, const NearUse& one) {
    if (!there || (found != Found::None && (one.no || (!n->no && one.dist >= n->dist)))) return;
    found = which, *n = one;
  };
  NearUse one;
  nearer(Found::Spot, GimFind(base, f, &one), one);
  one = {};
  nearer(Found::Vehicle, VehicleFind(base, f, &one), one);
  return found != Found::None;
}

bool UseIt(PPCContext& ctx, uint8_t* base, uint32_t f, int i, const NearUse&) {
  switch (g_found[i]) {
    case Found::Spot: return GimUse(ctx, base, f, i);
    case Found::Vehicle: return VehicleUse(ctx, base, f, i);
    case Found::None: break;
  }
  return false;
}

// (SYM's own buttons work a vehicle, R1 gets off: nothing for the core's button)
const char* On(uint32_t f, int) { return OnVehicle(f) || GimHolds(f) ? "" : nullptr; }

void Forget() {
  for (auto& [k, r] : g_sym)
    for (Gim& g : r.gims) StopSe(g.se);
  g_sym.clear(), g_sym_read.clear(), g_small_steps.clear();
  std::fill(std::begin(g_blows), std::end(g_blows), Blow{});
  std::fill(std::begin(g_found), std::end(g_found), Found::None);
  ForgetGims(), ForgetVehicles(), ForgetTrain(), ForgetSnow(), ForgetCars(), ForgetWalls(), ForgetEffects(), ForgetFixCamera(), ForgetIQuit(), ForgetWords();
}

// Back to the ring from a room of a ring match, under black, before anybody is placed (world.cpp RoomSleep, which lets who is in a room act stand and
// starts anew what a match starts anew). What was read from the set stays: the next arrival has Fresh.
void Sleep(PPCContext&, uint8_t* base) {
  SleepTrain(base), SleepGims(), SleepEffects(base), SleepFixCamera();
  ForgetVehicles(), ForgetSnow(), ForgetCars(), ForgetWalls();  // (the vehicles are read from the room's props again)
  std::fill(std::begin(g_pains), std::end(g_pains), Pain{});  // (OURS: in the ring there is none, so no mark comes back from there)
  std::fill(std::begin(g_blows), std::end(g_blows), Blow{});
  std::fill(std::begin(g_found), std::end(g_found), Found::None);
}

// (every visit finds the room as it was read - CMoveStage sets the stage up anew: nothing hit, open, burning or broken is left)
void Fresh(PPCContext& ctx, uint8_t* base, int k) {
  if (k < 0) return void(g_sym_read = g_sym);
  const int no = g_rooms[size_t(k)].number;
  const auto it = g_sym_read.find(no);
  if (it == g_sym_read.end()) return;
  Room_& r = g_sym[no];
  for (Gim& g : r.gims) {
    StopSe(g.se);
    if (const int n = g.shown; g.mark && n >= 0 && size_t(n) < Cur().props.size())  // (what was fading away)
      for (int rec : Cur().props[size_t(n)].recs) FadeRec(ctx, base, rec, 1.0f);
  }
  r = it->second;
}

// How worn a man is, by all four parts together (Level 0x2302e0, halved): 0 with 4/6 and more left, 1 from 2/6, 2 less.
int Worn(const uint8_t* base, uint32_t hp) {
  int left = 0, full = 0;
  for (uint32_t k = 0; k < 8; k += 2) {
    left += int16_t(uint16_t(base[hp + 56 + k]) << 8 | base[hp + 57 + k]);
    full += int16_t(uint16_t(base[hp + 64 + k]) << 8 | base[hp + 65 + k]);
  }
  return full > 0 ? std::max(0, 5 - 6 * std::max(left, 0) / full) / 2 : 0;
}

// Does the computer use a special (ChkSmackUse 0x1f14d0, IsSmackDownGoKakuritu 0x1f1260; re_sym_world.md 3.5 G)? Once an update for each computer
// man, in the match's own thread; 2011's AI asks at any time for the answer (offline from a thread of its own) and asks beside a fresh man too.
// - The gate (his +0x226, Chk_SmackDown 0x221cf0): his button would start one now. He is on his feet with empty hands, nearer than 20, and the
//   other man is dazed (a standing special) or lies (a ground one); a running one (25) asks for no daze. These are 2011's own conditions as well
//   (sub_822DBCD0, sub_822DC188), but from behind 2011 takes a fresh man too, SYM never.
// - The waits: none in his first 1500 updates; after a special 600 from the end of its act, or until he is next hurt, and 750 more.
// - Then 10, 25 or 50 in 100 by how worn the other is, with two in stock 80, 100, 100: a new number each update. It is made from the match's
//   update and his place, not drawn, so that it is the same in both games online.
// - A yes: he presses for 30 updates (Presses; 2011's AI alone let most of them go by, NB19), and the 750 begin with it, used or not.
//   OURS: only as long as the gate stays open too (2011 would start on the fresh man).
struct Uses {
  uint32_t f = 0, mark = 0, spent = 0, act = 0, hit = 0;
  uint32_t yes = 0, until = 0;
  int left = 0, late = 0;
};
Uses g_uses[8];
std::atomic<uint32_t> g_may[8];  // (the update in which he may, 0: he may not)
std::atomic<uint32_t> g_go[8];   // (the update in which the game lets him into one, 0: it doesn't - MayStart)
const AtMatchStart g_fresh_uses([] {
  std::fill(std::begin(g_uses), std::end(g_uses), Uses{});
  for (int i = 0; i < 8; ++i) g_may[i] = 0, g_go[i] = 0;
});

// (2011's situations a move is for, sub_828B8A00: 0, 1 standing from the front, behind; 2 to 7 on a lying man; 16 running. The others need the
// ring. The AI's mind has his moves with them, sub_827FF1B8: from +1956 four times 96 bytes - the kind, 17 and 18 the finishers, .., +16 the 20)
bool GateOpen(uint8_t* base, uint32_t f, const FState& st, uint32_t mind) {
  const uint32_t foe = Rd32(base + f + 2224);
  const int j = foe ? Slot(base, foe) : -1;
  if (j < 0 || foe == f || st.paired || st.weapon || !OnFeet(st.pose)) return false;
  const FState& other = State(j);
  if (other.paired) return false;
  const float away = same::hypot(st.px - other.px, st.pz - other.pz);
  if (away >= 25.0f || std::fabs(st.py - other.py) > 1.7f) return false;  // (the height: SYM's, and 2011's own, sub_822DC188)
  const uint32_t act = Rd32(base + foe + 212) & 0x7FFF;
  const bool dazed = act == 3 || Rd32(base + foe + 604) != 0;  // (sub_821B6768)
  const bool lies = !dazed && (other.pose == Pose::LyingUp || other.pose == Pose::LyingDown || act == 5 || act == 6);
  for (uint32_t row = mind + 1956; row < mind + 1956 + 4 * 96; row += 96) {
    const uint32_t kind = Rd32(base + row);
    if ((kind != 17 && kind != 18) || !Rd32(base + row + 4)) continue;
    const auto is_for = [&](uint32_t s) { return Rd32(base + row + 16 + 4 * s) != 0; };
    if (st.pose == Pose::Run) {
      if (is_for(16) && (dazed || OnFeet(other.pose))) return true;
      continue;
    }
    if (away >= 20.0f) continue;
    if (dazed && (is_for(0) || is_for(1))) return true;
    for (uint32_t s = 2; lies && s <= 7; ++s)
      if (is_for(s)) return true;
  }
  return false;
}

void ComSpecials(uint8_t* base) {
  static constexpr int kChance[2][3] = {{10, 25, 50}, {80, 100, 100}};
  const uint32_t now = Rd32(base + kMatchFrames);
  for (int i = 0; i < 8; ++i) {
    Uses& u = g_uses[i];
    const uint32_t f = Man(base, i), mind = f && Com(base, f) ? MindOf(base, f) : 0;
    if (!mind) {
      g_may[i] = 0, g_go[i] = 0;
      continue;
    }
    const LastHit hit = LastHitOn(base, f);
    uint32_t spent = 0;
    const int stock = SpecialsInStock(base, f, &spent);
    if (u.f != f) u = {f, now + 750, spent, 0, hit.frame};
    const FState& st = State(i);
    const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
    if (spent != u.spent) u.spent = spent, u.left = 600, u.act = 0, u.late = 60, u.until = 0;
    if (hit.frame != u.hit) u.hit = hit.frame, u.left = 0;  // (hurt: only the 750 are left)
    if (u.left > 0) {
      // (paid for as it starts: its act is the first he isn't on his feet in; the 600 stand still while it plays, 0x2246b0)
      if (u.late > 0 && !u.act) --u.late, u.act = OnFeet(st.pose) ? 0 : act;
      else if (!u.act || act != u.act) u.act = 0, u.late = 0, --u.left;
      u.mark = now;
    }
    const uint32_t foe = Rd32(base + f + 2224), hp = foe ? Rd32(base + foe + 2572) : 0;
    const bool open = stock > 0 && hp >= 0x10000u && hp < 0xF0000000u && GateOpen(base, f, st, mind);
    if (open && now > u.until && int32_t(now - u.mark) > 750) {
      uint32_t n = (now * 9u + uint32_t(i)) * 2654435761u;
      n = (n ^ n >> 15) * 2246822519u;
      if (int((n >> 16) % 100) < kChance[std::min(stock, 2) - 1][Worn(base, hp)]) {
        u.yes = u.mark = now, u.until = now + 30;
        UpdateLogNote(fmt::format("sym: fighter {} may use his special: {} in stock, fighter {} worn {} of 2, in act {}, {:.1f} away", i, stock,
                                  Slot(base, foe), Worn(base, hp), Rd32(base + foe + 212) & 0x7FFF,
                                  same::hypot(st.px - RdF(base + foe + 288), st.pz - RdF(base + foe + 296))));
      }
    }
    g_may[i] = open && u.yes && now <= u.until ? now : 0;
    // (OURS: after a yes 45 updates more to get there; from his feet only while the gate is open, once he has hold of the man however that goes on.
    // The payments seen came 23 to 33 updates after the yes. 0 as soon as he has paid)
    g_go[i] = u.until && now <= u.until + 45 && (open || !OnFeet(st.pose)) ? now : 0;
  }
}

// (asked by 2011's AI, offline from its own thread: it only reads)
bool Special(uint8_t* base, uint32_t f) {
  const int i = Slot(base, f);
  const uint32_t may = i >= 0 ? g_may[i].load() : 0;
  return may && Rd32(base + kMatchFrames) - may <= 1;
}

// 2011's AI has a second question, "is his meter full?" (sub_82801D60, asked by its lists without his moves): the gate above never saw it, and
// KANE did two finishers 453 updates apart (m6_furn2, 25 Dec). So the same rule at the door itself, by which every special begins: sub_822D04B8.
bool MayStart(uint8_t* base, uint32_t f) {
  if (!f || !RoomNumbers() || !Cur().game || Cur().game->special != &Special) return true;
  if (!Com(base, f) || SpecialsInStock(base, f, nullptr) < 0 || svr2011::InfiniteFinishersOn()) return true;
  const int i = Slot(base, f);
  const uint32_t go = i >= 0 ? g_go[i].load() : 0;
  return i < 0 || (go && Rd32(base + kMatchFrames) - go <= 1);
}

// SYM's computer presses the button itself after a yes (CComAction_SmackDown 0x23e350). 2011 looks for a man's move by a record of its own, 'way':
// +0 the man, +12 is the button pressed, +20 the kind of move. Its AI has its own word for a press and seldom gave it in time (8 yes, 6 specials beside one
// lying in act 284; 13 yes, none beside the others: m9, NB19). So here for him: pressed. 2011 still asks everything it asks of a person.
void Presses(uint8_t* base, uint32_t way) {
  const uint32_t f = Rd32(base + way);
  if (!f || Rd32(base + way + 12) || !RoomNumbers() || !Cur().game || Cur().game->special != &Special) return;
  if (!Com(base, f) || SpecialsInStock(base, f, nullptr) < 1 || svr2011::InfiniteFinishersOn() || !Special(base, f)) return;
  Wr32(base + way + 12, 1), Wr32(base + way + 20, 0);
}

// The computer throws what he holds (command 34/3, CComAction_WPThrow 0x23b300; MOVES.PAC COM4, all 43 tables alike): 10 in 100 beside one who is dazed on
// his feet, 40 at a man on a ladder; never at one far off, and one who lies has rows before it. Nearer than 14, as the covers' rows.
// [G] One draw as it comes to that, and again after 150 updates of it. With the core's throw, as a person's (Square).
struct Hurl { uint32_t f = 0; int t = 0; };
Hurl g_hurls[8];
const AtMatchStart g_fresh_hurls([] { std::fill(std::begin(g_hurls), std::end(g_hurls), Hurl{}); });
void ComThrows(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    Hurl& h = g_hurls[i];
    const uint32_t f = Man(base, i), foe = f && Com(base, f) && !Hands(base, f) ? Rd32(base + f + 2224) : 0;
    const int j = foe && foe != f ? Slot(base, foe) : -1;
    if (h.f != f) h = {f};
    // (I QUIT: when he throws the microphone, model 142, its own table says: IQuitCom)
    if (const uint32_t slot = foe ? Rd32(base + f + 1828) : 72, w = slot < 72 ? Rd32(base + 0x82DE0220 + 4 * slot) : 0; w && Rd32(base + w + 80) == 142 && svr2011::SymIQuitMatch(base)) continue;
    const FState& st = State(i);
    const auto now = [&] {  // -> his chance, 0: it isn't that
      if (j < 0 || st.paired || OurAct(base, f) || (st.pose != Pose::Stance && st.pose != Pose::Idle && st.pose != Pose::Walk)) return 0;
      const FState& other = State(j);
      if (other.paired || same::hypot(st.px - other.px, st.pz - other.pz) >= 14.0f) return 0;
      const uint32_t ours = OurAct(base, foe);
      if (ours == 12503 || ours == 13903) return 40;
      const bool dazed = (other.act & 0x7FFF) == 3 || Rd32(base + foe + 604) != 0;
      return dazed && !Lying(other.pose) && std::fabs(st.py - other.py) <= 1.7f ? 10 : 0;
    };
    const int chance = now();
    if (!chance) {
      h.t = 0;
      continue;
    }
    if (h.t++ % 150) continue;
    const bool yes = RoomRand() % 100 < chance;
    UpdateLogNote(fmt::format("sym: fighter {} could throw his weapon at fighter {}, {} in 100: {}", i, j, chance, yes ? "yes" : "no"));
    if (yes && ThrowHeldWeapon(ctx, base, i, 15090, YawToward(RdF(base + foe + 288) - st.px, RdF(base + foe + 296) - st.pz)))
      Say(fmt::format("fighter {} (the computer) throws his weapon at fighter {}", i, j));
  }
}

// What a computer man does beside one who is down (re_sym_world.md 3.5: MOVES.PAC COM4, the commonest tables; Level 0x2302e0): by the health of
// the one who LIES, all four parts together - 5 less a sixth part of it each, halved; a part empty: the last. In the big down (the core's),
// and as long as he lies after a finisher (SmackDownedDown 0x16c6b0), always the cover.
bool DownThere(uint8_t* base, uint32_t, uint32_t foe, svr2011::DownChoice& c) {
  static constexpr int kCover[3] = {5, 10, 10}, kTaunts[3] = {0, 10, 5};
  const uint32_t hp = Rd32(base + foe + 2572);
  if (hp < 0x10000u || hp >= 0xF0000000u) return false;
  const int column = EmptyParts(base, hp) ? 2 : Worn(base, hp);
  const LastHit hit = LastHitOn(base, foe);
  const uint32_t act = hit.by == foe ? 0 : hit.act;  // (his own missed dive is no finisher on him: 0x16c730)
  const bool holder = svr2011::HctpTitleHolder(base) >= 0;  // (its match with a time limit: 5 whatever his health)
  c = {holder ? 5 : kCover[column], 30, 20, 30, kTaunts[column], act >= 3500 && act <= 3849};  // (2011's finishers, sub_8221F858)
  if (svr2011::SymIQuitMatch(base)) c.cover = 0, c.sure = false;  // (no pins: his cover command is the microphone's, sym_iquit.cpp)
  return true;
}

void Sums(const uint8_t* base, uint32_t sum[5]) {
  Sum men{sum[0]}, room{sum[1]}, objects{sum[2]}, weapons{sum[3]}, random{sum[4]};
  for (const Blow& b : g_blows) men.All(Who(base, b.f), b.was);
  for (const Goes& g : g_goes) men.All(g.to, g.beside);
  for (const Breaks& b : g_breaks) men.All(b.to);
  for (const Uses& u : g_uses) men.All(Who(base, u.f), u.mark, u.left, u.until);
  for (const Hurl& h : g_hurls) men.All(Who(base, h.f), h.t);
  for (const Breaks& b : g_breaks) men.All(Who(base, b.f), b.to, b.t, b.run, b.idle, b.away);
  for (const Pain& p : g_pains) men.All(Who(base, p.f), p.left, p.due, p.act, p.plays);
  room.All(RoomNo(), Here().bound, Here().settled);
  SumIQuit(base, men), SumWalls(base, men), SumCars(base, men), SumGims(base, men, objects), SumVehicles(base, objects), SumTrain(base, objects);
  SumFurniture(objects), SumSnow(base, weapons), SumFixCamera(base, room, random), SumSymCamera(room);
  sum[0] = men.v, sum[1] = room.v, sum[2] = objects.v, sum[3] = weapons.v, sum[4] = random.v;
}

// (by name: two branches add a last field each, and a merge could put them in either order)
constexpr RoomGame kSym = {
    .name = "sym", .line = Line, .update = Update, .fighter = Fighter, .find = Find, .use = UseIt, .on = On, .forget = Forget, .fresh = Fresh,
    .light = LightHere, .way = ComWay, .step = StepSound, .sums = Sums, .down = DownThere, .special = Special, .hits = SnowHits,
    .rider = StrikerReach, .seated = SeatedInVehicle, .sleep = Sleep, .com = ComWord, .floor = StairsFloor, .strike = IQuitStrike,
};
[[maybe_unused]] const bool g_registered = (RegisterRoomGame(&kSym), true);

constexpr ActOf kActs[] = {
    {319, 0, 13916, End::FloorUp},    {330, 0, 13930, End::FloorUp},   {340, 0, kHitByObject, End::FloorUp},
    {341, 0, 13918, End::FloorUp},    {342, 0, 13919, End::FloorUp},   {380, 0, 13917, End::Feet},
    {664, 0, 12504, End::FloorUp},    {678, 0, 13912, End::Hold},      {678, 112, 13915, End::FloorDown},
    {679, 0, 13902, End::FloorUp},    {1657, 0, 13904, End::Hold},     {1658, 0, 13905, End::Hold},
    {1659, 0, 13906, End::FloorUp},   {1660, 0, 13907, End::Hold},     {1661, 0, 13908, End::Hold},
    {1662, 0, 13909, End::Hold},      {1663, 0, 13910, End::FloorDown}, {3381, 0, 13920, End::Feet},
    {15475, 1, 13922, End::Feet},
};

}  // namespace

Room_& Here() { return g_sym[RoomNo()]; }

void SceneBegins(PPCContext& ctx, uint8_t* base) {
  Sleep(ctx, base);
  TrainAway(ctx, base);
  Say("the winner's scene: the room's own things are put away, the traffic goes on");
}
void SceneRuns(PPCContext& ctx, uint8_t* base) {
  if (Here().bound) SceneTraffic(ctx, base);
}

void Say(const std::string& s) {
  REXLOG_INFO("sym: {}", s);
  UpdateLogNote("sym: " + s);
}

// (nobody while a gate's scene runs: SYM's waiting men are hidden and out of everything's reach, the leaver plays his act)
// (nor one who waits at the ring)
uint32_t Man(uint8_t* base, int i) { return DoorSceneActive() ? 0 : RoomChar(base, uint32_t(i)); }
uint32_t LastBlow(uint8_t* base, uint32_t f) {
  const int i = Slot(base, f);
  return i >= 0 && g_blows[i].f == f ? g_blows[i].was : 0;
}
void HurtsAs(uint8_t* base, uint32_t f, uint32_t blow) { Wr32(base + f + 2180, blow << 12 | (Rd32(base + f + 2180) & 0xFFFu)); }
bool Com(uint8_t* base, uint32_t f) { return ComputerMan(base, f); }
bool Hands(uint8_t* base, uint32_t f) { return Rd32(base + f + 1828) == 0xFFFFFFFFu; }

int PropIndex(const std::string& name) {
  for (size_t k = 0; k < Cur().props.size(); ++k)
    if (Cur().props[k].name == name) return int(k);
  return -1;
}

float Area::Distance(float x, float z, float* dx, float* dz) const {
  const float rx = x - cx, rz = z - cz, along = rx * ux + rz * uz, across = rz * ux - rx * uz;
  const float a = along - std::clamp(along, -hx, hx), b = across - std::clamp(across, -hz, hz);
  if (dx) *dx = -(a * ux - b * uz);
  if (dz) *dz = -(a * uz + b * ux);
  return same::hypot(a, b);
}

float Mover::Step(float at_, float to, bool go) {
  t = std::clamp(t + (go ? 1 : -1), 0, n);
  const float limit = top * (t >= n ? 1.0f : float(t + 1) / float(n + 1));
  return !go && t == 0 ? 0.0f : std::clamp((to - at_) * f, -limit, limit);
}

const ActOf* FindAct(int act, int x) {
  for (const ActOf& a : kActs)
    if (a.act == act && a.x == x) return &a;
  return nullptr;
}

bool Play(PPCContext& ctx, uint8_t* base, uint32_t f, int act, const char* why, std::optional<float> yaw, int x) {
  const float px = RdF(base + f + 288), py = RdF(base + f + 292), pz = RdF(base + f + 296), way = yaw.value_or(RdF(base + f + 276));
  // (in the air it is always the fall: 2011's own, whose landing the core knows)
  if (act == 660) {
    if (!TestJumpAct(ctx, base, f, 660)) return false;
    PlaceFighter(base, f, px, RdF(base + f + 292), pz, way);
    return true;
  }
  const ActOf* a = FindAct(act, x);
  if (!a) {
    Say(fmt::format("act ({}, {}) has no key ({})", act, x, why));
    return false;
  }
  if (!StartAct(ctx, base, f, {.key = a->key, .end = a->end}, why)) return false;
  PlaceFighter(base, f, px, py, pz, way);
  return true;
}

void Hurts(uint8_t* base, uint32_t f, uint32_t head, uint32_t body, uint32_t arms, uint32_t legs) {
  Wr32(base + f + 2180, head << 27 | body << 22 | arms << 17 | legs << 12 | (Rd32(base + f + 2180) & 0xFFFu));
}

// The walk (20500) and its like do not start from +288: the 'eMad' data keeps a place for each of its six tracks (+3680, 832 apart) and
// writes +288 from it every update. The game's own correction out of a wall (sub_821E6998) moves both, by sub_8239F620(*(f+2600), step), and
// so does its placing (sub_8237DA18) [C asm]. Without that a man held at the train's side went on into it in that place, 8 deep
// within a second, and came out on the other side [C exe_s7, s7d_ride u 990-1004].
// His physics body and root stand at his place while he walks, and PlaceBody puts them there. In a swing, a blow or a throw they are up to 30 off it, and
// jumped there and back on every update he was moved (m10_slidegap 1343, m10_gaterows 2258 and 7234; drawn right): then they go the same step.
void MoveMan(uint8_t* base, uint32_t f, float x, float z) {
  const float dx = x - RdF(base + f + 288), dz = z - RdF(base + f + 296);
  const uint32_t body = Rd32(base + f + 304);
  const bool off = body >= 0x10000u && body < 0xF0000000u && same::hypot(RdF(base + body) - RdF(base + f + 288), RdF(base + body + 8) - RdF(base + f + 296)) > 0.5f;
  constexpr uint32_t kCopies[] = {0, 704, 768};
  float was[3][3] = {};
  for (int n = 0; off && n < 3; ++n)
    for (uint32_t k = 0; k < 3; ++k) was[n][k] = RdF(base + body + kCopies[n] + 4 * k);
  PlaceBody(base, f, x, RdF(base + f + 292), z, RdF(base + f + 276));
  for (int n = 0; off && n < 3; ++n)
    WrF(base + body + kCopies[n], was[n][0] + dx), WrF(base + body + kCopies[n] + 4, was[n][1]), WrF(base + body + kCopies[n] + 8, was[n][2] + dz);
  if (off) PlaceRoot(base, f, was[0][0] + dx, was[0][1], was[0][2] + dz);  // (at the hips, as PlaceBody has it)
  if (BackstageWalk(Rd32(base + f + 212) & 0x7FFF)) return;  // (PlaceBody has moved them: fighter.cpp MoveWalk)
  const uint32_t own = Rd32(base + f + 2600);
  if (Rd32(base + f + 92) != 0 || own < 0x10000u || own >= 0xF0000000u) return;
  for (uint32_t k = 0; k < 6; ++k) {
    const uint32_t at = own + 3680 + 832 * k;
    WrF(base + at, RdF(base + at) + dx), WrF(base + at + 8, RdF(base + at + 8) + dz);
  }
}

namespace {

// Out of 'a' and 3 off it, from x, z -> was he in it?
bool OutOf(const Area& a, float* x, float* z) {
  constexpr float kBody = 3.0f;  // (as the core's moving.cpp)
  const float rx = *x - a.cx, rz = *z - a.cz;
  float along = rx * a.ux + rz * a.uz, across = rz * a.ux - rx * a.uz;
  const float px = a.hx + kBody - std::fabs(along), pz = a.hz + kBody - std::fabs(across);
  if (px <= 0 || pz <= 0) return false;
  // Past a corner: round it, by the distance to the corner (SYM's own rule, PlaceStandard 0x2c9c10; re_sym_world.md 2.6). (The nearer side alone kept a man beside the train's edge before its front:
  // 1 forward on every update, 80 in all, never aside [exe_s9, s9_edge u 2285-2366])
  const float ex = std::fabs(along) - a.hx, ez = std::fabs(across) - a.hz, d = same::hypot(ex, ez);
  if (ex > 0 && ez > 0) {
    if (d >= kBody) return false;
    along += std::copysign(ex * (kBody / d - 1), along), across += std::copysign(ez * (kBody / d - 1), across);
  } else if (px < pz) {
    along += std::copysign(px, along);
  } else {
    across += std::copysign(pz, across);
  }
  *x = a.cx + along * a.ux - across * a.uz, *z = a.cz + along * a.uz + across * a.ux;
  return true;
}

// How much of the step dx, dz a man at x, y, z can go before a wall of the room is in his way, 0 to 1. (A wall he only stands at or goes along isn't.)
float UpToWall(PPCContext& ctx, uint8_t* base, float x, float y, float z, float dx, float dz) {
  constexpr float kFeet = 3.0f, kUp = 8.0f, kStep = 0.5f;  // (3: the ball SYM has at a man's feet, ActionLink__8CReflect 0x2cb4b0; 8 up, as the core's sweep)
  const float d = same::hypot(dx, dz);
  if (!std::isfinite(d) || d < 0.01f) return 1.0f;
  const int n = std::min(80, int(std::ceil(d / kStep)));
  for (int k = 1; k <= n; ++k) {
    const float t = float(k) / float(n), cx = x + dx * t, cz = z + dz * t;
    float c[3] = {cx, y - kUp, cz};
    if (StageSphere(ctx, base, c, kFeet, 1) <= 0) continue;
    const float px = c[0] - cx, pz = c[2] - cz;
    if (px * dx + pz * dz < -0.3f * same::hypot(px, pz) * d) return float(k - 1) / float(n);
  }
  return 1.0f;
}

}  // namespace

float UpToWalls(PPCContext& ctx, uint8_t* base, uint32_t f, float dx, float dz) {
  const float y = RdF(base + f + 292), t = UpToWall(ctx, base, RdF(base + f + 288), y, RdF(base + f + 296), dx, dz);
  float hips[3];
  return HipsOf(base, f, hips) ? std::min(t, UpToWall(ctx, base, hips[0], y, hips[2], dx, dz)) : t;
}

void PushedAt(uint8_t* base, int i, uint32_t f, float* x, float* z) {
  *x = RdF(base + f + 288), *z = RdF(base + f + 296);
  float hips[3];
  if (State(i).paired && !Arriving(f) && HipsOf(base, f, hips)) *x = hips[0], *z = hips[2];
}
void PushMan(uint8_t* base, int i, uint32_t f, float dx, float dz) {
  if (State(i).paired) PushWhole(base, f, dx, dz);
  else MoveMan(base, f, RdF(base + f + 288) + dx, RdF(base + f + 296) + dz);
}

int PushOut(uint8_t* base, const Area& a, uint32_t skip, const char* what) {
  int n = 0;
  constexpr float kOnTop = 1.0f, kHeight = 18.0f;  // (as the core's moving.cpp)
  for (int i = 0; i < 8; ++i) {
    const uint32_t f = Man(base, i);
    // (who is shut in the train is held in it by KeepIn: its shut side threw him out by 18 on every update, and he was put back
    // [exe_s8, s8_wall 17:15:21-23])
    if (!f || f == skip || OurAct(base, f) || OnTrain(f)) continue;
    const float y = RdF(base + f + 292);
    if (y <= a.y0 + kOnTop || y - kHeight >= a.y1) continue;
    float x = 0, z = 0;
    PushedAt(base, i, f, &x, &z);
    float nx = x, nz = z;
    if (!OutOf(a, &nx, &nz)) continue;
    PushMan(base, i, f, nx - x, nz - z);
    ++n;
    if (g_log) REXLOG_INFO("sym: {} pushes fighter {} by {:.2f} {:.2f}", what, i, nx - x, nz - z);
  }
  return n;
}

void PutWeapon(uint8_t* base, uint32_t w, float x, float y, float z) {
  WrF(base + w + 288, x), WrF(base + w + 292, y), WrF(base + w + 296, z);
  const uint32_t body = Rd32(base + w + 304);
  if (body >= 0x40000000u && body < 0xA0000000u) WrF(base + body, x), WrF(base + body + 4, y), WrF(base + body + 8, z);
}

bool AnyoneIn(uint8_t* base, const Area& a, uint32_t skip1, uint32_t skip2, float up) {
  for (int i = 0; i < 8; ++i)
    if (const uint32_t f = Man(base, i); f && f != skip1 && f != skip2 && a.Has(RdF(base + f + 288), RdF(base + f + 296)) &&
                                         RdF(base + f + 292) > a.y0 - up && RdF(base + f + 292) < a.y1 + up)
      return true;
  return false;
}

bool RoomWeapon(const uint8_t* base, uint32_t w) { return HctpRoomMatch() || svr2011::AccessRoomPlace(RdF(base + w + 288), RdF(base + w + 296)); }

bool WeaponIn(uint8_t* base, const Area& a) {
  for (uint32_t k = 0; k < 72; ++k)
    if (const uint32_t w = Rd32(base + 0x82DE0220 + 4 * k); w && !Rd32(base + w + 96) && a.Has(RdF(base + w + 288), RdF(base + w + 296)) &&
                                                           std::fabs(RdF(base + w + 292) - a.y1) < 20.0f)
      return true;
  return false;
}

}  // namespace svr2011::sym

// sub_822D04B8(man): has he a finisher ready (his meter full)? Asked where a move is chosen, at its price and by the AI. Nothing else is changed: his
// meter is still drawn full. For a computer man in SYM's rooms no, until SYM's rule lets him (ComSpecials).
REX_EXTERN(__imp__sub_822D04B8);
REX_HOOK_RAW(sub_822D04B8) {
  if (svr2011::sym::MayStart(base, ctx.r3.u32)) return __imp__sub_822D04B8(ctx, base);
  ctx.r3.u64 = 0;
}

// sub_822DA470(way): the last of 2011's three looks at the things round a man (a table, a wall ..) before it looks for his move by the other man, sub_822DBCD0
// and sub_822DC188. What is pressed only from here on starts a special or nothing.
REX_EXTERN(__imp__sub_822DA470);
REX_HOOK_RAW(sub_822DA470) {
  const uint32_t way = ctx.r3.u32;
  __imp__sub_822DA470(ctx, base);
  if (!ctx.r3.u32) svr2011::sym::Presses(base, way);
}
