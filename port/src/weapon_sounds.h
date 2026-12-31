// WWE SmackDown vs. Raw 2011 - a weapon mod's own sounds.
//
//   manifest.txt  sound_hit=<file>    it strikes a man, in the hand or thrown
//                 sound_drop=<file>   it lands, or knocks against something as it falls
//                 sound_break=<file>  it breaks
// Files of the mod's own folder (.wav, .mp3); several with commas between them are taken in turn. The limits: weapon_sound_file.h.
//
// These three are what the game asks of a weapon there. A swing has no sound of the weapon's. Picking up, sliding along the ropes and being
// walked on stay those of the weapon it sounds as (sounds=, else like=), and so does all of an event whose key is missing or has no good file.
//
// The game has two sounds for each of the three, and ours takes the place of both:
//   by name     sub_825E69C0: {+0 event, +8 the weapon's id, +12 its object, +64 how hard}: 0x1873B strike, 3C strike_weak, 39 Break, 4D impact
//               (_primary over 7, _secondary over 1.5, else _finalSettling), 49 collide
//   by number   in its settings: +16 it hits, +18 it lands from a throw, +20 it breaks (the chair: 2031, 2033, 2034)
//
// The files are read as the match's weapons load, on a thread, and held decoded; a blow only adds one to the game's finished mix (sub_82D11150,
// hctp/audio.cpp), so it is the same on PC, Android and Switch, muted with the game and in a room's echo. A match knows nothing of it: what is
// played, and which file's turn it is, is never read by the game.
#pragma once

#include <cstdint>

namespace svr2011 {

struct WeaponMod;

// The match loads this weapon: its files are read, unless they are here and unchanged.
void WeaponSoundsWanted(const WeaponMod& mod);
// A weapon's sound event by name (sub_825E69C0's r3): true: one of ours took its place.
bool WeaponOwnSound(uint8_t* base, uint32_t event);
// A weapon in nobody's hand is about to hit something (sub_82283988).
void WeaponSoundFlew(uint8_t* base, uint32_t weapon);
// The game posts this event for a blow that has one of our sounds (sub_82BEC030): true: it isn't passed on.
bool WeaponSoundMuted(const char* event);
// The match camera, each time the scene's view is made.
void WeaponSoundEar(float x, float y, float z);
// The game's mix on its way out: 256 samples of six channels.
void WeaponSoundMix(uint8_t* frame);

}  // namespace svr2011
