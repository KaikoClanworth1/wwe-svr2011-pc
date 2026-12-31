// How big a custom arena is, and whether this device can hold it (arena-no-limit, 30 Dec). The Mod Maker and the
// converters make an arena of any size since 2.3.0 (they warn above svrfmt/arena.h's kMaxArena...New); the game measures it
// before a match gets it: one this device has no room for isn't put in place, the game's own arena is played with a notice
// (arena_mods.cpp PointAt), and online a player's lobby hears it (online_mods.cpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace svr2011 {

struct ArenaSize {
  bool read = false;  // (false: no arena file this can read - left to the game, as before)
  size_t points = 0, corners = 0, pieces = 0;
  uint64_t longest = 0;  // corners of the longest strip over svrfmt::kMaxMeshCorners (0: none is)
  uint64_t file = 0;
  uint64_t models = 0, pictures = 0;  // unpacked bytes
  float reach = 0;                    // the farthest point from the ring's middle (the game's own: about 1,500)
};

// The arena file's size (a full path): measured once per file, then kept. From any thread.
ArenaSize MeasureArena(const std::string& path);
// These files measured ahead on a thread of their own, so that a tile of the arena select never waits for it.
void MeasureArenasAhead(std::vector<std::string> paths);
// Too big for this device: why, for the player ("458,150 points, this device takes up to 350,000"); "" when it fits.
std::string ArenaTooBig(const std::string& path);
// More pieces than every device plays (svrfmt/arena.h kMaxArenaMeshesNew).
bool ArenaManyPieces(const std::string& path);

}  // namespace svr2011
