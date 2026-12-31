// HCTP rooms: HCTP's light on the wrestlers. The mod's hctp.txt has a line per room (the converter writes it from the
// player's own disc: no values here):
//   light <room> <ambient r g b> <light 1: dir x y z, r g b> <light 2: ..> <light 3: ..>
//   show <room> <object> <update> ...: the light's changes in play (ShowKey below)
//   directions = the way the light travels, in 2011's axes (y down); colours 1.0 = full
// No such line for the room the wrestlers are in: 2011's own light stays.
//
// In 2011 each wrestler (class 0x82002E30) keeps his own copy of a light set at +2736 (its number, +2720, from set 10 of
// the arena's bank 0x7530), taken again by his method sub_82194BF0; sub_821DD410 sends it to the renderer when he is
// drawn. The type-4 class (0x8200FFF8) has the same at +3808, method sub_82376138 on its part at +1088. In the copy
// [C, read from sub_8257F148, sub_82224720, sub_826E5A40]:
//   +64  4 x float4  directions, axis by axis: [C] below       +128 4 x float4 their colours
//   +304 / +320      the two fill colours, each half round from its side (the same in both = plain ambient)
//   +832 4 x float4  the directions again, +912 4 x u32 light n on
// The stage, the props and everything else keep their own sets.
// Which way they point [C by pictures, build 43, one white light per room, t43_ldir30 / t43_ldir31]: y as the light travels (a
// light from above, stored turned round, lit the men from below: chins and bellies bright, heads and shoulders black), z the
// other way, to the light (one from the camera's side lit that side). x as z (t43_ldix31). That is the way it
// travels, as the code has it (bg03's own light 1, the upload sub_826EAED0, the shaders), in a space turned half round about the
// vertical against the room's [L: where that turn is made isn't found].
#include "backstage_access.h"
#include "hctp/hctp.h"
#include "sym/sym_effects.h"
#include "weapon_mods.h"

#include <utility>

REX_EXTERN(sub_8257E6B8);
REX_EXTERN(sub_82224720);

