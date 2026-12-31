// More exhibition match types: rows added to the PLAY menus for rule
// records the game has but doesn't offer (and new ones). Research and plan:
// docs/MATCH_TYPES_RESEARCH.md.
#pragma once

#include <cstdint>
#include <map>
#include <string>

struct PPCContext;

namespace rex::memory {
class Memory;
}
namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

void InstallMatchTypes(rex::memory::Memory* memory);

// The last match placed (its rule and arena; ~0 before one): the online live report.
void LastMatch(uint32_t* rule, uint32_t* arena);
// How many times a match's people were placed (sub_822AD738, as a match loads) - it changes when a new match starts.
uint32_t MatchPlacements();
// A backstage match's rule (its rooms are bg78 - where backstage mods play).
bool BackstageRule(uint32_t rule);
// The menu's label (string id) of the TWO ON TWO -> BACKSTAGE area row playing `rule` (0x70-0x76), 0 unknown -
// online PORT RULES' area names (online_rules.cpp). Read as the menu table is.
uint32_t BackstageAreaLabel(uint32_t rule);

// Match type mods: each match type the port adds is on unless
// <game>\Mods\MatchTypes\<id>\disabled exists (the launcher's Mods tab; read
// once, at the first ask). Ids: falls_count_anywhere, championship_scramble,
// royal_rumble_15_25, lumberjack, free_roaming_backstage,
// backstage_more_people, weapons_everywhere, slobber_knocker,
// three_stages_of_hell, elimination, mystery_opponent, hiac_tables_ladders, hiac_roof_start,
// gauntlet_eliminator, gauntlet_turmoil, cage_weapons, inferno_weapons, online_first_blood,
// three_stages_tables_ladders, three_stages_pick, defeat_clock, i_quit,
// king_of_the_ring, team_matches.
// MatchTypeSwitchOn: the player's own switch - the menus (which rows the
// match menus and the online MATCH TYPE lists offer). MatchTypeOn: what a
// match plays - the switch offline; in an online match session (p2p.h
// P2PMatchLobby: hosted or joined) every type is on, so two games in one
// lockstep match play the host's pick the same whatever their switches (the
// switches aren't in the online mod set: online_files.h).
bool MatchTypeSwitchOn(const char* id);
// Every restored type's switch (id -> on); all off with Start Without Mods.
const std::map<std::string, bool>& MatchTypeSwitches();
bool MatchTypeOn(const char* id);

// A SYM or HCTP room's own match: the minutes the player picks on the match card, 10 (both games' default), 15, 20, 30 or 0, no limit [sym-rules:
// OptionEnd 0x20d700; HCTP COptionFrame]. SymTimeOffered: the match set up last has the choice - ONE ON ONE, TWO ON TWO, 3 on 3, 2-2-2, and SYM's ten
// minutes with a holder, which has no "no limit" (HCTP's is locked at ten); not three or four each for himself, not online. SymTimeStep: to the next one (+1 / -1), kept in the settings.
bool SymTimeOffered();
int SymTimeMinutes();
void SymTimeStep(int step);

// I QUIT in a SYM room (sym/): the match set up last is one, until the next set-up. No pins, no holds that win: the live rules' +1 and +7 are 0.
// Hidden behind SVR2011_TEST_SYM_IQUIT=1 (=2: every ONE ON ONE of a SYM room is one, for a match started without the menus).
bool SymIQuitMatch(const uint8_t* base);

// Each world update (frame_rate.cpp): the Lumberjack match's lumberjacks
// (match_types.cpp: their controller).
void MatchTypesUpdate(PPCContext& ctx, uint8_t* base);

// Menu text of the match rows added at run time (string id), else 0.
uint32_t MatchTypeString(uint32_t id);

// A fighter's input object (its control +36, seen once a frame; 0 if none):
// +68 buttons pressed this frame, +76 held (X = 0x10).
uint32_t FighterInput(uint32_t fighter);

// Each world update (frame_rate.cpp): an HCTP backstage room's gimmicks
// (hctp_room.cpp; only in a match from a row with hctp=).
void HctpRoomUpdate(PPCContext& ctx, uint8_t* base);

