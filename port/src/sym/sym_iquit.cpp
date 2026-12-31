// SYM's I QUIT in its backstage rooms (rule 40): two men, no pins, holds don't win; one microphone, and who has it asks the man who is down.
// Read: IQuit 0x169b70, MakeWeaponMic 0x13c780, the end TransactionCase 0x228984, ChkFinish 0x230580, the places WazaStartPos 0x154e30 (10, 11, 20, 21).
// - The microphone lies halfway between the two in x, in z and height at the first man, at the start and in every room they come to (Station: a place of its own).
// - Who holds it, on his feet and not running, presses circle (here B) nearer than 20 to a man who lies or is on all fours, on his height: his time on the
//   floor is over, and the pair act 1005 (from behind his facing) or 1105. A man on his front is turned over first, 1050 or 1150.
// - At update 160 of 1005, 165 of 1105, ChkFinish decides by his weakest part, the last blow's power and his empty parts + 2: he quits and has lost, or
//   the act and the match go on. After it the one who was asked gets up by himself, act 39; until update 380 both fall, act 660, once they are more
//   than 5 apart in height (0x2289c4).
// - The computer's man: re_sym_world.md 3.4 and sym-rules' reading of the command tables; he also strikes with the microphone and throws it.
// - A microphone nobody can have any more comes back (GuardMic): OURS, SYM has no such rule. Test aid SVR2011_TEST_SYM_IQUIT_LOST=1 or 2.
// A set without these motions (13950 to 13953): 2011's own question by itself, as iquit.cpp has it: motion 203, there the referee's, here his who asks,
//   the other kept lying as he lies; the same time and the same test, then both are let go.
// - Circle with nobody down before him: the grapple with the microphone, 15250 (CaseWeaponFight 0x22f910). It touches a man who stands in front: the pair act
//   15251, he keeps the microphone, the other lies [sym-rules, not played]. 2011 has both acts and goes from one to the other itself (sub_8221FFD8 [C asm]).
//   Reversed, it is 15490 by 2011 itself: the other has the
//   microphone then (+1828). So who has it is always asked (HasMic), never kept. SVR2011_TEST_SYM_IQUIT_GRAPPLE=0: without it.
// Not here: SYM's picture at the end (LoopResult 0x138ab0). Whether it is such a match, no pins and no giving up to holds: match_types.cpp (SymIQuitMatch).
// Nothing is read that is one PC's own, but it is an offline match for now. Test aid SVR2011_TEST_SYM_IQUIT_ASK=yes or no: the answer to every question.
// (Written, not built, not played.)
#include "sym/sym.h"

#include "backstage_normal.h"
#include "generated/default/svr2011_init.h"
#include "match_types.h"

REX_EXTERN(sub_82397228);  // (a man's motion: r3 who, r4 which)
REX_EXTERN(sub_82396E80);  // (an act of his: r3 who, r4 which, r5 x, r6 y, f1 the frame it starts at)
REX_EXTERN(sub_8269DFB0);  // (a part of an object by its tag: r3 the object + 1120, r4 the tag)
REX_EXTERN(sub_82191A98);  // (the slot of the weapon a man could pick up, -1 none)

