// The entrance stage of an arena file (12 Dec, the floating entrances): the game walks an arena's entrance stage at
// one of two heights - raised (the 2011 arenas: 18.1 up from z 243, the ramp rising from z 97) or flat at the floor
// (the Royal Rumble arenas 9 and 22) - by its arena number (misc.pac STG +31, sub_82185258). For a custom arena the
// game (src/arena_mods.cpp) and the Mod Maker read it from the file: its stage collision (996).
#pragma once
#include "pac.h"

namespace svrfmt {

// From the stage collision (stage entry 996, HMD: 96-byte records - a 4x4 frame, then the triangle's outline in its
// own plane): 1 raised when a floor triangle (flat, y under -10, y down) lies along the aisle (|x| < 40, z 200-320),
// 0 flat when none does, -1 when the file has no 996 (the base arena's then). `floors`: the raised pieces found.
int StageRaisedFromCollision(const Epac& e, int* floors = nullptr);

}  // namespace svrfmt
