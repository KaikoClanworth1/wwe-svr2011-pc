// WWE SmackDown vs. Raw 2011 - SmackDown! Here Comes the Pain rooms: what the buttons do with one of the rooms' own weapons in a man's hands, by HCTP's rules
// (re_play_rules.md 13.1, 13.3; weapons-spec-48 sections 2, 3 and 8). The game's own handler (sub_82297D40) still reads the pad; changed is what it starts:
// - the strike button with the stick up or down: 15250, which becomes 15251 / 15252 as it hits; left or right with a stick or a chair: 15140. Players only:
//   a computer man goes on choosing as 2011's does.
// - a strike becomes the pair act of its hit only with a chair, a lid or a tyre (types 3 and 16); 2011 has one for the others too, a steps' 15121.
// - put down: he just lets go, the weapon falls.
// - the B button throws it: 15090 standing or walking, 15100 running. It hits the men on their feet or riding in its way (ThrownHits).
// - a blow with it takes HCTP's amount by weapon (sub_821FC330 below).
// HCTP's rooms only (not another game's), and only a weapon of the rooms' own.
#include <cstring>

#include "hctp.h"
#include "match_sum.h"

#include "../backstage_access.h"
#include "../backstage_normal.h"
#include "../guest_mem.h"
#include "../match_types.h"
#include "../weapon_mods.h"
#include "../weapon_sounds.h"
#include "../weapon_motions.h"

REX_EXTERN(sub_821CE318);  // (a weapon is let go: it falls, 15160)
REX_EXTERN(sub_8286E4D0);  // (r3 +12 = r4: a word of the man's part at +780)
REX_EXTERN(sub_8218FDD0);  // (a man and the weapon in his hands into one act: r4 it, r5 the weapon's type)
REX_EXTERN(sub_8221DD88);  // (does r3 reverse: his button in its window, or his AI's word; r4 0 a strike, r6 by whom or 0)
REX_EXTERN(sub_8269DFB0);  // (the component with a tag)
REX_EXTERN(sub_82220BC8);  // (a hit on r4: his +2276 who hits, his +2284.. or, by himself, his +2176.. the attack)
REX_EXTERN(sub_825E69C0);  // (a weapon's sound event: audio.cpp answers for the rooms' own)
REX_EXTERN(sub_8220E8B8);  // (a man back to his stance, r4 how soft)

namespace svr2011::hctp {
namespace {

bool g_low[8] = {};                       // (his 15250 was started with the stick down)
thread_local uint32_t t_type = 0;         // (inside sub_8221FFD8: the type of the rooms' weapon that hits, 0 none)
thread_local bool t_low = false;
thread_local bool t_sprays = false;    // (... is HCTP's extinguisher)
thread_local bool t_stands = false;    // (... the man it hits stands still with a rooms' weapon)

struct Throw {
  uint32_t man = 0, weapon = 0, act = 0;  // (weapon 0: it is on its way, he plays the rest; so with a catch, 15476)
  int t = 0, still = 0;
  float yaw = 0, frame = -1.0f;
};
Throw g_throw[8];

// Who stood still with which of the rooms' weapons as the last update ended, and the way he faced.
struct Stood {
  uint32_t man = 0, weapon = 0;
  float yaw = 0;
};
Stood g_stood[8];

// A thrown weapon in the air, and whom it has hit (each man once a throw).
struct Flying {
  uint32_t weapon = 0, by = 0, hit = 0;
  uint32_t struck = 0;  // (whose blow has met it: once a blow)
};
Flying g_flying[8];
// What he had in his hands at the last update, and in which act.
struct Had {
  uint32_t man = 0, weapon = 0, act = 0;
};
Had g_had[8];
// His last attack that had a record (its four amounts, 2011's word at +2180), and whether it was one with a weapon. 0: none yet.
struct LastAttack {
  uint32_t man = 0, parts = 0;
};
LastAttack g_attack[8];
// HCTP's place of each weapon in its list (g_pWeapon), by 2011's.
struct Place {
  uint32_t weapon = 0;
  int at = -1;
};
Place g_place[72];
size_t g_place_room = ~size_t(0);

const AtMatchStart g_fresh([] {
  Fresh(g_stood), Fresh(g_flying), Fresh(g_had), Fresh(g_attack), Fresh(g_place), g_place_room = ~size_t(0);
  for (Throw& t : g_throw) t = {};
  for (bool& low : g_low) low = false;
});

// The microphone of SYM's I QUIT is 2011's own model, thrown, falling and hitting like a room's own weapon.
bool IquitMic(const uint8_t* base, uint32_t weapon) { return Rd32(base + weapon + 80) == 142 && Cur().game && svr2011::SymIQuitMatch(base); }
bool Thrown(const uint8_t* base, uint32_t weapon) { return svr2011::RoomsOwnWeapon(Rd32(base + weapon + 80)) || IquitMic(base, weapon); }

uint32_t HeldThrown(const uint8_t* base, uint32_t man) {
  if (!man || !RoomMan(base, man)) return 0;
  const uint32_t held = Rd32(base + man + 1828), weapon = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
  return weapon && Thrown(base, weapon) ? weapon : 0;
}
// ... any weapon at all, 2011's own too.
uint32_t HeldAny(const uint8_t* base, uint32_t man) {
  const uint32_t held = man ? Rd32(base + man + 1828) : ~0u;
  return held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
}
// ... in one of HCTP's rooms (another game's keeps its own blows, sprays and holds).
uint32_t HeldOwn(const uint8_t* base, uint32_t man) { return Cur().game ? 0 : HeldThrown(base, man); }

// The speed of a loose weapon: its 'GRAV' component, +64 (x, y, z). 0: none.
uint32_t SpeedOf(PPCContext& ctx, uint8_t* base, uint32_t weapon) {
  const auto saved = ctx;
  ctx.r3.u64 = weapon + 1120, ctx.r4.u64 = 0x47524156;
  sub_8269DFB0(ctx, base);
  const uint32_t found = ctx.r3.u32;
  ctx = saved;
  const uint32_t data = found ? Rd32(base + found + 24) : 0;
  return data ? data + 64 : 0;
}

bool Tyre(const uint8_t* base, uint32_t weapon) { return svr2011::RoomsWeaponIs(Rd32(base + weapon + 80), "hctp_hubcap"); }

// How a loose weapon of the rooms' own falls [C re_play_rules.md 13.5, 13.11]: 0.09 more an update, the tyre 0.04; 2011 has 0.08 for all. The
// component keeps a pull of its own (+32) while its +52 isn't 0 (sub_822758A0); back to the game's as soon as the weapon isn't in the air.
void Gravity(PPCContext& ctx, uint8_t* base) {
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * i);
    if (!w || !Thrown(base, w)) continue;
    const uint32_t speed = SpeedOf(ctx, base, w);
    if (!speed) continue;
    const bool falls = Rd32(base + w + 212) == 15160;
    if (falls) WrF(base + speed - 32, Tyre(base, w) ? 0.04f : kFallMore), WrF(base + speed - 12, 1.0f);
    else if (RdF(base + speed - 12) == 1.0f) WrF(base + speed - 12, 0.0f);
  }
}

// The room's start weapons take the 'w' places of its weapon_slots line in 2011's order (no line: 0, 1, 2 ..); one that comes later the first
// that is free (MakeWeaponGame / GetWeaponAki). [OURS: a weapon carried in from another room counts as one that comes later]
void Places(uint8_t* base) {
  const bool fresh = g_place_room != g_cur;
  if (fresh) Fresh(g_place), g_place_room = g_cur;
  const std::string& line = Cur().weapon_slots;
  const auto taken = [&](int at) {
    if (size_t(at) < line.size() && line[size_t(at)] == 'p') return true;
    for (const Place& p : g_place)
      if (p.weapon && p.at == at) return true;
    return false;
  };
  const auto place = [&](uint32_t i, uint32_t w, bool start) {
    int at = 0;
    while (taken(at) || (start && size_t(at) < line.size() && line[size_t(at)] != 'w')) ++at;
    g_place[i] = {w, at};
  };
  for (const bool held : {false, true})
    for (uint32_t i = 0; i < 72; ++i) {
      const uint32_t w = Rd32(base + 0x82DE0220 + 4 * i);
      const bool here = w && svr2011::RoomsOwnWeapon(Rd32(base + w + 80)) && RdF(base + w + 292) < 2500.0f;  // (not one put away)
      if (!here || g_place[i].weapon != w) {
        if (!here) g_place[i] = {};
        else if (held || !HeldWeapon(base, i)) place(i, w, fresh && !held);
      }
    }
}

// The hit balls of a room's weapon (this room's, or those of the room it was carried from; null: none known).
const std::vector<std::array<float, 4>>* BallsOf(int id) {
  if (const auto it = Cur().weapon_balls.find(id); it != Cur().weapon_balls.end()) return &it->second;
  for (const Room& r : g_rooms)
    if (const auto it = r.weapon_balls.find(id); it != r.weapon_balls.end()) return &it->second;
  return nullptr;
}

// The underside it lies on at rest (the same rooms asked; null: it lies as in HCTP, on its balls).
const float* RestOf(int id) {
  if (const auto it = Cur().weapon_rest.find(id); it != Cur().weapon_rest.end()) return &it->second;
  for (const Room& r : g_rooms)
    if (const auto it = r.weapon_rest.find(id); it != r.weapon_rest.end()) return &it->second;
  return nullptr;
}

