// WWE SmackDown vs. Raw 2011 - weapon mods: new weapons for matches and backstage areas.
//
// A weapon mod is Mods/Weapons/<folder>/ with
//   weapon.pac    the weapon as the game keeps one: a PACH (model JBOY 0x0, texture set 0xA, ...) like a
//                 bgEtc.pac STG/WPON entry - made by the converters (another game's weapon, a PS2 model) or
//                 the Mod Maker
//   manifest.txt  type=weapon, id=, name=<shown name>, like=<a stock weapon's id> (its settings - grip type, sounds, weight,
//                 hits to break, damage, hit spheres - are copied), and pool=extreme / backstage (where it
//                 may be chosen; both when not given); break_hits=<hits before it breaks, 0 never>, damage=<0-10>
//                 (over like='s own number: how much more or less of the health its blows take, 0.1 to 3 times),
//                 weight=<0 light, 1 medium, 2 heavy> (the stamina a blow with it costs), hit1= .. hit5=<x y z radius>
//                 (where it hits, on the model, 10 cm a unit; one given: like='s don't count),
//                 sounds=<a stock weapon's id> (each like='s when not given); source=stock: made from one of the game's own models
//                 sound_hit= / sound_drop= / sound_break=<file of the folder, .wav or .mp3>: its own sounds (weapon_sounds.h)
//                 pose=<state> <turn x y z> [<move x y z>]; ...; blend <updates>: how it is DRAWN in each state (weapon_pose.h)
//   disabled      (optional) the mod is off
// The backstage rooms' own weapons, which their converter makes, are the same in Mods/Backstage/_hctp_weapons/<folder>/ or a package's
// own weapons/<folder>/: they have the places from 201 down in a match in those rooms, and none in any other (weapon_places.h).
// Each of the player's gets a weapon id of its own (160-201: the game's settings index ends there), kept in
// Mods/Weapons/ids.txt so it stays the same across starts. At start the game's bgEtc.pac is read and its
// weapon tables - STG/WPON, STG/WPBS and STG3/WPON - are made again in memory with the mods' packs added
// (and a record each in the weapon settings table, 0x9C41); the game's look-ups in its own tables are
// pointed at those (weapon_mods.cpp). The game's file is never written, nor a copy of it.

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// pose=: a turn (degrees, R = Rz Ry Rx) and a move (cm) of the drawn model about its origin, as the Mod Maker's hold builds one in
// (svrfmt/weapon_hold.h), for each state of the weapon. weapon_pose.cpp has the states and draws it.
constexpr int kWeaponStates = 8;  // floor, pickup, hold, walk, run, swing, throw, setup
struct WeaponPose {
  float turn[3] = {}, move[3] = {};
};

// Its own sounds (weapon_sounds.h): sound_hit=, sound_drop=, sound_break=.
constexpr int kWeaponSounds = 3, kWeaponHit = 0, kWeaponDrop = 1, kWeaponBreak = 2;

struct WeaponMod {
  std::string folder, name;
  int id = 0;    // its weapon id (160-201)
  int like = 0;  // the stock weapon whose settings it has
  int break_hits = -1;  // break_hits=: hits before it breaks (0 never; -1: like='s)
  float damage = -1.0f; // damage=: the record's damage, 0-10 (-1: like='s)
  float factor = 1.0f;  // (a player's mod: damage= over like='s own, 0.1 to 3: WeaponDamageFactor)
  int weight = -1;      // weight=: 0 light .. 2 heavy (-1: like='s)
  std::vector<std::array<float, 4>> hits;  // hit1= .. hit5=: x y z radius, on the model (none: like='s)
  int grip = 0;         // grip= (a room's own weapon only): its type, for its motions, in place of like='s
  int sounds = 0;       // sounds=<a stock weapon>: that weapon's hit / break sounds (0: like='s)
  int kb = 0;    // its pack unpacked (KB): what loading it takes, as the WEAPONS page counts the game's
  uint32_t play = 0;  // hash of its settings record (like='s with this mod's own values)
  std::string key;  // online: "<folder>\t<pack hash>\t<like>\t<play>" - the same mod, played the same, on two games
  bool extreme = true, backstage = true;  // pool=
  bool hctp = false;  // one of the backstage rooms' own: on its place in their matches only
  bool thrown = false;  // it has every bone that like='s physics body moves: B throws it as that weapon (ThrownAs)
  bool lit = false;   // light=code (a room's own weapon only): no light painted into its model, the room's men light is written over 2011's
  int bend = 0;       // bend= (a room's own weapon only): `turn x|y|z <degrees a hit>` 1 to 3, `move x|y|z <a hit>` 4 to 6: its model's last bone
  float bend_step = 0.0f;
  bool posed = false;  // pose= (a player's mod only): a state at least has a turn or a move
  std::array<WeaponPose, kWeaponStates> pose{};
  int pose_blend = 8;  // (updates from one state's to the next's)
  std::string path;   // its folder's full path
  std::array<std::string, kWeaponSounds> own_sounds;  // (a player's mod only: the lines as written; online nobody compares them)
};

