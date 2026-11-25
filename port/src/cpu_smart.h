// WWE SmackDown vs. Raw 2011 - a smarter CPU (OPTIONS -> GRAPHICS, CPU tab; docs/CPU_AI.md).
#pragma once

#include <cstdint>
#include <string>

namespace svr2011 {

// The CPU's decisions, lever by lever (svr2011.toml). Each: -1 AUTO (the match's difficulty decides - kSmartAuto),
// 0 the game's own, 1-10 stronger.
//  aggression - the attack machines' go-chances up, taunts and emotes down;
//  moves      - the attack machines' picks evened out: the rare branches (strong grapples, combos, pull-back and
//               corner attacks) come more often;
//  finishers  - the finisher set-up machines run on every difficulty, the CPU's momentum builds faster, and it
//               leaves its special moves alone in a match's first 45-60 s;
//  pins       - a pin after an attack on a hurt opponent more often;
//  kickouts   - the CPU stays down for the 3 count less often while it is not badly hurt (white: lever x 10 % off
//               the game's chance, yellow 8 %, orange 4 %, red: the game's own), and hardly at all early in a
//               match, whatever its damage (the first minute, or lever x 15 s when that is longer);
//  weapons    - fetching a weapon / a ladder / a table more often;
//  ringout    - with the opponent outside the ring, going after him instead of waiting for the count;
//  reads      - a kind of attack the opponent repeats is reversed more.
struct SmartTuning {
  int aggression = -1, moves = -1, finishers = -1, pins = -1, kickouts = -1, weapons = -1, ringout = -1, reads = -1;
  bool operator==(const SmartTuning&) const = default;
};
inline constexpr int kSmartLevers = 8;
// AUTO, by difficulty (EASY, NORMAL, HARD, LEGEND): smarter on each, tougher on the higher ones.
inline constexpr SmartTuning kSmartAuto[4] = {
    {3, 5, 4, 3, 2, 3, 5, 2},
    {5, 6, 6, 5, 4, 4, 7, 4},
    {7, 8, 8, 7, 7, 6, 8, 7},
    {9, 9, 10, 9, 8, 8, 9, 10},
};
// The page's presets: the game's own AI, and everything at the top (SMART AI).
inline constexpr SmartTuning kSmartStock{0, 0, 0, 0, 0, 0, 0, 0};
inline constexpr SmartTuning kSmartTop{10, 10, 10, 10, 10, 10, 10, 10};

// At the game's start: the settings read and the hosted sessions' property set (before any lobby).
void InstallSmartCpu();
SmartTuning LocalSmartTuning();
void SetSmartTuning(const SmartTuning& t);
// The levers a match uses, AUTO resolved for `level` (0-3): online the host's, else this game's.
SmartTuning EffectiveSmartTuning(int level);

// For the logs (the match box, match.json): this game's levers as set (-1 AUTO) and the difficulty in use.
std::string SmartTuningLine();
std::string SmartTuningJson();
// The match's difficulty as the game's AI uses it, read now (match_record.cpp, each world update: match.json's
// "difficulty" and "in_use" are right from the bell on, before any CPU has thought).
void SmartNoteLevel(const uint8_t* base);

// PIN BAR BY DAMAGE (cpu_pin_bar, 0-10; 0 the game's own): a wrestler a person plays gets a narrower kick-out zone
// the more damage he has taken (the game's zone x (1 - lever x 8 % x min(1, 1.5 x damage taken / total health)),
// never under the game's own smallest zone). Online the host's value counts (session property 0x1000F008).
int LocalPinBar();
void SetPinBar(int v);
int EffectivePinBar();

// cpu_difficulty.cpp's hooks: the reversal charge of kind 0-5 (standing strike, standing grapple, ground strike,
// ground grapple, finisher, foreign object) asked for the CPU's roll object `self` - the charge to use.
uint32_t SmartReversalCharge(uint8_t* base, uint32_t self, int kind, uint32_t charge);
// ... and a momentum gain (the stats block's pending gain, +148) just added: a CPU's, scaled.
void SmartMomentumGain(uint8_t* base, uint32_t stats, float before);

}  // namespace svr2011
