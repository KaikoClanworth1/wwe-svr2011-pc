// The Weapons page's "In the hands" view: a superstar plays the game's weapon motions with the weapon being made in the
// hand, against an opponent, and the weapon is put right in the hand with the mouse. What is changed there is a
// svrfmt::WeaponHold, which the page bakes into the model: the game needs nothing new for it.
#pragma once

#include <memory>
#include <string>

#include "svrfmt/weapon.h"
#include "svrfmt/weapon_hold.h"

namespace mm {
namespace weapon_view {

// Draws the panel. pack: the weapon made, without its hold. like: the weapon it acts like. True: `hold` was changed.
bool Draw(std::shared_ptr<const svrfmt::Bytes> pack, const svrfmt::StockWeapon& like, svrfmt::WeaponHold& hold);
// (another weapon was opened: nothing to undo any more)
void Reset();
// Test aid (--weapon-test: view=<motion id>[,<key>[,<star>,<opponent>[,<2K24 move>]]]).
void TestStart(const std::string& spec);

}  // namespace weapon_view
}  // namespace mm
