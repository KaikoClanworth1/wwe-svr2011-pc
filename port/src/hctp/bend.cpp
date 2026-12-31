// Weapons that bend (audit ALL-88): the lid, the pipe and the trash can lose their shape hit by hit, as in HCTP.
//
// HCTP [C re_play_rules.md 13.7, CWeaponChairBend 0x211a90, Ateta 0x211d00]: one count a weapon, 0 as it is made. A hit with it in the hand is one
// more, 9 at most: once a man and swing, a man the blow does nothing to too; not a throw, not a weapon touched, not a blow whose holder is in another
// act after it (a pair act, a reversal). Shown is count x step, set anew. In 15121 the count goes up by one an update while it is under 5, and shown is
// 10 degrees x the count. In 15010 (stands) it is straight again. The rooms' chair has no such bone and stays as it is.
// Which weapon, its axis and its step: bend= in the weapon's own manifest (weapon_mods.h); what moves is its model's last bone, made for this. A
// weapon without the line has none. It is drawn only: no rule of the match reads it.
#include <array>
#include <cmath>
#include <cstring>

#include "hctp.h"
#include "same_math.h"
#include "../weapon_mods.h"

namespace svr2011::hctp {
namespace {

struct Bend {
  uint32_t weapon = 0, id = 0;  // (whose count this is)
  int count = 0;
  float shown = 0.0f;          // (times its step)
  uint32_t act = 0, time = 0;  // the holder's swing the hits below belong to
  uint8_t hit = 0;             // (the men it has hit in it, a bit each)
  int before = 0;              // (the count before its first hit, for a blow that becomes a pair act an update later)
  int since = 99;              // (updates since that hit)
};
std::array<Bend, 72> g_bend;
uint32_t g_frame = 0;

// Its line; false: it doesn't bend.
bool Line(const uint8_t* base, uint32_t weapon, int* kind, float* step) {
  return weapon && svr2011::RoomsWeaponBend(Rd32(base + weapon + 80), kind, step);
}
Bend* Of(const uint8_t* base, uint32_t weapon) {
  const uint32_t slot = Rd32(base + weapon + 1152);
  if (slot >= g_bend.size()) return nullptr;
  Bend& b = g_bend[slot];
  if (const uint32_t id = Rd32(base + weapon + 80); b.weapon != weapon || b.id != id) b = {weapon, id};
  return &b;
}
uint32_t ActOf(const uint8_t* base, uint32_t who) { return Rd32(base + who + 212) & 0x7FFF; }

void SwingOf(const uint8_t* base, uint32_t holder, Bend& b) {
  const uint32_t act = ActOf(base, holder), time = Rd32(base + holder + 220);
  if (act != b.act || time < b.time) b.act = act, b.hit = 0;
  b.time = time;
}

}  // namespace

void BendHit(uint8_t* base, uint32_t weapon, uint32_t man, uint32_t act) {
  int kind = 0;
  float step = 0.0f;
  if (!HctpRoomActive() || !man || !Line(base, weapon, &kind, &step)) return;
  const uint32_t holder = Rd32(base + weapon + 96);
  const int who = Slot(base, man);
  Bend* b = Of(base, weapon);
  if (!b || !holder || who < 0 || who > 7 || ActOf(base, holder) != act || ActOf(base, weapon) != act) return;
  SwingOf(base, holder, *b);
  if (b->hit & 1u << who) return;
  if (!b->hit) b->before = b->count;
  b->hit |= uint8_t(1u << who), b->since = 0;
  b->count = std::min(9, b->count + 1), b->shown = float(b->count);
  UpdateLogNote(fmt::format("bend: weapon {} hits fighter {} in {}: {} of 9", b->id, who, act, b->count));
}

// Once an update.
void BendUpdate(const uint8_t* base) {
  const uint32_t frame = Rd32(base + kMatchFrames);
  if (frame < g_frame) g_bend.fill({});  // (a new match, a restart)
  g_frame = frame;
  for (Bend& b : g_bend) {
    if (!b.weapon) continue;
    const uint32_t slot = Rd32(base + b.weapon + 1152);
    if (slot >= g_bend.size() || Rd32(base + 0x82DE0220u + 4 * slot) != b.weapon || Rd32(base + b.weapon + 80) != b.id) {
      b = {};
      continue;
    }
    const uint32_t act = ActOf(base, b.weapon), holder = Rd32(base + b.weapon + 96);
    // (2011 may start the pair act an update after the hit: then that hit was none by HCTP's rule)
    if (b.since < 3 && holder && b.act != 15121 && ActOf(base, holder) == 15121) b.count = b.before, b.shown = float(b.count), b.since = 99;
    if (b.since < 99) ++b.since;
    if (act == 15010) b.count = 0, b.shown = 0.0f;
  }
  for (uint32_t i = 0; i < 8; ++i) {  // (the pair act: its weapon may have no count yet)
    const uint32_t man = Rd32(base + kChars + 4 * i), slot = man ? Rd32(base + man + 1828) : ~0u;
    if (slot >= g_bend.size() || ActOf(base, man) != 15121) continue;
    int kind = 0;
    float step = 0.0f;
    const uint32_t weapon = Rd32(base + 0x82DE0220u + 4 * slot);
    if (!Line(base, weapon, &kind, &step) || kind > 3 || step == 0.0f || ActOf(base, weapon) != 15121) continue;
    if (Bend* b = Of(base, weapon); b && b->count < 5) {
      if (b->act != 15121) UpdateLogNote(fmt::format("bend: weapon {} in 15121 from {}", b->id, b->count));
      b->act = 15121, b->count += 1, b->shown = float(b->count) * 10.0f / std::abs(step);  // (set, not added [C 0x211cb4])
    }
  }
}

// How it is drawn now: kind 1 to 3 a turn about x, y or z in degrees, 4 to 6 a shift along x, y or z. False: straight.
bool BendShown(const uint8_t* base, uint32_t weapon, int* kind, float* by) {
  float step = 0.0f;
  if (!Line(base, weapon, kind, &step)) return false;
  const uint32_t slot = Rd32(base + weapon + 1152);
  if (slot >= g_bend.size() || g_bend[slot].weapon != weapon || g_bend[slot].id != Rd32(base + weapon + 80)) return false;
  *by = g_bend[slot].shown * step;
  return *by != 0.0f;
}

}  // namespace svr2011::hctp
