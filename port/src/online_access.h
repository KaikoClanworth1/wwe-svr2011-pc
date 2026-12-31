// WWE SmackDown vs. Raw 2011 - backstage access from a ring match, online (docs/BACKSTAGE_ACCESS.md, "Online"; online_access_core.h: how the
// games agree on the step the way opens). The host picks it in PORT RULES and the lobby agrees on the room mod (online_rooms.h).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace svr2011 {

// Is it offered at all? Not before it has been played (docs/BACKSTAGE_ACCESS.md, OA1 to OA3) but with SVR2011_TEST_ACCESS_ONLINE=1. false: nothing below does anything.
bool OnlineAccessOffered();
// A match loads: with the access online or not. Nothing of the match before counts any more.
void OnlineAccessBegin(bool on);
// Each update at the ring once this game has all it needs for a trip: what it has. "" as the stage goes.
void OnlineAccessTell(const std::string& answer);
// This game's room has gone in the middle of the match: the way shuts, at the same step in every game.
void OnlineAccessGone();
// The way is open: from the same step of the match on in every game.
bool OnlineAccessOpen();
// The pad word of the player in this place at the step now under way (false: a place without one, a computer man's).
bool OnlineAccessWord(uint32_t place, uint32_t* word);

// The lockstep's own hooks (net_stats.cpp): the word this game sends; each word as it comes; all of a step's words were taken.
uint32_t OnlineAccessPut(uint32_t word);
uint32_t OnlineAccessTake(uint32_t place, uint32_t word);
void OnlineAccessNoteWord(uint32_t place, uint32_t word);  // (as the game gets it)
void OnlineAccessStep(uint32_t places, uint32_t clock);

// A message of this kind came on the lobby's mod channel (online_mods.cpp).
constexpr uint8_t kOnlineAccessMessage = 5;
void OnlineAccessMessage(const uint8_t* data, size_t size);

}  // namespace svr2011