namespace svr2011::sym {

namespace {

constexpr int kMic = 142;  // (OURS: 2011's own model; SYM's is its weapon type 2)
constexpr uint32_t kWeaponObjects = 0x82DE0220, kTarget = 2224, kLost = 447, kBeatenBy = 448, kPerson = 1156, kHeld = 1828, kLyingLeft = 1760;
constexpr uint32_t kOver = 0x82E3DF20;
constexpr uint32_t kAsking = 203;  // (iquit.cpp)
constexpr float kReach = 20.0f, kLevel = 1.7f, kBeside = 15.0f;

// (SYM's act, our key of it, when it is over or decides, the frames of the other man's side; sym_iquit.py puts the motions there)
struct Motion { int act; uint32_t key; float at; int his = 0; };
constexpr Motion kAsks[2] = {{1105, 13951, 165.0f, 193}, {1005, 13950, 160.0f, 206}};    // (from the side he faces, from the other)
constexpr Motion kTurns[2] = {{1150, 13953, 91.0f}, {1050, 13952, 83.0f}};     // (the one before the question of the same row)

constexpr uint32_t kGetUp = 13954;  // (SYM's 39)

struct Question {
  uint32_t by = 0, man = 0;
  int row = 0;        // of kAsks and kTurns
  bool turning = false, said = false;
  bool own = false;   // 2011's question: no pair act
  int t = 0;          // ... updates of it
  uint32_t lies = 0;  // ... the motion he lies in
  bool up = false;        // (SYM's: his side is over)
  int late[2] = {};       // (... updates each stood on his last frame)
};
Question g_ask;
int g_clings = 0;  // (FreeMic)
// The guard for a microphone nobody can have any more (OURS, by Main's order of 29 Dec: such a match must be able to end; SYM has nothing of the kind)
struct Lost {
  uint32_t w = 0;           // the one of this room, last seen
  float x = 0, z = 0;       // where it lay then
  float best = 1.0e9f;      // the nearest anybody has come since it lies there
  int gone = 0, tries = 0;  // updates without any; updates somebody tried to get to it and came no nearer
  int wait = 0;             // ... the two aren't on one height yet
  int asks[8] = {};         // (a player's A close to it counts for a while)
};
Lost g_lost;
struct Back { uint32_t w = 0; int t = 0; };
Back g_back;  // (for the log alone: one that came back, and the updates since)
int g_lost_test = 0;  // (SVR2011_TEST_SYM_IQUIT_LOST: updates it has lain, -1: done)
int g_mic_room = -1;  // (the room it was made in, -1: not yet in this one)

enum class Does { Nothing, Fetch, Strike, Wait, Walk, Circle, Back, Run, Own, Grapple };  // (Own: 2011's own man for a while)
struct Mind {  // (the computer's man)
  uint32_t f = 0;
  Does does = Does::Nothing;
  int t = 0, lasts = 0;  // updates of it, and how many it goes on
  int press = 0;         // (Fetch: beside it; Strike: since the first press)
  int rest = 0;          // no draw for so long
  int side = 1;          // (Circle)
  float gap = 0;         // Fetch: the nearest he has come ...
  int gap_t = 0;         // ... and how long ago
  bool cant = false;     // he has given it up, as long as his rest goes on
};
Mind g_minds[8];
struct End_ { int t = 0; bool quit = false; };  // (updates since the match was decided, and whether by a man who gave up)
End_ g_end;

void Reset() {
  g_ask = {}, g_clings = 0, g_mic_room = -1, g_end = {}, g_lost = {}, g_lost_test = 0, g_back = {};
  std::fill(std::begin(g_minds), std::end(g_minds), Mind{});
}
const AtMatchStart g_fresh_iquit([] { Reset(); });

bool Over(const uint8_t* base) { return Rd32(base + kOver) != 0; }
uint32_t Stats(const uint8_t* base, uint32_t f) {
  const uint32_t hp = Rd32(base + f + 2572);
  return hp >= 0x10000u && hp < 0xF0000000u ? hp : 0;
}
uint32_t HeldOf(const uint8_t* base, uint32_t f) {
  const uint32_t slot = Rd32(base + f + kHeld), w = slot < 72 ? Rd32(base + kWeaponObjects + 4 * slot) : 0;
  return w && Rd32(base + w + 96) == f ? w : 0;
}
bool HasMic(const uint8_t* base, uint32_t f) {
  const uint32_t w = HeldOf(base, f);
  return w && Rd32(base + w + 80) == uint32_t(kMic);
}
// The one that lies in this room, 0: none does.
uint32_t MicLies(uint8_t* base) {
  for (uint32_t k = 0; k < 72; ++k) {
    const uint32_t w = Rd32(base + kWeaponObjects + 4 * k);
    if (w && Rd32(base + w + 80) == uint32_t(kMic) && !HeldWeapon(base, k) && !Rd32(base + w + 2596) && RdF(base + w + 292) < 500.0f && RoomWeapon(base, w)) return w;
  }
  return 0;
}
// The two: the other man of f, 0 none.
uint32_t Other(uint8_t* base, uint32_t f) {
  for (int k = 0; k < 8; ++k)
    if (const uint32_t m = Man(base, k); m && m != f && !base[m + 446] && !SpecialReferee(base, m)) return m;
  return 0;
}

// (its place, the same for a new one)
std::array<float, 3> MicPlace(const uint8_t* base, uint32_t a, uint32_t b) {
  // (Station: -70, -12, 70 in SYM's places; ours are turned half round about its 0, 0)
  if (float zx, zz; (RoomNo() == 123 || HctpRoom() == 123) && SymZero(&zx, &zz)) return {zx + 70.0f, -12.0f, zz - 70.0f};
  return {(RdF(base + a + 288) + RdF(base + b + 288)) * 0.5f, RdF(base + a + 292), RdF(base + a + 296)};  // (his height and z, only x is halfway [C 0x13c780])
}
void MakeMic(PPCContext& ctx, uint8_t* base) {
  constexpr int kAfter = 12;  // (OURS: the room's own weapons are noted by then, world.cpp FirstRoomWeapons)
  if (Cur().set_up_frames < kAfter) return void(g_mic_room = -1);
  if (g_mic_room == RoomNo() || Over(base)) return;
  const uint32_t a = Man(base, 0), b = a ? Other(base, a) : 0;
  if (!a || !b) return;
  g_mic_room = RoomNo(), g_lost = {};
  if (HasMic(base, a) || HasMic(base, b) || MicLies(base)) return Say("I QUIT: the microphone is here already");
  const auto [x, y, z] = MicPlace(base, a, b);
  const bool made = SpawnWeapon(ctx, base, kMic, x, y, z);
  Say(fmt::format("I QUIT: the microphone at ({:.0f} {:.0f} {:.0f}) in room {}{}", x, y, z, HctpRoom(), made ? "" : " - NOT MADE"));
}

// Can f be asked, can he be turned over? (Down 0x16a430: on his back, on his front, on all fours)
bool IsDown(uint8_t* base, uint32_t v, const FState& st) {
  return !st.paired && !st.partner && !OurAct(base, v) && !GimHolds(v) && !OnVehicle(v) &&
         (st.pose == Pose::LyingUp || st.pose == Pose::LyingDown || (st.pose == Pose::Down && (st.act & 0x7FFF) == 2));
}
bool MayAsk(uint8_t* base, uint32_t f, const FState& st) {
  return !g_ask.by && !Over(base) && !st.paired && !st.partner && !OurAct(base, f) && !GimHolds(f) && !OnVehicle(f) && HasMic(base, f) &&
         (st.pose == Pose::Stance || st.pose == Pose::Idle || st.pose == Pose::Walk);
}

// Both in their places, `row` of the motions: he sits 15 from him, on the side he comes from, and looks as he looks (from behind his facing) or at him.
void Place(uint8_t* base, uint32_t f, uint32_t v, int row, float yaw) {
  const float x = RdF(base + v + 288), y = RdF(base + v + 292), z = RdF(base + v + 296), side = row ? -kBeside : kBeside;
  PlaceFighter(base, v, x, y, z, yaw);
  PlaceFighter(base, f, x + side * FacingX(yaw), y, z + side * FacingZ(yaw), row ? yaw : std::remainder(yaw + kPi, 2 * kPi));
}

// (for the first run: does the pair act or its end let the microphone fall?)
void NoteMic(const uint8_t* base, uint32_t f, const char* when) {
  Say(fmt::format("I QUIT: the microphone {}: slot {}, {}", when, int32_t(Rd32(base + f + kHeld)), HasMic(base, f) ? "in his hand" : "NOT in his hand"));
}

bool Asks(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t v, int row, float yaw) {
  const Motion& m = kAsks[row];
  // (Hold for both: the other one's side is 20 frames shorter, and its end by the core would cut his short. Both sides jump on by themselves at their
  // ends, he to 15020 with the microphone, the other to 13954; Goes helps where one doesn't)
  // (He lies on his back by now. The motion's first command, sub_822CBD00, has him turned over first by 1050 or 1150 where this word is 0; 2011 writes it before
  // its own moves on a man who lies, sub_8221A628 [C asm]. Ours never did: whatever the last such move had left there)
  constexpr uint32_t kLiesUp = 1832;
  const uint32_t was = Rd32(base + f + kLiesUp);
  Wr32(base + f + kLiesUp, 1);
  if (!StartPair(ctx, base, f, v, {.key = m.key, .keeps = true}, End::Hold, End::Hold, "I QUIT: he asks")) return Wr32(base + f + kLiesUp, was), false;
  Wr32(base + f + kLiesUp, 1);
  Place(base, f, v, row, yaw);
  g_ask = {.by = f, .man = v, .row = row};
  Say(fmt::format("I QUIT: fighter {} asks fighter {}, act {}", Slot(base, f), Slot(base, v), m.act));
  NoteMic(base, f, "at the start");
  return true;
}

void Play(PPCContext& ctx, uint8_t* base, uint32_t f, uint32_t motion) {
  const auto saved = ctx;
  ctx.r3.u64 = f, ctx.r4.u64 = motion;
  sub_82397228(ctx, base);
  ctx = saved;
}

bool AsksOwn(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st, uint32_t v, const FState& his) {
  g_ask = {.by = f, .man = v, .own = true, .lies = Rd32(base + v + 212)};
  PlaceFighter(base, f, RdF(base + f + 288), RdF(base + f + 292), RdF(base + f + 296), YawToward(his.px - st.px, his.pz - st.pz));
  Play(ctx, base, f, kAsking);
  Say(fmt::format("I QUIT: fighter {} asks fighter {} by 2011's own motion {} (now {}): SYM's are not in this set", Slot(base, f), Slot(base, v), kAsking,
                  Rd32(base + f + 212) & 0x7FFF));
  return true;
}

bool Begins(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st) {
  const uint32_t v = Other(base, f);
  if (!v || base[v + kLost] || !MayAsk(base, f, st)) return false;
  const FState& his = State(Slot(base, v));
  const float dx = st.px - his.px, dz = st.pz - his.pz, d = same::hypot(dx, dz);
  if (!IsDown(base, v, his) || d >= kReach || std::fabs(st.py - his.py) > kLevel) return false;
  // (1153 of 4096 and more off his facing: from behind it)
  const float yaw = RdF(base + v + 276);
  const bool behind = std::fabs(std::remainder(YawToward(dx, dz) - yaw, 2 * kPi)) >= 1153.0f * 2 * kPi / 4096.0f, up = his.pose == Pose::LyingUp;
  WrF(base + v + kLyingLeft, 0.0f);
  const auto has = [&](uint32_t key) { return HasKey(ctx, base, key, 0, 0) && HasKey(ctx, base, key, 0, 1); };
  if (!has(kAsks[0].key) || !has(kAsks[1].key) || !has(kTurns[0].key) || !has(kTurns[1].key)) return AsksOwn(ctx, base, f, st, v, his);
  if (up) return Asks(ctx, base, f, v, behind, yaw);
  // On his front: 1050 from the side he faces, then 1005; 1150 from the other, then 1105. Turned over he faces the other way, so who asks stays where he is.
  const int row = behind ? 0 : 1;
  const Motion& m = kTurns[row];
  if (!StartPair(ctx, base, f, v, {.key = m.key, .keeps = true}, End::Hold, End::Hold, "I QUIT: he turns him over")) return false;
  Place(base, f, v, row, std::remainder(yaw + kPi, 2 * kPi));
  PlaceFighter(base, v, RdF(base + v + 288), RdF(base + v + 292), RdF(base + v + 296), yaw);
  g_ask = {.by = f, .man = v, .row = row, .turning = true};
  Say(fmt::format("I QUIT: fighter {} turns fighter {} over, act {}", Slot(base, f), Slot(base, v), m.act));
  return true;
}

// The grapple with the microphone, as 2011 starts its own 15250 (sub_82297D40, 0x822984e0 [C asm]): the man alone, and his attack's number at +2176, without
// which the blow never lands. (Seen in play on exe_m45; SVR2011_TEST_SYM_IQUIT_GRAPPLE=0: without it)
bool GrappleOn() {
  static const bool on = [] { const char* const t = std::getenv("SVR2011_TEST_SYM_IQUIT_GRAPPLE"); return !t || *t != '0'; }();
  return on;
}
uint32_t g_starts = 0;  // (whose 15250 is ours, only while it is started)
bool Grapples(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st) {
  constexpr uint32_t kBlow = 15250, kPair = 15251, kAttack = 2176;
  if (!GrappleOn() || !MayAsk(base, f, st)) return false;
  const uint32_t type = Rd32(base + HeldOf(base, f) + 1156);
  const int blow = svr2011::HctpWeaponMotion(base, kBlow, type), pair = svr2011::HctpWeaponMotion(base, kPair, type);
  if (!blow || !pair) {
    Say(fmt::format("I QUIT: no grapple with the microphone, type {}: motion {} {}, {} {}", type, kBlow, blow, kPair, pair));
    return false;
  }
  const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296), yaw = RdF(base + f + 276);
  const auto saved = ctx;
  ctx.r3.u64 = f, ctx.r4.u64 = kBlow, ctx.r5.u64 = type, ctx.r6.u64 = 0, ctx.f1.f64 = 0.0;
  g_starts = f;
  sub_82396E80(ctx, base);  // (asks IQuitStrike)
  g_starts = 0;
  ctx = saved;
  const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
  if (act == kBlow) base[f + kAttack] = uint8_t(kBlow >> 8), base[f + kAttack + 1] = uint8_t(kBlow & 0xFF);
  PlaceFighter(base, f, x, y, z, yaw);
  Say(fmt::format("I QUIT: fighter {} grapples with the microphone, act {} (type {}, motions {} and {})", Slot(base, f), act, type, blow, pair));
  return act == kBlow;
}

// For the first run only, decides nothing: who has the microphone in the update before 15251 or 15490 begins, as it begins and two updates later.
struct Seen { uint32_t act = 0; int late = 0; std::string text; };
Seen g_seen[8];
void NoteGrapple(uint8_t* base) {
  uint32_t mic = 0;
  for (uint32_t k = 0; k < 72 && !mic; ++k)
    if (const uint32_t w = Rd32(base + kWeaponObjects + 4 * k); w && Rd32(base + w + 80) == uint32_t(kMic)) mic = w;
  std::string text;
  for (int k = 0; k < 8; ++k)
    if (const uint32_t m = Man(base, k)) text += fmt::format("fighter {} act {} slot {}, ", Slot(base, m), Rd32(base + m + 212) & 0x7FFF, int32_t(Rd32(base + m + kHeld)));
  text += fmt::format("the microphone's man {}", mic && Rd32(base + mic + 96) ? Slot(base, Rd32(base + mic + 96)) : -1);
  for (int k = 0; k < 8; ++k) {
    Seen& s = g_seen[k];
    const uint32_t m = Man(base, k), act = m ? Rd32(base + m + 212) & 0x7FFF : 0;
    if (act != s.act && (act == 15251 || act == 15490)) {
      Say(fmt::format("I QUIT: {} before: {}", act, s.text));
      Say(fmt::format("I QUIT: {} begins: {}", act, text));
      s.late = 2;
    } else if (s.late > 0 && !--s.late) {
      Say(fmt::format("I QUIT: two updates later: {}", text));
    }
    s.act = act, s.text = text;
  }
}

// ChkFinish with his empty parts + 2.
bool Quits(uint8_t* base, uint32_t v, std::string* how) {
  static const std::string test = [] { const char* const t = std::getenv("SVR2011_TEST_SYM_IQUIT_ASK"); return std::string(t ? t : ""); }();
  const uint32_t hp = Stats(base, v);
  if (!hp) return *how = "no health record", false;
  const int power = LastHitOn(base, v).power, times = EmptyParts(base, hp) + 2;
  const bool yes = Finishes(base, hp, power, times);
  *how = fmt::format("the last blow's power {}, {} times", power, times);
  if (test != "yes" && test != "no") return yes;
  return *how += " (the test's answer)", test == "yes";
}

// THE END OF THE MATCH, one place for both ways. The judge (sub_82245618) goes by the lost byte alone, whatever wins count [C core's reading, no run yet].
void Answers(uint8_t* base, uint32_t f, uint32_t v) {
  g_ask.said = true;
  if (Over(base) || base[v + kLost]) return;
  std::string how;
  const bool yes = Quits(base, v, &how);
  Say(fmt::format("I QUIT: fighter {} says {} - {}", Slot(base, v), yes ? "I QUIT, he has lost" : "NO", how));
  if (!yes) return;
  // (as iquit.cpp: the game gives a give up to the partner of the one who gives in. The pair's own links stand already, a question without a pair makes them)
  if (g_ask.own) Wr32(base + v + 96, f), Wr32(base + f + 96, v);
  Wr32(base + v + kTarget, f), Wr32(base + f + kTarget, v);
  base[v + kBeatenBy] = uint8_t(Rd32(base + f + kPerson));
  base[v + kLost] = 1;
}

// 2011's question goes on. Whatever happens to one of the two ends it, and so does its time: nobody is held longer.
void GoesOwn(PPCContext& ctx, uint8_t* base) {
  const uint32_t f = g_ask.by, v = g_ask.man, act = Rd32(base + f + 212) & 0x7FFF;
  const auto ends = [&](const char* why) {
    Say(fmt::format("I QUIT: the question is over - {}", why));
    g_ask = {};
    WrF(base + v + kLyingLeft, 0.0f);  // (he gets up by himself)
    if (act == kAsking) Stand(ctx, base, f, true, "I QUIT: the question is over");
  };
  const int i = Slot(base, f), j = Slot(base, v);
  if (i < 0 || j < 0) return void(g_ask = {});
  if (Rd32(base + f + 96) || Rd32(base + v + 96) || OurAct(base, f) || OurAct(base, v) || GimHolds(f) || GimHolds(v)) return ends("something else has begun");
  if (act != kAsking && !OnFeet(State(i).pose)) return ends("he who asks is knocked down");
  if (Over(base)) return ends("the match is over");
  const int before = g_ask.t;
  g_ask.t += Cur().steps;
  if (Rd32(base + v + 212) != g_ask.lies) Play(ctx, base, v, g_ask.lies);  // (his get-up starts at once)
  if (act != kAsking && g_ask.t / 18 != before / 18) Play(ctx, base, f, kAsking);
  if (float(g_ask.t) < kAsks[0].at) return;
  Answers(base, f, v);
  if (base[v + kLost]) return void(g_ask = {});  // (the game's own end has them now)
  ends("he goes on");
}

// In the act, by the core's player or by the game itself (after GamesTurn it goes on without the core).
bool In(uint8_t* base, uint32_t f, uint32_t key) { return OurAct(base, f) == key || (Rd32(base + f + 212) & 0x7FFF) == key; }

// 2011 has the two turned round first, its 1050 or 1150, then the act from its beginning: it did so at the first question of each match, the player's
// and the computer's [exe_m45: m45_iqyes u 1238-1302, m45_iqcom u 1137-1202], and the question was given up here and played on with no answer. kLiesUp
// stops it (Asks); where it comes all the same, the question waits.
bool GamesTurn(uint8_t* base, uint32_t f, uint32_t v) {
  constexpr int kLongest = 240;  // (63 updates seen)
  const uint32_t act = Rd32(base + f + 212) & 0x7FFF;
  if ((act != 1050 && act != 1150) || (Rd32(base + v + 212) & 0x7FFF) != act || Rd32(base + f + 96) != v || Rd32(base + v + 96) != f) return false;
  if (!g_ask.t) Say(fmt::format("I QUIT: 2011 turns them round first, act {}", act));
  g_ask.t += std::max(1, Cur().steps);
  return g_ask.t < kLongest;
}

void Goes(PPCContext& ctx, uint8_t* base) {
  if (!g_ask.by) return;
  if (g_ask.own) return GoesOwn(ctx, base);
  const uint32_t f = g_ask.by, v = g_ask.man;
  const Motion& m = (g_ask.turning ? kTurns : kAsks)[g_ask.row];
  const bool there = Slot(base, f) >= 0 && Slot(base, v) >= 0, asks = there && In(base, f, m.key);
  const bool his = there && !g_ask.up && In(base, v, m.key);
  if (GamesTurn(base, f, v)) return;
  if (!asks || (!his && !g_ask.up && !g_ask.said)) {
    if (g_ask.said && there) NoteMic(base, f, "at the end");
    else Say("I QUIT: the question is broken off");
    g_ask = {};
    return;
  }
  const float at = RdF(base + f + 24);
  if (g_ask.turning) {
    // (a held act stays on its last frame: 83 of 84, 91 of 92)
    if (at < std::min(m.at, LastTick(Frames(m.key, 42)))) return;
    const int row = g_ask.row;
    g_ask = {};
    if (Over(base) || !Asks(ctx, base, f, v, row, std::remainder(RdF(base + v + 276) + kPi, 2 * kPi))) {
      Wr32(base + f + 96, 0), Wr32(base + v + 96, 0);
      Stand(ctx, base, f, true, "I QUIT: no question"), TestJumpAct(ctx, base, v, 443);
    }
    return;
  }
  if (his && at < 380.0f && std::fabs(RdF(base + f + 292) - RdF(base + v + 292)) > 5.0f) {
    Say(fmt::format("I QUIT: more than 5 apart in height ({:.1f} {:.1f}): both fall", RdF(base + f + 292), RdF(base + v + 292)));
    g_ask = {};
    for (const uint32_t man : {f, v}) {  // (as hctp/fall.cpp: 660 begins with his root at his hips, and he would land at once)
      const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296), yaw = RdF(base + man + 276);
      Wr32(base + man + 96, 0);
      if (TestJumpAct(ctx, base, man, 660)) PlaceFighter(base, man, x, y, z, yaw), base[man + 457] = 0;
    }
    return;
  }
  if (!g_ask.said) {
    if (at < m.at) return;
    NoteMic(base, f, "at the answer");
    Answers(base, f, v);
    // His side is the shorter one. As a pair the core ended the other's with it, on his feet by way of 1700, and there 2011 empties his hand while the
    // microphone still counts as his: nobody could have it again [exe_m45, m45_iqnono u 4590-4592]. Without the pair he goes on to his own end and keeps it, as
    // he did where the game played the act alone [m45_iqyes u 1734].
    if (OurAct(base, v) == m.key) Adopt(base, v, Act{.end = End::Hold, .frames = m.his}, "I QUIT: he has answered");
    return;
  }
  // The ends: by their own jumps, or here once one stands on his last frame.
  constexpr int kStuck = 4;
  if (!g_ask.up) {
    if (his && RdF(base + v + 24) >= LastTick(m.his)) ++g_ask.late[1];
    if (!his || g_ask.late[1] >= kStuck) {
      g_ask.up = true;
      if (his && !Over(base)) {
        Wr32(base + f + 96, 0), Wr32(base + v + 96, 0);
        if (!StartAct(ctx, base, v, {.key = kGetUp, .end = End::Feet}, "I QUIT: he gets up")) Stand(ctx, base, v, true, "I QUIT: he gets up");
      }
    }
  }
  if (at >= LastTick(Frames(m.key, 226)) && ++g_ask.late[0] >= kStuck && !Over(base)) Stand(ctx, base, f, true, "I QUIT: his question is over");
}

