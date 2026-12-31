// WWE SmackDown vs. Raw 2011 - SPECIAL REFEREE (match_types.cpp: the TRIPLE THREAT rows playing the game's own
// rule 0x53): the player refereeing's prompt.
//
// The special referee is the person with the role +2624 1 (person 2 of rule 0x53). A CPU referee counts by itself;
// a player's referee counts only when his A is pressed (the game's virtual pad press: 11 Nov research,
// svr2011-wwe13-research) - each press one number of a pin (judge mode 1) or a count-out (mode 4). The judge is
// *0x82E3BC84: +92 its mode, +100 the count, +112 the person it judges. While a pin or a count-out waits on a player
// referee, the match HUD (match_hud.h) shows which button counts.
//
// A player referee's calls (28 Dec). Every foul of the game goes through sub_82212410(who, against whom, forced, ...);
// a CPU referee calls it at once, for a player's nothing came of it. Here it waits five seconds for his A
// (DISQUALIFY); A is the game's own forced foul, so tag teams, eliminations and the statistics are the game's. A blow
// at the referee (sub_8221E398) waits the same way; the game's own disqualification at 5 in a row or 10 in all stays.
// With several men to disqualify the nearest to the referee is meant. No disqualification rule (live rules +27 0): none
// of it.
// A tap in a hold (sub_822127E8) waits for his A the same way; without it the hold ends and the match goes on. While a
// hold runs his Y calls a tap that never came: the man held is made to give up as the game does it (sub_82218368 "may
// he", what he has left 0), and the match ends as a submission. Y does nothing else for him while its prompt shows.
// Somebody in the ring who isn't in the match now - a partner without a tag, a manager, somebody who ran in - and near
// him: his A sends them out. Their stick is the port's until they are at the ropes (a partner: in his own corner), as
// the CPU's own word (sub_8221D480), then the game's own ways out: 7012 to the apron, 717 (a manager move 5 of his
// set) out of the ring. A computer's manager or run-in then leaves for good, as the game sends them away (+1520, +1521).
// He slides into a pin (the user, 29 Dec: "Running to pin should make you slide like in HCTP/SYM", for the referee). Theirs
// [read in both games' code: re_play_rules.md 17.41, re_sym_world.md 3.10]: the count's button in a run while a pin waits
// starts act 202, 32 updates, 17 straight ahead wherever the men are; then he counts one by himself, and two and three are
// a press each. 2011 has no act 202, so its own get-down (act 190, part 0, from the frame that leaves those 32) is played
// while he is carried on, slower and slower; its slap (part 1) follows and counts one by itself, and the rest is the
// game's own. Ours: he stops short of the two men, the ropes and walls. The pin over before the one: no count, he gets up
// (part 2). A in a run without a pin, and A not running: as before. In the ring, outside and in the backstage rooms.
// All goes by the match's own state and the controls as the game reads them, so a replay calls the same.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>

#include <imgui.h>

#include <rex/logging.h>

#include <rex/cvar.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>

#include "backstage_access.h"
#include "hctp/hctp.h"
#include "hctp/same_math.h"
#include "match_hud.h"
#include "touch_controls.h"
#include "match_tools.h"
#include "match_types.h"
#include "mystery_opponent.h"
#include "pad_types.h"
#include "util.h"
#include "../modmaker/svrfmt/bytes.h"

REX_EXTERN(sub_82212410);  // (a foul: who, against whom, forced, 1)
REX_EXTERN(__imp__sub_8221D480);  // (a controller's word: the stick and the buttons)
REX_EXTERN(sub_8221CDF0);  // (a way of the stick, 0-7, as the world's)
REX_EXTERN(sub_821BE040);  // (is he going to the apron, on it or coming in?)
REX_EXTERN(sub_8218E600);  // (a move of his set)
REX_EXTERN(sub_822C9F48);  // (what goes with a way out of the ring)
REX_EXTERN(sub_82243660);  // (a result: who loses, how - 2 a submission -, the other's slot)
REX_EXTERN(sub_82246088);  // (the judge's count ends)
REX_EXTERN(sub_82397228);  // (plays a motion)
REX_EXTERN(sub_82396E80);  // (plays a motion's part from a frame)
REX_EXTERN(sub_8269DFB0);  // (a component by its name)
REX_EXTERN(__imp__sub_8228F2E0);  // (the run's buttons)
REX_EXTERN(sub_828B5A18);  // (a person's record in the match's people)

