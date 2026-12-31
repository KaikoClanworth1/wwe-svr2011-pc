// WWE SmackDown vs. Raw 2011 - a weapon mod drawn with a turn and a place of its own in each of its states (the user's list, 29 Dec, W4).
//
// Mods/Weapons/<folder>/manifest.txt, one optional line:
//   pose=floor 0 0 90; pickup 0 0 0; hold 10 0 0 0 0 5; walk 10 0 0; run 25 0 0; swing 0 0 0; throw 0 45 0; setup 0 0 0; blend 8
// Parts split by ';', any order, any missing. A state: turn x y z in degrees, then (optional) move x y z in cm - the Mod Maker's hold values
// (svrfmt/weapon_hold.h: R = Rz Ry Rx about the model's origin, then moved), on top of what is built into the model. A state without a part:
// nothing, as before - but the walk takes the hold's and the run the walk's. blend: the updates a change of state takes (0 to 60; 8).
// The states, told from the match as it stands at the draw:
//   floor   loose, on the ground (every loose act that is none of the two below)
//   setup   loose, standing set up or leaning (the weapon's act 15010, 15300)
//   throw   loose and in the air (15160, or one of the game's physics bodies: 15305, 15900-15931), or its holder throws it (15090, 15100)
//   pickup  its holder picks it up (15080, 15085)
//   swing   its holder strikes with it (15110-15299, 15550-15599)
//   hold / walk / run   in his hands in any other act: by whether he moves, and his running flag
// Drawn only: the turn is laid on the weapon's own bone matrices for the length of its draw (the way hctp/bend.cpp's is, doorscene.cpp) and
// taken off again. Nothing of the match reads it - hits, hands, where it lies and falls stay - and nothing is compared online, so two
// games need not have the same values. The player's mods only; the backstage rooms' own weapons never.
// Not for the players until seen right: read only with SVR2011_TEST_WEAPON_POSE=1.
#pragma once

#include <cstdint>

#include <rex/ppc.h>

namespace svr2011 {

// Around a weapon's draw (sub_821CFE58; `weapon` the weapon's object, 0 none).
struct WeaponPosed {
  WeaponPosed(PPCContext& ctx, uint8_t* base, uint32_t weapon);
  ~WeaponPosed();
  WeaponPosed(const WeaponPosed&) = delete;
  WeaponPosed& operator=(const WeaponPosed&) = delete;

 private:
  uint8_t* at_[2] = {};
  uint32_t bytes_ = 0;
  uint8_t was_[2][64 * 16];  // (a mod's model has few bones; one with more than 16 is left as it is)
};

}  // namespace svr2011