// How worn he is by all four parts, as in sym_rooms.cpp: 0, 1, 2.
int WornBy(const uint8_t* base, uint32_t hp) {
  int left = 0, full = 0;
  for (uint32_t k = 0; k < 8; k += 2) {
    left += int16_t(uint16_t(base[hp + 56 + k]) << 8 | base[hp + 57 + k]);
    full += int16_t(uint16_t(base[hp + 64 + k]) << 8 | base[hp + 65 + k]);
  }
  return full > 0 ? std::max(0, 5 - 6 * std::max(left, 0) / full) / 2 : 0;
}

bool InReach(PPCContext& ctx, uint8_t* base, uint32_t f) {
  const auto saved = ctx;
  ctx.r3.u64 = f;
  sub_82191A98(ctx, base);
  const uint32_t slot = ctx.r3.u32, w = slot < 72 ? Rd32(base + kWeaponObjects + 4 * slot) : 0;
  ctx = saved;
  return w && Rd32(base + w + 80) == uint32_t(kMic);
}

const char* Name(Does d) {
  switch (d) {
    case Does::Fetch: return "goes for the microphone";
    case Does::Strike: return "strikes with it";
    case Does::Wait: return "waits";
    case Does::Walk: return "walks up";
    case Does::Circle: return "circles";
    case Does::Back: return "steps back";
    case Does::Run: return "runs at him";
    case Does::Own: return "grapples (2011's own man)";
    case Does::Grapple: return "goes to grapple with it";
    default: return "nothing";
  }
}

