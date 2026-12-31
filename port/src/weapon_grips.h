// WWE SmackDown vs. Raw 2011 - weapons that sit in the hand though the match has no motions of their type.
//
// A weapon is held, picked up, swung and dropped by the motions of its type (the x of a motion key). A match loads only
// some types, and the baseball bat's (21) and the tire's (41) are in no bank at all: the dumbbell (58), the fire
// extinguisher (37, in Extreme Rules) and those two played the steel chair's, held where a chair is - beside the hand.
// So did every weapon mod made like one of them. Here is one more bank with a set for each, made at start from the
// player's own m.pac (weapon_grip_bank.cpp) and asked only when the match's banks have nothing. No setting and no file.
// Online every game has to choose the same: the lobby agrees on it as on the move packs (online_mods.cpp).
#pragma once

#include <cstdint>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// At start: makes the bank.
void PrepareWeaponGrips(rex::memory::Memory* memory);
// Its check number (the same on every game that has it), 0 without one.
uint64_t WeaponGripsCheck();

// Has the bank a set for type `x`? (cheap; false for every type when there is no bank)
bool WeaponGripType(uint32_t x);
// The motion (id, x, y) in it: the bank's +272 as the game's search returns it (sub_823941F8), and *index; else 0.
uint32_t FindWeaponGrip(uint32_t id, uint32_t x, uint32_t y, uint32_t* index);

// The type whose motion type `x` plays for `id` (hit data and sounds go by type too): x itself when it's its own or
// the bank isn't there.
uint32_t WeaponGripSource(uint32_t id, uint32_t x);

}  // namespace svr2011
