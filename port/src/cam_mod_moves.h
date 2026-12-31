// CREATE A MOVE-SET: the move packs' own moves as a "MOD:" group, and a moveset naming a move whose pack
// is gone (cam_mod_moves.cpp, docs/CAM_MOD_MOVES.md).
#pragma once

namespace rex::memory {
class Memory;
}

#include <cstdint>

namespace svr2011 {
void InstallCamModMoves(rex::memory::Memory* memory);
// Whether the match's motion banks (*0x82E3CC40 / *0x82E3C108) have motion `id` at any x / y; no bank lists (a menu):
// true. The missing-motion guard (match_types.cpp) and the moves' fallback ask.
bool MotionInMatchBanks(uint8_t* base, uint16_t id);
// After a save loads (superstar_mods.cpp's sub_8257A218 hook): a move-set slot naming a created finisher whose
// record is empty or past the 130 records gets its category's default move (report 35cad9) - the Created
// Superstars' move-sets in the save and every roster profile (stock, mods, big-roster ids). Returns the slots healed.
int HealCreatedFinishers(uint8_t* base);
// CREATE A MOVE-SET's motion block: the game's 43 MB (sub_82389350), grown for the packs' menu motions
// (CamMotionGrowth). CamBlockShrunk: the allocation (superstar_mods.cpp) had room for the game's size only.
constexpr uint32_t kCamBlockBytes = 0x2B00000;
void CamBlockShrunk(uint32_t bytes);
}