// His draw (rule 40's rows in the 43 command tables, sym-rules 29 Dec): one each time he is free again, every row adds up to 100.
// kAsk is no state: one step or the question itself, drawn anew in the next update.
constexpr int kAsk = -1, kThrow = -2, kNone = -3;  // (kNone: not one of these rows, his AI's own)
int Draws(uint8_t* base, uint32_t f, const FState& st, uint32_t v, const FState& his) {
  const uint32_t hp = Stats(base, v);
  if (!hp || std::fabs(st.py - his.py) > 5.0f) return kNone;
  const float d = same::hypot(st.px - his.px, st.pz - his.pz);
  const bool down = IsDown(base, v, his), mic = HasMic(base, f);
  if (!down && (!mic || !OnFeet(his.pose) || his.paired)) return kNone;
  int roll = RoomRand() % 100;
  const auto takes = [&](int chance) { return (roll -= chance) < 0; };
  if (down) {
    const LastHit hit = LastHitOn(base, v);
    const bool special = hit.by == f && hit.act >= 3500 && hit.act <= 3849;  // (SmackDownedDown 0x16c6b0; as sym_rooms.cpp DownThere)
    const bool deep = !special && (his.act & 0x7FFF) < 2 && (his.x == 1 || svr2011::HctpBigDown(base, v));  // (DaiDown 0x16bf20)
    const int worn = WornBy(base, hp);
    if (!mic) {
      static constexpr int kNear[3] = {5, 10, 10};
      if (!Hands(base, f) || d >= 35.0f) return kNone;
      if (special || (deep && d < 14.0f)) return int(Does::Fetch);
      return !deep && takes(d < 14.0f ? kNear[worn] : 5) ? int(Does::Fetch) : int(Does::Nothing);
    }
    if (d < 14.0f) {
      static constexpr int kDeep[3] = {100, 10, 100}, kPlain[3] = {10, 15, 20};
      if (takes(special ? 100 : deep ? kDeep[worn] : kPlain[worn])) return kAsk;
      return takes(30) ? int(Does::Wait) : int(Does::Strike);
    }
    if (special || deep) return d <= 35.0f ? kAsk : int(Does::Run);
    // (OURS: the shares aren't read for the ordinary down farther off: "walking up, circling, stepping back")
    return d > 35.0f ? int(Does::Run) : takes(80) ? int(Does::Walk) : takes(10) ? int(Does::Circle) : int(Does::Back);
  }
  if (d < 14.0f) return takes(10) ? int(Does::Strike) : takes(30) ? int(Does::Own) : takes(40) ? kThrow : int(Does::Wait);
  if (d > 35.0f) return int(Does::Run);
  return takes(40) ? int(Does::Walk) : takes(5) ? int(Does::Circle) : takes(5) ? int(Does::Back) : takes(10) ? int(Does::Strike)
         : takes(10) ? int(Does::Own) : takes(20) ? kThrow : int(Does::Run);
}