namespace {

using svr2011::NowMs;
using svrfmt::Rd32, svrfmt::RdF, svrfmt::Wr32, svrfmt::WrF;
constexpr uint32_t kChars = 0x82E3CC50, kJudge = 0x82E3BC84, kMatchFrames = 0x82E3CD0C;
constexpr uint32_t kRole = 2624, kPort = 1152;
constexpr uint32_t kModePin = 1, kModeCountOut = 4;

constexpr uint32_t kLive = 0x82E3DE00, kMatchOver = kLive + 288;
constexpr uint32_t kPartner = 96, kMotion = 212, kPlace = 288, kArea = 444, kState = 446, kLost = 447, kPerson = 1156, kTeam = 1800, kInput = 2584;
constexpr uint32_t kAll = 9;               // (0x82E3CC50: the match's people)
constexpr uint32_t kCallTime = 300;        // frames
constexpr uint32_t kSignals = 199;         // (the referee calls for the bell)
constexpr uint32_t kButtonA = 0x40, kButtonX = 0x80, kButtonY = 0x10;
constexpr uint32_t kFacing = 276, kSide = 440, kAtRopes = 453, kSentOut = 1520, kRanOff = 1521, kSentUp = 2013;
constexpr uint32_t kManager = 2, kRunIn = 3, kToApron = 7012, kRollOut = 717, kWayOut = 5;  // (kWayOut: a slot of the move set)
constexpr float kReach = 22.f, kInRing = 30.f, kCorner = 18.f, kNearRopes = 27.f;  // (the ropes at 31.3)
constexpr uint32_t kKickTime = 600;  // (frames he may take to the ropes)
constexpr uint32_t kSubmission = 2, kForceTime = 40;  // (frames a false tap has to come from the hold itself)
constexpr uint32_t kWeaponFoulEnd = 0x8221E740;

uint16_t Rd16At(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
void Clear16(uint8_t* p, uint16_t bits) { const uint16_t v = uint16_t(Rd16At(p) & ~bits); p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }

// The words on the screen, in the game's language (user_language). {}: the name.
struct Words {
  uint32_t language;
  const char *pin, *count_out, *disqualify, *weapon, *hit_referee, *foul, *tap, *false_tap, *kick_out;
};
constexpr Words kWords[] = {
    {1, "COUNT THE PIN", "COUNT HIM OUT", "DISQUALIFY {}", "WEAPON", "HIT THE REFEREE", "FOUL",
     "CALL THE SUBMISSION", "CALL A FALSE SUBMISSION", "KICK {} OUT"},
    {4, "COMPTER LE TOMB\xC3\x89", "COMPTER \xC3\x80 L'EXT\xC3\x89RIEUR", "DISQUALIFIER {}", "ARME", "A FRAPP\xC3\x89 L'ARBITRE", "FAUTE",
     "VALIDER LA SOUMISSION", "ANNONCER UNE FAUSSE SOUMISSION", "EXPULSER {}"},
    {3, "PIN ANZ\xC3\x84HLEN", "AUSZ\xC3\x84HLEN", "{} DISQUALIFIZIEREN", "WAFFE", "RINGRICHTER GESCHLAGEN", "FOUL",
     "AUFGABE WERTEN", "FALSCHE AUFGABE AUSRUFEN", "{} HINAUSWERFEN"},
    {5, "CONTAR LA CUENTA", "CONTAR FUERA DEL RING", "DESCALIFICAR A {}", "ARMA", "GOLPE\xC3\x93 AL \xC3\x81RBITRO", "FALTA",
     "DECLARAR LA SUMISI\xC3\x93N", "DECLARAR UNA SUMISI\xC3\x93N FALSA", "EXPULSAR A {}"},
    {6, "CONTA LO SCHIENAMENTO", "CONTA FUORI DAL RING", "SQUALIFICA {}", "ARMA", "HA COLPITO L'ARBITRO", "FALLO",
     "DICHIARA LA RESA", "DICHIARA UNA FALSA RESA", "ESPELLI {}"}};
const Words& Say() {
  const uint32_t language = rex::cvar::Query<uint32_t>("user_language");
  for (const Words& w : kWords)
    if (w.language == language) return w;
  return kWords[0];
}

std::atomic<int64_t> g_prompt_at{0};  // last world update something waited on a player referee
struct Prompt {
  uint32_t port = 0;
  char button = 'A';
  std::string text, note;
};
std::mutex g_prompt_mutex;
Prompt g_prompt;

uint32_t Person(const uint8_t* base, uint32_t i) { return i < kAll ? Rd32(base + kChars + i * 4) : 0u; }
bool Lying(uint32_t m) { return m >= 430 && m <= 448; }  // (match_box.cpp)

// The special referee, when a player plays him in a match that runs in the ring (0: not so - all of it is off).
uint32_t PlayerReferee(const uint8_t* base) {
  if (!svr2011::SpecialRefereeMatch() || Rd32(base + kMatchOver) || svr2011::BackstageAccessAway()) return 0;
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t c = Person(base, i); c && Rd32(base + c + kRole) == 1) return Rd32(base + c + kPort) < svr2011::kMaxPlayers ? c : 0;
  return 0;
}

// What waits for his call. (The characters' job writes these, the world update reads them.)
enum class Why { kFoul, kWeapon, kHitReferee };
struct Foul {
  uint32_t left = 0, victim = 0;  // frames; the character
  Why why = Why::kFoul;
};
struct Tap {
  uint32_t left = 0, man = 0, by = 0;  // frames; the character, the other's slot
};
std::mutex g_mutex;
Foul g_fouls[kAll];
Tap g_tap;
// The hold that runs, as its update last told (hctp/hold.cpp), and the man made to give up in it, until when.
struct Hold {
  uint32_t man = 0, by = 0, frame = 0;
};
Hold g_hold;
// The one being sent out: 0 to the ropes, 1 on his way over or under them.
struct Kick {
  uint32_t man = 0, left = 0, stage = 0;
};
Kick g_kick;
uint32_t g_tapped = 0, g_tapped_at = 0;  // (the last tap told: who, the frame)
uint32_t g_forced = 0, g_forced_by = 0, g_forced_left = 0;

// His buttons: the ones asked for now (the control's bits), the ones pressed, the ones kept from the game until let go.
std::atomic<uint32_t> g_want{0}, g_pressed{0};
uint16_t g_held_before = 0, g_kept = 0;

// The button that counts, as his control layout has it (sub_821F6670's action 2).
uint32_t CallButton(const uint8_t* base, uint32_t ref) {
  const uint32_t input = Rd32(base + ref + kInput);
  return input && Rd32(base + input + 132) >= 2 ? kButtonX : kButtonA;
}

float Apart(const uint8_t* base, uint32_t a, uint32_t b) {  // (squared)
  const float dx = RdF(base + a + kPlace) - RdF(base + b + kPlace), dz = RdF(base + a + kPlace + 8) - RdF(base + b + kPlace + 8);
  return dx * dx + dz * dz;
}

void Note(const uint8_t* base, uint32_t who, uint32_t victim, Why why) {
  for (uint32_t i = 0; i < kAll; ++i) {
    if (Person(base, i) != who) continue;
    std::lock_guard lock(g_mutex);
    if (!g_fouls[i].left)
      REXLOG_INFO("special referee: person {} may be disqualified ({}), frame {}", i,
                  why == Why::kWeapon ? "a weapon" : why == Why::kHitReferee ? "hit the referee" : "a foul", Rd32(base + kMatchFrames));
    g_fouls[i] = {kCallTime, victim, why};
  }
}

void Signal(PPCContext& ctx, uint8_t* base, uint32_t ref) {
  if (Lying(Rd32(base + ref + kMotion)) || Rd32(base + ref + kPartner)) return;
  PPCContext k = ctx;
  k.r3.u64 = ref, k.r4.u64 = kSignals;
  sub_82397228(k, base);
}

void Show(const uint8_t* base, uint32_t ref, char button, std::string text, std::string note = "") {
  const uint32_t port = Rd32(base + ref + kPort);
  // (player 1 without a pad type plays by touch - the prompt shows for him too)
  if (port != 0 && svr2011::PlayerPadType(port) == svr2011::PadType::kNone) return;
  std::lock_guard lock(g_prompt_mutex);
  g_prompt = {port, button, std::move(text), std::move(note)};
  g_prompt_at = NowMs();
}

// His name: his record in the match's people (match_box.cpp's look-up; +32 the superstar's id, +34 the name).
std::string NameOf(PPCContext& ctx, uint8_t* base, uint32_t who) {
  const uint32_t people = Rd32(base + 0x82EDEA88);
  if (!people) return {};
  PPCContext k = ctx;
  k.r3.u64 = people, k.r4.u64 = Rd32(base + who + kPerson);
  sub_828B5A18(k, base);
  const uint32_t rec = k.r3.u32;
  if (!rec) return {};
  std::string name;
  for (uint32_t at = 34; at < 34 + 40 && base[rec + at] >= 0x20; ++at) name += char(base[rec + at]);
  return name.empty() ? svr2011::SuperstarName(base, Rd16At(base + rec + 32)) : name;
}

std::string Naming(PPCContext& ctx, const char* text, uint8_t* base, uint32_t who) {
  std::string out = text;
  const std::string name = svr2011::Upper(NameOf(ctx, base, who));
  const size_t at = out.find("{}");
  if (!name.empty()) return out.replace(at, 2, name);
  out.erase(at, out.size() > at + 2 && out[at + 2] == ' ' ? 3 : 2);  // (no name: the words alone)
  if (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// Is he one who shouldn't be in the ring, and in it?
bool Intruder(PPCContext& ctx, uint8_t* base, uint32_t c) {
  const uint32_t role = Rd32(base + c + kRole), state = base[c + kState];
  if (base[c + kArea] || base[c + kLost] || !Rd32(base + c + 476)) return false;
  if (role == 0 ? !(base[kLive + 14] && (state == 1 || state == 8)) : !(role == kManager || (role == kRunIn && state != 0))) return false;
  if (std::fabs(RdF(base + c + kPlace)) > kInRing || std::fabs(RdF(base + c + kPlace + 8)) > kInRing) return false;
  PPCContext k = ctx;
  k.r3.u64 = c;
  sub_821BE040(k, base);
  return !k.r3.u32;
}

// Where he goes: a partner to his team's corner (sub_821B62C0: the first team's at + +, the others' at - -), another
// to the ropes nearest to him. The side he leaves by, as the game counts them: 0 -z, 1 -x, 2 +z, 3 +x.
uint32_t WayOut(const uint8_t* base, uint32_t c, float& dx, float& dz, bool& there) {
  const float x = RdF(base + c + kPlace), z = RdF(base + c + kPlace + 8), ax = std::fabs(x), az = std::fabs(z);
  const bool ropes = base[c + kAtRopes] || std::max(ax, az) > kNearRopes;
  if (Rd32(base + c + kRole) == 0) {
    const float to = Rd32(base + c + kTeam) == 0 ? 1.f : -1.f;
    dx = to * kInRing - x, dz = to * kInRing - z;
    there = ropes && x * to > kCorner && z * to > kCorner;
    return to > 0 ? 2 : 0;
  }
  there = ropes;
  dx = ax > az ? (x < 0 ? -1.f : 1.f) : 0.f, dz = ax > az ? 0.f : (z < 0 ? -1.f : 1.f);
  return ax > az ? (x < 0 ? 1 : 3) : (z < 0 ? 0 : 2);
}

// On his feet, doing nothing else (iquit.cpp).
bool Free(const uint8_t* base, uint32_t c) {
  const uint32_t m = Rd32(base + c + kMotion);
  return (m == 0 || m == 20 || m == 20400 || m == 20500) && !Rd32(base + c + kPartner);
}

// The one sent out, each update: his way over the ropes once he is there.
void KickOn(PPCContext& ctx, uint8_t* base, uint32_t passed) {
  Kick kick;
  {
    std::lock_guard lock(g_mutex);
    if (!g_kick.man) return;
    g_kick.left = g_kick.left > passed ? g_kick.left - passed : 0;
    kick = g_kick;
  }
  const uint32_t c = kick.man, role = Rd32(base + c + kRole);
  bool over = !kick.left || base[c + kLost];
  if (!over && kick.stage == 0) {
    float dx, dz;
    bool there;
    const uint32_t side = WayOut(base, c, dx, dz, there);
    if (!Intruder(ctx, base, c)) {
      over = true;  // (tagged in, or gone by himself)
    } else if (there && Free(base, c)) {
      constexpr float kHalfPi = 1.5707963f;
      WrF(base + c + kFacing, side == 3 ? -kHalfPi : float(side) * kHalfPi);  // (out of the ring)
      PPCContext k = ctx;
      uint32_t motion = role == 0 ? kToApron : kRollOut;
      if (role == 0) base[c + kSide] = uint8_t(side), base[c + kState] = 1;
      if (role == kManager) {
        k.r3.u64 = c, k.r4.u64 = kWayOut;
        sub_8218E600(k, base);
        if (k.r3.u32 & 0x7FFF) motion = k.r3.u32 & 0xFFFF;
        k = ctx;
      }
      k.r3.u64 = c, k.r4.u64 = motion;
      sub_82397228(k, base);
      if (role != 0) {
        k = ctx;
        k.r3.u64 = c, k.r4.u64 = 301, k.r5.u64 = c + 1120;
        sub_822C9F48(k, base);
      }
      REXLOG_INFO("special referee: person {} leaves the ring, motion {}, side {}", Rd32(base + c + kPerson), motion, side);
      std::lock_guard lock(g_mutex);
      g_kick.stage = 1;
      return;
    }
  } else if (!over && base[c + kArea]) {  // (outside)
    if (role != 0 && Rd32(base + c + kPort) >= svr2011::kMaxPlayers) {
      if (role == kManager) base[c + kSentOut] = 1, base[c + kSentUp] = 1;
      else base[c + kRanOff] = 1;
    }
    over = true;
  } else if (!over && role == 0) {
    over = true;  // (on his way to the apron: his own control has him)
  }
  if (!over) return;
  if (!kick.left) REXLOG_INFO("special referee: person {} didn't get out (motion {}, at {:.0f} {:.0f})", Rd32(base + c + kPerson),
                              Rd32(base + c + kMotion), RdF(base + c + kPlace), RdF(base + c + kPlace + 8));
  std::lock_guard lock(g_mutex);
  g_kick = {};
}

// "KICK <name> OUT": true while it is asked.
bool AskKick(PPCContext& ctx, uint8_t* base, uint32_t ref, bool pressed) {
  {
    std::lock_guard lock(g_mutex);
    if (g_kick.man) return false;
  }
  uint32_t who = 0;
  float nearest = kReach * kReach;
  for (uint32_t i = 0; i < kAll; ++i)
    if (const uint32_t c = Person(base, i); c && c != ref && Intruder(ctx, base, c))
      if (const float d = Apart(base, c, ref); d < nearest) who = c, nearest = d;
  if (!who) return false;
  if (pressed) {
    REXLOG_INFO("special referee: the player kicks person {} out (role {}, state {}), frame {}", Rd32(base + who + kPerson),
                Rd32(base + who + kRole), base[who + kState], Rd32(base + kMatchFrames));
    std::lock_guard lock(g_mutex);
    g_kick = {who, kKickTime, 0};
    return false;
  }
  Show(base, ref, CallButton(base, ref) == kButtonX ? 'X' : 'A', Naming(ctx, Say().kick_out, base, who));
  return true;
}

// The controller word for a push toward (dx, dz), the stick alone: its 8 ways count from the camera (hctp/follow.cpp).
uint32_t PushWord(PPCContext& ctx, uint8_t* base, float dx, float dz) {
  constexpr float kFlat = 0.41421356f;  // (tan 22.5 degrees)
  const bool x = std::fabs(dx) > std::fabs(dz) * kFlat, z = std::fabs(dz) > std::fabs(dx) * kFlat;
  const uint32_t want = !x ? (dz < 0 ? 0 : 4) : !z ? (dx < 0 ? 2 : 6) : dx < 0 ? (dz < 0 ? 1 : 3) : (dz < 0 ? 7 : 5);
  uint32_t way = want;
  if (Rd32(base + 0x82E3CD4C))
    for (uint32_t i = 0; i < 8; ++i) {
      PPCContext k = ctx;
      k.r3.u64 = 0, k.r4.u64 = i;
      sub_8221CDF0(k, base);
      if (k.r3.u32 == want) {
        way = i;
        break;
      }
    }
  return (0x80u | way << 4) << 16;
}

// He gave up, says the referee.
void Submission(PPCContext& ctx, uint8_t* base, uint32_t ref, uint32_t man, uint32_t by) {
  PPCContext k = ctx;
  Signal(ctx, base, ref);
  k.r3.u64 = man, k.r4.u64 = kSubmission, k.r5.u64 = by;
  sub_82243660(k, base);
  k = ctx;
  sub_82246088(k, base);
}

// "CALL THE SUBMISSION": true while it is asked.
bool AskTap(PPCContext& ctx, uint8_t* base, uint32_t ref, uint32_t passed, bool pressed) {
  Tap tap;
  {
    std::lock_guard lock(g_mutex);
    if (!g_tap.left) return false;
    g_tap.left = !base[g_tap.man + kLost] && g_tap.left > passed ? g_tap.left - passed : 0;
    tap = g_tap;
    if (pressed) g_tap = {};
  }
  if (!tap.left) return false;
  if (pressed) {
    REXLOG_INFO("special referee: the player calls the submission, frame {}", Rd32(base + kMatchFrames));
    Submission(ctx, base, ref, tap.man, tap.by);
    return false;
  }
  Show(base, ref, CallButton(base, ref) == kButtonX ? 'X' : 'A', Say().tap, std::to_string((tap.left + 59) / 60));
  return true;
}

// Y while a hold runs: a tap that never came. True while he may.
bool FalseTap(PPCContext& ctx, uint8_t* base, uint32_t ref, uint32_t passed, bool pressed) {
  Hold hold;
  uint32_t late = 0, by = 0;
  {
    std::lock_guard lock(g_mutex);
    if (g_forced) {
      g_forced_left = g_forced_left > passed ? g_forced_left - passed : 0;
      if (g_forced_left) return false;
      late = g_forced, by = g_forced_by, g_forced = 0;
    }
    hold = g_hold;
  }
  if (late) {  // (the hold was over before he gave up in it)
    if (!base[late + kLost]) Submission(ctx, base, ref, late, by);
    return false;
  }
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (!hold.man || frame < hold.frame || frame - hold.frame > 4 || !base[kLive + 7]) return false;
  for (uint32_t c : {hold.man, hold.by})
    if (base[c + kState] || base[c + kLost] || base[c + kArea] || c == ref) return false;
  if (Rd32(base + hold.man + kTeam) == Rd32(base + hold.by + kTeam)) return false;
  if (pressed) {
    REXLOG_INFO("special referee: the player calls a submission that never came, frame {}", frame);
    std::lock_guard lock(g_mutex);
    g_forced = hold.man, g_forced_by = Rd32(base + hold.by + kPerson), g_forced_left = kForceTime;
    return false;
  }
  Show(base, ref, 'Y', Say().false_tap);
  return true;
}

// "DISQUALIFY <name>": true while it is asked.
bool AskFoul(PPCContext& ctx, uint8_t* base, uint32_t ref, uint32_t passed, bool pressed) {
  uint32_t best = kAll;
  Foul foul;
  {
    std::lock_guard lock(g_mutex);
    float nearest = 0.f;
    for (uint32_t i = 0; i < kAll; ++i) {
      Foul& f = g_fouls[i];
      if (!f.left) continue;
      const uint32_t who = Person(base, i);
      f.left = who && !base[who + kLost] && f.left > passed ? f.left - passed : 0;
      if (!f.left) continue;
      if (const float d = Apart(base, who, ref); best == kAll || d < nearest) best = i, nearest = d;
    }
    if (best == kAll) return false;
    foul = g_fouls[best];
    if (pressed)
      for (Foul& f : g_fouls) f.left = 0;
  }
  const uint32_t who = Person(base, best);
  if (pressed) {
    REXLOG_INFO("special referee: the player disqualifies person {}, frame {}", best, Rd32(base + kMatchFrames));
    PPCContext k = ctx;
    k.r3.u64 = who, k.r4.u64 = foul.victim, k.r5.u64 = 1, k.r6.u64 = 1;
    sub_82212410(k, base);
    Signal(ctx, base, ref);
    return false;
  }
  const Words& w = Say();
  Show(base, ref, CallButton(base, ref) == kButtonX ? 'X' : 'A', Naming(ctx, w.disqualify, base, who),
       std::string(foul.why == Why::kWeapon ? w.weapon : foul.why == Why::kHitReferee ? w.hit_referee : w.foul) + "  " +
           std::to_string((foul.left + 59) / 60));
  return true;
}

// -- The slide into a pin -----------------------------------------------------------------------------------------
constexpr uint32_t kCounts = 190, kGetDown = 0, kSlap = 1, kGetUp = 2;  // (the referee's count of a pin and its parts)
constexpr uint32_t kPart = 216, kFrame = 24, kCounting = 1856, kPinOn = 516, kBody = 304;
constexpr float kSlideWay = 17.0f;   // (hips; what is in the way makes it shorter)
constexpr float kOwnWay = 3.3f;      // (of that the get-down's own)
constexpr float kDownFrom = 28.0f, kSlideTime = 32.0f;  // (the get-down has 60 frames)
constexpr float kFirstSlap = 22.0f;  // (the slap's frame that counts)
constexpr float kClearMen = 6.0f;    // (his hips kept from either man: head, hips, knees and feet)
constexpr float kFront = 5.0f, kClearFront = 3.5f;  // (what goes ahead of his hips, and how far that is kept from them)
constexpr uint32_t kEarly = 30;      // (frames a press waits for the pin to be open for a count, while he runs)
constexpr float kRingEdge = 27.0f, kApronEdge = 36.0f;  // (the ropes at 31.3)

struct Slide {
  uint32_t ref = 0, pinner = 0, start = 0;  // the characters; the match frame
  float dx = 0, dz = 0, done = 0;           // the way he is carried; the part of it made
};
Slide g_slide;
struct Early {
  uint32_t ref = 0, at = 0;  // who pressed in his run before the count was open; the match frame
};
Early g_early;

// The special referee, when a player plays him and he is where the men are (in a room too, unlike the calls).
uint32_t CountingReferee(uint8_t* base) {
  if (!svr2011::SpecialRefereeMatch() || Rd32(base + kMatchOver)) return 0;
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t c = Person(base, i); c && Rd32(base + c + kRole) == 1) {
      if (Rd32(base + c + kPort) >= svr2011::kMaxPlayers) return 0;
      return svr2011::hctp::HctpRoomActive() && !svr2011::hctp::RoomMan(base, c) ? 0 : c;
    }
  return 0;
}

// The man whose pin the judge waits to be counted, or 0.
uint32_t Pinner(const uint8_t* base) {
  const uint32_t judge = Rd32(base + kJudge);
  if (!judge || Rd32(base + judge + 92) != kModePin) return 0;
  const uint32_t c = Person(base, Rd32(base + judge + 112));
  return c && Rd32(base + c + kPinOn) == 2 && Rd32(base + c + kPartner) ? c : 0;
}

struct Spot { float x = 0, z = 0; };
bool Bone(const uint8_t* base, uint32_t man, uint32_t part, Spot& at) {  // (1 the hips, 4 the head, 14 18 the knees, 15 19 the feet: hctp/fighter.cpp)
  const uint32_t m = Rd32(base + man + 112 + 4 * part);
  if (m < 0x10000u || m >= 0xF0000000u) return false;
  at = {RdF(base + m + 48), RdF(base + m + 56)};
  const float dx = at.x - RdF(base + man + kPlace), dz = at.z - RdF(base + man + kPlace + 8);
  return dx * dx + dz * dz < 20.0f * 20.0f;  // (false for a NaN too)
}

float ToLine(Spot p, Spot a, Spot b) {
  const float dx = b.x - a.x, dz = b.z - a.z, l = dx * dx + dz * dz;
  const float t = l > 0.0001f ? std::clamp(((p.x - a.x) * dx + (p.z - a.z) * dz) / l, 0.0f, 1.0f) : 0.0f;
  return svr2011::same::hypot(p.x - a.x - t * dx, p.z - a.z - t * dz);
}
// A man on the mat, as lines from his hips: to his head, and down each leg. (Head alone before 29 Dec: a slide past his legs
// pushed both men ~5 to the side, run 71slide2.)
struct OnMat {
  Spot hips, head, knee[2], foot[2];
};
OnMat LiesAt(const uint8_t* base, uint32_t man) {
  OnMat l;
  if (!Bone(base, man, 1, l.hips)) l.hips = {RdF(base + man + kPlace), RdF(base + man + kPlace + 8)};
  if (!Bone(base, man, 4, l.head)) l.head = l.hips;
  for (uint32_t i = 0; i < 2; ++i) {
    if (!Bone(base, man, 14 + 4 * i, l.knee[i])) l.knee[i] = l.hips;
    if (!Bone(base, man, 15 + 4 * i, l.foot[i])) l.foot[i] = l.knee[i];
  }
  return l;
}
float ToMan(Spot p, const OnMat& l) {
  float d = ToLine(p, l.hips, l.head);
  for (int i = 0; i < 2; ++i) d = std::min({d, ToLine(p, l.hips, l.knee[i]), ToLine(p, l.knee[i], l.foot[i])});
  return d;
}

// How far he gets the way he looks, his hips: to kSlideWay, or to what is in the way.
float FreeWay(PPCContext& ctx, uint8_t* base, uint32_t ref, uint32_t pinner, float ux, float uz) {
  const OnMat men[2] = {LiesAt(base, pinner), LiesAt(base, Rd32(base + pinner + kPartner))};
  const Spot from = {RdF(base + ref + kPlace), RdF(base + ref + kPlace + 8)};
  const float y = RdF(base + ref + kPlace + 4);
  const bool room = svr2011::hctp::HctpRoomActive(), ring = !room && !base[ref + kArea];
  const auto out = [](Spot p) { return std::max(std::fabs(p.x), std::fabs(p.z)); };
  float furthest = out(from);  // (outside: no further out than he or they are, the barricades stay behind that)
  for (const OnMat& m : men) furthest = std::max(furthest, out(m.hips));
  const auto front = [&](Spot p) { return Spot{p.x + kFront * ux, p.z + kFront * uz}; };
  float way = 0.0f, near_men[2], near_front[2];
  for (int i = 0; i < 2; ++i) near_men[i] = ToMan(from, men[i]), near_front[i] = ToMan(front(from), men[i]);
  for (float w = 1.0f; w <= kSlideWay; w += 1.0f) {
    const Spot p = {from.x + w * ux, from.z + w * uz};
    bool stop = ring ? out(p) > kRingEdge && out(p) > out({from.x + way * ux, from.z + way * uz})
                     : !room && (out(p) < kApronEdge || out(p) > furthest + 1.0f);
    for (int i = 0; i < 2; ++i) {  // (away from a man he stands close to he may go)
      const float d = ToMan(p, men[i]), f = ToMan(front(p), men[i]);
      stop |= (d < kClearMen && d < near_men[i]) || (f < kClearFront && f < near_front[i]);
      near_men[i] = d, near_front[i] = f;
    }
    if (stop || (room && !svr2011::hctp::ComClear(ctx, base, from.x, y, from.z, p.x, y, p.z))) break;
    way = w;
  }
  return way;
}

// He, all of him: his place, his body and the root his next motion starts from (hctp/sweep.cpp's MoveWhole, for the ring too).
void MoveMan(PPCContext& ctx, uint8_t* base, uint32_t man, float dx, float dz) {
  WrF(base + man + kPlace, RdF(base + man + kPlace) + dx), WrF(base + man + kPlace + 8, RdF(base + man + kPlace + 8) + dz);
  if (const uint32_t body = Rd32(base + man + kBody); body >= 0x10000u && body < 0xF0000000u)
    for (uint32_t at : {0u, 704u, 768u}) WrF(base + body + at, RdF(base + body + at) + dx), WrF(base + body + at + 8, RdF(base + body + at + 8) + dz);
  PPCContext k = ctx;
  k.r3.u64 = Rd32(base + man + 2596), k.r4.u64 = 0x434D4D44;  // ('CMMD')
  if (!k.r3.u32) return;
  sub_8269DFB0(k, base);
  const uint32_t root = k.r3.u32 ? Rd32(base + k.r3.u32 + 24) : 0;
  if (root >= 0x10000u && root < 0xF0000000u) WrF(base + root + 176, RdF(base + root + 176) + dx), WrF(base + root + 184, RdF(base + root + 184) + dz);
}

void PlayPart(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t part, float from) {
  PPCContext k = ctx;
  k.r3.u64 = man, k.r4.u64 = kCounts, k.r5.u64 = part, k.r6.u64 = 0, k.f1.f64 = from;
  sub_82396E80(k, base);
}

uint32_t MotionOf(const uint8_t* base, uint32_t man) { return Rd32(base + man + kMotion) & 0x7FFF; }

// He runs (the hook of sub_8228F2E0) and the count's button is pressed: down he goes. A press shortly before the judge has
// opened the count stays good for kEarly frames, as long as he runs. Too close to the men to slide: down on the spot. True: he is down.
bool SlideIn(PPCContext& ctx, uint8_t* base, uint32_t man) {
  if (!man || man != CountingReferee(base)) return false;
  const uint32_t input = Rd32(base + man + kInput);
  const uint32_t clock = Rd32(base + kMatchFrames);
  if (input && Rd16At(base + input + 72) & CallButton(base, man)) g_early = {man, clock};  // (+72: pressed now, frame_rate.cpp)
  if (g_early.ref != man || clock - g_early.at > kEarly) return false;
  const uint32_t pinner = Pinner(base);
  if (!pinner || pinner == man || Rd32(base + man + kPartner)) return false;
  for (uint32_t i = 0; i < kAll; ++i)  // (somebody counts already)
    if (const uint32_t c = Person(base, i); c && MotionOf(base, c) == kCounts) return false;
  const float yaw = RdF(base + man + kFacing), ux = -svr2011::same::sin(yaw), uz = -svr2011::same::cos(yaw);
  const float way = FreeWay(ctx, base, man, pinner, ux, uz), carried = std::max(way - kOwnWay, 0.0f);
  REXLOG_INFO("special referee: he slides into the pin - from ({:.1f} {:.1f}) yaw {:.2f}, {:.0f} ahead, frame {} (pressed {} before)",
              RdF(base + man + kPlace), RdF(base + man + kPlace + 8), yaw, way, clock, clock - g_early.at);
  g_early = {};
  PlayPart(ctx, base, man, kGetDown, kDownFrom);
  Wr32(base + man + kCounting, 1);  // (as the game's own start of the count, sub_82309B18)
  g_slide = {man, pinner, clock, carried * ux, carried * uz, 0.0f};
  return true;
}

// The slide, each update until his first slap has counted.
void SlideOn(PPCContext& ctx, uint8_t* base) {
  Slide& s = g_slide;
  if (!s.ref) return;
  const uint32_t clock = Rd32(base + kMatchFrames), part = Rd32(base + s.ref + kPart);
  if (CountingReferee(base) != s.ref || MotionOf(base, s.ref) != kCounts || part > kSlap) {  // (hit, or the match is over)
    REXLOG_INFO("special referee: the slide ends - motion {} part {}, frame {}", Rd32(base + s.ref + kMotion), part, clock);
    s = {};
    return;
  }
  if (part == kSlap && RdF(base + s.ref + kFrame) >= kFirstSlap) {
    REXLOG_INFO("special referee: he counts out of the slide, at ({:.1f} {:.1f}), count {}, frame {}", RdF(base + s.ref + kPlace),
                RdF(base + s.ref + kPlace + 8), Rd32(base + Rd32(base + kJudge) + 100), clock);
    s = {};
    return;
  }
  if (Pinner(base) != s.pinner) {
    REXLOG_INFO("special referee: the pin is over before he counts, he gets up, frame {}", clock);
    PlayPart(ctx, base, s.ref, kGetUp, 0.0f);
    s = {};
    return;
  }
  const float t = std::min(float(clock - s.start) / kSlideTime, 1.0f), made = t * (2.0f - t);
  if (made > s.done) MoveMan(ctx, base, s.ref, (made - s.done) * s.dx, (made - s.done) * s.dz), s.done = made;
}

void ForgetCalls() {
  std::lock_guard lock(g_mutex);
  for (Foul& f : g_fouls) f = {};
  g_kick = {}, g_tap = {}, g_hold = {}, g_forced = 0, g_tapped = 0;
  g_want = 0, g_pressed = 0;
}

// The referee's panel on character select: when it last drew, its fade (0-1) and the select screen's layout (the
// game's number, the rule's +52: 6 TRIPLE THREAT's, 9 FATAL-4-WAY's, 4 the CHAMPIONSHIP SCRAMBLE's, 11 the 2 on 3's).
std::atomic<int64_t> g_mark_at{0};
std::atomic<float> g_mark_alpha{0.0f};
std::atomic<uint32_t> g_mark_layout{0};
constexpr uint32_t kSelect = 0x82EDE630;  // (the select manager)

class RefereePrompt final : public rex::ui::ImGuiDialog {
 public:
  explicit RefereePrompt(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (NowMs() - g_mark_at.load() < 200) DrawMark(io);
    if (NowMs() - g_prompt_at.load() > 300 || !svr2011::MatchHudVisible()) return;
    Prompt p;
    {
      std::lock_guard lock(g_prompt_mutex);
      p = g_prompt;
    }
    svr2011::DrawHudPanel(io.DisplaySize.x, io.DisplaySize.y, svr2011::ButtonName(p.port, p.button), p.text, p.note);
    svr2011::TouchPromptCaption(p.port, svr2011::TouchButtonOf(p.button), p.text);  // (the touch button says the call)
    svr2011::HudShot(p.text);
  }

 private:
  // REFEREE beside the name bar of the panel that picks him, in the game's 16:9 area.
  void DrawMark(ImGuiIO& io) {
    struct Place { uint32_t layout; float x, y; };  // (the bar's right end and its middle)
    static constexpr Place kPlaces[] = {{6, 0.888f, 0.383f}, {9, 0.852f, 0.433f}, {4, 0.850f, 0.478f}, {11, 0.852f, 0.478f}};
    for (const Place& p : kPlaces)
      if (p.layout == g_mark_layout.load()) svr2011::DrawHudTag(io.DisplaySize.x, io.DisplaySize.y, p.x, p.y, "REFEREE", g_mark_alpha.load());
  }
};

}  // namespace

namespace svr2011 {

void SpecialRefereeSelectPanel(uint8_t* base, uint32_t panel) {
  const int slot = SpecialRefereeSelectSlot(base);
  if (slot < 0 || Rd32(base + panel + 256) != uint32_t(slot)) return;
  const uint32_t screen = Rd32(base + panel + 244), mgr = Rd32(base + kSelect);
  if (!screen || !mgr) return;
  const uint32_t bits = Rd32(base + screen + 92);  // (the screen's fade, 0-255: the panels draw with it)
  float fade;
  std::memcpy(&fade, &bits, 4);
  g_mark_layout = Rd32(base + mgr + Rd32(base + mgr + 13520) * 1352 + 1344);
  g_mark_alpha = std::clamp(fade / 255.0f, 0.0f, 1.0f);
  static int64_t last = 0;  // (once a visit: hidden test games have no overlay in their shots)
  const int64_t now = NowMs();
  if (now - last > 1000) REXLOG_INFO("special referee: REFEREE mark by panel {} (layout {}, fade {:.2f})", slot, g_mark_layout.load(), g_mark_alpha.load());
  last = now;
  g_mark_at = now;
}

void InstallSpecialRefereeOverlay(rex::ui::ImGuiDrawer* drawer) { new RefereePrompt(drawer); }

// A foul the game reports, before it does what it does with it (backstage_access.cpp's hook of sub_82212410; `from`: its caller).
void SpecialRefereeFoul(uint8_t* base, uint32_t who, uint32_t victim, bool forced, uint32_t from) {
  if (forced || !who || !base[kLive + 27]) return;
  const uint32_t ref = PlayerReferee(base);
  if (!ref || who == ref || base[who + 1622] || (victim && Rd32(base + victim + kTeam) == Rd32(base + who + kTeam))) return;
  const bool weapon = from > 0x8221E5E0 && from < kWeaponFoulEnd;  // (sub_8221E5E0: a hit with a weapon)
  Note(base, who, victim, victim == ref ? Why::kHitReferee : weapon ? Why::kWeapon : Why::kFoul);
}

// A man taps (match_types.cpp's hook of sub_822127E8): true when a player referee decides about it.
bool SpecialRefereeTap(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t by) {
  const uint32_t ref = man ? PlayerReferee(base) : 0;
  if (!ref) return false;
  // (told again within a second: the same tap still - he is asked once, whether his time is over or not)
  constexpr uint32_t kSameTap = 60;
  const uint32_t frame = Rd32(base + kMatchFrames);
  bool forced = false;
  {
    std::lock_guard lock(g_mutex);
    const bool again = g_tapped == man && frame >= g_tapped_at && frame - g_tapped_at <= kSameTap;
    g_tapped = man, g_tapped_at = frame;
    if (g_forced == man) forced = true, g_forced = 0;
    else if (again) return true;
    else g_tap = {kCallTime, man, by};
  }
  REXLOG_INFO("special referee: a tap{}, frame {}", forced ? " the referee called" : "", frame);
  if (forced && !base[man + kLost]) Submission(ctx, base, ref, man, by);
  return true;
}

// A submission hold's update (hctp/hold.cpp's hook of sub_82219830), and whether the man in it is made to give up.
void SpecialRefereeHold(uint32_t by, uint32_t man, uint32_t frame) {
  if (!SpecialRefereeMatch()) return;
  std::lock_guard lock(g_mutex);
  g_hold = {man, by, frame};
}
bool SpecialRefereeForcedTap(uint32_t man) {
  if (!man || !SpecialRefereeMatch()) return false;
  std::lock_guard lock(g_mutex);
  return g_forced == man;
}

// A fighter's control is about to run (match_types.cpp's hook of sub_82216C58): the referee's buttons, and the stick of the one sent out.
void SpecialRefereeControl(PPCContext& ctx, uint8_t* base, uint32_t fighter, uint32_t input) {
  if (!input || !fighter || !SpecialRefereeMatch()) return;
  const uint32_t ref = PlayerReferee(base);
  if (!ref) return;
  bool kicked;
  {
    std::lock_guard lock(g_mutex);
    kicked = g_kick.man == fighter && g_kick.stage == 0;
  }
  if (kicked) {
    float dx, dz;
    bool there;
    WayOut(base, fighter, dx, dz, there);
    PPCContext k = ctx;
    k.r3.u64 = input, k.r4.u64 = PushWord(ctx, base, dx, dz);
    __imp__sub_8221D480(k, base);
    return;
  }
  if (fighter != ref) return;
  const uint16_t held = Rd16At(base + input + 54), pressed = held & ~g_held_before & uint16_t(g_want.load());
  g_held_before = held;
  g_kept = uint16_t((g_kept & held) | pressed);
  if (pressed) g_pressed |= pressed;
  if (g_kept)
    for (uint32_t at : {68u, 70u, 72u, 74u, 76u}) Clear16(base + input + at, g_kept);  // (+54 stays: else the next reading is a new press)
}

// ONE ON ONE's own rule (0x53) has GIVE UP off (live +7: "does he give up", sub_821F24A8, says no without it), so nobody
// taps and the referee has no submission to call. With a player as the referee it counts as in ONE ON ONE and TAG TEAM
// (+7 1). From who is in the match alone, at every update: both sides of an online match and a replay set the same.
void SubmissionsCount(uint8_t* base) {
  constexpr uint32_t kOneOnOneReferee = 0x53, kGiveUp = 7;
  if (base[kLive] != kOneOnOneReferee || base[kLive + kGiveUp]) return;
  base[kLive + kGiveUp] = 1;
  REXLOG_INFO("special referee: one on one - submissions count, frame {}", Rd32(base + kMatchFrames));
}

void SpecialRefereeUpdate(PPCContext& ctx, uint8_t* base) {
  const uint32_t clock = Rd32(base + kMatchFrames);
  if (!clock) return;
  // (once a match, 2 s in: who has which role - +2624: 0 wrestler, 1 the special referee, 4 the normal referee - and
  // who plays him, +1152: a pad 0-3, else the CPU)
  static uint32_t last_clock = 0;
  static bool told = false;
  if (clock < last_clock) told = false, g_slide = {}, g_early = {}, ForgetCalls();
  const uint32_t passed = clock > last_clock ? clock - last_clock : 0;
  last_clock = clock;
  if (!told && clock >= 120) {
    told = true;
    std::string who;
    for (uint32_t i = 0; i < 10; ++i)
      if (const uint32_t c = Rd32(base + kChars + i * 4))
        who += " " + std::to_string(i) + ": role " + std::to_string(Rd32(base + c + kRole)) + " port " +
               std::to_string(Rd32(base + c + kPort)) + ";";
    REXLOG_INFO("special referee: people -{}", who);
  }
  SlideOn(ctx, base);
  const uint32_t ref = PlayerReferee(base), judge = Rd32(base + kJudge);
  if (!ref || !judge) return ForgetCalls();
  SubmissionsCount(base);
  KickOn(ctx, base, passed);
  const uint32_t pressed = g_pressed.exchange(0), mode = Rd32(base + judge + 92), a = CallButton(base, ref);
  if (mode == kModePin || mode == kModeCountOut) {  // (A counts: the calls wait, their time stands still)
    g_want = 0;
    const Words& w = Say();
    return Show(base, ref, a == kButtonX ? 'X' : 'A', mode == kModePin ? w.pin : w.count_out);
  }
  uint32_t want = 0;
  if (AskTap(ctx, base, ref, passed, pressed & a) || AskFoul(ctx, base, ref, passed, pressed & a) || AskKick(ctx, base, ref, pressed & a)) want |= a;
  else if (FalseTap(ctx, base, ref, passed, pressed & kButtonY)) want |= kButtonY;
  g_want = want;
}

}  // namespace svr2011

// A blow at the referee, counted by the game (+1958, +1960): r3 who, r4 the referee. A man who isn't in the match now
// answers for his team: his partner who is.
REX_EXTERN(__imp__sub_8221E398);
REX_HOOK_RAW(sub_8221E398) {
  uint32_t who = ctx.r3.u32;
  const uint32_t victim = ctx.r4.u32;
  __imp__sub_8221E398(ctx, base);
  const uint32_t ref = PlayerReferee(base);
  if (!who || !ref || victim != ref || who == ref || !base[kLive + 27]) return;
  if (base[who + kState])
    for (uint32_t i = 0; i < 6; ++i)
      if (const uint32_t c = Person(base, i); c && c != ref && !base[c + kState] && !base[c + kLost] && Rd32(base + c + kTeam) == Rd32(base + who + kTeam)) {
        who = c;
        break;
      }
  Note(base, who, ref, Why::kHitReferee);
}

// The run's buttons (r3 the walk object, +280 the man; -> 1: he has begun something else). Rooms and ring alike.
REX_HOOK_RAW(sub_8228F2E0) {
  if (ctx.r3.u32 && SlideIn(ctx, base, Rd32(base + ctx.r3.u32 + 280))) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_8228F2E0(ctx, base);
}
