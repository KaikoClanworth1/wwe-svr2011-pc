// WWE SmackDown vs. Raw 2011 - SmackDown! Here Comes the Pain rooms: how a man stands, walks and runs with one of the rooms' own weapons.
// 2011 plays its armed walk (act 20400, an object of its own: sub_82296FA8 -> sub_82295FC0) from motions 20400-20408, one family by the weapon's type; a weapon that
// is carried in another way hung off his hand. The converter's armed_walk.ymb in the world's folder has HCTP's stand, walks and run under
// numbers no bank of the game's has, 20410-20417 by type and 20418-20426 for SYM's nine foam hands, with the x's the game asks for (10 the stand, 11-17 the ways, 40 / 41 turning, 100 the run). The walk's six
// layers take YMBs banks only (sub_8239F860), so that is what the file is. It isn't put into the game's bank list, whose places are the
// game's: the search (superstar_mods.cpp, sub_823941F8) asks here for these numbers. No file, or a type it lacks: 2011's walk.
#include "hctp.h"

#include "../weapon_mods.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

REX_EXTERN(sub_8269DFB0);  // (the component with a tag, from a man's +1120)
REX_EXTERN(sub_823B6C70);  // (a limb's size: r3 the limbs' component, r4 1 as made / 2 his own size, r5 0 / 1 the hands; eased in by the game)