// The matrix of its first part, rows the axes and the place.
void PlacedAs(uint8_t* base, uint32_t weapon, float (&m)[16]) {
  const float x = RdF(base + weapon + 288), y = RdF(base + weapon + 292), z = RdF(base + weapon + 296);
  const float plain[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
  std::copy(std::begin(plain), std::end(plain), m);
  if (const uint32_t at = Rd32(base + weapon + 112); at >= 0x10000u && at < 0xF0000000u) {
    float g[16];
    for (uint32_t k = 0; k < 16; ++k) g[k] = RdF(base + at + 4 * k);
    const float off = std::fabs(g[12] - x) + std::fabs(g[13] - y) + std::fabs(g[14] - z);
    if (off < 15.0f) std::copy(std::begin(g), std::end(g), m);
    static int said = 0;
    if (!(off < 15.0f) && ++said <= 5) UpdateLogNote(fmt::format("weapon: the matrix of {} is not at its place ({:.1f} off): taken unturned", Rd32(base + weapon + 80), off));
  }
}

// Its balls, turned with it: through the matrix of its first part (+112), as HCTP does (0x20f080) and as 2011's own test of a weapon's balls
// (sub_82283348) [C asm]. Should that one not be where the weapon is: unturned, about its place.
template <typename F>
bool AnyBall(uint8_t* base, uint32_t weapon, F&& touches) {
  const float x = RdF(base + weapon + 288), y = RdF(base + weapon + 292), z = RdF(base + weapon + 296);
  const auto* balls = BallsOf(int(Rd32(base + weapon + 80)));
  if (!balls) return touches(x, y, z, 3.0f);
  float m[16];
  PlacedAs(base, weapon, m);
  for (const auto& b : *balls)
    if (touches(b[0] * m[0] + b[1] * m[4] + b[2] * m[8] + m[12], b[0] * m[1] + b[1] * m[5] + b[2] * m[9] + m[13],
                b[0] * m[2] + b[1] * m[6] + b[2] * m[10] + m[14], b[3]))
      return true;
  return false;
}

// HCTP's shadow under a weapon (CWeaponMaruKage 0x20ad50, re_effects.md 20): one soft round spot, always while the weapon is drawn, lying, in the
// air or in a hand. Its kind has a size n and two points; between them, seen from above, the spot is stretched: n wide, n + their distance
// long. It is 0.1 over the weapon's place and at least 0.6 over height 0, wherever the floor is. The spots are the records of the room's prop of kind
// 'weaponshadow', a flat 10 x 10 on the model's second bone. Only seen: nothing of the match goes by it.
std::map<int, bool> g_blob_out;  // (record -> it lies out of sight)
const AtMatchStart g_fresh_blobs([] { g_blob_out.clear(); });

const std::array<float, 7>* BlobOf(int id) {
  if (const auto it = Cur().weapon_blobs.find(id); it != Cur().weapon_blobs.end()) return &it->second;
  for (const Room& r : g_rooms)
    if (const auto it = r.weapon_blobs.find(id); it != r.weapon_blobs.end()) return &it->second;
  return nullptr;
}

// As its draw decides it (sub_821CFE58) [C asm], and a man a door scene leaves out takes it with him (doorscene.cpp).
bool WeaponDrawn(const uint8_t* base, uint32_t w) {
  if (!Rd32(base + w + 476) || !Rd32(base + w + 492) || Rd32(base + w + 624)) return false;
  const uint32_t man = Rd32(base + w + 96);
  if (!man || Rd32(base + man + 1828) != Rd32(base + w + 1152)) return true;
  return Rd32(base + man + 476) && !SceneLeavesOut(man);
}

// HCTP's hit by a thrown weapon [C re_play_rules.md 13.10]: he counts as his own attacker. So it takes what his own last attack would take, on the
// one part the weapon's place in the list names, and he reacts by the way he faces in the room, not by where it came from.
constexpr uint32_t kGone = 446;  // (a byte: he is beaten)
void HitByThrown(PPCContext& ctx, uint8_t* base, uint32_t man, int i, uint32_t weapon) {
  const int n = WeaponSlot(base, weapon), at = n >= 0 ? g_place[n].at : -1;
  const int part = at < 0 || at > 14 ? -1 : at == 0 ? 0 : at < 3 ? 1 : at < 9 ? 2 : 3;
  const uint32_t last = g_attack[i].man == man ? g_attack[i].parts : 0;
  const uint32_t took = part < 0 ? 0 : last >> (27 - 5 * part) & 31;
  const bool gone = base[man + kGone] != 0;
  LetGoOfWeapon(ctx, base, man);  // (as in HCTP: only a blow struck by a man leaves it in his hands, KeepsIt below)
  if (took) {
    uint32_t had[8];
    const uint32_t who = Rd32(base + man + 2276);
    for (uint32_t k = 0; k < 8; ++k) had[k] = Rd32(base + man + 2176 + 4 * k), Wr32(base + man + 2176 + 4 * k, 0);
    Wr32(base + man + 2176, had[0]);
    Wr32(base + man + 2180, took << (27 - 5 * part));
    Wr32(base + man + 2276, Rd32(base + man + 1156));
    const auto saved = ctx;
    // (the special meter: nobody is paid, as in HCTP - SetDamage and Da add nothing when the man is his own attacker, and the thrower isn't in
    // it at all [C re_play_rules.md 13.10, 17.20]. Here: lying.cpp's sub_821F5938 leaves before MeterGive when the hitter is the man himself)
    ctx.r3.u64 = man, ctx.r4.u64 = man;
    sub_82220BC8(ctx, base);
    ctx = saved;
    Wr32(base + man + 2276, who);
    for (uint32_t k = 0; k < 8; ++k) Wr32(base + man + 2176 + 4 * k, had[k]);
  }
  // (the level of his last attack's record: 1 for a weapon's swing. 2011's own moves have none of HCTP's: 1 too, 0 before his first attack)
  // (HCTP's fixed way is -45 degrees; the rooms are turned by 180 in 2011: 135)
  const float yaw = std::remainder(RdF(base + man + 276) - 2.356194f, 6.2831853f), off = std::fabs(yaw);
  uint32_t act = at >= 10 && at <= 12 ? 410 : at == 13 ? 411 : off <= 0.785398f ? 330 : off > 2.303835f ? 380 : yaw > 0 ? 390 : 391;
  if (!last && act == 330) act = at == 2 || at == 3 ? 400 : RoomRand() & 15 ? 300 : 360;
  if (!last && act == 380) act = 370;
  // (beaten already: 360, or 380 from behind; beaten by this: 360 [C re_play_rules.md 13.10])
  const bool legs = act == 410 || act == 411, out = base[man + kGone] != 0;
  if (gone) act = act == 370 || act == 380 ? 380 : 360;
  else if (out) act = 360;
  const uint32_t drawn = uint32_t(RoomRand()) % ReactionKinds(act), variant = legs && out ? 0 : drawn;  // (evenly, by nothing else; after the legs' x 0)
  const HitAct plays = React(ctx, base, man, act, variant);
  UpdateLogNote(fmt::format("weapon: thrown {} (place {}) hits fighter {}: {} on part {}, act {} (HCTP's {}){}, kind {}", Rd32(base + weapon + 80), at, i, took, part, plays.act, act,
                            plays.act ? "" : " (no motion)", plays.kind));
}

// HCTP's catch [C re_play_rules.md 13.5]: the thrown weapon has reached him and his reversal succeeds. 2011's own test for a strike's reversal
// (sub_8221DD88: the button within its window; no attacker named), then act 15476 with the weapon (46 updates for the TV), facing it; after
// it he stands armed. No damage. A man with a weapon in his hands can't, and the computer never tries [C 0x1bcbc0, 0x293ca0]: there it could only
// come from a press meant for something else.
bool Catches(PPCContext& ctx, uint8_t* base, uint32_t man, int i, uint32_t weapon, uint32_t speed) {
  constexpr uint32_t kCatch = 15476;
  if (Rd32(base + man + 1828) != 0xFFFFFFFFu || ComputerMan(base, man)) return false;
  const uint32_t type = Rd32(base + weapon + 1156);
  const auto saved = ctx;
  bool can = svr2011::HctpWeaponMotion(base, kCatch, type) > 0;
  if (can) {
    ctx.r3.u64 = man, ctx.r4.u64 = 0, ctx.r5.u64 = 0, ctx.r6.u64 = 0;
    sub_8221DD88(ctx, base);
    can = ctx.r3.u32 != 0;
    ctx = saved;
  }
  if (!can) return false;
  if (speed) WrF(base + speed, 0.0f), WrF(base + speed + 4, 0.0f), WrF(base + speed + 8, 0.0f);
  const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296);
  const float yaw = same::atan2(-(RdF(base + weapon + 288) - x), -(RdF(base + weapon + 296) - z));
  Wr32(base + man + 1828, Rd32(base + weapon + 1152));
  WrF(base + man + 276, yaw), WrF(base + weapon + 276, yaw);  // (both turned: the weapon follows his place in such an act, not his way)
  ctx.r3.u64 = man, ctx.r4.u64 = kCatch, ctx.r5.u64 = type;  // (both start it, the weapon is linked to him)
  sub_8218FDD0(ctx, base);
  ctx = saved;
  PlaceFighter(base, man, x, y, z, yaw);
  WrF(base + weapon + 276, yaw);
  Adopt(base, man, End::Feet, "catches a weapon");
  g_throw[i] = {man, 0, kCatch, 0, 0, yaw, -1.0f};
  UpdateLogNote(fmt::format("weapon: thrown {} (type {}) caught by fighter {}, yaw {:.2f}", Rd32(base + weapon + 80), type, i, yaw));
  return true;
}

