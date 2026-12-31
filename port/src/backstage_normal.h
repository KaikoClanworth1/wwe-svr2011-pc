#pragma once
// WWE SmackDown vs. Raw 2011 - BACKSTAGE MATCHES: NORMAL MOVES AND PINS (backstage_normal.cpp).
#include <cstdint>

#include <rex/ppc.h>

namespace svr2011 {

// The setting is on and the match may use it (offline, not a story match).
bool BackstageNormalAllowed(const uint8_t* base);

// A match's live rules were built (sub_828C48E8, at its end): a room's get pinfall anywhere, no K.O.
// An HCTP room's whatever the setting (offline and online alike), as in HCTP; `more_men`: its triple threat, fatal 4-way or
// 6-man, which keep the rooms' moves.
void BackstageNormalRules(uint8_t* base, uint32_t rule, uint32_t live, bool more_men = false);

// The match being played has them (an HCTP room's too).
bool BackstageNormalActive(const uint8_t* base);
// ... or only the pins (an HCTP room with the setting off).
bool BackstagePinsActive(const uint8_t* base);

// The rooms' AI machine for an opponent who is down (com.pac AIE/S999 "DownBS": its name's id, its states): the
// taunt among its picks made a cover. `states` its bytes in the game's memory, for one run (cpu_smart.cpp puts them
// back); `person` whose AI runs, `pins` his PINS lever.
inline constexpr uint32_t kBackstageDownMachine = 1507, kBackstageDownStates = 15;
void BackstageCover(const uint8_t* base, uint8_t* states, int person, int pins);
// ... and in an HCTP room, the own moves off, after it: HCTP's chances for all of it [re_play_rules.md 17.19 C] - a cover 5 % (10 % once one
// of them is badly hurt), 100 % in the big down -, and a submission hold as the ring's machine for it (DownNearN) has. The hold's state is
// the one after the machine's own (`states`: kBackstageDownStates + 1 of them, all put back after the run).
void HctpDownPicks(uint8_t* base, uint8_t* states, int person);
// What another game's computer does beside a man who is down, in its rooms (hctp/hctp.h RoomGame::down, asked by lying.cpp GameDownChoice; false:
// HCTP's chances hold). In 100; what they leave is a new thought. ground: a ground move, of which some are holds. sure: he covers him, always.
struct DownChoice {
  int cover = 0, strike = 0, ground = 0, pull = 0, taunt = 0;
  bool sure = false;
};
bool GameDownChoice(uint8_t* base, uint32_t f, uint32_t foe, DownChoice* c);
// May the computer man f do a special now, by another game's rule in its rooms (RoomGame::special)? 1 yes, 0 no, -1 no such rule.
int GameSpecialChoice(uint8_t* base, uint32_t f);
void HctpBlowRecord(uint8_t* base, uint32_t act, uint32_t record);  // (a blow's amounts in an HCTP or SYM room: hctp/lying.cpp)
// (hctp/lying.cpp) He lies in HCTP's big down.
bool HctpBigDown(const uint8_t* base, uint32_t man);
// (hctp/follow.cpp) An HCTP room: the computer man's opponent is about to lie, and may lie badly: his machine for a man who is down stands still.
bool HctpComWaits(int person);
// HctpDownPicks' chances are in force (an HCTP room, the own moves off).
bool HctpDownRules();

// (hctp/cover.cpp) In an HCTP room: the man whose grapple is being chosen (sub_8220D7F0) has the other on the floor before him, so the
// submission button is one there as in the ring.
bool HctpHoldChosen(uint8_t* base);
// (hctp/hold.cpp) He is in a hold that HCTP's meter hasn't decided: no giving up by 2011's own tests.
bool HctpHoldUndecided(const uint8_t* base, uint32_t man);
// (hctp/weaponuse.cpp) The act a man with a weapon begins when he strikes or swings (sub_82297D40): another one with a weapon of an HCTP room
// (0: none, the extinguisher sprays).
uint32_t HctpArmedStrike(uint8_t* base, uint32_t man, uint32_t id);
// (superstar_mods.cpp) A weapon motion in an HCTP room: 2 HCTP's own set has it, 1 only the game, 0 neither. Not logged.
int HctpWeaponMotion(uint8_t* base, uint32_t id, uint32_t type);
// (hctp/comchoice.cpp) A match in one of HCTP's own rooms: the option for the normal moves off: its computer men fetch weapons by HCTP's chances, not by 2011's AI's.
bool HctpComWeapons(uint8_t* base);
// The match is in an HCTP room now (hctp.h's HctpRoomActive, for the shared files).
bool HctpRoomNow();
// ... and one in which a man's grapples are his own moves whatever the option (HCTP's and SYM's).
bool HctpOwnMoves();
// A grapple is about to be chosen (sub_822E35E8, crowd_fight.cpp's hook) on the man in that slot; and, inside it, whether one from behind
// is the man's own move, not the rooms' 7400 (sub_828B4BD8's hook, match_types.cpp).
void BackstageGrappleStart(const uint8_t* base, uint32_t victim_slot);
bool BackstageOwnFromBehind(uint8_t* base);
// (hctp/meter.cpp) An HCTP room with HCTP's own special meter: 2011 adds nothing to a man's and takes nothing from it.
bool HctpMeterHeld(const uint8_t* base);
// An HCTP room's own window for a reversal (hctp/reversal.cpp), around 2011's question: what the first gives goes into the second.
uint32_t HctpReversalAsk(uint8_t* base, uint32_t man);
void HctpReversalAsked(uint8_t* base, uint32_t man, uint32_t age, bool yes);
// (hctp/lying.cpp) An HCTP room: `man` was in a signature or finisher of `by`'s less than 250 updates ago.
bool HctpAfterSpecial(uint8_t* base, uint32_t man, uint32_t by);

// The rooms' AI machines that set a finisher up (S999 "F01FrontBSB", "F02BackBSB", "F12DashBSB"): how many states,
// 0: another machine. INFINITE FINISHERS keeps the meter full, so the AI never leaves them - and, unlike the ring's,
// they have no pin: with it on, the opponent down and badly hurt is covered instead of pulled up.
uint32_t BackstageSetupStates(uint32_t machine);
void BackstageSetupCover(const uint8_t* base, uint8_t* states, uint32_t count, int person);

// Once an update in a match: the walls after a pair move.
void BackstageNormalUpdate(PPCContext& ctx, uint8_t* base);

}  // namespace svr2011
