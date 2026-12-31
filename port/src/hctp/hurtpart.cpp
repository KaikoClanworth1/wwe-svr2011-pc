// A badly hurt man holds the hurt part once, then goes on, in an HCTP room as in HCTP [C CLegPain 0x1d8300, CArmPain, CBodyPain, CHeadPain, MakePain 0x1d8d70,
// MakeGloNagePain 0x1d8f90; re_play_rules.md 17.38, row ALL-90]. The four motions are 2011's own (511 to 514, bank 0), which its own code never starts [L: no
// place found]. Set off, always with that part under 20 of 100: 1 in 6 as he goes into one of the lying acts below, by the part that act is for; or 100 in 256 as
// he does a grapple move on a dazed man, the first such part from a random one on. Then for 900 updates, and it plays at his first update standing, walking or
// dazed (act 3) with empty hands, never out of a run; again each time he has lain down in between.
// Not by a whip, a special, a move that is reversed (all of Nage 0x1c7f90). 2011's grapple can go through a lock-up first: that he was dazed is noted as the pair
// begins, the draw is at the move itself.
// Only where the stances are HCTP's too (OwnMeter). By the match's state and its shared random row, so two PCs do the same. Potential: not played.
#include "hctp/hctp.h"

namespace svr2011::hctp {
namespace {
constexpr int kLasts = 900, kLimit = 400;  // (updates; the longest motion is 133 frames, 266 updates)
constexpr const char* kPart[4] = {"head", "body", "arms", "legs"};

struct Hurt {
  uint32_t man = 0;
  int left[4] = {};     // updates it still counts, 0: not set off
  bool due[4] = {};     // it plays at his next chance
  int plays = 0;        // updates since one of the motions began, 0: none
  uint32_t dazed = 0;   // the man he has in a pair, dazed as it began; 0 once drawn, or when it is no move
};
Hurt g_hurt[8];
const AtMatchStart g_fresh([] { Fresh(g_hurt); });

// The part a lying act is for, -1 none: 441 to 452 face up, 471 to 482 the same face down.
int PartOf(uint32_t act) {
  switch (act >= 471 && act <= 482 ? act - 30 : act) {
    case 446: case 447: case 452: return 0;
    case 443: case 448: case 449: case 450: case 451: return 1;
    case 442: case 445: return 2;
    case 441: case 444: return 3;
    default: return -1;
  }
}

// 2011's grapple moves: 1000 on, less the strikes and the whip; before one, the lock-up or the tries (room31.cpp OffTrailer, comchoice.cpp Locked).
bool Move(uint32_t a) { return a >= 1000 && a < 12500 && a != 1700 && a != 8030 && (a < 3000 || a > 3999); }
bool Before(uint32_t a) { return a == 220 || a == 53 || a == 56 || a == 234 || (a >= 21100 && a < 21300); }

bool Low(const uint8_t* base, uint32_t hp, int part) {
  const int full = int(int16_t(uint16_t(base[hp + 64 + 2 * part]) << 8 | base[hp + 65 + 2 * part]));
  return 5 * PartsLeft(base, hp).left[part] < full;
}

void SetOff(Hurt& h, int i, int part, const char* why) {
  h.left[part] = kLasts, h.due[part] = true;
  UpdateLogNote(fmt::format("hurt part: fighter {}, {} - {}", i, kPart[part], why));
}
}  // namespace

void HurtParts(PPCContext& ctx, uint8_t* base) {
  if (!OwnMeter(base) || Cur().game || Cur().steps == 0) return;
  const bool over = Rd32(base + 0x82E3DF20) != 0;
  for (int i = 0; i < 8; ++i) {
    Hurt& h = g_hurt[i];
    const uint32_t man = RoomChar(base, uint32_t(i)), hp = man ? Rd32(base + man + 2572) : 0;
    if (man != h.man) h = {}, h.man = man;
    if (!man || !hp) continue;
    const FState& st = State(i);
    if (st.f != man) continue;
    if (st.act >= 511 && st.act <= 514) {  // (its end is the motion's own; one that doesn't end is ended here)
      if (++h.plays > kLimit) h.plays = 0, Stand(ctx, base, man, true, "his hurt part's motion didn't end");
    } else {
      h.plays = 0;
    }
    for (int p = 0; p < 4; ++p) {
      if (h.left[p] > 0) h.left[p] = std::max(0, h.left[p] - Cur().steps);
      if (!h.left[p]) h.due[p] = false;
      else if (Lying(st.pose)) h.due[p] = true;
    }
    if (st.act != st.prev_act) {
      if (const int p = PartOf(st.act); p >= 0 && Low(base, hp, p) && RoomRand() % 6 == 0) SetOff(h, i, p, "as he goes down");
      const FState& his = StateOf(base, st.partner);
      if (st.paired && st.prev_pose != Pose::PairDrive && st.prev_pose != Pose::PairDriven)
        h.dazed = his.f == st.partner && GroggyAct(his.prev_act) ? st.partner : 0;
      const bool does = h.dazed && h.dazed == st.partner && st.pose == Pose::PairDrive && Move(st.act) && !SpecialNow(base, man);
      if (does || !st.paired || !Before(st.act)) h.dazed = 0;
      if (does && (RoomRand() & 0xFF) < 100)
        for (int k = 0, from = RoomRand() & 3; k < 4; ++k)
          if (const int p = (k + from) & 3; Low(base, hp, p)) {
            SetOff(h, i, p, "at his move on a dazed man");
            break;
          }
    }
    const bool can = st.act == 3 || st.pose == Pose::Stance || st.pose == Pose::Idle || st.pose == Pose::Walk;
    if (!can || over || st.paired || st.partner || st.weapon || base[man + 446] || OurAct(base, man)) continue;
    for (int p = 0; p < 4; ++p) {
      if (!h.due[p]) continue;
      h.due[p] = false;
      const uint32_t act = p == 0 ? 513 : p == 1 ? 514 : p == 2 ? 512 : 511, x = p < 2 ? uint32_t(RoomRand() & 1) : 0;
      const bool plays = TestJumpAct(ctx, base, man, act, x);
      UpdateLogNote(fmt::format("hurt part: fighter {} holds his {}, act {} ({}){}", i, kPart[p], act, x, plays ? "" : " - NOT THERE"));
      if (plays) h.plays = 1;
      break;
    }
  }
}

}  // namespace svr2011::hctp