// Another man's blow hit one who stood still with his weapon (HCTP's act 15020 and no other): whatever its level, he plays one of 15500 to 15502
// and keeps the weapon; he isn't turned and doesn't go down by it [C CCharAtari::Ateta 0x1d04c4, re_play_rules.md 13.4]. The part it struck
// has lost its health already. 2011 has just let the weapon fall and started its own reaction: both are taken back in the same update.
void KeepsIt(PPCContext& ctx, uint8_t* base, uint32_t man, int i) {
  const Stood s = g_stood[i];
  if (!s.weapon || s.man != man || Rd32(base + man + 1828) != 0xFFFFFFFFu || Rd32(base + man + 96) || OurAct(base, man)) return;
  if (WeaponSlot(base, s.weapon) < 0 || Rd32(base + s.weapon + 212) != 15160) return;  // (it falls, and nobody else has it)
  const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
  if (!(act < 20 || (act >= 300 && act < 700))) return;
  const LastHit hit = LastHitOn(base, man);
  if (!hit.by || hit.by == man || Slot(base, hit.by) < 0 || Rd32(base + kMatchFrames) - hit.frame > 1) return;
  const uint32_t type = Rd32(base + s.weapon + 1156), key = 15500 + uint32_t(RoomRand() % 3);
  const auto saved = ctx;
  if (!svr2011::HctpWeaponMotion(base, key, type)) return;  // (a weapon whose set isn't in yet: 2011's way)
  if (const uint32_t speed = SpeedOf(ctx, base, s.weapon)) WrF(base + speed, 0.0f), WrF(base + speed + 4, 0.0f), WrF(base + speed + 8, 0.0f);
  const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296);
  Wr32(base + man + 1828, Rd32(base + s.weapon + 1152));
  WrF(base + man + 276, s.yaw), WrF(base + s.weapon + 276, s.yaw);  // (both turned: see the catch)
  ctx.r3.u64 = man, ctx.r4.u64 = key, ctx.r5.u64 = type;  // (both start it, the weapon is linked to him)
  sub_8218FDD0(ctx, base);
  ctx = saved;
  PlaceFighter(base, man, x, y, z, s.yaw);
  WrF(base + s.weapon + 276, s.yaw);
  Adopt(base, man, End::Feet, "struck with a weapon in his hands");
  g_throw[i] = {man, 0, key, 0, 0, s.yaw, -1.0f};
  UpdateLogNote(fmt::format("weapon: fighter {} struck by {} (2011's act {}) keeps {} (type {}): {}", i, Slot(base, hit.by), act, Rd32(base + s.weapon + 80), type, key));
}

// ... from its first loose update until it lands: a man on his feet or in a strike with a weapon. A man it hits doesn't stop
// it: it goes on to the next, each once a throw. A blow with a weapon that meets it doesn't turn it either: it may hit everybody again, the
// thrower too (HCTP means to send it back but turns the speed of the weapon in the hand; 2011 has kept that, with the rumble: sub_82283988).
// Only the tyre stops there and falls, and only in rooms 33 and 34 [C 13.11].
void ThrownHits(PPCContext& ctx, uint8_t* base) {
  Places(base);
  for (Flying& f : g_flying) {
    if (!f.weapon) continue;
    if (WeaponSlot(base, f.weapon) < 0 || Rd32(base + f.weapon + 212) != 15160) {
      f = {};
      continue;
    }
    if (Cur().game && Cur().game->hits && Cur().game->hits(base, f.weapon)) continue;  // (the snowball: sym/snow.cpp sees to its hits)
    const uint32_t speed = SpeedOf(ctx, base, f.weapon);
    for (int i = 0; i < 8 && f.weapon; ++i) {
      const uint32_t man = RoomChar(base, uint32_t(i));
      if (!man) continue;
      const FState& st = State(i);
      if (st.f != man) continue;
      if (st.pose == Pose::WeaponStrike) {
        const uint32_t held = Rd32(base + man + 1828), w = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0, body = w ? Rd32(base + w + 304) : 0;
        const bool meets = body && !(f.struck >> i & 1) && AnyBall(base, f.weapon, [&](float x, float y, float z, float r) {
          return same::hypot(same::hypot(RdF(base + body) - x, RdF(base + body + 8) - z), RdF(base + body + 4) - y) < r + 3.0f;
        });
        if (meets) {
          f.struck |= 1u << i, f.hit = 0, f.by = 0;
          UpdateLogNote(fmt::format("weapon: thrown {} met by fighter {}'s blow: it may hit everybody again", Rd32(base + f.weapon + 80), i));
        }
      } else {
        f.struck &= ~(1u << i);
      }
      if (man == f.by || (f.hit >> i & 1)) continue;
      // (and a man who rides, as any standing one [C re_play_rules.md 10.9]; not while he gets on or off, or drags somebody)
      float mx = RdF(base + man + 288), my = RdF(base + man + 292), mz = RdF(base + man + 296);
      const bool rides = RiderReach(base, man, mx, mz) > 0.0f;
      if (!rides && ((!OnFeet(st.pose) && st.pose != Pose::WeaponStrike) || OurAct(base, man))) continue;
      const bool seated = rides && SeatedBody(man, &mx, &mz);  // (on the bike his body is 6.4 from his place)
      // (his body: 3.5 round his place, 18 tall [G])
      const bool meets = AnyBall(base, f.weapon, [&](float x, float y, float z, float r) {
        return same::hypot(x - mx, z - mz) < r + 3.5f && y < my + r && y > my - 18.0f - r;
      });
      if (!meets) continue;
      if (!rides && Catches(ctx, base, man, i, f.weapon, speed)) {  // (who rides can't [C 10.9])
        f = {};
        break;
      }
      f.hit |= 1u << i;
      const bool stops = (Cur().number == 33 || Cur().number == 34) && Tyre(base, f.weapon);
      if (speed && stops) WrF(base + speed, 0.0f), WrF(base + speed + 4, 0.0f), WrF(base + speed + 8, 0.0f);
      const uint32_t ev = (ctx.r1.u32 - 0x200) & ~15u;  // (below the frames: what the game posts as a weapon strikes)
      Wr32(base + ev, 0x1873B), Wr32(base + ev + 4, 0), Wr32(base + ev + 8, Rd32(base + f.weapon + 80)), Wr32(base + ev + 12, f.weapon);
      const auto saved = ctx;
      ctx.r1.u64 = ev - 0x100, ctx.r3.u64 = ev;
      sub_825E69C0(ctx, base);
      ctx = saved;
      const float yaw = RdF(base + man + 276);
      const bool drives = g_fork.rider == man;
      HitByThrown(ctx, base, man, i, f.weapon);
      if (drives) KnockOffForklift(ctx, base, man);  // (every hit does, with its own fall [C 10.9])
      else if (seated) PlaceFighter(base, man, mx, my, mz, yaw), SnapRoot(base, man, true);  // (his reaction starts under his body, as in HitReact)
      if (rides) UpdateLogNote(fmt::format("ride: fighter {} is hit by a thrown weapon", i));
    }
  }
}

// What a blow with the rooms' weapon takes of a part, HCTP's way (a free swing only of the part it struck, a pair act of all four: 2011's own
// damage step, sub_821F3A88, goes by the same mask) [C ActionLink 0x1d7a00, re_play_rules.md 13.4]: the act's own amounts x 3 x the weapon's
// factor, 31 at most. The mod's damage= is twice that factor. The acts of a hit without a record of their own go on with the blow's.
uint32_t BlowParts(uint32_t act, float damage) {
  int own[4] = {};
  switch (act) {
    case 15110: case 15111: case 15115: case 15116: case 15120: case 15130: case 15131: case 15140: case 15141: case 15150: case 15160:
    case 15250: case 15251: case 15252:
      for (int& v : own) v = 4;
      break;
    case 15121: own[0] = 16, own[1] = 4; break;
    case 15261: case 15271: case 15281: own[0] = 20; break;
    default: return 0;
  }
  uint32_t word = 0;
  for (int k = 0; k < 4; ++k) word |= uint32_t(std::min(31, int(float(own[k]) * 1.5f * damage))) << (27 - 5 * k);
  return word;
}

// SYM's amounts for a blow with any weapon in its rooms, head / body / arms / legs, the same for every weapon [C SYM's attack table, read by
// SYM's weapons chat; not measured in SYM].
uint32_t SymBlowParts(uint32_t act) {
  const auto word = [](uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a << 27 | b << 22 | c << 17 | d << 12; };
  switch (act) {
    case 15110: case 15115: case 15120: case 15130: case 15140: case 15150: case 15160: case 15250: case 15251:
    case 15550: case 15551: case 15552: case 15553: case 15554: case 15560: case 15561: case 15562: case 15563: case 15564: case 15730:
    case 15111: case 15116: case 15121: case 15131: case 15141: case 15252:  // (pair acts without a row of their own: the blow's before them)
      return word(4, 4, 4, 4);
    case 15555: case 15565: return word(4, 4, 0, 0);
    case 15261: case 15271: case 15281: return word(20, 0, 0, 0);
    default: return 0;
  }
}

}  // namespace

void WeaponShadows(PPCContext& ctx, uint8_t* base) {
  Prop* p = FindKind("weaponshadow");
  if (!p) return;
  size_t used = 0;
  for (uint32_t i = 0; i < 72 && used < p->recs.size(); ++i) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * i), id = w ? Rd32(base + w + 80) : 0;
    const auto* b = id && svr2011::RoomsOwnWeapon(id) ? BlobOf(int(id)) : nullptr;
    if (!b || !WeaponDrawn(base, w)) continue;
    float m[16], at[2][2];
    PlacedAs(base, w, m);
    for (int e = 0; e < 2; ++e) {
      const float x = (*b)[1 + 3 * e], y = (*b)[2 + 3 * e], z = (*b)[3 + 3 * e];
      at[e][0] = x * m[0] + y * m[4] + z * m[8] + m[12], at[e][1] = x * m[2] + y * m[6] + z * m[10] + m[14];
    }
    // (its height goes by the weapon's place, not by its part, which a lying one's motion lifts: the can's 2.76. In a hand HCTP's place is 0,0,0: on the
    // floor of height 0 [C 0x20b02c-0x20b068, re_effects.md 20; here log tm9_lk198: place -0.66, part -3.42])
    const uint32_t man = Rd32(base + w + 96);
    const bool held = man && Rd32(base + man + 1828) == Rd32(base + w + 1152);
    float high = held ? -0.6f : std::min(RdF(base + w + 292) - 0.1f, -0.6f);
    if (const float* rest = RestOf(int(id)); !held && rest && (Rd32(base + w + 212) & 0x7FFF) == 15000)
      high = m[13] + *rest - 0.1f;  // (it lies on the floor: the spot just over that, not on top of it)
    const float dx = at[1][0] - at[0][0], dz = at[1][1] - at[0][1], apart = std::sqrt(dx * dx + dz * dz);
    const int rec = p->recs[used++];
    static bool said = false;
    if (!BendRec(ctx, base, rec, {Mat3{(*b)[0] / 10.0f, 0, 0, 0, 1, 0, 0, 0, ((*b)[0] + apart) / 10.0f}}) && !said)
      said = true, UpdateLogNote("weapon shadow: the model has no second bone, it stays 10 x 10");
    MoveRec(ctx, base, rec, (at[0][0] + at[1][0]) / 2, high, (at[0][1] + at[1][1]) / 2, 0, apart > 0.01f ? std::atan2(dx, dz) : 0.0f, 0);
    g_blob_out[rec] = false;
  }
  for (; used < p->recs.size(); ++used)
    if (bool& out = g_blob_out[p->recs[used]]; !out) out = true, MoveRec(ctx, base, p->recs[used], 0, 1000.0f, 0);
}