namespace svr2011::hctp {

namespace {

// HCTP's colours x this on the wrestlers. HCTP's rooms are drawn as texture x light x 2; that the men are too is a guess
// [G]: the picture beside HCTP decides. Test aid SVR2011_TEST_HCTP_LIGHT=<strength>[z]: another strength, 0 = 2011's own
// light; with a z after it the directions' z turned round.
constexpr float kMenLight = 2.0f;

struct Aid {
  float strength = kMenLight;
  bool flip_z = false;
};
const Aid& LightAid() {
  static const Aid a = [] {
    Aid r;
    if (const char* v = std::getenv("SVR2011_TEST_HCTP_LIGHT")) {
      r.strength = std::clamp(float(std::atof(v)), 0.0f, 8.0f);
      r.flip_z = std::string(v).find('z') != std::string::npos;
    }
    return r;
  }();
  return a;
}

int g_light_room = -1;  // (the room last written to the log)

// Light changes in play (re_effects.md 18): 'show <room> <object> <update> <the room, a factor: r g b> <the men's ambient> <their
// three lights>', straight lines between the updates; past the last one the room's own light again.
struct ShowKey {
  int at = 0;
  std::array<float, 15> v{};
};
std::map<std::pair<int, int>, std::vector<ShowKey>> g_shows;  // (by room and object)
struct Show {
  int room = -1, object = 0, t = 0;
};
Show g_show;
bool g_room_lit = false;  // (the room's fill is not its own now)

bool ShowNow(std::array<float, 15>* v) {
  const auto it = g_show.room < 0 || g_show.room != HctpRoom() ? g_shows.end() : g_shows.find({g_show.room, g_show.object});
  if (it == g_shows.end() || g_show.t >= it->second.back().at) return false;
  const std::vector<ShowKey>& keys = it->second;
  size_t k = 0;
  while (k + 1 < keys.size() && keys[k + 1].at <= g_show.t) ++k;
  *v = keys[k].v;
  if (k + 1 < keys.size()) {
    const float u = std::clamp(float(g_show.t - keys[k].at) / float(keys[k + 1].at - keys[k].at), 0.0f, 1.0f);
    for (size_t i = 0; i < v->size(); ++i) (*v)[i] += (keys[k + 1].v[i] - (*v)[i]) * u;
  }
  return true;
}

// The room's models and props are drawn as picture x vertex colour x the fill of light set 100, which the converter makes flat
// (re_effects.md 9): its fill x the factor is the whole room's. The bank [0x82EC1A84] has a set's number in +100, how many in
// +108, its own colours in +88 and the copy that is drawn in +96, made of them by sub_8257F460 / sub_8257F148: the two fills
// +4560 / +4640 to +304 / +320, x the bank's +352 [C asm].
void RoomFill(uint8_t* base, const float* rgb) {
  const uint32_t bank = Rd32(base + 0x82EC1A84u);
  const uint32_t ids = bank ? Rd32(base + bank + 100) : 0, from = bank ? Rd32(base + bank + 88) : 0, to = bank ? Rd32(base + bank + 96) : 0;
  if (!ids || !from || !to) return;
  const uint32_t n = std::min(Rd32(base + bank + 108), 256u);
  for (uint32_t i = 0; i < n; ++i) {
    if (Rd32(base + ids + 4 * i) != 100) continue;
    const uint32_t s = Rd32(base + from + 4 * i), d = Rd32(base + to + 4 * i);
    if (!s || !d) return;
    const float k = RdF(base + bank + 352);
    // (a ring match: the bank's own is the arena's; the room's flat 2 is what backstage_access.cpp writes there)
    const bool ring = !HctpRoomMatch();
    for (uint32_t c = 0; c < 3; ++c) {
      WrF(base + d + 304 + 4 * c, (ring ? svr2011::kAccessRoomFill : RdF(base + s + 4560 + 4 * c)) * k * rgb[c]);
      WrF(base + d + 320 + 4 * c, (ring ? svr2011::kAccessRoomFill : RdF(base + s + 4640 + 4 * c)) * k * rgb[c]);
    }
    return;
  }
}

void Put(uint8_t* base, uint32_t at, float x, float y, float z) {
  WrF(base + at, x), WrF(base + at + 4, y), WrF(base + at + 8, z), WrF(base + at + 12, 1.0f);
}

// HCTP's light into the copy at `l`. The strongest goes into slot 3: 2011's skin draws a bright edge for lights 0-2 that
// stand behind him, and 2011's own sets keep their strongest in 3 for that (re_effects.md 11): with
// room 34's there no edge is left from the match camera. (Until 44 its second one, from the camera's side, was folded into the
// fill as well, against the same shine: the men's front got 0.78 of light, not HCTP's 1.10 [worked out, re_effects.md 11].)
// (by: the light whose strongest it goes by - a change in play keeps the places the room's own has)
void Write(uint8_t* base, uint32_t l, const MenLight& m, const MenLight& by) {
  const Aid& aid = LightAid();
  const float k = aid.strength;
  int order[3] = {0, 1, 2};  // (strongest first)
  const auto sum = [&](int i) { return by.colour[i][0] + by.colour[i][1] + by.colour[i][2]; };
  std::stable_sort(std::begin(order), std::end(order), [&](int a, int b) { return sum(a) > sum(b); });
  for (const uint32_t at : {304u, 320u}) Put(base, l + at, m.ambient[0] * k, m.ambient[1] * k, m.ambient[2] * k);
  const int slots[4] = {order[1], order[2], -1, order[0]};
  for (uint32_t s = 0; s < 4; ++s) {
    const int i = slots[s];
    if (i < 0) {
      // (black, and straight down: four of the skin shaders draw the bright edge from the direction alone, whatever the colour -
      // re_effects.md 11)
      Put(base, l + 64 + 16 * s, 0, 1, 0);
      Put(base, l + 832 + 16 * s, 0, 1, 0);
      Put(base, l + 128 + 16 * s, 0, 0, 0);
      continue;
    }
    const auto& d = m.dir[i];
    const auto& c = m.colour[i];
    const float z = aid.flip_z ? d[2] : -d[2];
    Put(base, l + 64 + 16 * s, -d[0], d[1], z);
    Put(base, l + 832 + 16 * s, -d[0], d[1], z);
    Put(base, l + 128 + 16 * s, c[0] * k, c[1] * k, c[2] * k);
    Wr32(base + l + 912 + 4 * s, 1);
  }
}

// The room a ring match's men can go to (backstage_access.cpp): its own line, read for that match. g_men_lights is a backstage match's.
struct AccessLight {
  int room = -1;
  MenLight light;
};
AccessLight g_access;

// The room's light where a man or a weapon is now (both have their place at +288): with what the room's own code and a change in play make of it.
MenLight LightAt(uint8_t* base, uint32_t object, const MenLight& own) {
  MenLight m = own;
  if (&own == &g_access.light) return m;  // (a ring match whose room code doesn't run: nothing changes in play)
  if (const RoomGame* g = Cur().game; g && g->light) g->light(base, object, m);
  if (std::array<float, 15> v; ShowNow(&v))
    for (size_t c = 0; c < 3; ++c) {
      m.ambient[c] = v[3 + c];
      for (size_t i = 0; i < 3; ++i) m.colour[i][c] = v[6 + 3 * i + c];
    }
  return m;
}

// The room's 'light' line, or null: nothing of ours to write here.
const MenLight* RoomMenLight(uint8_t* base) {
  // (with the room's own code awake in a ring match it is as in a room's own match: the room they are in now, a door may have led on)
  if (svr2011::BackstageAccessAway() && !g_woken) return g_access.room >= 0 && LightAid().strength > 0 ? &g_access.light : nullptr;
  if (g_men_lights.empty() || LightAid().strength <= 0 || !HctpRoomActive() || !Cur().loaded || !HctpArenaLive(base)) return nullptr;
  const auto it = g_men_lights.find(HctpRoom());
  return it == g_men_lights.end() ? nullptr : &it->second;
}

// The weapons too: both games light them with the men's light of the room they are in (HCTP CWeapon::Draw 0x20BE10, SYM 0x175DC0 [C]). Their own
// copy of a set is at +1648 [L tm4_winez: it is what is sent, 2.0 / 2.0 in room 30]. Only a model without a light painted in: a room's own weapon says
// so in its manifest, light=code (hctp_weapons.py: every one of a set made since then but the three HCTP lights with the room), so an older set looks as
// before. A stock weapon has none painted in; it stays as 2011 lights it until the pictures of the textures' levels are seen (Main, 25 Dec): test switch
// SVR2011_TEST_HCTP_STOCK_WEAPON_LIGHT=1.
bool WeaponIsLit(const uint8_t* base, uint32_t w) {
  const uint32_t id = Rd32(base + w + 80);
  static const bool stock = [] { const char* v = std::getenv("SVR2011_TEST_HCTP_STOCK_WEAPON_LIGHT"); return v && *v == '1'; }();
  return svr2011::RoomsOwnWeapon(id) ? svr2011::RoomsWeaponLit(id) : stock;
}
void LightWeapon(uint8_t* base, uint32_t w, const MenLight& own) {
  if (WeaponIsLit(base, w)) Write(base, w + 1648, LightAt(base, w, own), own);
}

// Where a man's own copy of a light set is (0: a class without one).
uint32_t MansCopy(const uint8_t* base, uint32_t f) {
  const uint32_t vt = Rd32(base + f);
  return vt == 0x82002E30 ? f + 2736 : vt == 0x8200FFF8 ? f + 3808 : 0;
}

// fresh: the game has just taken his own set again (the log line reads it: later the copy holds ours).
void LightOne(uint8_t* base, uint32_t f, bool fresh = false) {
  const MenLight* own = RoomMenLight(base);
  if (!own) return;
  bool ours = false;  // (a wrestler of this match: the class may have others - a referee, a manager)
  for (uint32_t i = 0; i < 8 && !ours; ++i) ours = Rd32(base + kChars + 4 * i) == f;
  const uint32_t l = ours ? MansCopy(base, f) : 0;
  if (!l) return;
  if (const int room = own == &g_access.light ? g_access.room : HctpRoom(); fresh && g_light_room != room) {
    g_light_room = room;
    REXLOG_INFO("hctp: light: room {}: HCTP's light on the wrestlers x{:.2f}{} (2011's own: fills {:.2f} / {:.2f}, light 1 "
                "{:.2f} from ({:.2f}, {:.2f}, {:.2f}))",
                room, LightAid().strength, LightAid().flip_z ? ", z turned round" : "", RdF(base + l + 304),
                RdF(base + l + 320), RdF(base + l + 128), RdF(base + l + 64), RdF(base + l + 68), RdF(base + l + 72));
  }
  Write(base, l, LightAt(base, f, *own), *own);
}

// Test log (SVR2011_TEST_HCTP_LOG): what lights each weapon. Its draw sub_821CFE58 sends its own copy of a light set at +1648 (fill +304 /
// +320, first light +128), taken from the bank by the index in +1636 (sub_821CE2B0), or the set of the word 0x82D9DBEC while that is
// not -1 (0x82D9DBE8 is the other of the two, sub_821DD410) [C]. Beside it that set as the bank has it now: its number, its own fill, the drawn
// copy's, the bank's factor +352, and the other copy sub_8257E6B8 hands out when the list +104 names one. A line when a weapon's values change.
void LogWeaponLights(const uint8_t* base) {
  static std::array<uint32_t, 72> was{};
  static int lines = 0, room = -1;
  if (room != HctpRoom()) room = HctpRoom(), lines = 0, was = {};
  const auto fill = [&](uint32_t set, uint32_t at) { return set ? RdF(base + set + at) : -1.0f; };
  const uint32_t bank = Rd32(base + 0x82EC1A84u);
  const uint32_t n = bank ? std::min(Rd32(base + bank + 108), 256u) : 0;
  const auto list = [&](uint32_t at, uint32_t i) {   // (entry i of one of the bank's lists)
    const uint32_t l = bank && i < n ? Rd32(base + bank + at) : 0;
    return l ? Rd32(base + l + 4 * i) : 0;
  };
  const int man = int(Rd32(base + 0x82D9DBE8u)), all = int(Rd32(base + 0x82D9DBECu));
  for (uint32_t i = 0; i < was.size() && lines < 80; ++i) {
    const uint32_t w = Rd32(base + 0x82DE0220u + 4 * i);
    if (!w) {
      was[i] = 0;
      continue;
    }
    const uint32_t index = Rd32(base + w + 1636), l = w + 1648;
    const uint32_t own = list(88, index), drawn = list(96, index), names = bank ? Rd32(base + bank + 104) : 0;
    const int other = names && index < n ? int(Rd32(base + names + 4 * index)) : -1;
    const uint32_t others = other >= 0 ? Rd32(base + bank + 120) : 0, instead = others ? Rd32(base + others + 4 * uint32_t(other)) : 0;
    std::string line = fmt::format(
        "weapon light: room {} slot {} weapon {}: index {} (set {}), copy fill {:.2f} / {:.2f}, light 1 {:.2f}; the bank's own {:.2f}, drawn "
        "{:.2f}, x {:.2f}, other copy {} {:.2f}; words {} / {}",
        room, i, Rd32(base + w + 80), int(index), int(list(100, index)), fill(l, 304), fill(l, 320), fill(l, 128), fill(own, 4560),
        fill(drawn, 304), bank ? RdF(base + bank + 352) : -1.0f, other, fill(instead, 304), man, all);
    const uint32_t sum = uint32_t(std::hash<std::string>{}(line)) | 1;
    if (was[i] == sum) continue;
    was[i] = sum, ++lines;
    REXLOG_INFO("hctp: {}", line);
  }
}

}  // namespace

// Once an update, after the room code: a wrestler whose copy the game doesn't take again still changes with the room.
void LightMen(uint8_t* base) {
  // (the room; put back once a change is over, after a restart in the middle of one too)
  if (std::array<float, 15> v; ShowNow(&v)) {
    RoomFill(base, v.data());
    g_room_lit = true;
  } else {
    constexpr float kOwn[3] = {1.0f, 1.0f, 1.0f};
    if (g_room_lit) RoomFill(base, kOwn);
    if (g_show.room >= 0) UpdateLogNote(fmt::format("light: object {}'s change is over after {} updates", g_show.object, g_show.t));
    g_room_lit = false, g_show = {};
  }
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i)) LightOne(base, f);
  if (g_show.room >= 0) ++g_show.t;
  if (g_log && HctpRoomActive() && Cur().loaded && HctpArenaLive(base)) LogWeaponLights(base);
  if (const MenLight* own = RoomMenLight(base))
    for (uint32_t i = 0; i < 72; ++i)
      if (const uint32_t w = Rd32(base + 0x82DE0220u + 4 * i)) LightWeapon(base, w, *own);
}

