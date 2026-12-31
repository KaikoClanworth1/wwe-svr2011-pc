// WWE SmackDown vs. Raw 2011 - a weapon mod's own picture on the wheel under the ring.
//
// Mods/Weapons/<folder>/icon.png: square, transparent, up to 512 x 512 and 1 MB. The wheel has nine pictures of its own, each a
// texture bound later than its place is drawn; so the game's picture of that place is left out and ours is drawn over the
// frame, where, as large and as faded as the game would have drawn its own. Without the file, with a bad one, until it is
// loaded, with the pause menu or one of the port's pages up, and with more than one wheel on the screen: the game's
// picture, as weapons_page.cpp picks it. For the eyes only: nothing in the match or the online step check reads any of it.
#pragma once

#include <cstdint>
#include <vector>

namespace rex::ui {
class ImGuiDrawer;
class ImmediateDrawer;
}  // namespace rex::ui

namespace svr2011 {

void InstallWeaponIcons(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate);
// The match's chosen weapons, as its load starts: their icon.png are read and unpacked on a thread of their own, each once a run.
void LoadWeaponIcons(const std::vector<uint32_t>& weapons);
// Weapon `id` (a mod's or not) is in `place` (0-7) of this search's screen now.
void WeaponIconPlace(uint32_t screen, uint32_t place, uint32_t id);

}  // namespace svr2011