uint32_t HeldRoomWeapon(const uint8_t* base, uint32_t man) { return HeldOwn(base, man); }

// (for a room of another game whose code moves its thrown thing itself: the hit alone, once, when it touches him)
void ThrownWeaponHits(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t weapon) {
  const int i = Slot(base, man);
  if (i < 0 || WeaponSlot(base, weapon) < 0) return;
  Places(base);
  HitByThrown(ctx, base, man, i, weapon);
}

// (his last attack's four amounts, 2011's word at +2180; 0: none yet. For another game's rooms: SYM's bike)
uint32_t LastAttackOf(uint8_t* base, uint32_t man) {
  const int i = Slot(base, man);
  return i >= 0 && g_attack[i].man == man ? g_attack[i].parts : 0;
}

// (match_sums.cpp: what decides a throw, a catch and what a thrown weapon takes; the weapons by their places in the game's table)
uint32_t ThrowSum(uint8_t* base) {
  Sum s;
  for (int i = 0; i < 8; ++i) {
    const Throw& t = g_throw[i];
    s.All(Who(base, t.man), t.weapon ? WeaponSlot(base, t.weapon) : -1, t.act, t.t, t.still, t.yaw, t.frame, g_low[i]);
    s.All(Who(base, g_stood[i].man), g_stood[i].weapon ? WeaponSlot(base, g_stood[i].weapon) : -1, g_stood[i].yaw);
    const Flying& f = g_flying[i];
    s.All(f.weapon ? WeaponSlot(base, f.weapon) : -1, Who(base, f.by), f.hit, f.struck);
    s.All(Who(base, g_attack[i].man), g_attack[i].parts);
  }
  for (const Place& p : g_place) s.Add(p.weapon ? p.at : -1);
  return s.v;
}

void LetGoOfWeapon(PPCContext& ctx, uint8_t* base, uint32_t man) {
  const uint32_t held = Rd32(base + man + 1828), w = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
  if (!w) return;
  const auto saved = ctx;
  ctx.r3.u64 = w;
  sub_821CE318(ctx, base);
  ctx = saved;
  Wr32(base + w + 96, 0), Wr32(base + w + 44, 0xFFFFFFFFu), Wr32(base + man + 1828, 0xFFFFFFFFu);
}

// A weapon that lies by him, into his hands: he and it into the armed stand, as the game links the two for any act of both.
bool TakeInHand(PPCContext& ctx, uint8_t* base, uint32_t man, int model) {
  constexpr uint32_t kArmedStand = 15020;
  if (!man || Rd32(base + man + 1828) != 0xFFFFFFFFu) return false;
  const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296), yaw = RdF(base + man + 276);
  uint32_t w = 0;
  float closest = 15.0f;
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t o = Rd32(base + 0x82DE0220 + 4 * i);
    if (!o || Rd32(base + o + 80) != uint32_t(model) || Rd32(base + o + 96)) continue;
    if (const float d = std::hypot(RdF(base + o + 288) - x, RdF(base + o + 296) - z); d < closest) closest = d, w = o;
  }
  if (!w) return false;
  const uint32_t type = Rd32(base + w + 1156);
  const auto saved = ctx;
  if (!svr2011::HctpWeaponMotion(base, kArmedStand, type)) return false;
  Wr32(base + man + 1828, Rd32(base + w + 1152));
  WrF(base + w + 276, yaw);
  ctx.r3.u64 = man, ctx.r4.u64 = kArmedStand, ctx.r5.u64 = type;
  sub_8218FDD0(ctx, base);
  ctx = saved;
  PlaceFighter(base, man, x, y, z, yaw);
  WrF(base + w + 276, yaw);
  if (Rd32(base + w + 96) == man) return true;
  Wr32(base + man + 1828, 0xFFFFFFFFu);
  return false;
}

bool ThrowHeldWeapon(PPCContext& ctx, uint8_t* base, int slot, uint32_t key, float yaw) {
  const uint32_t man = RoomChar(base, uint32_t(slot)), weapon = HeldThrown(base, man);
  if (!weapon) return false;
  const uint32_t type = Rd32(base + weapon + 1156);
  const auto saved = ctx;
  if (!svr2011::HctpWeaponMotion(base, key, type)) {  // (2011 has none of its own: a weapon whose set isn't in yet)
    UpdateLogNote(fmt::format("weapon: fighter {} can't throw {}: the room set has no motion {} for type {}", slot, Rd32(base + weapon + 80), key, type));
    return false;
  }
  const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296);
  // (both turned: the weapon follows his place all through the act, but his way only in the armed stand, 15020. With its old way it went off beside
  // him, along the line but not on it [C tm10_thr196_back u 3926-3957: his yaw 3.14, the chair's 0.35]. 2011 turns both too where one man
  // takes the other's weapon, sub_822017F0)
  WrF(base + man + 276, yaw), WrF(base + weapon + 276, yaw);
  ctx.r3.u64 = man, ctx.r4.u64 = key, ctx.r5.u64 = type;
  sub_8218FDD0(ctx, base);
  ctx = saved;
  PlaceFighter(base, man, x, y, z, yaw);
  WrF(base + weapon + 276, yaw);
  Adopt(base, man, End::Feet, "throws his weapon");
  g_throw[slot] = {man, weapon, key, 0, 0, yaw, -1.0f};
  UpdateLogNote(fmt::format("weapon: fighter {} throws {} (type {}): {}, yaw {:.2f}", slot, Rd32(base + weapon + 80), type, key, yaw));
  return true;
}

// Up a car's side or the box in the parking lot with the weapon in his hands [C asm CaseWeaponDash 0x1ed6a0; SYM's 0x229da0 the same]: act 15180 for him
// and the weapon, all types but the cart's. It takes him 12 up and 19 forward in its last frame, the empty-handed 256 12 and 13, and goes on into
// the armed stand by itself; the locker door (HCTP's table class) is pushed up first by its own track, and he follows it with empty hands. The act has its
// own collision word in HCTP (ordinary triangles ignored, no gravity): 'coll'. Both games refuse the cart alone.
// Which motion: the room set's for the weapons that play it, else 2011's own, for the types whose own does the same: 0 none, else its frames
// [C data, m.pac MOT/WE00 and WEPB]. All of these go 12.0 up and 19.1 to 20.7 on and end in the armed stand of their type. Not: 15 and 33 put the
// weapon down on top first and end without it; 61 goes 24.6 on, past the far side of a car (21 deep); 11, the table, isn't in either bank.
static int OwnArmedClimb(uint32_t type) {
  switch (type) {
    case 2: return 28;
    case 3: return 52;
    case 4: return 34;
    case 5: case 14: case 43: case 57: case 58: case 62: case 63: return 27;
    case 30: case 44: case 45: case 46: return 26;
    default: return 0;
  }
}
bool ClimbWithWeapon(PPCContext& ctx, uint8_t* base, int slot, float yaw, Coll coll, bool onto, std::string* why) {
  const uint32_t man = RoomChar(base, uint32_t(slot)), held = man ? Rd32(base + man + 1828) : 0xFFFFFFFFu;
  const uint32_t weapon = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
  if (!weapon || Rd32(base + weapon + 96) != man) {
    *why = "no weapon found in his hands";
    return false;
  }
  const uint32_t type = Rd32(base + weapon + 1156), number = Rd32(base + weapon + 80);
  // (in a ring match's room the game's own weapons and the mods play 2011's motions, whatever the room's set has for their type; there a mod with
  // motions of its own plays those: how high and how far they go is its maker's, so not with it)
  const int motion = svr2011::HctpWeaponMotion(base, kArmedClimb, type);
  const bool in_room = svr2011::HctpInRoomMatch(), rooms_set = motion == 2 && (in_room || svr2011::RoomsOwnWeapon(number));
  const bool mods_own = !in_room && !svr2011::RoomsOwnWeapon(number) && svr2011::WeaponMotionX(int(number), int(type), kArmedClimb) >= 0;
  const int frames = rooms_set ? (type == 5 ? 58 : 27) : motion && !mods_own ? OwnArmedClimb(type) : 0;
  if (!frames) {
    *why = fmt::format("no motion {} that fits weapon {} (type {}){}, not with it in his hands", kArmedClimb, number, type,
                       mods_own ? ", it has its own" : "");
    return false;
  }
  const float x = RdF(base + man + 288), y = RdF(base + man + 292), z = RdF(base + man + 296);
  const float man_yaw = RdF(base + man + 276), weapon_yaw = RdF(base + weapon + 276);
  PlaceRoot(base, man, x, y, z);
  WrF(base + man + 276, yaw), WrF(base + weapon + 276, yaw);  // (both turned, as for a throw: ThrowHeldWeapon)
  const auto saved = ctx;
  // (1 while the act is started, then 0: 2011's own start of it at the ring does so, sub_82215500 [C asm], and SYM's and HCTP's have a flag at the same
  // place, which in SYM keeps him from the ring's edge and the ropes still)
  ctx.r3.u64 = man + 780, ctx.r4.u64 = 1;
  sub_8286E4D0(ctx, base);
  ctx = saved;
  ctx.r3.u64 = man, ctx.r4.u64 = kArmedClimb, ctx.r5.u64 = type;
  sub_8218FDD0(ctx, base);
  ctx = saved;
  ctx.r3.u64 = man + 780, ctx.r4.u64 = 0;
  sub_8286E4D0(ctx, base);
  ctx = saved;
  if ((Rd32(base + man + 212) & 0x7FFF) != kArmedClimb) {
    WrF(base + man + 276, man_yaw), WrF(base + weapon + 276, weapon_yaw);
    *why = fmt::format("the game didn't start {} for weapon {} (type {})", kArmedClimb, number, type);
    return false;
  }
  PlaceFighter(base, man, x, y, z, yaw);
  WrF(base + weapon + 276, yaw);
  Adopt(base, man, Act{.end = End::Feet, .coll = coll, .onto = onto, .frames = frames}, "climbs with his weapon");
  UpdateLogNote(fmt::format("weapon: fighter {} goes up with {} (type {}): {}, {} frames, {}, yaw {:.2f}", slot, number, type, kArmedClimb, frames,
                            rooms_set ? "the room set's" : "2011's own", yaw));
  return true;
}

