// WWE SmackDown vs. Raw 2011 - a weapon mod's own motions.
//
// A weapon's motions go by its type (the x of a motion key: the settings table's type of its like= weapon), and a
// match loads only some types: the others play the steel chair's, held where a chair is (the dumbbell, the baseball
// bat - and every mod made like one). A weapon mod can bring its own set instead: Mods/Weapons/<folder>/motions.txt,
// one item a line -
//   base like                          the like= weapon's own motions as the game has them (m.pac MOT/WE00, which has
//                                      every type): copied from the player's own file at start, never part of a mod
//   motion <id> <y> <frames> <file>    one motion track of the mod's own (y 0 the person, 1 the weapon - or the victim
//                                      of a two-person motion, whose weapon track is 2); it replaces the base's
// The set goes into the banks every match loads under a number of its own (the mod's "private x", 128-191; 192-255
// are the HCTP rooms') - move_packs.cpp merges it with the move packs, into Mods/PacOverlay. In a match the two bank
// searches look the mod's weapon's motions up under that number instead of the type, the way a backstage room's
// weapon keeps its own at the ring (superstar_mods.cpp, RingWeaponX): the number stays inside the searches, the
// game's own fields keep the type, so hit data, sounds and everything that tests a weapon's type go on as they are.
// A motion the banks don't have under the number is looked up by the type as before.
// Only motions the like= weapon's type has can be given (the game asks for no others). Online the like='s motions
// play, on every game (the numbers are each PC's own).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace svr2011 {

constexpr int kWeaponMotionFirstX = 128, kWeaponMotionLastX = 191;

struct WeaponMotionSet {
  std::string folder;         // Mods/Weapons/<folder>
  int x = 0;                  // its private x
  int type = 0;               // its like= weapon's type
  std::vector<uint16_t> ids;  // the motion ids it has (sorted)
};

// The sets of this start (move_packs.cpp: after a merge, or read back from the overlay's list).
void SetWeaponMotionSets(std::vector<WeaponMotionSet> sets);
bool SaveWeaponMotionSets(const std::filesystem::path& file, const std::vector<WeaponMotionSet>& sets);
bool LoadWeaponMotionSets(const std::filesystem::path& file);

// Is `x` the type of a weapon mod with a set (cheap: the first question)?
bool WeaponMotionType(uint32_t x);
// Has any weapon mod a set (cheap)?
bool WeaponMotionAny();
// The private x the weapon mod `weapon_id` (160-255) of type `type` has motion `id` under, or -1 (no set, not in
// it, or online).
int WeaponMotionX(int weapon_id, int type, uint32_t id);
// The like= type a private x stands for, or -1 if no set has that x.
int WeaponMotionLikeType(uint32_t x);

}  // namespace svr2011
