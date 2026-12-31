// What SYM's rooms need of 2011's drawing, the newspapers in the wind, the extinguisher's spray, the sweat, the red light of the
// alarm and the other light in parts of a room.
// The word `glass <prop>`: holds a prop a hair under solid, so that 2011's blended pass draws it (objects.cpp, FadeRec). NOT USED: the
// normal pass blends a pane already, and the blended one covers about as four coats of it would - a dark grey sheet (the user's
// pictures of 24 Dec; docs/sym_modding/80_effects.md 1). The converter must not write the line.
#include "sym/sym_effects.h"

namespace svr2011::sym {

namespace {

constexpr float kAlmost = 0.996f, kSolid = 0.999f;

struct Glass { std::string prop; int index = -2; };   // (-2: not looked for yet, -1: no such prop)
std::map<int, std::vector<Glass>> g_glass;            // (by the room's number, as g_sym: RoomNo)

void Hold(PPCContext& ctx, uint8_t* base, int rec) {
  const uint32_t e = Element(ctx, base, rec);
  if (!e) return;
  for (uint32_t at : {92u, 96u})
    if (const uint32_t node = Rd32(base + e + at); node && RdF(base + node + 224) >= kSolid) {
      FadeRec(ctx, base, rec, kAlmost);
      return;
    }
}

// -- Newspapers (type 66, CNewsPaperParam 0x29b070..0x29b660): they lie on the ground, and a driving car blows them away from it.
struct Paper { size_t gim = 0; float x = 0, y = 0, z = 0, yaw = 0, vx = 0, vz = 0; };
struct Papers { std::vector<Paper> all; bool looked = false; };
std::map<int, Papers> g_papers;                       // (by the room's number)
constexpr float kNear2 = 400.0f;                      // (SYM compares the squared distance: 20 units, the height counts)
constexpr float kKerb = -287.0f;                      // (SYM's z 30 in this room's axes: stage 22 only, its papers stay on the road)

void Settle(Paper& p) {
  if (p.y < -1.8f) p.y *= 0.098f;                     // (up is less: the data's 4.92 becomes 0.48 in the first update)
  if (HctpRoom() == 122) p.z = std::max(p.z, kKerb);
}

void PutPaper(PPCContext& ctx, uint8_t* base, const Paper& p) {
  const Gim& g = Here().gims[p.gim];
  if (g.prop < 0) return;
  const Prop& prop = Cur().props[size_t(g.prop)];
  for (int rec : prop.recs) MoveRec(ctx, base, rec, p.x, p.y, p.z, 0, prop.Drawn() + p.yaw, 0);
}

void UpdatePapers(PPCContext& ctx, uint8_t* base) {
  Papers& r = g_papers[RoomNo()];
  const auto& gims = Here().gims;
  // (each entry lays them out anew, as SYM loads the stage anew)
  if (!r.looked || Cur().set_up_frames < 30) {
    r.looked = true, r.all.clear();
    for (size_t k = 0; k < gims.size(); ++k)
      if (gims[k].type == 66) {
        Paper& p = r.all.emplace_back(Paper{k, gims[k].x, gims[k].y, gims[k].z});
        Settle(p);
        PutPaper(ctx, base, p);
      }
    return;
  }
  for (Paper& p : r.all) {
    const bool lay = p.vx == 0 && p.vz == 0;
    for (const Gim& c : gims) {
      if (c.type != 40) continue;
      const float dx = c.x + c.px * c.at - p.x, dy = c.y - p.y, dz = c.z + c.pz * c.at - p.z;
      const float d2 = dx * dx + dy * dy + dz * dz, flat = std::hypot(dx, dz);
      if (d2 >= kNear2) continue;
      if (flat > 0) p.vx -= dx / flat * d2 / 100.0f, p.vz -= dz / flat * d2 / 100.0f;
      p.yaw = std::remainder(p.yaw + d2 / 2000.0f, 6.2831853f);
    }
    if (p.vx == 0 && p.vz == 0) continue;
    if (lay && g_log) Say(fmt::format("{} blown by a car at ({:.1f}, {:.1f})", gims[p.gim].name, p.x, p.z));
    p.x += p.vx, p.z += p.vz;
    p.vx *= 0.9f, p.vz *= 0.9f;
    if (std::hypot(p.vx, p.vz) < 0.001f) p.vx = p.vz = 0;   // (ours: SYM lets it run out)
    Settle(p);
    PutPaper(ctx, base, p);
  }
}

// -- The fire extinguisher's spray (type 65, record 452; CCharaExtinguisherParam 0x2fd5b0): from update 21 to 69 of act 15250 with
// weapon 13 it sprays ahead of the man, and whoever stands in its area plays act 341, which has no damage. The effect is one of the
// 'fx' lines without a place. SYM starts it at the weapon's part 8 (its nozzle); where 2011's has none near the man, at his right hand.
constexpr uint32_t kMatchWeapons = 0x82DE0220, kSprayAct = 15250;
constexpr int kSprayRow = 452, kSprayFrom = 21, kSprayTo = 69, kSprayHit = 341, kExtinguisher = 37;  // (2011's type: 70_weapons.md)
constexpr float kSprayLong = 15.0f, kSprayHalf = 5.5f, kSprayMan = 2.0f;  // (collision 2259, and the radius a man counts as)
struct Spray { uint32_t f = 0; int t = 0; bool on = false; };
Spray g_sprays[8];

bool HasExtinguisher(uint8_t* base, uint32_t f) {
  const uint32_t n = Rd32(base + f + 1828), w = n < 72 ? Rd32(base + kMatchWeapons + 4 * n) : 0;
  return w && (Rd32(base + w + 1160) & 63) == uint32_t(kExtinguisher);   // (its own type; 0xC0 + type with a motion set of its own)
}

// The place of part n of a man or a weapon (its matrix, docs/HIT_VOLUMES.md; SYM numbers the parts the same way: 4 is the head).
bool PartOf(uint8_t* base, uint32_t o, uint32_t n, float* c) {
  const uint32_t m = o ? Rd32(base + o + 112 + 4 * n) : 0;
  if (m < 0x10000u || m >= 0xF0000000u) return false;
  for (uint32_t k = 0; k < 3; ++k) c[k] = RdF(base + m + 48 + 4 * k);
  return std::isfinite(c[0] + c[1] + c[2]);
}
bool PartNear(uint8_t* base, uint32_t f, uint32_t o, uint32_t n, float* c) {
  float hips[3];
  if (!PartOf(base, o, n, c) || !HipsOf(base, f, hips)) return false;
  const float dx = c[0] - hips[0], dy = c[1] - hips[1], dz = c[2] - hips[2];
  return dx * dx + dy * dy + dz * dz < 625.0f;          // (within 25; plain arithmetic, the same with every C library)
}

void UpdateSprays(PPCContext& ctx, uint8_t* base) {
  for (int i = 0; i < 8; ++i) {
    Spray& s = g_sprays[i];
    const uint32_t f = Man(base, i);
    if (!f || State(i).act != kSprayAct || !HasExtinguisher(base, f)) {
      if (s.on) FxRowStop(ctx, base, kSprayRow, 0, 0);
      s = {};
      continue;
    }
    if (s.f != f) s = {f};
    const int t = s.t++;
    if (t < kSprayFrom || t > kSprayTo) {
      if (s.on) FxRowStop(ctx, base, kSprayRow, 0, 0), s.on = false;
      continue;
    }
    const float yaw = RdF(base + f + 276), ux = FacingX(yaw), uz = FacingZ(yaw);
    const float x = RdF(base + f + 288), y = RdF(base + f + 292), z = RdF(base + f + 296);
    float from[3];
    const char* at = "the nozzle";
    if (!PartNear(base, f, Rd32(base + kMatchWeapons + 4 * Rd32(base + f + 1828)), 8, from)) {
      at = "his hand";
      if (!PartNear(base, f, f, 12, from)) from[0] = x + 4.0f * ux, from[1] = y - 11.0f, from[2] = z + 4.0f * uz, at = "before him";
    }
    for (FxSpot& e : Cur().fx)
      if (e.row == kSprayRow) e.yaw = yaw;               // (made for a man who faces yaw 0)
    if (!s.on) {
      s.on = true;
      const bool shown = FxRow(ctx, base, kSprayRow, 0, 0, from, 0);
      Say(fmt::format("fighter {} sprays from {}{}", i, at, shown ? "" : " (no effect line)"));
    } else {
      FxRowMove(ctx, base, kSprayRow, 0, 0, from);
    }
    for (int k = 0; k < 8; ++k) {
      const uint32_t o = Man(base, k);
      if (!o || o == f || OurAct(base, o) || State(k).act == uint32_t(kSprayHit) || State(k).paired || !OnFeet(State(k).pose)) continue;
      const float dx = RdF(base + o + 288) - x, dy = RdF(base + o + 292) - y, dz = RdF(base + o + 296) - z;
      const float along = dx * ux + dz * uz, across = std::fabs(dx * uz - dz * ux);
      if (along < -kSprayMan || along > kSprayLong + kSprayMan || across > kSprayHalf + kSprayMan || std::fabs(dy) > kSprayMan) continue;
      Say(fmt::format("the spray hits fighter {}: act {}", k, kSprayHit));
      Play(ctx, base, o, kSprayHit, "the spray");
    }
  }
}

// -- Sweat (type 6, records 230-233; CCharaSwetParam 0x2fca30): drops from a man's chest for 15 updates when he is hurt or in one of
// six acts, again 40 updates after the last start at the earliest. The place is the one at the start. SYM leaves it out when a fifth
// man is in the match. The rooms without its model or picture have no 'fx' line: nothing there.
constexpr int kSweatRow = 230, kSweatMen = 4, kSweatRun = 15, kSweatAgain = 40;
// SYM's six are the light hits on a standing man: 300 from the front, 370 from behind, 390 and 391 from the sides (371 and 372 are not on its disc).
// 2011 plays 300-302, 303-305, 306 and 307 there (sub_82232A10 [C asm]).
constexpr uint32_t kSweatActFirst = 300, kSweatActLast = 307;
struct Sweat { uint32_t f = 0; int health = 0, wait = 0; };
Sweat g_sweat[kSweatMen];

int HealthOf(uint8_t* base, uint32_t f) {  // (his four parts' added up)
  const uint32_t s = Rd32(base + f + 2572);
  if (s < 0x10000u || s >= 0xF0000000u) return 0;
  int sum = 0;
  for (uint32_t k = 56; k < 64; k += 2) sum += int16_t(base[s + k] << 8 | base[s + k + 1]);
  return sum;
}

void UpdateSweat(PPCContext& ctx, uint8_t* base) {
  const bool five = Man(base, kSweatMen) != 0;
  for (int i = 0; i < kSweatMen; ++i) {
    Sweat& s = g_sweat[i];
    const uint32_t f = Man(base, i);
    const int health = f ? HealthOf(base, f) : 0;
    if (s.f != f) s = {f, health};
    const bool hurt = health < s.health;
    s.health = health;
    if (s.wait > 0) s.wait -= std::min(s.wait, Cur().steps);
    if (!f || five || s.wait > 0) continue;
    const bool acts = State(i).act >= kSweatActFirst && State(i).act <= kSweatActLast;
    float at[3];
    if ((!hurt && !acts) || !PartOf(base, f, 2, at)) continue;
    if (FxRow(ctx, base, kSweatRow + i, 0, 0, at, kSweatRun)) s.wait = kSweatAgain;
  }
}

// -- The light: 'symlight' (50003, CAreaLight 0x150240) and 'symflash' (type 50, cbCRedFlash2 0x254fb0). Both change the room's light on
// the men (LightHere, asked by light.cpp for each man); the flash changes the stage's too, through light set 100, which every still
// stage model is drawn with (moving lamps have sets of their own and stay as they are, as SYM's added layers do).
struct AreaLight { float x0 = 0, z0 = 0, x1 = 0, z1 = 0; MenLight to; };
struct FlashLight { bool there = false; float stage[3] = {1, 1, 1}; MenLight men; };  // (stage: the set x this x the flash's colour)
struct ThingLight { bool there = false; MenLight own; };   // (a weapon's light where the men's line was changed for 2011's skin: 'symlight weapons')
struct Lights { std::vector<AreaLight> areas; FlashLight flash; ThingLight weapons; };
std::map<int, Lights> g_lights;                       // (by the room's number)

struct Flash { bool on = false; int count = 0, max = 24, dir = 1; float c[3] = {}; };
Flash g_flash;

bool ReadMenLight(std::istringstream& in, MenLight* m) {
  for (float& v : m->ambient) in >> v;
  for (int i = 0; i < 3; ++i) {
    for (float& v : m->dir[i]) in >> v;
    for (float& v : m->colour[i]) in >> v;
  }
  return bool(in);
}

// SYM: 24 updates up to the first colour, then 16 down to the second and 16 up again, until the alarm stops.
void StepFlash(const Gim& g) {
  Flash& f = g_flash;
  if (!f.on) f = {true}, Say("the room's light turns red");
  const float part = f.count >= f.max ? 1.0f : f.count < 0 ? 0.0f : float(f.count + 1) / float(f.max + 1);
  for (size_t k = 0; k < 3; ++k) f.c[k] = (g.p[k] - g.p[k + 3]) * part + g.p[k + 3];
  f.count += f.dir;
  if (f.dir == 1 && f.count >= f.max) f.count = f.max = 16, f.dir = -1;
  else if (f.dir != 1 && f.count < 0) f.count = 0, f.max = 16, f.dir = 1;
}

// The stage's light set in the game's memory: what the game had there, and what was written over it.
constexpr uint32_t kLightSets = 0x82EC1A84;           // (the manager: 6788 of 0x82EC0000)
constexpr int kStageSet = 100;
constexpr uint32_t kSetColours[] = {128, 144, 160, 176, 304, 320};  // (four lights, two fills)
struct Tint { uint32_t set = 0; float was[18] = {}, wrote[18] = {}; };
Tint g_tint;

uint32_t StageSet(uint8_t* base) {                    // (sub_8257E8D0 and sub_8257E6B8: number -> index -> the set)
  const auto ok = [](uint32_t p) { return p >= 0x10000u && p < 0xF0000000u; };
  const uint32_t m = Rd32(base + kLightSets);
  if (!ok(m)) return 0;
  const uint32_t n = Rd32(base + m + 108), ids = Rd32(base + m + 100), sets = Rd32(base + m + 96), moved = Rd32(base + m + 104);
  if (n > 256 || !ok(ids) || !ok(sets)) return 0;
  for (uint32_t i = 0; i < n; ++i) {
    if (Rd32(base + ids + 4 * i) != uint32_t(kStageSet)) continue;
    const uint32_t to = ok(moved) ? Rd32(base + moved + 4 * i) : ~0u, others = Rd32(base + m + 120);
    const uint32_t set = to != ~0u && ok(others) ? Rd32(base + others + 4 * to) : Rd32(base + sets + 4 * i);
    return ok(set) ? set : 0;
  }
  return 0;
}

void TintStage(uint8_t* base) {
  if (!g_flash.on && !g_tint.set) return;
  const uint32_t set = StageSet(base);
  if (set != g_tint.set) g_tint = {};                 // (another match's memory: nothing to put back)
  if (!set) return;
  float now[18];
  for (size_t k = 0; k < 18; ++k) now[k] = RdF(base + set + kSetColours[k / 3] + 4 * uint32_t(k % 3));
  const bool ours = g_tint.set && std::equal(std::begin(now), std::end(now), std::begin(g_tint.wrote));
  const auto put = [&](const float* v) {
    for (size_t k = 0; k < 18; ++k) WrF(base + set + kSetColours[k / 3] + 4 * uint32_t(k % 3), v[k]);
  };
  if (!g_flash.on) {
    if (ours) put(g_tint.was);
    g_tint = {};
    return;
  }
  if (!ours) std::copy(std::begin(now), std::end(now), std::begin(g_tint.was));  // (the game has filled it again)
  g_tint.set = set;
  const auto it = g_lights.find(RoomNo());
  for (size_t k = 0; k < 18; ++k) g_tint.wrote[k] = g_tint.was[k] * (it == g_lights.end() ? 1.0f : it->second.flash.stage[k % 3]) * g_flash.c[k % 3];
  put(g_tint.wrote);
}

void UpdateLights(uint8_t* base) {
  const Gim* alarm = nullptr;
  const auto it = g_lights.find(RoomNo());
  if (it != g_lights.end() && it->second.flash.there)
    for (const Gim& g : Here().gims)
      if (g.type == 50 && g.mark) alarm = &g;
  if (alarm)
    for (int k = 0; k < Cur().steps; ++k) StepFlash(*alarm);
  else if (g_flash.on)
    g_flash = {}, Say("the room's light is its own again");
  TintStage(base);
}

bool IsWeapon(const uint8_t* base, uint32_t object) {
  for (uint32_t i = 0; i < 72; ++i)                   // (the game's weapons, as light.cpp goes through them)
    if (Rd32(base + 0x82DE0220u + 4 * i) == object) return true;
  return false;
}

}  // namespace

// The room's light as it falls on this man or weapon now (light.cpp, for each).
void LightHere(uint8_t* base, uint32_t f, MenLight& m) {
  const auto it = g_lights.find(RoomNo());
  if (it == g_lights.end()) return;
  if (it->second.weapons.there && IsWeapon(base, f)) m = it->second.weapons.own;
  if (g_flash.on && it->second.flash.there) {         // (SYM: the three lights and the ambient one colour, from the stage's directions)
    m = it->second.flash.men;
    for (size_t c = 0; c < 3; ++c) {
      m.ambient[c] *= g_flash.c[c];
      for (auto& l : m.colour) l[c] *= g_flash.c[c];
    }
  }
  const float x = RdF(base + f + 288), z = RdF(base + f + 296);
  for (const AreaLight& a : it->second.areas) {
    if (x < a.x0 || x > a.x1 || z < a.z0 || z > a.z1) continue;
    // (all of it in the middle, nothing at the edge: sin(acos(d)), d how far out he is, 0 to 1)
    const float d = std::max(std::fabs(x - (a.x0 + a.x1) / 2) / ((a.x1 - a.x0) / 2), std::fabs(z - (a.z0 + a.z1) / 2) / ((a.z1 - a.z0) / 2));
    const float w = std::sqrt(std::max(0.0f, 1.0f - d * d));
    const auto to = [w](std::array<float, 3>& v, const std::array<float, 3>& t) {
      for (size_t c = 0; c < 3; ++c) v[c] += (t[c] - v[c]) * w;
    };
    to(m.ambient, a.to.ambient);
    for (size_t k = 0; k < 3; ++k) {
      to(m.colour[k], a.to.colour[k]), to(m.dir[k], a.to.dir[k]);
      const float n = std::hypot(m.dir[k][0], m.dir[k][1], m.dir[k][2]);
      if (n > 0.001f) for (float& v : m.dir[k]) v /= n;
      else m.dir[k] = a.to.dir[k];
    }
  }
}

uint32_t StageLightSet(uint8_t* base) { return StageSet(base); }

// The game has worked out its light sets (hctp/light.cpp's hook): the alarm's red over the
// stage's again (they may be the picture's before our next update).
void LightSetsMade(uint8_t* base, uint32_t manager) {
  if (manager == Rd32(base + kLightSets)) TintStage(base);
}

bool EffectsLine(const std::string& what, std::istringstream& in) {
  if (what == "symlight") {                           // <x0> <z0> <x1> <z1> or the word weapons, then as the core's 'light' line without its room
    AreaLight a;
    const auto start = in.tellg();
    if (std::string word; in >> word && word == "weapons") {
      ThingLight l;
      if (ReadMenLight(in, &l.own)) l.there = true, g_lights[RoomNo()].weapons = l;
      else REXLOG_WARN("sym: a 'symlight weapons' line can't be read");
      return true;
    }
    in.clear(), in.seekg(start);
    if (in >> a.x0 >> a.z0 >> a.x1 >> a.z1 && ReadMenLight(in, &a.to) && a.x1 > a.x0 && a.z1 > a.z0) g_lights[RoomNo()].areas.push_back(a);
    else REXLOG_WARN("sym: a 'symlight' line can't be read");
    return true;
  }
  if (what == "symflash") {                           // <stage r g b>, then the men's as above, both for the colour 1 1 1
    FlashLight l;
    if (in >> l.stage[0] >> l.stage[1] >> l.stage[2] && ReadMenLight(in, &l.men)) l.there = true, g_lights[RoomNo()].flash = l;
    else REXLOG_WARN("sym: a 'symflash' line can't be read");
    return true;
  }
  if (what != "glass") return false;
  Glass g;
  if (in >> g.prop) g_glass[RoomNo()].push_back(std::move(g));
  return true;
}

void UpdateEffects(PPCContext& ctx, uint8_t* base) {
  UpdatePapers(ctx, base);
  UpdateSprays(ctx, base);
  UpdateSweat(ctx, base);
  UpdateLights(base);
  const auto it = g_glass.find(RoomNo());
  if (it == g_glass.end()) return;
  if (it->second.front().index == -2) {
    int found = 0;
    for (Glass& g : it->second) g.index = PropIndex(g.prop), found += g.index >= 0;
    Say(fmt::format("{} of {} panes are drawn see-through", found, it->second.size()));
  }
  for (const Glass& g : it->second)
    if (g.index >= 0)
      for (int rec : Cur().props[size_t(g.index)].recs) Hold(ctx, base, rec);
}

bool StageTinted() { return g_tint.set != 0; }

void SleepEffects(uint8_t* base) {
  g_flash = {};
  TintStage(base);                                    // (off: writes back what stood there, if our colours still do)
  g_tint = {};
  std::fill(std::begin(g_sweat), std::end(g_sweat), Sweat{});
  std::fill(std::begin(g_sprays), std::end(g_sprays), Spray{});
}

void ForgetEffects() {
  g_glass.clear(), g_papers.clear(), g_lights.clear();
  g_flash = {}, g_tint = {};
  std::fill(std::begin(g_sweat), std::end(g_sweat), Sweat{});
  std::fill(std::begin(g_sprays), std::end(g_sprays), Spray{});
}

}  // namespace svr2011::sym