bool RoomLit() { return g_room_lit; }
void LightShowOff(uint8_t* base) {
  constexpr float kOwn[3] = {1.0f, 1.0f, 1.0f};
  if (g_room_lit) RoomFill(base, kOwn);
  g_room_lit = false, g_show = {};
}

// (the game makes the drawn copies anew: the change over it again)
void RoomLightAgain(uint8_t* base, uint32_t bank) {
  if (!g_room_lit || !HctpRoomActive() || !Cur().loaded || !HctpArenaLive(base) || bank != Rd32(base + 0x82EC1A84u)) return;
  if (std::array<float, 15> v; ShowNow(&v)) RoomFill(base, v.data());
}

void WeaponLightAgain(uint8_t* base, uint32_t w) {
  const MenLight* own = RoomMenLight(base);
  if (!own) return;
  for (uint32_t i = 0; i < 72; ++i)
    if (Rd32(base + 0x82DE0220u + 4 * i) == w) return LightWeapon(base, w, *own);
}

// Backstage from a ring match: the room's line out of the room mod's hctp.txt (dir; empty: no mod), before the match.
void AccessLightRead(const std::string& dir, int room) {
  g_access = {};
  if (dir.empty()) return;
  std::ifstream in(std::filesystem::path(dir) / "hctp.txt");
  const std::map<int, MenLight> kept = std::exchange(g_men_lights, {});
  for (std::string l; std::getline(in, l);)
    if (l.rfind("light ", 0) == 0) {
      std::istringstream ls(l.substr(6));
      ReadLight(ls);
    }
  if (const auto it = g_men_lights.find(room); it != g_men_lights.end()) g_access = {room, it->second};
  g_men_lights = kept;
  if (g_access.room < 0) REXLOG_WARN("hctp: light: no 'light' line for room {} in {} - the men keep the arena's light there", room, dir);
}

