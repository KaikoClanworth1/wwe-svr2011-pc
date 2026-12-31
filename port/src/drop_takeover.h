// WWE SmackDown vs. Raw 2011 - when the CPU takes over a player who left an online match (drop_log.cpp, docs/ONLINE_VPS_PLAN.md 6.4).
#pragma once

#include <cstdint>

namespace svr2011 {

// Each step of the match, as its inputs have been taken (net_stats.cpp, after sub_82893E18). net: the match's net object.
void DropInputsTaken(const uint8_t* base, uint32_t net);

}  // namespace svr2011
