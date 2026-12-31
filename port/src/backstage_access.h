// Backstage access from ring matches (docs/BACKSTAGE_ACCESS.md): a backstage room loaded as a hidden part of the ring arena's
// own stage. It loads and stays hidden; Y at the top of the stage takes everybody there, Y at the gate in the room back.
// Off unless the match has it - chosen on the match card (backstage_choice.h), or by SVR2011_TEST_BACKSTAGE_ACCESS: every call below then
// returns at once and changes nothing.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct PPCContext;

namespace svr2011 {

// The line between the two: every arena's collision ends at z -119, no room of HCTP's or SYM's comes nearer than z -195.
constexpr float kAccessRoomLine = -157.0f;
// And one at the side, for a room that is too long for the place behind it: SYM's Plaza B, 660 of road (the game finds walls only up to z 600 either way,
// whatever their x). Every arena's walls stand at x -100 and 100; who was sent away stands at x 200, a desk an arena mod leaves out lies at x 350.
constexpr float kAccessRoomSide = 380.0f;
// Is this place one of the rooms', and not at the ring?
constexpr bool AccessRoomPlace(float x, float z) { return z < kAccessRoomLine || x > kAccessRoomSide; }
constexpr float kAccessRoomFill = 2.0f;  // (the flat fill the rooms' walls want in light set 100)

// What a match with the access has of its own: the room's models in the arena's file, the gate at the ring, where they come back.
// The two gates at the sides of the stage (SYM's way), at x and -x, and where they come back from them. SYM's lie beside its stage, x 120 and z 250; ours ends at x 100, its stage's floor at 66. Measured in the files of
// arenas 0 to 8 and 10 to 19: flat at all of these, the nearest wall 5 off the gate and 6 to 18 off the places, all out of the three gates' reach.
inline constexpr float kSideX = 48.0f, kSideBack[6][2] = {{36.0f, 270.0f}, {52.0f, 270.0f}, {36.0f, 258.0f}, {52.0f, 258.0f}, {24.0f, 264.0f}, {24.0f, 278.0f}};
struct AccessPlaces {
  std::vector<std::pair<uint32_t, uint32_t>> models;  // (each one's number in the room mod's own file, and in this arena's)
  bool all_rooms = false;                             // (all of the world's are in the file; else only the one the way leads to)
  bool table = false;                                 // (a table lies in one of them, and there is memory for its motions: BackstageAccessWantsTable)
  float gate[3] = {0.0f, -18.0f, 287.0f}, reach = 10.0f;  // (the top of the stage; a wall at z 292 stops a man at 288.5 to 290)
  // (the stage's floor is flat from z 256 to 300 and 60 wide to each side in every arena of 0-8 and 10-19)
  float back[6][2] = {{9.0f, 272.0f}, {-9.0f, 272.0f}, {9.0f, 256.0f}, {-9.0f, 256.0f}, {22.0f, 264.0f}, {-22.0f, 264.0f}};  // (out of the gate's reach)
  float back_y = -18.0f, facing = 0.0f;  // (0: looking at the ring)
  bool online = false;                   // (a session's match: the way opens in every game at the same step, online_access.h)
  bool sides = false;                    // (the side gates' places have floor and no wall before them, and the arena has no gate or place of its own)
};
// The ways: 0 HCTP's, 1 SYM's, 2 SYM's winter rooms, 3 SYM's Plaza B; the number of the room each leads to, and of the room its mod's own match starts in
// (its manifest's hctp=; another one for the winter rooms alone: their Corridor is the way in, their own match starts in the Plaza).
int BackstageAccessWayRoom(int way);
int BackstageAccessWayStart(int way);
bool BackstageAccessWayAside(int way);  // (its room has to stand past kAccessRoomSide)
int BackstageAccessWayMen(int way);     // (for so many men at most, as its game has it)
// The room this match's trip leads to, for the rooms' own code: it has to be the first it reads (hctp_room.cpp StartRooms).
int BackstageRoomFirst();
// The next match's (way -1: none), before anything of its arena is loaded.
void SetBackstageAccess(int way, uint32_t arena, const std::string& package, const AccessPlaces& places);
// The match SetBackstageAccess was just called for goes on from the rooms (HCTP's gate 201: backstage_choice.h, BackstageArenaLoads): it is black until everybody
// stands at the top of the stage, as they come back from backstage.
void BackstageAccessFromRoom();
// ... and there they are, still in the black: true once.
bool BackstageArenaArrived();
// The test variable is there: it decides, not the match card.
bool BackstageAccessByTestVariable();

// The stage loader's second collision pass (sub_82187258): the room's entries (1004 / 1003) in place of the arena's (996 / 995).
uint32_t AccessCollisionId(uint32_t lr, uint32_t id);

// How much of the console's memory is free, in MB (model_mem.cpp; 0: not known).
uint32_t ConsoleMemoryFree();

// An object package's name asked (sub_824B0090): the room's, when BackstageAccessPlaced asks. True: written.
bool AccessPackageName(uint32_t kind, uint32_t arena, char* out);

// The match is placed (sub_822AD738), its loading screen still up: the room's objects are loaded now.
void BackstageAccessPlaced(PPCContext& ctx, uint8_t* base);

// The file of the room's objects, as model_mem.cpp's RequestName writes it (empty: access off). With the loader's cache full it comes from the
// fallback memory at once, not after 3 s in which the loader reads nothing else.
const std::string& AccessRoomFile();

// Each world update: the room stays hidden while the match is at the ring; the way there (step 2).
void BackstageAccessUpdate(PPCContext& ctx, uint8_t* base);

// The match is backstage now, in the room (never without the access).
bool BackstageAccessAway();

// Everybody back to the ring by the next world update, wherever they are on the trip, and also while the match's clock stands (the main menu opens over
// the practice ring). At the ring already: nothing. Offline only; any thread.
void BackstageAccessBringBack();
// While it is shut no gate has a prompt and no button takes anybody through one (the main menu lies over the practice ring; they stand by the gate as
// they come back). Any thread; whoever shuts it opens it again.
void BackstageAccessShut(bool shut);

// Everybody is backstage and this weapon isn't (the steps and the announcers' tables are weapons too): it isn't drawn.
bool BackstageAccessRingWeapon(const uint8_t* base, uint32_t weapon);

// They have just been placed on the other side, in the black or as it fades in: every pad is stopped, a player's and the computer's, as at HCTP's own
// doors (DoorPadsStopped, which rests while the room sleeps). The computer began a lock-up meanwhile, and its man was placed again out of it (tm22_e2c).
bool BackstageAccessPadsStopped();

// He waits at the ring, unseen, while the match is backstage (a tag match's partner, a manager): his control doesn't run.
bool BackstageAccessHolds(const uint8_t* base, uint32_t fighter);

// The judge is about to count (a pin, a man down in Last Man Standing). Away, with no referee there, it counts by the clock itself, as in the
// game's own matches without a referee. True: it does.
bool BackstageAccessCounts(uint8_t* base, uint32_t judge);

// Is this place (x, z) in the room, and not at the ring? The line, and past it who rides out on SYM's train (room 123: to z 323, by x 60 to 99) or
// whose body a gate's act carries out while his place stays (room 126: to z -111), and
// what is within 20 of him.
// The sound's hook asks too, on a thread of its own and without a lock (hctp/audio.cpp, AtRing): so it, and sym::OnTrain, may only read fixed arrays.
bool BackstageAccessRoomAt(const uint8_t* base, float x, float z);

// 2011's table in a room (weapon 5: SYM's Locker Room, 133). Its motions, 3 MB, come with a match only if its rule asks for them. Wants: this match loads
// them for the room (match_types.cpp, sub_82325E78). Motions: they are there now, whoever loaded them - without them no table may be laid out, nobody
// could play a thing with it. In a room's own match yes: its load is sym_weapons.cpp's.
bool BackstageAccessWantsTable();
bool BackstageAccessTableMotions(PPCContext& ctx, uint8_t* base);

// The rooms' own code in a ring match with access (step B; docs/BACKSTAGE_ACCESS.md). Off: it asks and answers as if there were no access.
// On in every match with access (until 28 Dec only with SVR2011_TEST_BACKSTAGE_ROOM=1, so the user's m25 had bare rooms); SVR2011_TEST_BACKSTAGE_ROOM=0 turns it off
// to compare. A room set whose code can't go to sleep (RoomGame::sleep) plays without it.
bool BackstageRoomCode();
// ... and everybody is in the room now, from their placing there to the black of the way back.
bool BackstageRoomAwake();
// The room mod's row of this match with access, with that code on; -1: none.
int BackstageRoomRow();
// The ways to the other rooms are open: everybody is in the room, nobody on his way out, and all rooms are in this stage.
bool BackstageRoomWays();
// The near walls of a room, which only a door scene's or a fixed camera's picture has (hctp.txt 'behind'): shown now or not.
void BackstageRoomBehind(bool shown);
// "Is this a backstage match?" (sub_828B4BD8, sub_821852E0) stays no in a ring match; yes only at these places (lr: who asks), for a man who is in the room.
bool BackstageAccessYes(uint32_t lr);
// The grids' own step (r3: their manager): the room's grid goes along to the room a door has led to.
void BackstageAccessGridStep(PPCContext& ctx, uint8_t* base, uint32_t mgr);
// The number a model of the rooms' world has in this match's stage (-1: it isn't in it).
int BackstageRoomModel(int own);

// Online, for the step check (hctp/match_sums.cpp): where the trip stands, in one number; false: this match has no access online.
bool BackstageAccessSum(const uint8_t* base, uint32_t* sum);

// This match has backstage access (or the last one had it, until the next loads).
bool BackstageAccessOn();
// The stage of a match with it is still loaded.
bool BackstageAccessStageThere();

// The backstage row whose rooms are loaded with this ring match (its weapons come along); -1: none - every match without the access.
int BackstageAccessRow(const uint8_t* base);

// While it lives, the stage's collision asked for on this thread is the one of the place a sphere is in (sub_821E5910's: +16 / +24 its
// x and z): the room's for who stands in the room, else the game's own answer.
class AccessPlace {
 public:
  AccessPlace(const uint8_t* base, uint32_t sphere);
  ~AccessPlace();
  AccessPlace(const AccessPlace&) = delete;
  AccessPlace& operator=(const AccessPlace&) = delete;

 private:
  int was;
};

// A grid of the computer's way finding is given its walls (sub_8281B118, r3: it). The room's own beside a ring arena takes them from the room's
// collision and nothing of the ring's: done here, true. Any other grid: false, nothing done.
bool BackstageAccessWalls(PPCContext& ctx, uint8_t* base);

// On this thread the computer thinks for a man who is in the room of a match with a ring: nothing at the ring is a goal for him.
bool BackstageAccessThinks();

// The light bank has worked out its sets (hctp/light.cpp's hook): while backstage, the room's flat light over the stage's again.
void BackstageAccessLight(uint8_t* base, uint32_t bank);

// The scene's view as it is built (sub_82227150's caller, its eye and direction): HCTP's own framing while away.
void BackstageAccessCamera(uint8_t* base, uint32_t lr, uint32_t eye, uint32_t dir);

}  // namespace svr2011