// The HCTP backstage as one stage (hctp_room.cpp): after each CFRS room-visibility
// update (match_types.cpp), only the current room's models and objects are shown.
void HctpWorldVisibility(PPCContext& ctx, uint8_t* base);
// The door prompt over the match (a player at a door: his Y button, "GO TO <room>").
void InstallHctpOverlay(rex::ui::ImGuiDrawer* drawer);
// (hctp_room.cpp) A world frame's start, before the game's update: wrestlers put through a door held there.
void HctpBeforeFrame(uint8_t* base);
// A sphere the game has tested against the stage (sub_826AB2E8), against what moves in an HCTP room too: room 33's taxis.
void HctpMovingSolids(PPCContext& ctx, uint8_t* base, uint32_t trip, uint32_t sphere);
void SetHctpMemory(rex::memory::Memory* memory);
// (hctp/doorscene.cpp) An HCTP door scene's shot: the eye, the look direction and the zoom (x / y scale of the built
// view) to build the scene's view from - false when no scene runs.
bool HctpDoorView(float* eye, float* dir, float* zoom);
// (hctp/camera.cpp) Round a match camera's frame (sub_822285F0, sub_822F2A38): a room's shot is seen though nobody else is, SYM's train trips.
struct HctpShotSeen {
  explicit HctpShotSeen(uint8_t* base);
  ~HctpShotSeen();
  HctpShotSeen(const HctpShotSeen&) = delete;
  HctpShotSeen& operator=(const HctpShotSeen&) = delete;
};
void HctpFollowCamera(uint32_t camera);  // (the ring match's follow camera, for the test value below)
void HctpTripShake(uint8_t* base, int id, int u);  // (test aid SVR2011_TEST_TRAIN_SHAKE, from the trip's own updates)
bool HctpShotCounts(uint32_t man);  // (... and sub_82225D68, "does he count", says yes for him just then)
// (hctp/world.cpp) The camera's log around an HCTP door (test aid): the built view's eye / direction and zoom.
void HctpCameraLog(uint8_t* base, uint32_t eye, uint32_t dir, float zoom, bool door);
// (hctp/camera.cpp) HCTP's camera behaviour on the follow camera's view in an HCTP room (its heading, pitch, easing),
// before the view is built; lr: who builds it; backstage_frame: inside the backstage camera's frame update. With no
// HCTP room loaded it returns at once.
void HctpCamera(uint8_t* base, uint32_t lr, uint32_t eye, uint32_t dir, bool backstage_frame);
// (hctp/doorscene.cpp) An HCTP door scene is running (the HUD can hide).
bool HctpDoorSceneActive();
// (test aid SVR2011_TEST_SYM_PAUSE: START or B put into pad 0's state as the game reads it)
void HctpTestPad(uint32_t user, uint8_t* state);
// (hctp/audio.cpp) A sound event of the game an HCTP room replaces (2011's backstage ambience): not to be passed on.
// False with no HCTP room loaded.
bool HctpDropsSound(uint8_t* base, const char* event, uint32_t object);
// The match is in an HCTP room (hctp=) - superstar_mods.cpp: its weapons' motions.
bool HctpInRoom();        // (... or a ring match's men are in one now: hctp/hctp.h, the four questions)
bool HctpInRoomMatch();   // (the match itself is a room's)
bool HctpInRoomLoaded();  // (... or a ring match that was loaded with a room)
// Which row of BackstageRows() that room is, in its own match and in a ring match loaded with it (-1: none). Ask this and not g_active_row, which is
// -1 in a ring match: hctp::RoomRow.
int HctpRoomRow();
// The person who holds the title in HCTP's 10 minute match, -1 in any other match (match_types.cpp).
int HctpTitleHolder(const uint8_t* base);
// (hctp/follow.cpp) The word a CPU's controller is about to get, in an HCTP room his steering's; elsewhere word as it is.
uint32_t HctpPadWord(uint8_t* base, uint32_t controller, uint32_t word);
// (hctp/interact.cpp) The game has just read a pad into this controller: in an HCTP room a press of A that is a door's or an
// object's is taken out of it. Elsewhere it returns at once.
void HctpPadRead(uint8_t* base, uint32_t controller);
// Online: the word of the man in slot `person` (0 to 7) that this update of the match applies, without the A press the room has taken (all
// of it while a door's scene has the pads stopped). The same on every PC; call it once an update, for every one that came. Other matches: as it is.
uint32_t HctpOnlineWord(const uint8_t* base, uint32_t person, uint32_t word);
// (match_types.cpp) The backstage fight box set up for the match: a new centre and
// half sizes (the fighters went through a door into another room); the match
// camera snapped onto them (not panning across).
void SetFightBox(uint8_t* base, float cx, float cz, float hx, float hz);
// The ring's own, kept as a ring match goes backstage, and put back.
void KeepFightBox(const uint8_t* base);
void PutBackFightBox(uint8_t* base);
void SnapMatchCamera();
// ... and none pending from the match before (an HCTP room's load only: hctp_room.cpp).
void ForgetMatchCameraSnap();

// Slobber Knocker (slobber_knocker.cpp): the match set up is one
// (match_types.cpp), a new one starts, and each world update while it runs.
bool SlobberKnockerMatch();
void SlobberKnockerStart();
void SlobberKnockerUpdate(PPCContext& ctx, uint8_t* base);