// Reads Mods/Weapons and makes the tables with the mods (at start).
void SetWeaponModsMemory(rex::memory::Memory* memory);
void LoadWeaponMods();
// The player's mods that loaded (by id).
const std::vector<WeaponMod>& WeaponMods();
// A weapon's id in the matches of a backstage row (its data in row_dir) by its folder name: one of the rooms' own, else a mod of the player's
// (0: neither) - load_weapons= / weapons= may name one. The second: in the row chosen now, or the room a ring match was loaded with.
int RoomWeaponId(const std::string& folder, const std::string& row_dir);
int WeaponModId(const std::string& folder);
// What a weapon number stands for in this match, alike on every game: a mod's by its folder name (its number can be another one there),
// a stock weapon's is its number. For the online step check.
uint32_t WeaponSame(uint32_t id);
// It is a mod's in this match, a player's or a room's.
bool ModWeapon(uint32_t id);
// The game's weapon whose physics body one of the player's mods flies with when B throws it: its like= where 2011 throws that one and the mod's
// model has the bones for it; 0: none (it isn't thrown), and 0 in the backstage rooms, which have throws of their own.
uint32_t ThrownAs(uint32_t id);
// This mod of the player's can be in the match being loaded: false where a ring match has a room's weapons with it (backstage_access.h) and
// one of them has this one's number.
bool PlayersWeaponHere(const uint8_t* base, uint32_t id);
// It is one of the backstage rooms' own in this match (WeaponMod::hctp).
bool RoomsOwnWeapon(uint32_t id);
// ... and its damage= (-1: none given). 2011 reads that number nowhere; hctp/weaponuse.cpp does, for a blow in an HCTP room.
float RoomsWeaponDamage(uint32_t id);
// ... and its model has no light painted in (light=code in its manifest): hctp/light.cpp gives it the men's.
bool RoomsWeaponLit(uint32_t id);
// ... and it bends when it hits somebody (bend= in its manifest): hctp/bend.cpp has the rule.
bool RoomsWeaponBend(uint32_t id, int* kind, float* step);
// ... and it is the one in this folder.
bool RoomsWeaponIs(uint32_t id, const char* folder);
// The player's mod with this number in this match that has a pose= line, else nullptr (a room's own, a stock weapon, none).
const WeaponMod* PosedWeapon(uint32_t id);
// The player's mod with this number in this match if it has a sound of its own, else nullptr. And a number of the game's for a weapon's sound, from
// its settings (+16 it hits, +18 it lands from a throw, +20 it breaks; 0: none).
const WeaponMod* OwnSoundWeapon(uint32_t id);
uint32_t WeaponSoundNumber(const uint8_t* base, uint32_t id, uint32_t at);
// How much of a blow's damage a weapon takes: a player's mod with damage= more or less than its like=, 1 any other (a room's own has HCTP's way:
// RoomsWeaponDamage). 2011 never reads the number, so hctp/lying.cpp puts this on the hit (sub_821F3A88).
float WeaponDamageFactor(uint32_t id);
// The weapon with this number in this match is the PLAYER's mod in this folder (not a room's own that has taken the number): by the
// number as the match has it - with no room, in a ring match with a room loaded, and in a room's own match alike. (WeaponModId answers
// for a backstage row only and by the folder: it gives 0 in an ordinary match.)
bool PlayersWeaponIs(uint32_t id, const std::string& folder);

// The picked arena's own announce table (part 0: weapon 6) or its cover (part 1: weapon 7) for the match whose weapons are loaded next: `file` is a
// weapon pack as announce_table.pac / announce_lid.pac, an empty path the game's own. To be called for both parts at every ring match's load list
// (sub_82301148; the weapons load after it), else a part keeps what it was told last. False: the file can't be used - the log says why, the game's
// own is loaded. The numbers stay 6 and 7, so it is broken, uncovered and heard as the game's; the model's bones are the caller's to check.
bool SetMatchDesk(int part, const std::filesystem::path& file);

}  // namespace svr2011