// HCTP's throw [C re_play_rules.md 13.5]: the weapon stays with him until its own track is over (the TV, the box, a chair and a lid 30 updates, 24
// out of the run), then it flies off at 1.5 an update the way he threw and 0.3 up. From there it is a loose weapon of the game's:
// 0.98 along in the air and 0.8 on the floor are HCTP's too, the fall is made so (Gravity).
void WeaponThrows(PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t kThrow = 15090, kThrowRun = 15100, kRun = 15070;
  // (SYM's rooms too: its rules for a throw, a thrown weapon's hits, the catch, how fast it falls and who keeps his weapon when struck are HCTP's
  // [read in SYM's program, docs/sym_modding/70_weapons.md, re_sym_world.md 3.8]. The sprays aren't read there)
  for (int i = 0; i < 8; ++i)
    if (const uint32_t man = RoomChar(base, uint32_t(i))) KeepsIt(ctx, base, man, i);
  if (!Cur().game) Sprays(ctx, base);
  ThrownHits(ctx, base);
  for (uint32_t i = 0; i < 8; ++i) {
    Throw& t = g_throw[i];
    const uint32_t man = RoomChar(base, i);
    if (!man) {
      t = {};
      continue;
    }
    const uint32_t act = Rd32(base + man + 212) & 0x7FFF;
    // (one that leaves his hands at the end of 15250 or 15251 is live like a thrown one; one he lets go because he is hit isn't [C 13.5])
    const Had had = g_had[i];
    g_had[i] = {man, HeldOwn(base, man), act};
    if (had.man == man && had.weapon && !g_had[i].weapon && (had.act == 15250 || had.act == 15251) && WeaponSlot(base, had.weapon) >= 0 &&
        (Rd32(base + had.weapon + 212) & 0x7FFF) == 15160 && (act == had.act || act == 1700 || BackstageWalk(act))) {
      g_flying[i] = {had.weapon, man};
      UpdateLogNote(fmt::format("weapon: fighter {}'s {} flies off at the end of {}", i, Rd32(base + had.weapon + 80), had.act));
    }
    if (t.act) {
      // (the end of the weapon's own track lets it go by itself, 15160, and the man may be back in his stance in the same update [C tm4_fallw u 3466, the
      // extinguisher]: a throw all the same. Hit or grabbed he is in another act: then the game has seen to the weapon)
      const bool gone = t.man == man && t.weapon && HeldThrown(base, man) != t.weapon;
      const bool by_itself = gone && t.t > 4 && WeaponSlot(base, t.weapon) >= 0 && !Rd32(base + t.weapon + 96) &&
                             (Rd32(base + t.weapon + 212) & 0x7FFF) == 15160 && (act == t.act || act == 1700 || BackstageWalk(act));
      if (t.man != man || (!by_itself && (act != t.act || gone))) {
        t = {};
        continue;
      }
      ++t.t;
      if (!t.weapon) {
        const float now = RdF(base + man + 24);
        t.still = now == t.frame ? t.still + 1 : 0, t.frame = now;
        // (a motion that never comes to rest must not hold him: HCTP's throws are over after 60 and 82 updates [worked out from their tracks])
        const bool late = (t.act == kThrow || t.act == kThrowRun) && t.t >= 120;
        if (late) UpdateLogNote(fmt::format("weapon: fighter {} still in {} after {} updates, stood up", i, t.act, t.t));
        if (t.still >= 2 || late) Stand(ctx, base, man, true, t.act == 15476 ? "he has caught it" : t.act >= 15500 ? "struck, he kept it" : "his throw is over"), t = {};
        continue;
      }
      const uint32_t type = Rd32(base + t.weapon + 1156);
      // (one update before that end: HCTP's tracks are 15 frames for the TV, the box, a chair and a lid, 13 for the extinguisher, 12 out of the run for all)
      const int known = type == 15 || type == 3 ? (t.act == kThrow ? 30 : 24) : type == 37 ? (t.act == kThrow ? 26 : 24) : 0;
      const float frame = RdF(base + t.weapon + 24);
      const bool over = by_itself || (known ? t.t >= known : (t.t > 4 && frame == t.frame) || t.t >= 60);
      t.frame = frame;
      if (!over) continue;
      if (!by_itself) {
        const auto saved = ctx;
        ctx.r3.u64 = t.weapon;
        sub_821CE318(ctx, base);
        ctx = saved;
      }
      const uint32_t speed = SpeedOf(ctx, base, t.weapon);
      float along = 1.5f, up = 0.3f;
      if (Tyre(base, t.weapon)) {  // (it sails: to his target faster and higher, without one low [C 13.11])
        if (const uint32_t foe = Rd32(base + man + 2224)) {
          const float d = same::hypot(RdF(base + foe + 288) - RdF(base + man + 288), RdF(base + foe + 296) - RdF(base + man + 296));
          along *= std::min(1.0f + d / 60.0f, 3.0f), up = std::min(0.5f + (RdF(base + man + 292) - RdF(base + foe + 292)) / 30.0f, 3.0f);
        } else {
          along *= 1.1f, up = -0.2f;
        }
      }
      if (speed) WrF(base + speed, along * FacingX(t.yaw)), WrF(base + speed + 4, -up), WrF(base + speed + 8, along * FacingZ(t.yaw));
      g_flying[i] = {t.weapon, man};
      Wr32(base + t.weapon + 96, 0), Wr32(base + t.weapon + 44, 0xFFFFFFFFu), Wr32(base + man + 1828, 0xFFFFFFFFu);
      UpdateLogNote(fmt::format("weapon: fighter {}'s {} flies off from ({:.1f} {:.1f} {:.1f}), yaw {:.2f}, after {} updates{}{}", i, Rd32(base + t.weapon + 80),
                                RdF(base + t.weapon + 288), RdF(base + t.weapon + 292), RdF(base + t.weapon + 296), t.yaw, t.t,
                                by_itself ? ", let go by its own track" : "", speed ? "" : " (no speed found)"));
      t.weapon = 0, t.frame = -1.0f;
      if (act != t.act) t = {};
      continue;
    }
    const uint32_t weapon = HeldThrown(base, man);
    if (!weapon || ComputerMan(base, man) || DoorSceneActive() || !(Pressed(base, man) & kButtonB)) continue;
    if (IquitMic(base, weapon)) continue;  // (B is the question there and the grapple: only the computer throws it)
    const int way = ArmedWalkWay(ctx, base, man);
    if (way < 0 && act != kRun) {
      UpdateLogNote(fmt::format("weapon: fighter {}'s B with {} not taken, in act {}", i, Rd32(base + weapon + 80), act));
      continue;
    }
    const bool runs = act == kRun || way == 100;
    const float x = RdF(base + man + 288), z = RdF(base + man + 296);
    float yaw = RdF(base + man + 276);
    if (!runs) {
      const int stick = WorldStick(base, man);
      const uint32_t foe = Rd32(base + man + 2224);
      if (stick >= 0) yaw = float(stick) * 0.785398f;
      else if (foe) yaw = same::atan2(-(RdF(base + foe + 288) - x), -(RdF(base + foe + 296) - z));
    }
    ThrowHeldWeapon(ctx, base, int(i), runs ? kThrowRun : kThrow, yaw);
  }
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t man = RoomChar(base, i), weapon = man && ArmedWalkWay(ctx, base, man) == 10 ? HeldThrown(base, man) : 0;
    g_stood[i] = weapon ? Stood{man, weapon, RdF(base + man + 276)} : Stood{};
  }
  Gravity(ctx, base);
}

bool PairRefused(uint32_t id) {
  if (t_stands && ((id >= 15111 && id <= 15141) || id == 15251 || id == 15252)) return true;  // (he keeps his weapon: KeepsIt)
  if (t_sprays && (id == 15251 || id == 15252)) return true;  // (the extinguisher sprays: no pair act at all)
  return t_type && t_type != 3 && t_type != 16 && (id == 15111 || id == 15116 || id == 15121 || id == 15131 || id == 15141);
}

// He has thrown his weapon and it is gone: his act goes on to its own end (HCTP's man ends it with empty hands [C re_play_rules.md 13.5]).
bool ThrowGoesOn(const uint8_t* base, uint32_t man) {
  if (!man || !RoomMan(base, man) || Rd32(base + man + 1828) != 0xFFFFFFFFu || (Rd32(base + man + 212) & 0x7FFF) != 15090) return false;
  for (const Throw& t : g_throw)
    if (t.man == man && t.act == 15090) return true;
  return false;
}

}  // namespace svr2011::hctp

