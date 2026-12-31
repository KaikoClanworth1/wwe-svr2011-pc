// WWE SmackDown vs. Raw 2011 - a backstage mod's room in an online match (HCTP's and SYM's; online_rooms_core.h: how the lobby agrees).
// The host picks one in PORT RULES on CREATE SESSION (online_rules.cpp): the session then has PORT RULES' BACKSTAGE with the row's own area,
// and the room's number beside it (property 0x1000F00A). Every player installs the same file of the rooms; none is ever sent. When everyone
// has the same room, the match is played there; else in the game's own area, and both sides read which and why in the lobby. No game parts
// in here.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace svr2011 {

// Both sides have agreed on this match's room: set before the row is chosen, unchanged until the players are back in the lobby.
bool OnlineRoomAgreed();
// The same without the test aid: the match started in the agreed room, and nothing but the lobby's next screen may take its row away.
bool OnlineRoomStands();

void InstallOnlineRooms();

// CREATE SESSION: the rows (arena_mods.h BackstageRows) this player can host with - whole, as they were made, for that many people; and a line
// for the player when some can't be ("" none, or none installed).
struct OnlineRoomOffer {
  std::vector<int> rows;
  std::string note;
};
OnlineRoomOffer OnlineRoomsToHost(bool more_than_two);
// A row's name in the lobby: "HCTP: TIMES SQUARE".
std::string OnlineRoomName(int row);
// Backstage access from the ring (online_access.h) as the lobby names it: "BACKSTAGE ACCESS: SYM WINTER". The room is then the one its way's mod starts in.
std::string OnlineAccessName(int choice);
// The access this match was started with (backstage_choice.h's number; 0: none, or not everybody has its rooms).
int OnlineRoomAccess();
// The host's pick, for the sessions it makes from now on (-1: none).
void OnlineRoomPick(int row);

// The lobby (any thread): the session's room - its name, and the line that says where the match is played and why. False: it has none.
bool OnlineRoomLobby(std::string* name, std::string* line);
// The host's START: false while somebody's room is still being checked or a game hasn't taken the answer yet.
bool OnlineRoomMayStart(std::string* why);

// The game's thread: the lobby's screen is made (nothing is agreed for the next match yet) ...
void OnlineRoomLobbyMade();
// ... and the match starts from it: the room, if it was agreed, becomes the row the match is played in.
void OnlineRoomMatchStart();
// For the match set-up both games compare (online_chat.h OnlineMatchSetup): ", room <number>", "" in any other match.
std::string OnlineRoomSetup();

// A message of kind kOnlineRoomMessage came on the lobby's mod channel (p2p.h SetP2PModHandler, online_mods.cpp).
constexpr uint8_t kOnlineRoomMessage = 4;
void OnlineRoomMessage(const uint8_t* data, size_t size);

}  // namespace svr2011
