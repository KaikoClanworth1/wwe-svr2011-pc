// BACKSTAGE ACCESS on the match card (docs/BACKSTAGE_ACCESS.md): the VS screen's row OFF / HCTP / SYM / SYM WINTER / SYM PLAZA (CARS), which matches can have it, and the
// arena file with the room in it, which this game makes from the player's own arena and room mod and keeps in Mods/ArenaAccess.
#pragma once

#include <cstdint>
#include <string>

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

void InstallBackstageChoice(rex::ui::ImGuiDrawer* drawer);
// Player 1's buttons as the game last read them (LB / RB: the row).
void BackstageChoicePad(uint16_t buttons);
// The VS screen's update (sub_8247A3D8).
void BackstageChoiceVsScreen(const uint8_t* base, uint32_t screen);
// A match loads (menu_hooks.cpp MatchLoads; session: an online match), its arena known, nothing of it read: the choice becomes this match's, its arena file goes in.
void BackstageChoiceAtLoad(uint8_t* base, bool session);
// A lobby opens: the last match's rooms go out of its arena's file, before the lobby's own stage is asked for.
void BackstageChoiceOut(uint8_t* base);
// The practice ring loads (practice_access.h): the same for it, with its own setting's choice. 0, any other load of an arena: the practice ring's room
// is taken out if it is still in, a match's own is left alone. The match card's choice and what goes with it stay as they are.
void BackstageChoiceAtPractice(uint8_t* base, int choice);
// HCTP's gate 201, the ramp out of room 30 in a match of the rooms' own: the arena is loaded there as the next match, with HCTP's rooms in its file, so the way
// back is the access (row 30-30; the match itself: hctp/). Can it lead to this arena? Asks for the file, made on a thread of its own. 1: it is there,
// 0: on its way, -1: no (online, a story, no room mod, an arena without a place for the gate). Cheap, for every update.
int BackstageArenaGate(const uint8_t* base, int arena);
// That arena's match is set up - the live rule and arena are its own - and nothing of it is loaded: the rooms go in, whatever the match card says. MatchLoads can't do
// it: it comes as the scene before is taken down, ahead of the set-up. False: the arena comes without them.
bool BackstageArenaLoads(uint8_t* base);
// The room that is in is the practice ring's. Any thread.
bool BackstageChoicePracticeIn();
// Online (online_rooms.h, online_rules.cpp): the choices by their numbers, 1 to kBackstageChoices - the row of the installed room mod (-1: none that has it)
// and its name in the menus (nullptr: no such choice).
constexpr int kBackstageChoices = 4;
int BackstageChoiceRow(int choice);
const char* BackstageChoiceLabel(int choice);
// What this match has: "off", "hctp", "sym", "symwinter" or "symplaza" (the match's recording keeps it).
std::string BackstageChoiceNow();

}  // namespace svr2011
