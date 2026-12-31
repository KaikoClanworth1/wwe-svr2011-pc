// WWE SmackDown vs. Raw 2011 - the team, handicap and more-people matches of MORE MATCHES (switch team_matches): which
// people on which match. The first 21 rows are based on Chanakya's match tools; the others are made from two lists, the
// teams (kTeamShapes) and the kinds of match (kTeamKinds). match_types.cpp puts them in the menus and sets them up
// (docs/MATCH_TYPES_RESEARCH.md, "Team and handicap matches").
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <string>

#include "match_tools.h"

namespace svr2011 {

struct TeamShape {
  uint32_t in;  // the list (menu group: 06 ONE ON ONE, 07 TWO ON TWO, 08 TRIPLE THREAT, 09 FATAL-4-WAY, 0A 6-MAN, 0B HANDICAP)
  uint8_t people, team[6];
  const char *name, *about;
  uint32_t kinds;  // the new rows: bits of TeamKind (those not of the game's own and not among the first 21)
};
enum TeamKind : int { kTeamNormal, kTeamTable, kTeamLadder, kTeamTlc, kTeamCell, kTeamCage, kTeamChamber, kTeamExtreme, kTeamNoDq,
                      kTeamSubmission, kTeamLastMan, kTeamInferno, kTeamKindCount };
struct TeamKindText {
  const char *name, *about;
};
constexpr TeamKindText kTeamKinds[kTeamKindCount] = {
    {"", "All in the ring at once."},
    {" TABLE", "Put an opponent through a table."},
    {" LADDER", "Climb a ladder and pull down the prize."},
    {" TLC", "Tables, ladders and chairs: pull down the prize."},
    {" CELL", "Inside Hell in a Cell."},
    {" CAGE", "Get out of the steel cage."},
    {" CHAMBER", "In the Elimination Chamber: two start, the pods open one by one, and the last one left wins."},
    {" EXTREME RULES", "No disqualifications, and weapons."},
    {" NO DQ", "No disqualifications and no count-outs."},
    {" SUBMISSION", "Only a submission wins."},
    {" LAST MAN", "Keep your opponent down for a count of ten."},
    {" INFERNO", "Set your opponent on fire."},
};
constexpr uint32_t TeamKindBits(std::initializer_list<TeamKind> k) {
  uint32_t bits = 0;
  for (const TeamKind b : k) bits |= 1u << b;
  return bits;
}
// Not made: LAST MAN for five and six (in Three Stages it never ended with six), INFERNO in teams (tag matches crashed with
// its ring), EXTREME RULES for five and six (its loading crashed with six: NO DQ there).
constexpr uint32_t kTeamKindsOfFive = TeamKindBits({kTeamTable, kTeamTlc, kTeamCage, kTeamChamber, kTeamNoDq, kTeamSubmission});
constexpr uint32_t kTeamKindsOfFew = TeamKindBits({kTeamCage, kTeamChamber, kTeamExtreme, kTeamSubmission, kTeamLastMan});
constexpr uint32_t kTeamKindsOfSix = kTeamKindsOfFive | TeamKindBits({kTeamNormal, kTeamLadder, kTeamCell});
constexpr TeamShape kTeamShapes[] = {
    {0x06, 2, {0, 1}, "1 VS 1", "One on one.", TeamKindBits({kTeamChamber})},
    {0x07, 4, {0, 1, 0, 1}, "2 VS 2", "Two teams of two.", TeamKindBits({kTeamChamber, kTeamSubmission, kTeamLastMan})},
    {0x08, 3, {0, 1, 2}, "3-WAY", "Three superstars, each on their own.", TeamKindBits({kTeamChamber, kTeamSubmission, kTeamLastMan, kTeamInferno})},
    {0x09, 4, {0, 1, 2, 3}, "4-WAY", "Four superstars, each on their own.", TeamKindBits({kTeamChamber, kTeamSubmission, kTeamLastMan, kTeamInferno})},
    {0x09, 5, {0, 1, 2, 3, 4}, "5-WAY", "Five superstars, each on their own.", kTeamKindsOfFive},
    // (6-WAY: BATTLE ROYAL, CELL, LADDER and CHAMBER are the game's own)
    {0x0A, 6, {0, 1, 2, 3, 4, 5}, "6-WAY", "Six superstars, each on their own.",
     TeamKindBits({kTeamNormal, kTeamTable, kTeamTlc, kTeamCage, kTeamNoDq, kTeamSubmission})},
    {0x0A, 6, {0, 1, 0, 1, 0, 1}, "3 VS 3", "Two teams of three.", kTeamKindsOfFive & ~TeamKindBits({kTeamChamber})},
    {0x0A, 6, {0, 1, 2, 0, 1, 2}, "2 VS 2 VS 2", "Three teams of two.", kTeamKindsOfFive},
    {0x0B, 3, {0, 1, 1}, "1 ON 2", "You against two opponents.", kTeamKindsOfFew},
    {0x0B, 4, {0, 1, 1, 1}, "1 ON 3", "You against three opponents.", kTeamKindsOfFew},
    {0x0B, 5, {0, 1, 1, 1, 1}, "1 ON 4", "You against four opponents.", kTeamKindsOfFive},
    {0x0B, 5, {0, 1, 0, 1, 1}, "2 ON 3", "Two against three.", kTeamKindsOfFive},
    {0x0B, 6, {0, 1, 1, 1, 1, 1}, "1 ON 5", "You against five opponents.", kTeamKindsOfSix},
    {0x0B, 6, {0, 1, 0, 1, 1, 1}, "2 ON 4", "Two against four.", kTeamKindsOfSix},
};

struct TeamRow {
  uint32_t in, rule;
  uint8_t people, team[6];
  bool tornado;     // a tag match made one: option +14 and +58 0, +36 1
  int rules_of;     // the option rules (+1..+32) of that match, -1 its own
  uint32_t select;  // the match whose select screen it takes (0: its own): five people in a six-person match
  bool proven;      // played in the game (kProvenTeamRows): the only ones fit for an online session, which offers none of them yet
  int shape = -1, kind = -1;  // (kTeamShapes, kTeamKinds; kind -1: one of the first 21)
  bool held = false;  // known to go wrong (kHeldBackTeamRows): not offered (TeamRowOn)
};
constexpr size_t kFirstTeamRows = 21;
constexpr TeamRow kTeamRowsByHand[kFirstTeamRows] = {
    {0x0A, 0x08, 6, {0, 1, 2, 0, 1, 2}, true, -1, 0x00, false},  // 2 VS 2 VS 2
    {0x0A, 0x35, 6, {0, 1, 2, 0, 1, 2}, false, -1, 0x00, false},  // 2 VS 2 VS 2 CELL
    {0x0A, 0x4C, 6, {0, 1, 2, 0, 1, 2}, false, -1, 0x00, false},  // 2 VS 2 VS 2 LADDER
    {0x0A, 0x35, 6, {0, 1, 0, 1, 0, 1}, false, -1, 0x00, false},  // 3 VS 3 CELL
    {0x0A, 0x4C, 6, {0, 1, 0, 1, 0, 1}, false, -1, 0x00, false},  // 3 VS 3 LADDER
    {0x0B, 0x46, 3, {0, 1, 1, 0, 0, 0}, false, -1, 0x00, false},  // 1 ON 2 TABLE
    {0x0B, 0x39, 3, {0, 1, 1, 0, 0, 0}, false, -1, 0x00, false},  // 1 ON 2 LADDER
    {0x0B, 0x4A, 3, {0, 1, 1, 0, 0, 0}, false, -1, 0x00, false},  // 1 ON 2 TLC
    {0x0B, 0x33, 3, {0, 1, 1, 0, 0, 0}, false, -1, 0x00, false},  // 1 ON 2 CELL
    {0x0B, 0x47, 4, {0, 1, 1, 1, 0, 0}, false, -1, 0x00, false},  // 1 ON 3 TABLE
    {0x0B, 0x3A, 4, {0, 1, 1, 1, 0, 0}, false, -1, 0x00, false},  // 1 ON 3 LADDER
    {0x0B, 0x4B, 4, {0, 1, 1, 1, 0, 0}, false, -1, 0x00, false},  // 1 ON 3 TLC
    {0x0B, 0x34, 4, {0, 1, 1, 1, 0, 0}, false, -1, 0x00, false},  // 1 ON 3 CELL
    {0x0B, 0x13, 5, {0, 1, 1, 1, 1, 0}, true, -1, 0x00, false},  // 1 ON 4
    {0x0B, 0x4C, 5, {0, 1, 1, 1, 1, 0}, false, -1, 0x13, false},  // 1 ON 4 LADDER
    {0x0B, 0x35, 5, {0, 1, 1, 1, 1, 0}, false, -1, 0x13, false},  // 1 ON 4 CELL
    {0x0B, 0x4C, 5, {0, 1, 0, 1, 1, 0}, false, -1, 0x13, false},  // 2 ON 3 LADDER
    {0x0B, 0x35, 5, {0, 1, 0, 1, 1, 0}, false, -1, 0x13, false},  // 2 ON 3 CELL
    {0x09, 0x13, 5, {0, 1, 2, 3, 4, 5}, true, 0x0E, 0x00, false},  // 5-WAY
    {0x09, 0x4C, 5, {0, 1, 2, 3, 4, 5}, false, -1, 0x13, false},  // 5-WAY LADDER
    {0x09, 0x35, 5, {0, 1, 2, 3, 4, 5}, false, -1, 0x13, false},  // 5-WAY CELL
};

constexpr int TeamShapeOf(const TeamRow& r) {
  for (size_t s = 0; s < std::size(kTeamShapes); ++s)
    if (kTeamShapes[s].in == r.in && kTeamShapes[s].people == r.people && std::equal(r.team, r.team + r.people, kTeamShapes[s].team)) return int(s);
  return -1;
}
constexpr int TeamCount(const TeamRow& r) { return 1 + *std::max_element(r.team, r.team + r.people); }

// A row of a shape and a kind: the match it is played as is the game's own of that kind with as many people, or the
// nearest one below (its missing start places come from the six-man battle royal: match_types.cpp, sub_822AD738).
constexpr TeamRow MakeTeamRow(int shape, TeamKind kind) {
  const TeamShape& s = kTeamShapes[shape];
  const auto by = [&](uint32_t two, uint32_t three, uint32_t four, uint32_t six) {
    return s.people == 2 ? two : s.people == 3 ? three : s.people == 4 ? four : six;
  };
  TeamRow r{s.in, 0, s.people, {}, false, -1, 0, false, shape, int(kind)};
  std::copy(s.team, s.team + 6, r.team);
  const bool teams = TeamCount(r) < int(s.people);
  switch (kind) {
    case kTeamTable: r.rule = by(0x44, 0x46, 0x47, 0x47); break;
    case kTeamLadder: r.rule = by(0x37, 0x39, 0x3A, 0x4C); break;
    case kTeamTlc: r.rule = by(0x48, 0x4A, 0x4B, 0x4B); break;
    case kTeamCell: r.rule = by(0x31, 0x33, 0x34, 0x35); break;
    case kTeamCage: r.rule = by(0x3C, 0x3E, 0x3F, 0x3F); break;
    case kTeamChamber: r.rule = teams ? 0x28 : 0x27; break;
    case kTeamExtreme: r.rule = by(0x4D, 0x4F, 0x50, 0x50); break;
    default:  // (a normal match; for five and six people the tag match made a tornado one, as 5-WAY)
      r.rule = s.people == 5 ? 0x13 : by(0x00, 0x0D, 0x0E, 0x08);
      if (s.people > 4) r.tornado = true, r.rules_of = 0x0E;
      break;
  }
  // (the select screen of as many people: 0x31 and 0x35 are one on one's and six people's, 0x13 the only one of five)
  const uint32_t own = r.rule == 0x27 || r.rule == 0x28 || r.rule == 0x35 || r.rule == 0x4C || r.rule == 0x08 ? 6 : r.rule == 0x13 ? 5 : std::min<uint32_t>(s.people, 4);
  if (own != s.people) r.select = s.people == 5 ? 0x13 : by(0x31, 0x0D, 0x0E, 0x35);
  return r;
}

constexpr size_t kTeamRowCount = [] {
  size_t n = kFirstTeamRows;
  for (const TeamShape& s : kTeamShapes)
    for (int k = 0; k < kTeamKindCount; ++k) n += s.kinds >> k & 1;
  return n;
}();
// Played (30 Dec, on the PC but for 9, on a Galaxy A51; all but 44 with the rematch): the right people and teams, the judge's
// own winner, the results. A test aid brought the ends on: nobody has broken a table or taken the prize himself in one yet.
// 1 ON 3 TABLE; 6-WAY TABLE, TLC, CAGE, SUBMISSION; 1 ON 5 LADDER.
constexpr size_t kProvenTeamRows[] = {9, 40, 41, 42, 44, 80};
// Known to go wrong: offered to nobody (Main, 30 Dec: all others are offered, played or not). Row numbers, as MATCH_ORDER.txt's.
constexpr std::array<size_t, 0> kHeldBackTeamRows = {};
constexpr std::array<TeamRow, kTeamRowCount> kTeamRows = [] {
  std::array<TeamRow, kTeamRowCount> out{};
  size_t n = 0;
  for (const TeamRow& r : kTeamRowsByHand) out[n] = r, out[n].shape = TeamShapeOf(r), ++n;
  for (size_t s = 0; s < std::size(kTeamShapes); ++s)
    for (int k = 0; k < kTeamKindCount; ++k)
      if (kTeamShapes[s].kinds >> k & 1) out[n++] = MakeTeamRow(int(s), TeamKind(k));
  for (const size_t row : kProvenTeamRows) out[row].proven = true;
  for (const size_t row : kHeldBackTeamRows) out[row].held = true;
  return out;
}();
static_assert([] {
  for (const TeamRow& r : kTeamRows)
    if (r.shape < 0) return false;
  return true;
}());
// (the numbers above are the ones that were played: a new row in the middle would move them)
static_assert(kTeamRows[9].rule == 0x47 && kTeamRows[9].people == 4 && kTeamRows[40].kind == kTeamTable && kTeamRows[41].kind == kTeamTlc && kTeamRows[42].kind == kTeamCage &&
              kTeamRows[44].kind == kTeamSubmission && kTeamRows[80].kind == kTeamLadder && kTeamRows[80].people == 6 &&
              TeamCount(kTeamRows[80]) == 2 && TeamCount(kTeamRows[44]) == 6);

// String ids: the first 21 rows' are in match_tools.cpp's table; the others' and the shapes' (a list of their own) here.
constexpr uint32_t kMoreTeamText = 0x0FA0B300, kTeamShapeText = 0x0FA0B400;
static_assert(kFirstTeamRows * 2 == kTeamTextLast - kTeamText + 1);
static_assert(kMoreTeamText + kTeamRowCount * 2 <= kTeamShapeText);
constexpr uint32_t TeamRowText(size_t row) {
  return row < kFirstTeamRows ? kTeamText + uint32_t(2 * row) : kMoreTeamText + uint32_t(2 * (row - kFirstTeamRows));
}
// The text of an id of kMoreTeamText / kTeamShapeText ("" : not one).
inline std::string TeamMatchText(uint32_t id) {
  if (id >= kTeamShapeText && id < kTeamShapeText + 2 * std::size(kTeamShapes)) {
    const TeamShape& s = kTeamShapes[(id - kTeamShapeText) / 2];
    return id & 1 ? s.about : s.name;
  }
  if (id < kMoreTeamText || id >= TeamRowText(kTeamRowCount)) return {};
  const TeamRow& r = kTeamRows[kFirstTeamRows + (id - kMoreTeamText) / 2];
  const TeamShape& s = kTeamShapes[r.shape];
  const TeamKindText& k = kTeamKinds[r.kind];
  return id & 1 ? std::string(s.about) + " " + k.about : std::string(s.name) + k.name;
}

}  // namespace svr2011
