// HCTP's gate 201, room 30's ramp up to the arena (arena_gate.cpp).
#pragma once

#include <cstdint>

#include <rex/ppc.h>

namespace svr2011::hctp {

constexpr int kArenaDoor = 201;
bool ArenaGateOn();                      // (its switch: off, the door isn't there at all)
bool ArenaGateOpen(const uint8_t* base);  // (may somebody go up now; asks for the arena's file. Each update)
bool ArenaTestGo(const uint8_t* base);    // (test aid: the player is sent up now)
bool ArenaThrough(uint8_t* base, int door);  // (somebody is through it, under black: true, the room ends here)
uint32_t ArenaClockGone();                // (updates of the match's time used up before the arena; 0: no such match)
// From slobber_anywhere.cpp, whose hooks these are, when no course is on.
void ArenaMatchLoads(const uint8_t* base);                      // sub_82575250: a match from the menus
void ArenaFlow(PPCContext& ctx, uint8_t* base, uint32_t flow);  // after each update of the match's flow
bool ArenaAgain(PPCContext& ctx, uint8_t* base, uint32_t flow);  // RESTART: true, it begins in its room again (flow 0: the caller takes the scene down)
void ArenaNext(PPCContext& ctx, uint8_t* base);                 // sub_82165290, after the game's own
bool ArenaRestart(PPCContext& ctx, uint8_t* base);              // sub_82197C98, in its place; false: the game's own

}  // namespace svr2011::hctp
