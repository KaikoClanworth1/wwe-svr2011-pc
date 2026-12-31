// The belt over the ring in a title ladder match, in a title mod's own shape (belt_hang.cpp).
#pragma once

namespace svr2011 {

// At start, after the move packs' merge and the new titles, before the superstar mods' files are mounted.
void InstallHangingBelts();
// The number the game puts in "/STGL/%04d" for this title's belt (0-13 the game's, 32 up a new title's): a file of
// ours, or -1 when the title has none (the game's own then).
int HangingBeltFile(int title);

}  // namespace svr2011