// Each update while they are there: the men and the weapons that came along or lie there.
void AccessLightMen(uint8_t* base) {
  const MenLight* own = RoomMenLight(base);
  if (!own) return;
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i)) LightOne(base, f);
  for (uint32_t i = 0; i < 72; ++i)
    if (const uint32_t w = Rd32(base + 0x82DE0220u + 4 * i)) LightWeapon(base, w, *own);
}

// Back at the ring: everybody takes the arena's set again, as the game does it (sub_82194BF0, sub_821CE2B0: the set of his number, 16 bytes
// before the copy - a weapon's 12 -, copied whole; then the copy's +816, bit 0).
void AccessLightBack(const PPCContext& from, uint8_t* base) {
  const uint32_t bank = Rd32(base + 0x82EC1A84u);
  if (g_access.room < 0 || !bank) return;
  const auto take = [&](uint32_t copy, uint32_t number) {
    PPCContext c = from;
    c.r3.u64 = bank, c.r4.u64 = number;
    sub_8257E6B8(c, base);
    if (!c.r3.u32) return false;
    c.r4.u64 = c.r3.u32, c.r3.u64 = copy;
    sub_82224720(c, base);
    Wr32(base + copy + 816, Rd32(base + copy + 816) | 1);
    return true;
  };
  int men = 0, weapons = 0;
  for (uint32_t i = 0; i < 8; ++i)
    if (const uint32_t f = Rd32(base + kChars + 4 * i), l = f ? MansCopy(base, f) : 0; l) men += take(l, Rd32(base + l - 16));
  for (uint32_t i = 0; i < 72; ++i)
    if (const uint32_t w = Rd32(base + 0x82DE0220u + 4 * i); w && WeaponIsLit(base, w)) weapons += take(w + 1648, Rd32(base + w + 1636));
  REXLOG_INFO("hctp: light: the arena's own again on {} men and {} weapons", men, weapons);
}

