// Test aids for WWE Universe (universe_log.cpp; the map is docs/UNIVERSE.md). Both are off unless their
// environment variable is set, and neither changes a save on its own.
//
// SVR2011_TEST_UNIVERSE_LOG=1 - logs what Universe changes in the save image: the day and its show, cards,
// superstar entries, pair bytes, the event list, title holders, and the match settings' rule and arena.
//
// SVR2011_TEST_UNIVERSE_DOW=<day>:<show type>[,...] - the show type sub_825B7788 answers for a day of the week
// (0 Monday - 6 Sunday; types 0 none, 1 RAW, 2 SmackDown, 4 Superstars, 5 pay-per-view). Only in a test game (the
// exe in runs\svrtest\).
#pragma once

#include <cstdint>

namespace svr2011 {

// About six times a second, from the mods' frame tick.
void UniverseLogTick(uint8_t* base);

}  // namespace svr2011