namespace svr2011::hctp {
namespace {

constexpr uint32_t kDir = 276;
std::map<std::string, uint32_t> g_banks;  // (a file's bytes -> its block; kept for good: a man's layers may point into one after the match)
struct Bank {
  const char *file, *instead;  // (what is seen without it)
  uint32_t first, last;        // its motions' numbers
  uint32_t now = 0, old = 0;   // the current world's block (0: none); the last one there was (the room is over and a man still stands in it)
};
Bank g_walk{"armed_walk.ymb", "the game's own walk with a weapon", 20410, 20426};
constexpr uint32_t kFoam = 20417, kFirstHand = 20418, kLastHand = 20426;  // (all foam hands together; the nine by HandOf)
Bank g_stances{"stances.ymb", "the game's own stand", 1700, 1859};

// A man's stance in the rooms (StancesUpdate): his 'eMad' component and the stance's number in stances.ymb, 0 the game's own stand.
struct Stance {
  uint32_t man = 0, body = 0, id = 0;
};
Stance g_stance[6];
bool g_any_stance = false;
// The stances are asked for under numbers of ours, and only from inside the hook below: 1700 is a motion of the ring's as well.
constexpr uint32_t kStanceAsk = 26000;
thread_local bool t_stance = false;

// The hands on a weapon held in both: where the animation was made for them, however tall the man is - HCTP's key 64 (40 00 01 01 02 02) on
// the TV's and the box's stand and turns and on all of the chair's. The walk's bank can't carry keys, so they are set as the stand comes and
// put back as it goes.
struct Hands {
  uint32_t man = 0, limbs = 0, was[2] = {};
  float eased[2] = {};  // (how far the game is with ours: starting over = the next motion has set its own)
  bool on = false;
};
Hands g_hands[6];

bool HandsAsMade(uint32_t id, uint32_t x) { return id == 20411 || (id == 20410 && (x == 10 || x == 40 || x == 41)); }

uint32_t Component(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t tag) {
  const auto saved = ctx;
  ctx.r3.u64 = man + 1120, ctx.r4.u64 = tag;
  sub_8269DFB0(ctx, base);
  const uint32_t at = ctx.r3.u32;
  ctx = saved;
  return at ? Rd32(base + at + 24) : 0;
}

void SetHand(PPCContext& ctx, uint8_t* base, uint32_t limbs, uint32_t hand, uint32_t size) {
  const auto saved = ctx;
  ctx.r3.u64 = limbs, ctx.r4.u64 = size, ctx.r5.u64 = hand;
  sub_823B6C70(ctx, base);
  ctx = saved;
}

uint32_t Little(const std::string& d, size_t at) {
  const auto* p = reinterpret_cast<const uint8_t*>(d.data()) + at;
  return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

// Whole, in order, every motion inside it: the game reads it with no checks of its own. -> what is wrong with it, or nullptr
const char* Wrong(const std::string& d, const Bank& b) {
  if (d.size() < kDir || d.compare(0, 4, "YMBs")) return "is no YMBs bank";
  const uint32_t n = Little(d, 272);
  if (!n || n > 1000 || d.size() < kDir + 36u * n + 4) return "has a broken table";
  const size_t data = kDir + 16u * n, size = d.size() - data;
  for (uint32_t i = 0; i < n; ++i) {
    const size_t e = kDir + 16u * i;
    const uint32_t key = Little(d, e), at = Little(d, e + 4), next = i + 1 < n ? Little(d, e + 20) : uint32_t(size);
    if (i && key <= Little(d, e - 16)) return "isn't in order";
    if (at < 4 + 20u * n || at > next || next > size) return "has a motion outside it";
    const uint32_t id = key >> 16;
    if (i + 1 == n ? id != 0x7FFF : id < b.first || id > b.last || at == next || Little(d, e + 8) < 2) return "has a motion that doesn't belong there";
  }
  return nullptr;
}

uint32_t FamilyOf(uint32_t type) {
  switch (type) {
    case 15: return 20410;
    case 3: return 20411;
    case 33: return 20412;
    case 2: return 20413;
    case 5: return 20414;
    case 37: return 20415;
    case 16: return 20416;
    case 63: return kFoam;  // (SYM's foam hands, snowball)
  }
  return 0;
}

// SYM's foam hands: each has a stand of its own, a gesture that goes round and round while he stands with it (SYM's act 15020 by the
// hand). The file has only x 10 of these numbers; the ways and the run are kFoam's (ArmedWalkFind). 0: no such hand.
uint32_t HandOf(uint32_t weapon) {
  static constexpr const char* kFolders[] = {"sym_hand66", "sym_hand67", "sym_hand68", "sym_hand97", "sym_hand98", "sym_hand99", "sym_hand161", "sym_hand160", "sym_hand159"};
  for (uint32_t i = 0; i < 9; ++i)
    if (svr2011::RoomsWeaponIs(weapon, kFolders[i])) return kFirstHand + i;
  return 0;
}

void Load(uint8_t* base, const std::string& dir, Bank& b) {
  std::ifstream in(std::filesystem::path(dir) / b.file, std::ios::binary);
  if (!in) return;
  const std::string d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (const char* wrong = Wrong(d, b)) {
    REXLOG_WARN("hctp: {} {}: {}", b.file, wrong, b.instead);
    return;
  }
  uint32_t& at = g_banks[d];
  if (!at) {
    if (!(at = HctpGuestBlock(uint32_t(d.size())))) {
      REXLOG_WARN("hctp: no memory for {}: {}", b.file, b.instead);
      return;
    }
    std::copy(d.begin(), d.end(), reinterpret_cast<char*>(base + at));
    // (as sub_823948C8 turns a bank just read: its first two words, the count and the directory; the rest stays as on the disc)
    const uint32_t n = Little(d, 272);
    for (uint32_t o : {0u, 4u, 272u}) Wr32(base + at + o, Little(d, o));
    for (uint32_t o = kDir; o < kDir + 16 * n; o += 4) Wr32(base + at + o, Little(d, o));
  }
  b.now = b.old = at;
  REXLOG_INFO("hctp: {}: {} motions, {} bytes at {:08X}", b.file, Little(d, 272) - 1, d.size(), at);
}

uint32_t Find(const uint8_t* base, const Bank& b, uint32_t id, uint32_t x, uint32_t y, uint32_t* index) {
  if (!b.old || id < b.first || id > b.last) return 0;
  const uint32_t key = id << 16 | (x & 0xFF) << 8 | (y & 0xFF), n = Rd32(base + b.old + 272);
  uint32_t lo = 0, hi = n;
  while (lo < hi) {
    const uint32_t mid = (lo + hi) / 2;
    if (Rd32(base + b.old + kDir + 16 * mid) < key) lo = mid + 1;
    else hi = mid;
  }
  if (lo == n || Rd32(base + b.old + kDir + 16 * lo) != key) return 0;
  if (index) *index = lo;
  return b.old + 272;
}

// HCTP's stand (JumpFight): his own stance, 1700 without one; the tired one (1705) as soon as a part of him is under a fifth, but thirteen
// stances never change (hctp-rules, rows ALL-82 and ALL-83).
uint32_t StanceNow(const uint8_t* base, uint32_t man) {
  const uint32_t record = Rd32(base + man + 2588), hp = Rd32(base + man + 2572);
  if (!record) return 0;
  uint32_t own = uint32_t(base[record + 556]) << 8 | base[record + 557];  // (slot 0 of his moves, as sub_8218E600 reads it)
  if (!own) own = 1700;
  switch (own) {
    case 1735: case 1737: case 1738: case 1740: case 1743: case 1744: case 1765: case 1766: case 1767: case 1768: case 1771: case 1773: case 1789: break;
    default:
      if (!hp) break;
      const HitParts left = PartsLeft(base, hp);
      for (uint32_t k = 0; k < 4; ++k)
        if (5 * left.left[k] < int(int16_t(uint16_t(base[hp + 64 + 2 * k]) << 8 | base[hp + 65 + 2 * k]))) own = 1705;
  }
  if (Find(base, g_stances, own, 10, 0, nullptr)) return own;
  return Find(base, g_stances, 1700, 10, 0, nullptr) ? 1700 : 0;  // (one the file lacks)
}

}  // namespace

void ArmedWalkLoad(uint8_t* base, const std::string& dir) {
  ArmedWalkForget();
  Load(base, dir, g_walk);
  if (Cur().game) return;  // (HCTP's rooms only)
  Load(base, dir, g_stances);
  std::error_code ec;
  if (!g_stances.now && !std::filesystem::exists(std::filesystem::path(dir) / g_stances.file, ec)) REXLOG_INFO("hctp: no {}: {}", g_stances.file, g_stances.instead);
}

void ArmedWalkForget() {
  g_walk.now = g_stances.now = 0;
  g_any_stance = false;
  for (Hands& h : g_hands) h = {};
  for (Stance& s : g_stance) s = {};
}  // (men in them may go on with the last ones': Find)

void ArmedWalkSleep(PPCContext& ctx, uint8_t* base) {
  for (uint32_t i = 0; i < std::size(g_hands); ++i) {
    Hands& h = g_hands[i];
    if (h.on && h.man && h.man == Rd32(base + kChars + 4 * i))
      for (uint32_t k = 0; k < 2; ++k)
        if (Rd32(base + h.limbs + 664 + 4 * k) == 1) SetHand(ctx, base, h.limbs, k, h.was[k]);
    h = {};
  }
  g_any_stance = false;
  for (Stance& s : g_stance) s = {};
}

uint32_t ArmedWalkFind(uint8_t* base, uint32_t id, uint32_t x, uint32_t y, uint32_t* index) {
  if (id >= kStanceAsk) return t_stance ? Find(base, g_stances, id - kStanceAsk, x, y, index) : 0;
  const uint32_t at = Find(base, g_walk, id, x, y, index);
  if (at || id < kFirstHand || id > kLastHand || x == 10) return at;
  return x == 40 || x == 41 ? Find(base, g_walk, id, 10, y, index) : Find(base, g_walk, kFoam, x, y, index);  // (turning on the spot he goes on with it)
}

// A foam hand's gesture has sounds of its own (actse lines under its motion's number, by its frames). Where it is comes from the game's clock
// for the clip: the first layer's +584, in updates; it goes round after 2 x frames - 2 of them, its last frame being its first [C sub_823A1600].
void ArmedWalkSounds(PPCContext& ctx, uint8_t* base) {
  if (!g_walk.now) return;
  static struct { uint32_t man, id; float upto; } heard[6];
  static const AtMatchStart fresh([] { for (auto& h : heard) h = {}; });
  for (uint32_t i = 0; i < 6; ++i) {
    auto& h = heard[i];
    const uint32_t man = RoomChar(base, i), hips = man ? Rd32(base + man + 304) : 0;
    uint32_t id = 0, body = 0;
    if (hips && Rd32(base + man + 212) == 20400 && (body = Component(ctx, base, man, 0x654D6164)) && base[body + 3848] == 10)  // ('eMad')
      id = uint32_t(base[body + 3846]) << 8 | base[body + 3847];
    if (id < kFirstHand || id > kLastHand) {
      h = {};
      continue;
    }
    const float to = RdF(base + body + 3248 + 584) / 2.0f;
    if (h.man != man || h.id != id || to < h.upto) h = {man, id, -1.0f};  // (a new start, or round again)
    if (to <= h.upto) continue;
    ActSounds(base, id, h.upto, to, RdF(base + hips), RdF(base + hips + 4), RdF(base + hips + 8));
    h.upto = to;
  }
}

// Three of the gestures carry the man along, one turns him as well (SYM's SetFront at the end of a round). Their clips stay on the spot and the way
// is the room's 'stand_way' line: he is moved along it by the clip's own clock, so the two together are SYM's picture, and walls hold him as
// they do a walk (Fighters, after this). Axes of the clip: toes to -z, his left at +x, turned as he faces. He leaves before the round is over: the
// way made stays, but SYM turns his place only at its end, so the turn is given back, over a few updates [ours].
void HandWays(PPCContext& ctx, uint8_t* base) {
  struct Go { uint32_t man, id; float at, turned, back; int left; };
  static Go go[6];
  static const AtMatchStart fresh([] { for (Go& g : go) g = {}; });
  constexpr float kRad = 3.14159265f / 180.0f;
  constexpr int kBack = 10;
  const auto turn = [&](uint32_t man, float degrees) {
    float yaw = RdF(base + man + 276) + degrees * kRad;
    if (yaw > 3.14159265f) yaw -= 6.2831853f;
    if (yaw < -3.14159265f) yaw += 6.2831853f;
    WrF(base + man + 276, yaw);
  };
  for (uint32_t i = 0; i < 6; ++i) {
    Go& g = go[i];
    const uint32_t man = RoomChar(base, i);
    if (man != g.man) g = {}, g.man = man;
    if (!man || !g_walk.now) continue;
    uint32_t id = 0, body = 0;
    if (Rd32(base + man + 212) == 20400 && (body = Component(ctx, base, man, 0x654D6164)) && base[body + 3848] == 10)  // ('eMad')
      id = uint32_t(base[body + 3846]) << 8 | base[body + 3847];
    const std::vector<std::array<float, 4>>* way = nullptr;
    const uint32_t held = Rd32(base + man + 1828), weapon = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
    if (id >= kFirstHand && id <= kLastHand && weapon)
      if (const auto it = Cur().stand_ways.find(int(Rd32(base + weapon + 80))); it != Cur().stand_ways.end()) way = &it->second;
    uint32_t index = 0;
    if (way && (!Find(base, g_walk, id, 10, 0, &index) || float(Rd32(base + g_walk.old + kDir + 16 * index + 8)) != way->back()[0] + 1.0f)) {
      static uint32_t told = 0;
      if (told != id) REXLOG_WARN("hctp: stand_way of motion {} ends at frame {}, the motion has another length: he stays where he is", id, way->back()[0]);
      told = id;
      way = nullptr;
    }
    const float at = way ? std::clamp(RdF(base + body + 3248 + 584) / 2.0f, 0.0f, way->back()[0]) : 0.0f;
    const bool round = way && g.id == id && at < g.at && g.at > way->back()[0] - 4.0f;  // (over the end, not a new start)
    if (g.id && (!way || g.id != id || (at < g.at && !round))) {
      if (g.turned != 0.0f) g.back = -g.turned / kBack, g.left = kBack;
      UpdateLogNote(fmt::format("stand way: fighter {} leaves motion {} at frame {:.1f}, {:.1f} degrees to give back", i, g.id, g.at, g.turned));
      g.id = 0, g.at = g.turned = 0.0f;
    }
    if (g.left > 0) {
      if (Rd32(base + man + 96)) g.left = 0;  // (in a hold his facing is the hold's)
      else --g.left, turn(man, g.back);
    }
    if (!way) continue;
    if (!g.id) g.id = id, g.at = g.turned = 0.0f, UpdateLogNote(fmt::format("stand way: fighter {} starts motion {} at frame {:.1f}", i, id, at));
    const auto where = [&](float t) {
      size_t k = 1;
      while (k + 1 < way->size() && (*way)[k][0] < t) ++k;
      const auto &a = (*way)[k - 1], &b = (*way)[k];
      const float s = (t - a[0]) / (b[0] - a[0]);
      return std::array<float, 3>{a[1] + s * (b[1] - a[1]), a[2] + s * (b[2] - a[2]), a[3] + s * (b[3] - a[3])};
    };
    const auto step = [&](float from, float to) {
      const auto a = where(from), b = where(to);
      const float h = RdF(base + man + 276) - g.turned * kRad;  // (how he faced as the round began, whatever else has turned him since)
      const float dx = b[0] - a[0], dz = b[1] - a[1], c = same::cos(h), s = same::sin(h);
      if (dx != 0.0f || dz != 0.0f) MoveWhole(base, man, c * dx + s * dz, c * dz - s * dx);
      if (b[2] != a[2]) turn(man, b[2] - a[2]);
      g.turned = b[2], g.at = to;
    };
    if (round) step(g.at, way->back()[0]), g.at = g.turned = 0.0f;
    if (at > g.at) step(g.at, at);
  }
}

// Once an update: how each man stands. It changes only while he does something else, as in HCTP, which picks it as he comes back to his stance.
void StancesUpdate(PPCContext& ctx, uint8_t* base) {
  g_any_stance = false;
  if (!g_stances.now || !OwnMeter(base) || Cur().game) return;  // (HCTP's rooms, normal moves off)
  for (uint32_t i = 0; i < 6; ++i) {
    Stance& s = g_stance[i];
    const uint32_t man = RoomChar(base, i);
    if (!man) {
      s = {};
      continue;
    }
    const uint32_t body = Component(ctx, base, man, 0x654D6164);  // ('eMad')
    const bool stands = man == s.man && body == s.body && body && Rd32(base + man + 212) == 20500 && base[body + 3848] == 10;
    if (!stands) {
      const uint32_t id = body ? StanceNow(base, man) : 0;
      if (id != s.id || man != s.man) UpdateLogNote(fmt::format("stance: fighter {} stands in {}", i, id));
      s = {man, body, id};
    }
    g_any_stance |= s.id != 0;
  }
}

// How he goes with the weapon now: the walk's x (10 the stand, 100 the run), -1 not in it.
int ArmedWalkWay(PPCContext& ctx, uint8_t* base, uint32_t man) {
  if (Rd32(base + man + 212) != 20400) return -1;
  const uint32_t body = Component(ctx, base, man, 0x654D6164);  // ('eMad')
  return body ? base[body + 3848] : -1;
}

void ArmedWalkHands(PPCContext& ctx, uint8_t* base) {
  if (!g_walk.now) return;
  for (uint32_t i = 0; i < 6; ++i) {
    Hands& h = g_hands[i];
    const uint32_t man = RoomChar(base, i);
    if (man != h.man) h = {}, h.man = man;
    if (!man) continue;
    bool want = false;
    if (Rd32(base + man + 212) == 20400)
      if (const uint32_t body = Component(ctx, base, man, 0x654D6164))  // ('eMad')
        want = HandsAsMade(uint32_t(base[body + 3846]) << 8 | base[body + 3847], base[body + 3848]);
    if (want && !h.on) {
      if (!(h.limbs = Component(ctx, base, man, 0x494B5445))) continue;  // ('IKTE')
      for (uint32_t k = 0; k < 2; ++k) {
        h.was[k] = Rd32(base + h.limbs + 664 + 4 * k);
        SetHand(ctx, base, h.limbs, k, 1);
        h.eased[k] = RdF(base + h.limbs + 272 + 4 * k);
      }
      h.on = true;
      UpdateLogNote(fmt::format("armed walk: fighter {} hands as made (before: {} {})", i, h.was[0], h.was[1]));
    } else if (h.on) {
      int back = 0;
      for (uint32_t k = 0; k < 2; ++k) {
        // (it counts up from 0 to the length beside it; there the game makes both 5, so 12 of 12 falls to 5 of 5 without a new start)
        const float eased = RdF(base + h.limbs + 272 + 4 * k);
        const bool done = eased == RdF(base + h.limbs + 288 + 4 * k);
        const bool ours = Rd32(base + h.limbs + 664 + 4 * k) == 1 && (done || eased >= h.eased[k]);
        h.eased[k] = eased;
        if (!want && ours) SetHand(ctx, base, h.limbs, k, h.was[k]), ++back;
      }
      if (!want) h.on = false, UpdateLogNote(fmt::format("armed walk: fighter {} hands given back ({} of 2, the rest set by the next motion)", i, back));
    }
  }
}

}  // namespace svr2011::hctp

// The armed walk's object is made (r3 the object, r4 the man): +148 the motion's number, and in each of the six layers of his 'eMad' component (+244). His act stays 20400,
// which is what the rest of the game goes by. Outside the HCTP rooms, and for a weapon that isn't the rooms' own: as the game made it.
REX_EXTERN(__imp__sub_82295FC0);
REX_HOOK_RAW(sub_82295FC0) {
  using namespace svr2011::hctp;
  const uint32_t walk = ctx.r3.u32, man = ctx.r4.u32;
  __imp__sub_82295FC0(ctx, base);
  if (!g_walk.now || !walk || !man || !RoomMan(base, man)) return;
  const uint32_t held = Rd32(base + man + 1828), weapon = held < 72 ? Rd32(base + 0x82DE0220 + 4 * held) : 0;
  if (!weapon || !svr2011::RoomsOwnWeapon(Rd32(base + weapon + 80))) return;
  const uint32_t type = Rd32(base + weapon + 1156), hand = type == 63 ? HandOf(Rd32(base + weapon + 80)) : 0;
  const uint32_t id = hand && ArmedWalkFind(base, hand, 10, 0, nullptr) ? hand : FamilyOf(type), was = Rd32(base + walk + 148), body = Rd32(base + walk + 244);
  if (!id || !body || !ArmedWalkFind(base, id, 10, 0, nullptr) || !ArmedWalkFind(base, id, 11, 0, nullptr)) return;
  Wr32(base + walk + 148, id);
  for (uint32_t k = 0; k < 6; ++k) {
    uint8_t* at = base + body + 3846 + 832 * k;
    if ((uint32_t(at[0]) << 8 | at[1]) == was) at[0] = uint8_t(id >> 8), at[1] = uint8_t(id);
  }
  UpdateLogNote(fmt::format("armed walk: fighter {} weapon {} type {}: motions {} for {}", Slot(base, man), Rd32(base + weapon + 80), type, id, was));
}

// A layer of a man's body fetches its clip (r3 the layer, +598 the motion's number, +600 x, +601 y; r4 the same as one key: it keeps the last
// eight by it). The stand of the walk without a weapon (20500-20503, x 10) is his stance in the HCTP rooms: its number for this one
// question, in the key as well, so another stance is another clip. The layer keeps 20500, which the rest of the game goes by.
REX_EXTERN(__imp__sub_8239F860);
REX_HOOK_RAW(sub_8239F860) {
  using namespace svr2011::hctp;
  if (!g_any_stance) return __imp__sub_8239F860(ctx, base);
  const uint32_t layer = ctx.r3.u32, key = ctx.r4.u32, id = key >> 16;
  if (id < 20500 || id > 20503 || (key & 0xFFFF) != 0x0A00) return __imp__sub_8239F860(ctx, base);
  uint32_t stance = 0;
  for (const Stance& s : g_stance)
    if (s.id && layer >= s.body + 3248 && layer < s.body + 3248 + 6 * 832 && (layer - s.body - 3248) % 832 == 0) stance = s.id;
  uint8_t* at = base + layer + 598;
  if (!stance || (uint32_t(at[0]) << 8 | at[1]) != id) return __imp__sub_8239F860(ctx, base);
  const uint32_t ask = kStanceAsk + stance;
  at[0] = uint8_t(ask >> 8), at[1] = uint8_t(ask);
  ctx.r4.u64 = ask << 16 | (key & 0xFFFF);
  t_stance = true;
  __imp__sub_8239F860(ctx, base);
  t_stance = false;
  at[0] = uint8_t(id >> 8), at[1] = uint8_t(id);
}