// 2011's own rule for a man in 15084, 15089 or 15090 (r4 him; 1: it has seen to him, 0: not): with nothing in his hands he goes back to his stance at
// once [C asm; tm4_fallw u 3466, tm4_boxc u 3018: the throw was cut short in the update after the weapon left]. In our rooms' throws he finishes.
REX_EXTERN(__imp__sub_822EDD38);
REX_HOOK_RAW(sub_822EDD38) {
  if (svr2011::hctp::ThrowGoesOn(base, ctx.r4.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_822EDD38(ctx, base);
}

uint32_t svr2011::HctpArmedStrike(uint8_t* base, uint32_t man, uint32_t id) {
  using namespace svr2011::hctp;
  // (another game's room: its own rule, if it has one for this - SYM's I QUIT)
  if (Cur().game && Cur().game->strike && RoomMan(base, man)) {
    const uint32_t held = Rd32(base + man + 1828), w = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
    const uint32_t act = w && Rd32(base + w + 96) == man ? Cur().game->strike(base, man, w, id) : 0;
    if ((act != 15120 && act != 15250) || act == id) return id;
    if (svr2011::HctpWeaponMotion(base, act, Rd32(base + w + 1156)) <= 0) return id;
    UpdateLogNote(fmt::format("weapon: fighter {} strikes with {} instead of {} (type {}), the room's own rule", Slot(base, man), act, id, Rd32(base + w + 1156)));
    return act;
  }
  const uint32_t weapon = HeldOwn(base, man);
  const int slot = weapon ? Slot(base, man) : -1;
  if (slot < 0 || slot > 7) return id;
  g_low[slot] = false;
  // (the locker door has no 15250 in HCTP, whoever holds it: the plain blow [C re_play_rules.md 13.3]. 2011 makes one of every third blow with a weapon)
  if (id == 15250 && Rd32(base + weapon + 1156) == 5) id = 15120;
  const bool sprays = id == 15120 && Sprayer(base, man);
  if (sprays && ComputerMan(base, man)) {
    SprayAsked(slot);
    return 0;
  }
  if (id != 15120 || ComputerMan(base, man)) return id;
  const uint32_t input = svr2011::FighterInput(man), way = input ? Rd32(base + input + 56) : 8, type = Rd32(base + weapon + 1156);
  if (way > 7) return sprays ? 0 : id;  // (the raw stick: 4 up the screen, 6 right, 0 down, 2 left; HCTP takes each with the diagonal after it)
  const bool up_down = way / 2 == 2 || way / 2 == 0;
  const auto has = [&](uint32_t act) { return svr2011::HctpWeaponMotion(base, act, type) > 0; };
  if (up_down && type != 5 && (type != 37 || sprays) && has(15250)) id = 15250, g_low[slot] = way / 2 == 0;  // (never the locker door; the extinguisher's is its high spray)
  else if (!up_down && (type == 2 || type == 3) && has(15140)) id = 15140;
  else if (sprays) return 0;  // (no strike: spray.cpp)
  if (id != 15120) UpdateLogNote(fmt::format("weapon: fighter {} strikes with {} (type {}, stick {})", slot, id, type, way));
  return id;
}

// A blow lands (r3 the hitter, r4 the man hit): here a strike turns into its pair act, if there is one.
REX_EXTERN(__imp__sub_8221FFD8);
REX_HOOK_RAW(sub_8221FFD8) {
  using namespace svr2011::hctp;
  const uint32_t man = ctx.r3.u32, weapon = HeldOwn(base, man);
  const int slot = weapon ? Slot(base, man) : -1;
  t_type = weapon ? Rd32(base + weapon + 1156) : 0;
  t_low = slot >= 0 && slot < 8 && g_low[slot];
  t_sprays = Sprayer(base, man);
  const int hit = ctx.r4.u32 && !Cur().game && RoomMan(base, ctx.r4.u32) ? Slot(base, ctx.r4.u32) : -1;
  t_stands = weapon && hit >= 0 && hit < 8 && g_stood[hit].weapon;
  __imp__sub_8221FFD8(ctx, base);
  t_type = 0, t_low = t_stands = t_sprays = false;
}

// Two men and a weapon into one act (r3, r4 the men, r5 the act, r6 the weapon's type).
REX_EXTERN(__imp__sub_823042C8);
REX_HOOK_RAW(sub_823042C8) {
  if (svr2011::hctp::t_type && svr2011::hctp::t_low && ctx.r5.u32 == 15251) ctx.r5.u64 = 15252;
  __imp__sub_823042C8(ctx, base);
}

// An act begins (r3: the man's stats): his attack's record is taken from the game's table - with no record all zero. In an HCTP room a blow
// with the rooms' weapon gets HCTP's amounts (a weapon without damage=: 2011's), in SYM's rooms one with any weapon SYM's, and his last attack is kept
// for a thrown weapon. (The record is the game's again with his next act anywhere else: it is taken anew each time.)
REX_EXTERN(__imp__sub_821FC330);
REX_HOOK_RAW(sub_821FC330) {
  using namespace svr2011::hctp;
  const uint32_t stats = ctx.r3.u32;
  __imp__sub_821FC330(ctx, base);
  if (!stats || !HctpRoomActive()) return;
  const uint32_t man = Rd32(base + stats + 32);
  const int i = man ? Slot(base, man) : -1;
  if (i < 0) return;
  const uint32_t old = Rd32(base + man + 2180);
  const bool sym = Cur().game && std::strcmp(Cur().game->name, "sym") == 0 && OwnDamage(base);
  if (const uint32_t weapon = sym ? HeldAny(base, man) : HeldOwn(base, man)) {  // (HeldOwn: none in another game's rooms)
    const float damage = !sym && RoomNumbers() ? svr2011::RoomsWeaponDamage(Rd32(base + weapon + 80)) : -1.0f;
    const uint32_t act = Rd32(base + man + 212) & 0x7FFF, parts = sym ? SymBlowParts(act) : damage >= 0.0f ? BlowParts(act, damage) : 0;
    if (parts) {
      Wr32(base + man + 2180, parts | (old & 0xFFFu));
      // (the game has just handed it to the man he has hold of)
      if (const uint32_t other = Rd32(base + man + 96); other && Slot(base, other) >= 0 && Rd32(base + other + 2292) == old)
        Wr32(base + other + 2292, parts | (old & 0xFFFu));
      UpdateLogNote(fmt::format("weapon: fighter {}'s blow {} with {}: {} / {} / {} / {}", i, act, Rd32(base + weapon + 80), parts >> 27, parts >> 22 & 31,
                                parts >> 17 & 31, parts >> 12 & 31));
    }
  }
  if (const uint32_t now = Rd32(base + man + 2180) & ~0xFFFu) g_attack[i] = {man, now};
}

// A weapon let go (r3 it). 2011 gives some of its own to its physics: act 15305, which has no motion (always after 15120, 15130 and 15140; else for a
// weapon with a body of its own there, sub_821C0638 [C asm]). The rooms' weapons have no such body: they hung in the air where they were let go, or
// lay where nobody could take them [C m3_winezc u 1750, tm2_winezb u 3020, 8403, 9260]. In HCTP every loose weapon falls by 15160 [C 13.5]: so do they.
// Which weapon has such a body 2011 looks up by its model number in a sorted table of the match (sub_821B1038: r3 the number, r4 a part of it, the key is
// their sum) [C asm]. The rooms' weapons aren't in it, but two of their numbers must be other things' keys there [L, by who went which way]: the pipe's 189 and the chair's 196 got a
// body that isn't theirs, the lid (191, the same type and like=), the locker door (190) and the barrel (201) none. So 2011's B button, asked
// before ours, threw the chair and the pipe its own way (15925) and left the rest to that body: gone for good [C tm8_giv196 u 2779-2800, tm8_giv189 u 1502,
// tm8_up196, tm8o_up196; tm8_fallb: the lid flew right]. None for all of them: they are loose weapons like the rest, whatever number they get, and
// WeaponThrows takes the press. (By the weapon set alone, not by the room: the body is made with the weapon.)
static thread_local bool t_no_body = false;  // (LooseByStage: this weapon falls without its body)
REX_EXTERN(__imp__sub_821B1038);
REX_HOOK_RAW(sub_821B1038) {
  if (t_no_body) {
    ctx.r3.u64 = 0;
    return;
  }
  // (a player's own weapon mod too: 2011 has no weapon of its own past 150, so whatever such a number finds there is another thing's, and
  // B made that weapon vanish on one PC and not on the next. None is what the numbers 160 to 184 mostly found as it was. Outside the rooms
  // one that is like= a weapon 2011 throws, with that one's bones, gets that one's body: B throws it (user, 26 Dec: ThrownAs))
  if (const uint32_t like = svr2011::ThrownAs(ctx.r3.u32)) {
    ctx.r3.u64 = like;
  } else if (svr2011::ModWeapon(ctx.r3.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_821B1038(ctx, base);
}
// ... and how that body behaves (weight, bounce, friction): records by the same number, with the same strays past 150.
REX_EXTERN(__imp__sub_821B1148);
REX_HOOK_RAW(sub_821B1148) {
  if (const uint32_t like = svr2011::ThrownAs(ctx.r3.u32)) ctx.r3.u64 = like;
  __imp__sub_821B1148(ctx, base);
}
REX_EXTERN(__imp__sub_821CE318);
namespace svr2011::hctp {
// A weapon with a body of 2011's physics (its own weapons, a player's mod that borrows one) in a room of a ring match. That physics has the
// arena's ground only, nothing under the rooms: a folding table let go with B (15925) fell through the floor, 141 down in 150 updates, until 2011
// laid it at the ring [C tm23_e2 u 4228-4381, room 133; its stage check did find the floor on the way]. Which act has the body sub_82278BE0 says anew
// every update [C asm], so in the fall of all other weapons, 15160, the room's floor and walls hold it.
bool BodyFallsThrough(const uint8_t* base, uint32_t w) {
  return HctpRoomActive() && !HctpRoomMatch() && !svr2011::RoomsOwnWeapon(Rd32(base + w + 80)) &&
         svr2011::BackstageAccessRoomAt(base, RdF(base + w + 288), RdF(base + w + 296));
}

void FallWithoutBody(PPCContext& ctx, uint8_t* base, uint32_t w) {
  const uint32_t act = Rd32(base + w + 212);
  const bool swung = act == 15120 || act == 15130 || act == 15140;  // (2011 gives these to its physics whatever they are: as below)
  if (swung) Wr32(base + w + 212, 15110);
  t_no_body = true;
  __imp__sub_821CE318(ctx, base);
  t_no_body = false;
  if (swung) Wr32(base + w + 96, 0), Wr32(base + w + 44, 0xFFFFFFFFu);
}

// Once an update: one that has left the hands in 2011's own throw (15925 and its like, sub_821B3198; 15305) goes on by 15160, as fast as it was. In a
// room's own match, where nobody has seen it yet, only one that is already under the ground, 0: it is put back on it.
void LooseByStage(PPCContext& ctx, uint8_t* base) {
  struct Last {
    uint32_t w = 0;
    float at[3] = {};
  };
  static Last last[72];
  static const AtMatchStart fresh([] { std::fill(std::begin(last), std::end(last), Last{}); });
  const int steps = Cur().steps;
  if (steps <= 0) return;
  for (uint32_t i = 0; i < 72; ++i) {
    const uint32_t w = Rd32(base + 0x82DE0220 + 4 * i), act = w ? Rd32(base + w + 212) & 0x7FFF : 0;
    const bool body = act == 15305 || act == 15900 || act == 15905 || (act >= 15925 && act <= 15931);
    const uint32_t at = body ? Rd32(base + w + 304) : 0;
    if (!at || svr2011::RoomsOwnWeapon(Rd32(base + w + 80))) {
      last[i] = {};
      continue;
    }
    const float now[3] = {RdF(base + at), RdF(base + at + 4), RdF(base + at + 8)};
    const Last was = last[i];
    last[i] = {w, {now[0], now[1], now[2]}};
    if (HeldWeapon(base, i)) continue;
    const bool under = now[1] > 2.0f && now[1] < 500.0f;
    if (HctpRoomMatch() ? !under : !BodyFallsThrough(base, w)) continue;
    const uint32_t type = Rd32(base + w + 1156);
    float v[3] = {};
    if (!under && was.w == w)
      for (int k = 0; k < 3; ++k) v[k] = std::clamp((now[k] - was.at[k]) / float(steps), -1.5f, 1.5f);
    const auto saved = ctx;
    ctx.r3.u64 = w;
    FallWithoutBody(ctx, base, w);  // (its place from the body's, then 15160)
    ctx = saved;
    if (under) PlaceObject(base, w, now[0], -1.0f, now[2]);
    const uint32_t speed = SpeedOf(ctx, base, w);
    if (speed)
      for (int k = 0; k < 3; ++k) WrF(base + speed + 4 * k, v[k]);
    last[i] = {};
    static int told = 0;
    if (++told <= 40)
      UpdateLogNote(fmt::format("weapon: loose {} (type {}, slot {}) leaves 2011's physics in act {} at ({:.1f} {:.1f} {:.1f}), {}: act {}, speed ({:.2f} {:.2f} {:.2f}){}{}",
                                Rd32(base + w + 80), type, i, act, now[0], now[1], now[2], under ? "under the ground, put back" : "in a room beside the ring",
                                Rd32(base + w + 212), v[0], v[1], v[2], speed ? "" : " (no speed found)",
                                svr2011::HctpWeaponMotion(base, 15160, type) ? "" : " - no motion 15160 for its type"));
  }
}
}  // namespace svr2011::hctp

REX_HOOK_RAW(sub_821CE318) {
  using namespace svr2011::hctp;
  const uint32_t w = ctx.r3.u32;
  // (in a room beside the ring nothing holds such a body up: LooseByStage. The game's own weapons and the mods that borrow a body fall by 15160 too)
  if (w && WeaponSlot(base, w) >= 0 && BodyFallsThrough(base, w)) return FallWithoutBody(ctx, base, w);
  // (a player's weapon mod without such a body too, in the ring as well: sub_821B1038. One that has it and the game's own: as in 2011)
  if (!w || WeaponSlot(base, w) < 0 || !svr2011::ModWeapon(Rd32(base + w + 80)) || svr2011::ThrownAs(Rd32(base + w + 80))) return __imp__sub_821CE318(ctx, base);
  const uint32_t act = Rd32(base + w + 212);
  const bool swung = act == 15120 || act == 15130 || act == 15140;
  if (swung) Wr32(base + w + 212, 15110);  // (the way of every other blow: it starts where the weapon is)
  __imp__sub_821CE318(ctx, base);
  if (swung) Wr32(base + w + 96, 0), Wr32(base + w + 44, 0xFFFFFFFFu);  // (nobody's any more: the game's own way for these three says so itself)
}

// What a loose weapon lies on and flies against. 2011's stage check holds a weapon up by the body balls of its entry in the settings (set 0), and a room's
// weapon has those of its like=: the lid and the chairs the steel chair's, ball 2.6, act 15000's root 0.35 up - they hung 2.17 over the floor, the
// extinguisher 5.82 [C the log's heights are these numbers less one step of falling, 0.08]. HCTP takes the weapon's own hit balls for it, turned with it, in
// 15160 (in the air) none smaller than 3 [C CWeaponReflect::ActionLink 0x20e690, re_weapons.md 4.1x]: so do the rooms' own weapons here. Standing (15010)
// too: the locker door by its balls as they are, the chair set up by HCTP's own point for it [C there, 0x20e7dc: x -1.5, y 1.5 under the root, z and the
// radius the ball's]. Only with HCTP's motion 15010 in the set: the point is in HCTP's frame, and 2011's own standing motion fits its own balls.
// comp the collision part, ball one of its balls, out the push so far. -> false: the game's own check, as it is.
REX_EXTERN(__imp__sub_821E5910);
namespace svr2011::hctp {
static bool StandsByOwn(uint8_t* base, uint32_t type) {
  static uint64_t has = 0;  // (by type, asked until the answer is yes: a search through the match's banks)
  static const AtMatchStart fresh([] { has = 0; });
  if (type >= 64) return false;
  if (!(has >> type & 1) && svr2011::HctpWeaponMotion(base, 15010, type) == 2) has |= 1ull << type;
  return has >> type & 1;
}

std::vector<std::array<float, 4>> LooseWeaponBalls(uint8_t* base, uint32_t slot) {
  std::vector<std::array<float, 4>> out;
  const uint32_t w = slot < 72 ? Rd32(base + 0x82DE0220 + 4 * slot) : 0, act = w ? Rd32(base + w + 212) & 0x7FFF : 0;
  if ((act != 15000 && act != 15010 && act != 15160 && act != 15170) || HeldWeapon(base, slot)) return out;
  const float at[3] = {RdF(base + w + 288), RdF(base + w + 292), RdF(base + w + 296)};
  const uint32_t m = Rd32(base + w + 112);
  const auto* balls = m >= 0x10000u && m < 0xF0000000u ? BallsOf(int(Rd32(base + w + 80))) : nullptr;
  if (!balls || balls->empty()) return {{at[0], at[1] - 3.0f, at[2], 3.0f}};
  for (const auto& b : *balls) {
    std::array<float, 4> o{0, 0, 0, act == 15160 ? std::max(b[3], 3.0f) : b[3]};
    for (uint32_t k = 0; k < 3; ++k) o[k] = at[k] + b[0] * RdF(base + m + 4 * k) + b[1] * RdF(base + m + 16 + 4 * k) + b[2] * RdF(base + m + 32 + 4 * k);
    out.push_back(o);
  }
  return out;
}

// (the weapon in his hands, where its first part is; none: empty)
std::vector<std::array<float, 4>> HeldWeaponBalls(const uint8_t* base, uint32_t man) {
  std::vector<std::array<float, 4>> out;
  const uint32_t slot = Rd32(base + man + 1828), w = slot < 72 ? Rd32(base + 0x82DE0220 + 4 * slot) : 0, m = w ? Rd32(base + w + 112) : 0;
  const auto* balls = m >= 0x10000u && m < 0xF0000000u && Rd32(base + w + 96) == man ? BallsOf(int(Rd32(base + w + 80))) : nullptr;
  if (!balls) return out;
  for (const auto& b : *balls) {
    std::array<float, 4> o{0, 0, 0, b[3]};
    for (uint32_t k = 0; k < 3; ++k) o[k] = RdF(base + m + 48 + 4 * k) + b[0] * RdF(base + m + 4 * k) + b[1] * RdF(base + m + 16 + 4 * k) + b[2] * RdF(base + m + 32 + 4 * k);
    out.push_back(o);
  }
  return out;
}

bool WeaponStage(PPCContext& ctx, uint8_t* base, uint32_t comp, uint32_t w, uint32_t ball, uint32_t out) {
  const uint32_t act = Rd32(base + w + 212) & 0x7FFF, id = Rd32(base + w + 80);
  if (!ball || !out || (act != 15000 && act != 15010 && act != 15160 && act != 15170) || !svr2011::RoomsOwnWeapon(id) || WeaponSlot(base, w) < 0) return false;
  if (act == 15010 && !StandsByOwn(base, Rd32(base + w + 1156))) return false;
  const auto* balls = BallsOf(int(id));
  const uint32_t m = Rd32(base + w + 112), first = Rd32(base + comp + 48) ? Rd32(base + Rd32(base + comp + 56)) : 0;
  const uint32_t settings = Rd32(base + 0x82E3BEA0);
  if (!balls || !first || !settings || m < 0x10000u || m >= 0xF0000000u) return false;
  if (ball != first) return true;  // (all of them are done with the first)
  // (where its first part is now: the game's own first ball is up to date, the matrix may be an update old - its turn is good enough)
  const uint32_t entry = Rd32(base + settings) + 40u * base[settings + 8 + id];
  const uint32_t own = Rd32(base + settings + 212) + 16u * base[entry + 22];
  const auto turned = [&](float x, float y, float z, uint32_t axis) {
    return x * RdF(base + m + 4 * axis) + y * RdF(base + m + 16 + 4 * axis) + z * RdF(base + m + 32 + 4 * axis);
  };
  float at[3], had[3], had_out[3], push[3] = {};
  const float radius = RdF(base + ball + 32);
  for (uint32_t k = 0; k < 3; ++k) {
    had[k] = RdF(base + ball + 16 + 4 * k), had_out[k] = RdF(base + out + 4 * k);
    at[k] = had[k] - turned(RdF(base + own), RdF(base + own + 4), RdF(base + own + 8), k);
  }
  if (std::fabs(at[0] - RdF(base + w + 288)) + std::fabs(at[1] - RdF(base + w + 292)) + std::fabs(at[2] - RdF(base + w + 296)) > 25.0f) return false;
  // (a push up also makes +457 1 and writes the part's +116, the height of what it stands on, each time, unless +457 has the 2: as it lands the weapon
  // is put there [C sub_821D21F0 -> sub_82396250]. By the ball that is pushed most, not by the last one. +457 starts each update without the 1
  // [C sub_821E70C0], so a 1 found here is from an earlier pass and stops nothing)
  const uint8_t up_was = base[w + 457];
  bool up = false;
  float height = RdF(base + comp + 116);
  const auto saved = ctx;
  // (a weapon with a weapon_rest line lies on its model's underside at rest, not on its balls: OURS, against HCTP. They still hold it off the walls)
  const float* rest = act == 15000 ? RestOf(int(id)) : nullptr;
  enum class Pushes { All, Up, Aside };
  const auto check = [&](const float (&c)[3], float r, Pushes which) {
    for (uint32_t k = 0; k < 3; ++k) WrF(base + ball + 16 + 4 * k, c[k]), WrF(base + out + 4 * k, 0.0f);
    WrF(base + ball + 32, r);
    base[w + 457] = uint8_t(up_was & ~1u);
    ctx = saved;
    __imp__sub_821E5910(ctx, base);
    const float dy = RdF(base + out + 4);
    if (which != Pushes::Aside && (base[w + 457] & 1) && (!up || dy < push[1])) up = true, height = RdF(base + comp + 116);
    for (uint32_t k = 0; k < 3; ++k)  // (the largest of each, as the game does with its own)
      if (const float d = RdF(base + out + 4 * k); (which == Pushes::All || (which == Pushes::Up ? k == 1 && d < 0.0f : k != 1)) && std::fabs(d) > std::fabs(push[k])) push[k] = d;
  };
  const bool chair_up = act == 15010 && int(id) == svr2011::WeaponModId("hctp_chair");
  for (auto b : *balls) {
    if (chair_up) b[0] = -1.5f, b[1] = 1.5f;
    const float c[3] = {at[0] + turned(b[0], b[1], b[2], 0), at[1] + turned(b[0], b[1], b[2], 1), at[2] + turned(b[0], b[1], b[2], 2)};
    check(c, act == 15160 ? std::max(b[3], 3.0f) : b[3], rest ? Pushes::Aside : Pushes::All);
  }
  // (its place itself never goes below the floor: 2011 lets a lying weapon down 0.08 an update until something holds it, and the TV's balls end 2.76
  // over its place - on a raised floor it would sink that far, and nobody can pick up what lies more than 2 lower than he stands [C sub_821916C8])
  constexpr float kPlaceBall = 3.0f;
  const float low = rest ? at[1] + *rest : RdF(base + w + 292);  // (the underside as built, in the space of its first part, which lies level in 15000)
  const float place[3] = {RdF(base + w + 288), low - kPlaceBall, RdF(base + w + 296)};
  check(place, kPlaceBall, Pushes::Up);
  ctx = saved;
  base[w + 457] = up ? 1 : up_was;  // (never up with the 2 set: the game's own check above leaves the 1 out then)
  WrF(base + comp + 116, height);
  WrF(base + ball + 32, radius);
  for (uint32_t k = 0; k < 3; ++k) WrF(base + ball + 16 + 4 * k, had[k] + push[k]), WrF(base + out + 4 * k, had_out[k] + push[k]);
  return true;
}
}  // namespace svr2011::hctp

// A loose weapon falls (r3 its +1088, once an update). It lands when something holds it up (+457), or when it is below the floor, past -0.5: it is put at
// its part's +116 then, the height of what it touched last. One that comes down fast is past -0.5 before anything has touched it, and the height is still
// that of the place it was picked up from: a chair thrown off SYM's gallery came down 2.8 over the floor, was up at the gallery's -32.6 again in the next
// update and fell a second time, straight down [C m28_thrchair u 448, 449; the user's match of 28 Dec: "float, THEN fall once the throw animation
// ends"]. In the air without a touch that height is the lowest floor's under it; 0, the game's own ground, where the room has none there. (SYM's Station
// and The World lie at -9.8 and -12 as a whole.) A touch writes its own, as before. (2011's own areas have one floor: nothing to see)
REX_EXTERN(sub_8218D0C0);  // (a weapon's stage part)
REX_EXTERN(__imp__sub_821D21F0);
REX_HOOK_RAW(sub_821D21F0) {
  using namespace svr2011::hctp;
  const uint32_t w = ctx.r3.u32 - 1088;
  constexpr float kNear = 15.0f;  // (over the ground: more than it falls in an update, and over the highest of such floors)
  if (HctpRoomActive() && (Rd32(base + w + 212) & 0x7FFF) == 15160 && !base[w + 457] && RdF(base + w + 292) > -kNear &&
      WeaponSlot(base, w) >= 0 && (HctpRoomMatch() || svr2011::BackstageAccessRoomAt(base, RdF(base + w + 288), RdF(base + w + 296)))) {
    const auto saved = ctx;
    ctx.r3.u64 = w + 1120;
    sub_8218D0C0(ctx, base);
    const uint32_t part = ctx.r3.u32;
    float floor = NAN;
    for (float y = 0.0f; part && y > -kNear && std::isnan(floor); y -= 1.0f) floor = FloorUnder(ctx, base, RdF(base + w + 288), y, RdF(base + w + 296));
    ctx = saved;
    if (part) WrF(svr2011::GuestMem(base, part + 116), std::isnan(floor) ? 0.0f : floor);
  }
  __imp__sub_821D21F0(ctx, base);
}

// The button that puts a weapon down (r3 the man, r4 the weapon; not 0: done).
REX_EXTERN(__imp__sub_82297C60);
REX_HOOK_RAW(sub_82297C60) {
  using namespace svr2011::hctp;
  const uint32_t man = ctx.r3.u32, weapon = ctx.r4.u32;
  if (!weapon || HeldOwn(base, man) != weapon) {
    __imp__sub_82297C60(ctx, base);
    return;
  }
  const auto saved = ctx;
  ctx.r3.u64 = weapon;
  sub_821CE318(ctx, base);
  Wr32(base + weapon + 96, 0), Wr32(base + weapon + 44, 0xFFFFFFFFu);
  ctx = saved;
  ctx.r4.u64 = 1;
  sub_8220E8B8(ctx, base);
  ctx = saved;
  ctx.r3.u64 = 1;
  UpdateLogNote(fmt::format("weapon: fighter {} lets go of {}", Slot(base, man), Rd32(base + weapon + 80)));
}

// 2011's own hit of one thing by a weapon (r3 its touching part, +440 the weapon; r5 the other's parts). A loose one of the rooms' own (+96 nobody)
// that touches a man goes on into his reaction there: ThrownHits does that by HCTP's rules, and a throw must not count twice. (In another game's
// rooms too; the weapons its own code sees to: RoomGame::hits.)
REX_EXTERN(__imp__sub_82283988);
REX_HOOK_RAW(sub_82283988) {
  using namespace svr2011::hctp;
  if (const uint32_t w = HctpRoomActive() ? Rd32(base + ctx.r3.u32 + 440) : 0; w) {
    if (!Rd32(base + w + 96) && Rd32(base + w + 212) == 15160 && Thrown(base, w)) {
      const auto saved = ctx;
      ctx.r3.u64 = ctx.r5.u32, ctx.r4.u64 = 0x43484152;  // ('CHAR': it is a man)
      sub_8269DFB0(ctx, base);
      const bool man = ctx.r3.u32 != 0;
      ctx = saved;
      if (man) {
        static int said = 0;
        if (++said <= 10) UpdateLogNote(fmt::format("weapon: 2011's own touch of loose {} left out", Rd32(base + w + 80)));
        ctx.r3.u64 = 0;
        return;
      }
    }
  }
  // (a loose one's hit takes its damage in here, 6 on the body for every weapon there is: sub_8222F010, sub_82233D90. A player's mod has its factor on it)
  const uint32_t w = Rd32(base + ctx.r3.u32 + 440);
  if (w && !Rd32(base + w + 96)) LooseHit() = {Rd32(base + w + 80), svr2011::WeaponDamageFactor(Rd32(base + w + 80))};
  if (w && !Rd32(base + w + 96)) svr2011::WeaponSoundFlew(base, w);  // (only heard: a mod's own sound for its blow)
  // (a held one that touches a man, both in the same act as the game asks here too: a weapon of the rooms' that bends counts it, bend.cpp)
  const uint32_t holder = w && HctpRoomActive() ? Rd32(base + w + 96) : 0, act = holder ? Rd32(base + holder + 212) & 0x7FFF : 0;
  uint32_t hit = 0;
  if (int kind = 0; holder && (Rd32(base + w + 212) & 0x7FFF) == act) {
    if (float step = 0.0f; svr2011::RoomsWeaponBend(Rd32(base + w + 80), &kind, &step)) {
      const auto saved = ctx;
      ctx.r3.u64 = ctx.r5.u32, ctx.r4.u64 = 0x43484152;  // ('CHAR')
      sub_8269DFB0(ctx, base);
      if (ctx.r3.u32) hit = Rd32(base + ctx.r3.u32 + 24);
      ctx = saved;
    }
  }
  __imp__sub_82283988(ctx, base);
  LooseHit() = {};
  if (hit) BendHit(base, w, hit, act);
}
