// WWE SmackDown vs. Raw 2011 - the GRAPHICS entry in MY WWE -> OPTIONS
// (see menu_hooks.cpp).

#pragma once

#include <cstdint>
#include <string>

struct PPCContext;

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// Once the game image is loaded: puts the entry's label in guest memory.
void InstallMenuHooks(rex::memory::Memory* memory);

// CREATE AN ENTRANCE's CUSTOM MOVIES row in the game's language (user_movies.cpp).
const char* CustomMoviesName();

// The menus' table was read (match_types.cpp, sub_82BAA6E8): the menus are up. After a match whose exit makes no menu
// select (the Universe's menus), this puts the menus' settings back - the touch MENU layout, menus' frame rate, 16:9 -
// and drops an armed match start (the Universe's exit loads a match structure, which armed one that fired in the menus).
// after_online: an online match is over and its results or ONLINE's menus come back (p2p.cpp).
void MenusShown(bool after_online = false);
// Back from an online match that way, and no menu entry chosen since: the menu object still has the group it had before the match.
bool BackFromOnlineMatch();

// A string.pac string's text in the game's language (printable characters, trimmed; empty until the game has
// looked up its first string, or for a blank one) - match recordings' rule and arena names.
std::string GameString(PPCContext& ctx, uint8_t* base, uint32_t id);

// The main menu's (group 1) last choice by its place: 0 PLAY, 1 WWE UNIVERSE, 2 ROAD TO WRESTLEMANIA, ~0 none yet.
uint32_t MainMenuRow();

// Is the main menu itself (PLAY to EXIT, group 1) on screen: not the title, a submenu, another screen or a match.
// Reads only; any thread.
bool MainMenuOnScreen();

// A match's people are being committed (sub_828BC5E8's hook, test_match.cpp - offline and online, before the match loads): the match before it,
// however it ended, is over. The logic thread.
void MatchCommitted();
// An online match's load begins, its stage not asked for yet (practice_access.cpp's hook of sub_821DF558); nothing without a lobby's set-up before it.
void SessionMatchLoads(uint8_t* base, uint32_t lr);

}  // namespace svr2011
