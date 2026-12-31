// WWE SmackDown vs. Raw 2011 - a backstage row's value for online play: equal values are rooms in which a match runs alike
// (hctp/match_value.h has the recipe). No game parts in here.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace svr2011 {

enum class RoomFiles {
  kChecking,  // not worked out yet: ask again
  kReady,     // its files are the ones its package was made with
  kChanged,   // a file is missing, broken or not the one match.txt was made from: the rooms' file has to be installed again
  kOld,       // a package without match.txt: made before the rooms could be played online
};

struct RoomValue {
  RoomFiles files = RoomFiles::kChecking;
  std::string value;               // (32 hex digits, worked out from the files themselves, never read from match.txt; kReady only)
  std::string content, disc, own;  // (why two values may differ: the converter's content step, the PS2 disc's stamp, 2011's)
};

// row: one of BackstageRowDirs. The first call starts the reckoning of all rows on a thread of its own, once in a run; never waits.
RoomValue BackstageRoomValue(const std::filesystem::path& mods, const std::filesystem::path& row);

// What the match in a room stands at after the last update, for the step check: the men, the room and its doors, its objects and vehicles,
// the weapons, the random numbers - each its own sum, so the one that differs says where. false: no such room is being played.
bool BackstageSums(const uint8_t* base, std::array<uint32_t, 5>* sums);
// Online, just before the men turn a step's pad words: in a backstage mod's room the way the stick is turned by, the same on every machine (hctp/camera.cpp).
void BackstageStickAtStep(uint8_t* base);

}  // namespace svr2011