// (test aid, once a match, 300 updates after it came to lie: 1 it hangs 60 above its place until a new one comes, 2 it is below the floor)
void LoseMic(uint8_t* base, uint32_t w) {
  static const int test = [] { const char* const t = std::getenv("SVR2011_TEST_SYM_IQUIT_LOST"); return t ? std::atoi(t) : 0; }();
  static float at[3] = {};
  if ((test != 1 && test != 2) || g_lost_test < 0 || (!w && g_lost_test <= 300)) return;
  if (++g_lost_test < 300) return;
  if (g_lost_test == 300) {
    for (uint32_t k = 0; k < 3; ++k) at[k] = RdF(base + w + 288 + 4 * k);
    Say(fmt::format("I QUIT: the test puts the microphone {}", test == 1 ? "out of reach" : "below the floor"));
  }
  if (!w) return;
  PutWeapon(base, w, at[0], test == 1 ? at[1] - 60.0f : at[1] + 600.0f, at[2]);
  if (test == 2) g_lost_test = -1;
}

// It lies at this place, and still: one that was falling has no speed left (its 'GRAV' part, +64, as core's SpeedOf) and the act of lying, 15000.
void LaysDown(PPCContext& ctx, uint8_t* base, uint32_t w, float x, float y, float z) {
  constexpr uint32_t kLies = 15000, kFell = 15170;
  PutWeapon(base, w, x, y, z);
  const auto saved = ctx;
  ctx.r3.u64 = w + 1120, ctx.r4.u64 = 0x47524156;
  sub_8269DFB0(ctx, base);
  const uint32_t found = ctx.r3.u32, data = found ? Rd32(base + found + 24) : 0;
  ctx = saved;
  if (data) WrF(base + data + 64, 0.0f), WrF(base + data + 68, 0.0f), WrF(base + data + 72, 0.0f);
  const uint32_t act = Rd32(base + w + 212) & 0x7FFF, type = Rd32(base + w + 1156);
  if (act == kLies || act == kFell || svr2011::HctpWeaponMotion(base, kLies, type) <= 0) return;
  ctx.r3.u64 = w, ctx.r4.u64 = kLies, ctx.r5.u64 = type, ctx.r6.u64 = 0, ctx.f1.f64 = 0.0;
  sub_82396E80(ctx, base);
  ctx = saved;
  PutWeapon(base, w, x, y, z);
}

