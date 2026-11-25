// The game's file loader cache, and the m.pac motion banks that must fit in it (report 74b75f).
//
// One limit for the game (move_packs.cpp's merge log), the Mod Maker (mod_check.cpp's installed set) and the
// porter (tools/moves_port.py FILE_CACHE_BYTES / PER_WRESTLER_BANKS - Python, the same numbers: change both).
#pragma once

#include <cstdint>
#include <string_view>

namespace svrfmt {

// The loader's cache: heap 16, 20 MB (model_mem.cpp "The file loader's cache"). A file bigger than it is
// given the fallback memory instead.
constexpr uint64_t kFileCacheBytes = 20ull << 20;

// The banks read whole into that cache once for EVERY wrestler in a match (the 74b75f trace: 24 loads each in
// an 8-person Rumble). Past kFileCacheBytes each wrestler's copy takes fallback memory and keeps it, so a match
// with many wrestlers ran out (a Royal Rumble ended after the 3rd entrant: RR00-02 at 20.8 / 22.1 / 21.6 MB).
// Other big banks (MOT/BM00 is 22.9 MB stock) are not read through the cache.
constexpr std::string_view kPerWrestlerBanks[] = {"MOT/RR00", "MOT/RR01", "MOT/RR02", "MOT/RR03", "MOT/RB00"};

// type_name: "MOT/RR01" - or as a pac's table pads it, "MOT /RR01" (the spaces are skipped).
inline bool PerWrestlerBank(std::string_view type_name) {
  char s[16];
  size_t n = 0;
  for (char c : type_name)
    if (c != ' ' && n < sizeof(s)) s[n++] = c;
  for (std::string_view b : kPerWrestlerBanks)
    if (b == std::string_view(s, n)) return true;
  return false;
}

// What a pack.txt motion line adds to its bank: the motion data plus a 16-byte directory entry.
constexpr uint64_t kBankEntryBytes = 16;

}  // namespace svrfmt
