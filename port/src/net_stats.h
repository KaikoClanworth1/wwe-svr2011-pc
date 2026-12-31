// WWE SmackDown vs. Raw 2011 - online match network statistics: how long the
// game's lockstep waited for other players' inputs (net_stats.cpp).
#pragma once

#include <cstdint>

namespace svr2011 {

struct NetStats {
  bool active = false;      // an online match is stepping (lockstep frames lately)
  float waited_pct = 0;     // frames spent waiting for inputs, last 5 s
  float longest_ms = 0;     // the longest wait, last 5 s
  uint32_t waits = 0;       // how many waits, last 5 s
};

NetStats NetStatsNow();

// How many steps of the online match had every player's input handed out (sub_82893E18: it runs only in a frame that advances, not in one that
// waits). Counts on from match to match; 0 until the first online match. The drawing thread counts it: for logs only, the world's rules ask below.
uint32_t OnlineStepsTaken();
// Did the world's last update stand, waiting for another player's input? The world's thread; asked once for each update (false until the next
// one, and without a net match).
bool OnlineWorldWaited();
// The lockstep of an online match begins (false) or has ended (true: one line, whether every step taken reached the world). frame_rate.cpp.
void OnlineStepsTold(bool tell);

}  // namespace svr2011