// It is no longer in his hand (+1828) and still his (+96): the question was cut off. It falls where he stands.
void FreeMic(PPCContext& ctx, uint8_t* base) {
  constexpr int kClingsFor = 30;
  const auto sticks = [&]() -> uint32_t {
    for (uint32_t k = 0; k < 72; ++k) {
      const uint32_t w = Rd32(base + kWeaponObjects + 4 * k), m = w && Rd32(base + w + 80) == uint32_t(kMic) ? Rd32(base + w + 96) : 0;
      if (!m || Slot(base, m) < 0 || !OnFeet(State(Slot(base, m)).pose)) continue;
      bool held = false;
      for (int i = 0; i < 8; ++i)
        if (const uint32_t o = Man(base, i)) held |= Rd32(base + o + kHeld) == k;
      const uint32_t act = Rd32(base + m + 212) & 0x7FFF;
      if (!held && !(act >= 15000 && act < 16000)) return w;
    }
    return 0;
  };
  const uint32_t w = g_ask.by || Over(base) || !Cur().steps ? 0 : sticks();
  if (!w) return void(g_clings = 0);
  if (++g_clings < kClingsFor) return;
  const uint32_t m = Rd32(base + w + 96);
  g_clings = 0;
  Wr32(base + w + 96, 0);
  LaysDown(ctx, base, w, RdF(base + m + 288), RdF(base + m + 292) - 1.0f, RdF(base + m + 296));
  Say(fmt::format("i quit: the microphone stuck to fighter {} without being in his hand: it falls, act {}", Slot(base, m), Rd32(base + w + 212) & 0x7FFF));
}

// No microphone for 180 updates, or one that lies where nobody comes nearer though somebody tried for 600 updates, a player or the computer: it comes to
// the first one's place again. It is the same one, moved, so there are never two; only if there is none left at all, one is made. Never while a man has it,
// a man is in any act with a weapon (he may be picking it up), or the question runs.
void GuardMic(PPCContext& ctx, uint8_t* base) {
  constexpr int kGoneFor = 180, kTriedFor = 600, kWaitFor = 600, kAskFor = 120;
  if (Over(base) || g_ask.by || g_mic_room != RoomNo() || !Cur().steps) return;
  const uint32_t a = Man(base, 0), b = a ? Other(base, a) : 0;
  if (!a || !b) return;
  for (uint32_t k = 0; k < 72; ++k)
    if (const uint32_t w = Rd32(base + kWeaponObjects + 4 * k); w && Rd32(base + w + 80) == uint32_t(kMic) && HeldWeapon(base, k)) return void(g_lost = {.w = w});
  for (const uint32_t m : {a, b})
    if (const uint32_t act = Rd32(base + m + 212) & 0x7FFF; act >= 15000 && act < 16000 && !(act >= 15020 && act <= 15060)) return;  // (15020 to 15060: he only stands or walks with one)
  LoseMic(base, MicLies(base));
  const uint32_t lies = MicLies(base);
  if (lies) {
    const float x = RdF(base + lies + 288), z = RdF(base + lies + 296);
    if (lies != g_lost.w || same::hypot(x - g_lost.x, z - g_lost.z) > 3.0f) g_lost = {.w = lies, .x = x, .z = z};  // (it lies somewhere else now)
    g_lost.gone = 0;
    bool tries = false;
    for (const uint32_t m : {a, b}) {
      const int i = Slot(base, m);
      if (i < 0 || i > 7) continue;
      const FState& st = State(i);
      int& asks = g_lost.asks[i];
      if (asks > 0) --asks;
      if (!OnFeet(st.pose) || st.paired || !Hands(base, m)) continue;
      const float dx = x - st.px, dz = z - st.pz, d = same::hypot(dx, dz);
      if ((st.pressed & kButtonA) && d < 25.0f && !Com(base, m)) asks = kAskFor;
      // (in reach, and yet he has pressed or given it up: then it can't be had after all)
      const bool cant = Com(base, m) && g_minds[i].f == m && g_minds[i].cant, reach = !cant && !asks && d < 30.0f && InReach(ctx, base, m);
      if (reach || d < g_lost.best - 1.0f) g_lost.best = std::min(d, g_lost.best), g_lost.tries = 0;
      if (reach) continue;
      const bool nearer = st.has_prev && same::hypot(x - st.prev_px, z - st.prev_pz) - d > 0.05f;
      if (Com(base, m)) {
        tries |= cant || (g_minds[i].f == m && g_minds[i].does == Does::Fetch && !nearer);
        continue;
      }
      const int stick = WorldStick(base, m);
      const float yaw = float(stick) * 0.785398f;
      tries |= asks > 0 || (stick >= 0 && !nearer && d > 1.0f && (FacingX(yaw) * dx + FacingZ(yaw) * dz) / d > 0.5f);
    }
    if (tries) ++g_lost.tries;
    if (g_lost.tries < kTriedFor) return void(g_lost.wait = 0);
  } else if (++g_lost.gone < kGoneFor) {
    return;
  }
  // (both on one height, so that it doesn't come to lie on a roof one of them stands on; not for ever)
  const auto stands = [&](uint32_t m) { return !Rd32(base + m + 96) && !OurAct(base, m) && !OnVehicle(m) && !GimHolds(m); };
  if ((!stands(a) || !stands(b) || std::fabs(RdF(base + a + 292) - RdF(base + b + 292)) > 5.0f) && ++g_lost.wait < kWaitFor) return;
  const auto [x, y, z] = MicPlace(base, a, b);
  const uint32_t old = lies ? lies : g_lost.w;
  const int slot = old ? WeaponSlot(base, old) : -1;
  const bool moves = slot >= 0 && !HeldWeapon(base, uint32_t(slot)) && Rd32(base + old + 80) == uint32_t(kMic) && !Rd32(base + old + 2596);
  Say(fmt::format("i quit: a new microphone: {}", lies ? fmt::format("nobody came nearer than {:.0f} to the one at ({:.0f} {:.0f} {:.0f}), {} updates of trying",
                                                                    g_lost.best, RdF(base + lies + 288), RdF(base + lies + 292), RdF(base + lies + 296), g_lost.tries)
                                                      : fmt::format("there was none in the room for {} updates", g_lost.gone)));
  if (moves) {
    const uint32_t was = Rd32(base + old + 212) & 0x7FFF;
    LaysDown(ctx, base, old, x, y - 1.0f, z);
    Say(fmt::format("i quit: its act was {}, now {}", was, Rd32(base + old + 212) & 0x7FFF));
    g_back = {old, 60};
  }
  const bool there = moves || SpawnWeapon(ctx, base, kMic, x, y, z);
  Say(fmt::format("i quit: it lies at ({:.0f} {:.0f} {:.0f}), {}", x, y, z, moves ? "the old one moved" : there ? "made" : "NOT MADE"));
  g_lost = {.w = moves ? old : 0};
  if (g_lost_test >= 300) g_lost_test = -1;
  for (Mind& c : g_minds) {  // (who was on his way to the old one starts afresh)
    if (c.cant) c.cant = false, c.rest = 0;
    if (c.does == Does::Fetch) c.t = c.press = c.gap_t = 0, c.gap = 1.0e9f;
  }
}

}  // namespace

