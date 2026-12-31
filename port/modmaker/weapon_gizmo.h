// The handles of the Weapons page's "In a superstar's hands" view: an arrow a direction that moves the weapon in the hand, and a
// ring a direction that turns it about the palm. What they change is char_preview's WeaponFit, live; weapon_view.cpp makes a
// svrfmt::WeaponHold of it once the button is up.
#pragma once

namespace mm {
namespace weapon_gizmo {

// Right after char_preview::Draw, whose picture is ImGui's last item. shown: the handles are wanted. True: the weapon was moved
// or turned with one and the button is up again (once).
bool Draw(bool shown);
bool Dragging();
// Test aid: SVR2011_MM_WEAPON_HANDLE=<handle>,<amount>[,<hold>] takes one handle once the weapon is in the hand, by the same steps
// as a mouse. handle: 0 to 2 the red, green and blue arrow (amount in cm), 3 to 5 their rings (in degrees). hold 1: not let go, so
// that a picture shows it held. In the log: "weapon handles: test ...".

}  // namespace weapon_gizmo
}  // namespace mm
