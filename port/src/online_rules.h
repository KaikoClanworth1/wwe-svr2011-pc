// WWE SmackDown vs. Raw 2011 - online PORT RULES: the port's match types in
// online Player Matches (online_rules.cpp). The host picks them on CREATE
// SESSION in a row drawn in the game's menu style; the choice travels in the
// session (property 0x1000F001 = mode << 16 | set: p2p.h SetPortRules /
// PortRules) and both sides switch the same mode on before the match is set
// up. Ranked sessions never carry it.
#pragma once

#include <cstdint>

#include <rex/ppc.h>

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

// The row and the lobby panel (svr2011_app.cpp).
void InstallOnlineRulesOverlay(rex::ui::ImGuiDrawer* drawer);

// The match picked on CREATE SESSION (~0: none): the online live report.
uint32_t OnlineCreateSessionRule();

// Player 1's buttons each controller reading (frame_rate.cpp): LB / RB cycle the row.
void OnlineRulesPad(uint16_t buttons);

// The match set up (match_types.cpp sub_827374A0): this session's port rules
// for `rule` - on: play `rule` (maybe another: Weapons Everywhere on a normal
// match is its Extreme Rules one) with these modes.
struct OnlineRulesSetup {
  bool on = false;
  uint32_t rule = 0;
  bool weapons = false, stages = false;
  bool mystery = false;  // (MYSTERY OPPONENT: the host's hidden CPU in the lobby)
  bool ge = false;       // (GAUNTLET ELIMINATOR: the lobby's CPUs are the entrants; rule 0x52)
  bool roof = false;     // (HELL IN A CELL: START ON THE ROOF)
  bool slobber = false;  // (SLOBBER KNOCKER: the 2 players a team against the lobby's CPUs in turn; rule 0x52)
  // BACKSTAGE (TRIPLE THREAT / FATAL-4-WAY / TAG TEAM TORNADO, suggestion 5cdfab): the area's rule 0x70 + area,
  // played with the session's people and teams - shaped like `like` (the session's rule), as the offline BACKSTAGE
  // submenus do (match_types.cpp). -1: not backstage.
  int backstage = -1;
  uint32_t like = 0;
  int set = 0;
};
OnlineRulesSetup OnlineRulesFor(uint32_t rule);

// The HOST's Player Match lobby, each frame while it waits (online_cpu.cpp's
// lobby hook): the port rules' CPU slots - MYSTERY OPPONENT's hidden one.
// Rolled once, by the host only; the record goes to everyone (a joiner,
// early or late, gets the same one).
void OnlineRulesLobby(PPCContext& ctx, uint8_t* base, uint32_t lobby);

// (online_cpu.cpp) the lobby's slots
uint32_t OnlineLobbySlots(uint8_t* base, uint32_t lobby);
const uint8_t* OnlineLobbyRecord(uint8_t* base, uint32_t lobby, uint32_t j);
bool OnlineLobbyIsCpu(uint8_t* base, uint32_t lobby, uint32_t j);
// The Player Match lobby on screen (its last frame within 300 ms): its state, its cursor slot, the memory, the lobby.
bool OnlineLobbyView(uint32_t* state, uint32_t* cursor, uint8_t** base, uint32_t* lobby);
// Was the lobby's screen up within `ms` (its keyboard over it stops its frames)?
bool OnlineLobbySeenWithin(int64_t ms);
void OnlineLobbyMakeCpu(PPCContext& ctx, uint8_t* base, uint32_t lobby, uint32_t j, const char* shown);

}  // namespace svr2011
