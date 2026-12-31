// WWE SmackDown vs. Raw 2011 - see weapon_grips.h.

#include "weapon_grips.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>

#include "generated/default/svr2011_init.h"

#include "../modmaker/svrfmt/pac.h"
#include "online_mods.h"
#include "weapon_grip_bank.h"

namespace svr2011 {
namespace {

using svrfmt::Bytes;

// The bank as made from the game's own m.pac (FNV-1a): another one would play other motions than the other games
// online, so then the steel chair's stay.
constexpr uint64_t kBankHash = 0xC1419A26517DC88Eull;

Bytes g_bank;           // (the host's copy: the look-ups go over it)
uint32_t g_guest = 0;   // the game's

Bytes Make(const std::filesystem::path& pac) {
  std::ifstream in(pac, std::ios::binary);
  Bytes head(0x4000);
  std::vector<svrfmt::EpacRow> rows;
  if (!in.read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size())) || !svrfmt::EpacTable(head, 0, rows)) {
    REXLOG_WARN("[svr2011] weapon grips: pac\\m.pac can't be read - the steel chair's motions stay");
    return {};
  }
  std::map<int, Bytes> banks;
  for (const auto& r : rows) {
    if (r.group.rfind("MOT", 0) != 0 || r.name.rfind("WE00", 0) != 0) continue;
    Bytes blob(r.size);
    in.seekg(std::streamoff(r.offset));
    std::vector<svrfmt::PachEntry> kids;
    if (!in.read(reinterpret_cast<char*>(blob.data()), std::streamsize(blob.size())) ||
        !svrfmt::PachRead(svrfmt::Unpack(blob), kids))
      break;
    for (const auto& k : kids)
      if (k.id == kGripChair || k.id == kGripExtinguisher || k.id == kGripKendo || k.id == kGripDumbbell || k.id == kGripSmall)
        banks[int(k.id)] = svrfmt::Unpack(k.data);
    break;
  }
  Bytes out;
  std::string why = "no MOT/WE00";
  if (banks.empty() || !BuildGripBank(banks, out, &why)) {
    REXLOG_WARN("[svr2011] weapon grips: not made ({}) - the steel chair's motions stay", why);
    return {};
  }
  uint64_t h = 0xCBF29CE484222325ull;
  for (uint8_t b : out) h = (h ^ b) * 0x100000001B3ull;
  if (h != kBankHash) {
    REXLOG_WARN("[svr2011] weapon grips: this m.pac's weapon motions aren't the game's own ({:016X}) - the steel chair's "
                "motions stay", h);
    return {};
  }
  return out;
}

// (online: only when every player's game has the same bank - online_mods.h; else the steel chair's on all of them)
bool Ready() { return g_guest && OnlineWeaponGripsAllowed(); }

bool Known(uint32_t x) {
  return x == kGripBat || x == kGripExtinguisher || x == kGripTire || x == kGripDumbbell;
}

int IndexOf(uint32_t key) {
  const uint8_t* rows = g_bank.data() + 0x114;
  uint32_t lo = 0, hi = svrfmt::Be32(g_bank.data() + 0x110);
  while (lo < hi) {
    const uint32_t mid = (lo + hi) / 2, k = svrfmt::Be32(rows + mid * 16);
    if (k == key) return int(mid);
    if (k < key) lo = mid + 1;
    else hi = mid;
  }
  return -1;
}

}  // namespace

void PrepareWeaponGrips(rex::memory::Memory* memory) {
  if (g_guest || std::getenv("SVR2011_TEST_WEAPON_GRIPS_OFF")) return;  // (test aid: the steel chair's, as before)
  const auto start = std::chrono::steady_clock::now();
  // (the disc's file, never the move packs' copy in PacOverlay)
  Bytes b = Make(rex::filesystem::GetExecutableFolder() / "pac" / "m.pac");
  if (b.empty()) return;
  const uint32_t at = memory->SystemHeapAlloc(uint32_t(b.size()), 0x40);
  if (!at) {
    REXLOG_WARN("[svr2011] weapon grips: no room for the bank - the steel chair's motions stay");
    return;
  }
  std::memcpy(memory->virtual_membase() + at + REX_PHYS_HOST_OFFSET(at), b.data(), b.size());
  g_bank = std::move(b), g_guest = at;
  REXLOG_INFO("[svr2011] weapon grips: motions for the bat, dumbbell, fire extinguisher and tire: {} KB at {:08X} (system "
              "heap), made in {} ms", g_bank.size() / 1024, at,
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
}

uint64_t WeaponGripsCheck() { return g_guest ? kBankHash : 0; }

bool WeaponGripType(uint32_t x) { return Known(x) && Ready(); }

uint32_t FindWeaponGrip(uint32_t id, uint32_t x, uint32_t y, uint32_t* index) {
  if (!WeaponGripType(x)) return 0;
  const int i = IndexOf((id & 0xFFFF) << 16 | (x & 0xFF) << 8 | (y & 0xFF));
  if (i < 0) return 0;
  *index = uint32_t(i);
  return g_guest + 272;
}

uint32_t WeaponGripSource(uint32_t id, uint32_t x) {
  if (id < 14000 || id >= 16000 || !WeaponGripType(x)) return x;
  switch (x) {
    case kGripTire: return kGripChair;
    case kGripBat: return kGripKendo;
    case kGripExtinguisher:  // (what its own set doesn't have)
      switch (id) {
        case 15011: case 15015: case 15085: case 15111: case 15121: case 15180: case 15190: case 15471: case 15481:
        case 15905: case 15925: case 15926: case 15927: case 15928: case 15929: case 15930:
          return kGripKendo;
        default: return kGripExtinguisher;
      }
    default:  // (the dumbbell: 63's set has no two-person swing, no pull from under the ring and no throws)
      if (id == 15010) return x;  // (lying: not of the bank's)
      return id == 15121 || id == 15481 || id >= 15900 ? kGripKendo : kGripSmall;
  }
}

}  // namespace svr2011