void UpdateIQuit(PPCContext& ctx, uint8_t* base) {
  if (!svr2011::SymIQuitMatch(base)) return;
  MakeMic(ctx, base);
  Goes(ctx, base);
  FreeMic(ctx, base);
  GuardMic(ctx, base);
  if (g_back.w && Cur().steps && !--g_back.t) {
    if (const uint32_t w = g_back.w; WeaponSlot(base, w) >= 0)
      Say(fmt::format("i quit: 60 updates after it came back: act {}, at ({:.1f} {:.1f} {:.1f})", Rd32(base + w + 212) & 0x7FFF, RdF(base + w + 288), RdF(base + w + 292), RdF(base + w + 296)));
    g_back = {};
  }
  if (GrappleOn()) NoteGrapple(base);
}

// SYM's words once the match is decided [C LoopResult 0x138ab0]: "I QUIT" after 40 updates; the time up: "TIME OUT" after 70, "DRAW" 60 later. The end
// itself stays 2011's. It is only shown and is in no sum. Called also while the match stands still.
void EndOfIQuit(const uint8_t* base) {
  if (!svr2011::SymIQuitMatch(base) || !Over(base) || g_match_paused || g_end.t > 200) return;
  if (g_end.t++ == 0) {
    for (int k = 0; k < 8; ++k)
      if (const uint32_t m = Man(const_cast<uint8_t*>(base), k); m && base[m + kLost]) g_end.quit = true;
    Say(fmt::format("I QUIT: the match is decided: {}", g_end.quit ? "a man gave up" : "nobody has lost, the time is up"));
  }
  if (g_end.quit ? g_end.t == 40 : g_end.t == 70) g_end.quit ? ShowSymWord("iquit") : ShowSymWord("time", "out");
  if (!g_end.quit && g_end.t == 130) ShowSymWord("draw");
}

// A player's press: 2011's B, SYM's circle. True: the core leaves him alone in this update.
bool IQuitFighter(PPCContext& ctx, uint8_t* base, uint32_t f, const FState& st) {
  if (!svr2011::SymIQuitMatch(base)) return false;
  if (g_ask.by == f || (g_ask.man == f && !g_ask.up)) return true;
  return (st.pressed & kButtonB) && !Com(base, f) && (Begins(ctx, base, f, st) || Grapples(ctx, base, f, st));
}

// RoomGame::strike: which blow a strike with the microphone is. SYM has a button for each, square (here X) strikes and circle (B) grapples; 2011 makes some of
// its strikes 15250 by itself. So a strike is 15120 for player and computer, and 15250 only what Grapples starts.
uint32_t IQuitStrike(uint8_t* base, uint32_t f, uint32_t weapon, uint32_t) {
  if (!GrappleOn() || !svr2011::SymIQuitMatch(base) || Rd32(base + weapon + 80) != uint32_t(kMic)) return 0;
  return g_starts == f ? 15250 : 15120;
}