bool LightShow(int object) {
  if (LightAid().strength <= 0 || !g_shows.count({HctpRoom(), object})) return false;
  g_show = {HctpRoom(), object, 0};
  UpdateLogNote(fmt::format("light: object {}'s change starts", object));
  return true;
}

void ForgetLight() { g_light_room = -1, g_show = {}, g_shows.clear(); }

void ReadShow(std::istringstream& ls) {
  int room = 0, object = 0;
  ShowKey k;
  ls >> room >> object >> k.at;
  for (float& v : k.v) ls >> v;
  std::vector<ShowKey>& keys = g_shows[{room, object}];
  if (ls && (keys.empty() || k.at > keys.back().at)) keys.push_back(k);
  else REXLOG_WARN("hctp: light: a 'show' line of hctp.txt can't be read (room {}, object {})", room, object);
  if (keys.empty()) g_shows.erase({room, object});
}

void ReadLight(std::istringstream& ls) {
  int room = 0;
  MenLight m;
  ls >> room >> m.ambient[0] >> m.ambient[1] >> m.ambient[2];
  for (int i = 0; i < 3; ++i) {
    for (float& v : m.dir[i]) ls >> v;
    for (float& v : m.colour[i]) ls >> v;
  }
  if (ls) g_men_lights[room] = m;
  else REXLOG_WARN("hctp: light: a 'light' line of hctp.txt can't be read (room {})", room);
}

}  // namespace svr2011::hctp