// The count over a Slobber Knocker match (slobber_knocker.cpp).
void InstallSlobberKnockerOverlay(rex::ui::ImGuiDrawer* drawer);

// SPECIAL REFEREE (special_referee.cpp): each world update of such a match (match_types.cpp), and the prompt shown
// while a pin or a count-out waits on a player refereeing.
void SpecialRefereeUpdate(PPCContext& ctx, uint8_t* base);
// A foul the game reports (backstage_access.cpp), and a fighter's control about to run (match_types.cpp).
void SpecialRefereeFoul(uint8_t* base, uint32_t who, uint32_t victim, bool forced, uint32_t from);
void SpecialRefereeControl(PPCContext& ctx, uint8_t* base, uint32_t fighter, uint32_t input);
// A tap (match_types.cpp), a submission hold's update and whether the man in it is made to give up (hctp/hold.cpp).
bool SpecialRefereeTap(PPCContext& ctx, uint8_t* base, uint32_t man, uint32_t by);
void SpecialRefereeHold(uint32_t by, uint32_t man, uint32_t frame);
bool SpecialRefereeForcedTap(uint32_t man);
void InstallSpecialRefereeOverlay(rex::ui::ImGuiDrawer* drawer);
// The match set up is a SPECIAL REFEREE one (extra_universe.cpp: no story scenes - the people they bring would join a match
// that holds 6).
bool SpecialRefereeMatch();
// A Universe card (88 bytes) as the game reads it: a finished SPECIAL REFEREE match's counts only the people it lists.
void SpecialRefereeCard(uint8_t* card);
// The character select panel that picks the special referee (-1: not a SPECIAL REFEREE's select screen).
int SpecialRefereeSelectSlot(uint8_t* base);
// A character select panel about to draw (its cursor + 28, as sub_82467C18 gets it): the referee's gets a REFEREE mark.
void SpecialRefereeSelectPanel(uint8_t* base, uint32_t panel);

// GAUNTLET ELIMINATOR (gauntlet_eliminator.cpp): the match set up is one
// (match_types.cpp), a new one starts, each world update while it runs,
// before each call of the falls judge, its panel over the match.
// A character's AI target (its pair's +20, last update; slobber_knocker.cpp) - research aid.
uint32_t AiTargetOf(uint32_t character);
bool GauntletEliminatorMatch();
// (turmoil: GAUNTLET TURMOIL - no timer, the next entrant comes in when one is beaten)
void GauntletEliminatorStart(bool turmoil);
void GauntletEliminatorUpdate(PPCContext& ctx, uint8_t* base);
void GauntletEliminatorBeforeJudge(PPCContext& ctx, uint8_t* base);
void InstallGauntletEliminatorOverlay(rex::ui::ImGuiDrawer* drawer);

// THREE STAGES OF HELL (three_stages.cpp): set up (on or not) with a match,
// before each call of the falls judge, its score overlay.
constexpr int kThreeStagesSets = 6;  // (its submenu's sets of stages: three_stages.cpp kSets)
// PICK THE FALLS (based on Chanakya's match tools): sets kThreeStagesPick on, the player's own three falls - in the
// normal ring, the TLC match's, the cell. Offline only (online_rules.cpp offers the sets above).
constexpr int kThreeStagesPick = kThreeStagesSets, kThreeStagesPicks = 3, kThreeStagesAll = kThreeStagesSets + kThreeStagesPicks;
void ThreeStagesSetup(bool on, int set);
// FINISHERS: a move cinematic (a finisher or signature: the world held) now.
void ThreeStagesCinematic();
bool ThreeStagesMatch();

// KING OF THE RING, I QUIT, DEFEAT THE CLOCK, PICK THE FALLS and the team rows (team_matches.h): no ally runs in (backstage_access.cpp, sub_82242A00). He keeps the
// referee busy for as long as his partner is pinned, and a pinned CPU only kicks out once the count has begun (sub_828247E0).
bool NoAlliesMatch();
// How many people the team row (team_matches.h) set up last has; 0: another match.
uint32_t TeamRowPeople();
void ThreeStagesUpdate(uint8_t* base);  // (each world update)
void ThreeStagesBeforeJudge(PPCContext& ctx, uint8_t* base);

// Lumberjack (match_types.cpp): before each call of the falls judge - a
// lumberjack's interference isn't a disqualification.
void LumberjackBeforeJudge(uint8_t* base);
// The same for an Elimination Chamber of three teams (match_types.cpp); true: call the second one after the judge.
bool TeamChamberBeforeJudge(uint8_t* base);
void TeamChamberAfterJudge(uint8_t* base);
void InstallThreeStagesOverlay(rex::ui::ImGuiDrawer* drawer);

}  // namespace svr2011