// The computer's man: the word for his controller (true: it is *word, 0 nothing pressed). SYM's: when he draws, the chances, the fetch's end after 1000
// updates, the waits. OURS: how long the other things last, the grapple left to 2011's own man, no draw for 60 updates after "something else" with
// empty hands (SYM's other actions there are 2011's own here), and the guard in the fetch.
bool IQuitCom(PPCContext& ctx, uint8_t* base, int i, uint32_t f, uint32_t* word) {
  if (!svr2011::SymIQuitMatch(base) || i < 0 || i > 7) return false;
  Mind& c = g_minds[i];
  if (c.f != f) c = {f};
  if (c.rest > 0) --c.rest;
  if (!c.rest) c.cant = false;
  const FState& st = State(i);
  const uint32_t v = Other(base, f);
  const int j = v ? Slot(base, v) : -1;
  if (j < 0 || Over(base) || g_ask.by || st.paired || !OnFeet(st.pose) || OurAct(base, f) || OnVehicle(f) || GimHolds(f)) {  // (not free: what he did is over)
    c.does = Does::Nothing;
    return false;
  }
  const FState& his = State(j);
  const float dx = his.px - st.px, dz = his.pz - st.pz, d = same::hypot(dx, dz);
  const bool mic = HasMic(base, f);
  const auto over = [&](const char* why, int rest) {
    Say(fmt::format("I QUIT: fighter {} (the computer): {}", i, why));
    c.does = Does::Nothing, c.rest = rest;
    return false;
  };
  const auto clear = [&] { return ComClear(ctx, base, st.px, st.py, st.pz, his.px, his.py, his.pz); };

  if (c.does == Does::Nothing) {
    if (!mic && c.rest > 0) return false;
    const int now = Draws(base, f, st, v, his);
    if (now == kNone) return false;
    if (now == kAsk) {
      const bool faces = std::fabs(std::remainder(YawToward(dx, dz) - RdF(base + f + 276), 2 * kPi)) < 0.8f;
      *word = 0;
      if (d < 12.0f && (faces || d < 4.0f)) return Begins(ctx, base, f, st);
      if (!clear()) return false;  // (the core brings him there)
      *word = ComPush(ctx, base, dx, dz, false);
      return true;
    }
    if (now == int(Does::Nothing)) return c.rest = 60, false;
    if (now == kThrow && ThrowHeldWeapon(ctx, base, i, 15090, YawToward(dx, dz))) {
      Say(fmt::format("I QUIT: fighter {} (the computer) throws the microphone", i));
      return *word = 0, true;
    }
    c.does = now == kThrow ? Does::Strike : now == int(Does::Own) && GrappleOn() ? Does::Grapple : Does(now);  // (no motion for that throw in this set)
    c.t = c.press = c.gap_t = 0, c.gap = 1.0e9f;
    static constexpr int kWaits[4] = {30, 90, 120, 60}, kBacks[3] = {30, 60, 120};
    c.lasts = c.does == Does::Wait ? kWaits[RoomRand() % 4] : c.does == Does::Back ? kBacks[RoomRand() % 3] : c.does == Does::Fetch ? 1000
              : c.does == Does::Circle ? 45 : c.does == Does::Own ? 60 : 120;
    c.side = RoomRand() & 1 ? 1 : -1;
    Say(fmt::format("I QUIT: fighter {} (the computer) {}, {:.0f} from him", i, Name(c.does), d));
  }

  ++c.t;
  if (c.does == Does::Fetch) {
    if (mic) return over("has the microphone", 0);
    const uint32_t w = MicLies(base);
    if (!w || !Hands(base, f)) return over("can't have the microphone now", 60);
    if (c.t > c.lasts) return over("goes for the microphone no longer: SYM's 1000 updates", 0);
    // (a guard against a fault of OURS, no rule of SYM's: there he would reach it. Each of these lines is a way to be looked into)
    const auto gives_up = [&](float from, int n) {
      Say(fmt::format("i quit: gives the microphone up, no nearer for {} updates (fighter {}, {:.0f} from it)", n, i, from));
      c.does = Does::Nothing, c.rest = 600, c.cant = true;
      return false;
    };
    const float mx = RdF(base + w + 288) - st.px, mz = RdF(base + w + 296) - st.pz, gap = same::hypot(mx, mz);
    if (gap < c.gap - 1.0f) c.gap = gap, c.gap_t = 0;
    else if (gap >= 15.0f && ++c.gap_t > 90) return gives_up(gap, c.gap_t);
    if (c.press > 90) return gives_up(gap, c.press);
    const int turn = gap < 15.0f ? ++c.press % 16 : 15;  // (as comchoice.cpp Fetches: stick let go, then the button, a step nearer in between)
    if (turn < 8) *word = turn >= 2 && InReach(ctx, base, f) ? kButtonA : 0;
    else *word = gap > 1.0f ? ComPush(ctx, base, mx, mz, gap > 60.0f) : 0;
    return true;
  }
  if (!mic) return over("has the microphone no more", 0);
  if (c.t > c.lasts) return c.does = Does::Nothing, false;
  *word = 0;
  switch (c.does) {
    case Does::Wait: return true;
    case Does::Own: return false;
    case Does::Back: return *word = ComPush(ctx, base, -dx, -dz, false), true;
    case Does::Circle: return *word = ComPush(ctx, base, -dz * float(c.side), dx * float(c.side), false), true;
    case Does::Grapple:  // (SYM: up to nearer than 12 and facing him, then the press, SingleThrow 0x23f090)
      if (d < 12.0f && std::fabs(std::remainder(YawToward(dx, dz) - RdF(base + f + 276), 2 * kPi)) < 0.8f) {
        c.does = Does::Nothing;
        return Grapples(ctx, base, f, st);
      }
      if (!clear()) return false;
      return *word = ComPush(ctx, base, dx, dz, false), true;
    case Does::Strike:
      if (d < 12.0f) {
        if (c.press++ >= 24) return c.does = Does::Nothing, false;
        return *word = c.press <= 4 ? kButtonX : 0, true;
      }
      if (!clear()) return false;
      return *word = ComPush(ctx, base, dx, dz, false), true;
    default:  // Walk, Run
      if (d < (c.does == Does::Run ? 25.0f : 13.0f)) return c.does = Does::Nothing, false;
      if (!clear()) return false;
      return *word = ComPush(ctx, base, dx, dz, c.does == Does::Run), true;
  }
}

void ForgetIQuit() { Reset(); }


void SumIQuit(const uint8_t* base, Sum& men) {
  if (!svr2011::SymIQuitMatch(base)) return;
  men.All(Who(base, g_ask.by), Who(base, g_ask.man), g_ask.row, g_ask.turning, g_ask.said, g_ask.own, g_ask.t, g_ask.lies, g_ask.up, g_ask.late[0], g_ask.late[1], g_mic_room);
  men.All(g_lost.w ? WeaponSlot(const_cast<uint8_t*>(base), g_lost.w) : -1, g_lost.x, g_lost.z, g_lost.best, g_lost.gone, g_lost.tries, g_lost.wait);
  for (const int n : g_lost.asks) men.All(n);
  for (const Mind& c : g_minds) men.All(Who(base, c.f), int(c.does), c.t, c.lasts, c.press, c.rest, c.side, c.gap, c.gap_t, c.cant);
}

}  // namespace svr2011::sym