// The light bank's own update (virtual): nothing but while an HCTP room's light changes.
REX_EXTERN(__imp__sub_8257F460);
REX_HOOK_RAW(sub_8257F460) {
  const uint32_t bank = ctx.r3.u32;
  __imp__sub_8257F460(ctx, base);
  svr2011::BackstageAccessLight(base, bank);  // (first: it keeps what the game has just made as the ring's own)
  svr2011::hctp::RoomLightAgain(base, bank);
  if (svr2011::hctp::HctpRoomActive() && svr2011::hctp::Cur().game) svr2011::sym::LightSetsMade(base, bank);  // (a SYM room: the alarm's red)
}

// A wrestler takes his light set again: HCTP's over it (nothing outside an HCTP room with a 'light' line).
REX_EXTERN(__imp__sub_82194BF0);
REX_HOOK_RAW(sub_82194BF0) {
  const uint32_t f = ctx.r3.u32;
  __imp__sub_82194BF0(ctx, base);
  svr2011::hctp::LightOne(base, f, true);
}

REX_EXTERN(__imp__sub_82376138);
REX_HOOK_RAW(sub_82376138) {
  const uint32_t f = ctx.r3.u32 - 1088;
  __imp__sub_82376138(ctx, base);
  svr2011::hctp::LightOne(base, f, true);
}

// A weapon takes its light set again: the room's over it, if it is one of the match's.
REX_EXTERN(__imp__sub_821CE2B0);
REX_HOOK_RAW(sub_821CE2B0) {
  const uint32_t w = ctx.r3.u32;
  __imp__sub_821CE2B0(ctx, base);
  svr2011::hctp::WeaponLightAgain(base, w);
}
