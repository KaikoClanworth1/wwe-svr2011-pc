// WWE SmackDown vs. Raw 2011 - saves that survive the game being ended while it saves (saves.cpp calls these).
//
// The runtime mounts a save from Saves\.mount\<name>\ and moves the file there over Saves\<name> when the game
// closes it, or at the next start when the game was ended first (ContentManager::SetFlatSavesRoot). Where the
// drive has no hard links (phone storage) the file there is a COPY made when the save is opened; a game ended
// while that copy, or the game's own write, is under way left a part of a file - and the next start put it over
// the good save. So:
//  - CheckLeftovers (before SetFlatSavesRoot): a file left in .mount that isn't whole by its own checksum is put
//    aside in Saves\.aside\<date> <name>\ (never deleted) and the save stays as it was.
//  - KeepSet (after it): the save set - SaveData.dat, the Created Superstars (.cas), the Paint Tool (.pt), their
//    .info headers and the port's .universe / .mods / .logos / .paint files, which belong together - is checked;
//    the last whole set is kept in Saves\.previous (only the files that changed are copied). A set with a damaged
//    file is put aside and the previous one brought back, all of it (never a mix of the two).
// Replays (.rec) and highlight reels (.scn) aren't in the set and their leftovers are taken as before: they stand
// alone and have no checksum known here.
// The set must agree with itself: each used record in SaveData.dat holds its Created Superstar's checksum - a .cas
// with another one (the game ended between the two saves) brings the previous set back; a missing .cas (deleted by
// the player, maybe) isn't brought back: a .previous that still has it is put aside once and the set taken anew.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace svr2011::save_safe {

using Log = std::function<void(int level, const std::string& text)>;  // level 0 info, 1 warning, 2 error

// The leftovers in <saves>\.mount that aren't whole, put aside. Returns how many.
int CheckLeftovers(const std::filesystem::path& saves, const Log& log);

struct SetResult {
  bool restored = false;     // the previous set was brought back (tell the player)
  bool damaged = false;      // a file is damaged and there was no whole previous set
  bool snapshot = false;     // .previous was brought up to date
  int copied = 0;            // files copied into .previous (the rest were unchanged)
  std::string why;           // the damaged file, for the log
};
SetResult KeepSet(const std::filesystem::path& saves, const Log& log);

// The records in <dir>\SaveData.dat against the Created Superstars there: `differ` records whose .cas has another
// checksum (the two saved by different saves), `missing` records with no .cas (deleted by the player, maybe).
struct Agreement {
  int differ = 0, missing = 0;
  std::string differ_why, missing_why;
  std::vector<int> missing_slots;
};
Agreement Agree(const std::filesystem::path& dir);

// Whole by its own checksum: SaveData.dat, *CreateSuperStar.cas, *PaintTool.pt by name; any other file is taken
// as whole (true, `checked` false).
bool Whole(const std::filesystem::path& file, const std::string& name, std::string* why, bool* checked = nullptr);

// A save the game turned down at its load (saves.cpp's sub_827237B0 hook: a DLC package it was saved with isn't
// installed, or its head or checksum is off). The game goes on with a new game, and its first save writes over
// the file, so the save set as it is on disk is kept once in Saves\.aside\<date> not loaded - <why>\ first:
//  - whole or not at all: made in Saves\.aside\.not loaded.tmp <date>\, renamed at the end (TidyNotLoaded removes
//    a half copy at the next start);
//  - not again for a SaveData.dat already kept, compared byte for byte;
//  - skipped (logged) when less than three times the set is free; a failure never blocks the game;
//  - the newest kKeepNotLoaded of them kept; an older one is deleted, and the log says when its SaveData.dat
//    isn't also in the save, .previous or another .aside folder. save_safe's own .aside folders aren't touched.
constexpr int kKeepNotLoaded = 3;
struct NotLoaded {
  enum class What { kKept, kAlready, kNoSave, kNoSpace, kFailed } what = What::kFailed;
  std::filesystem::path folder;  // the copy (kKept, kAlready)
  uint64_t bytes = 0;            // the set's size
};
struct NotLoadedTest {           // (host test only)
  int64_t free_bytes = -1;       // >= 0: taken as the free space
  int fail_after = -1;           // >= 0: the copy fails after this many files, as if the game were ended there
};
NotLoaded KeepNotLoaded(const std::filesystem::path& saves, const std::string& why, const Log& log,
                        const NotLoadedTest& test = {});
// What the player is told (empty: nothing - no SaveData.dat, so nothing is lost, e.g. a first start).
// answer: sub_827237B0's (3 = DLC missing, named in `names`; 1 = head or checksum off); `what`: KeepNotLoaded's.
std::string NotLoadedNotice(int answer, const std::string& names, NotLoaded::What what);
// Half copies of KeepNotLoaded (the game ended while it copied) removed. Returns how many.
int TidyNotLoaded(const std::filesystem::path& saves, const Log& log);

// The installed DLC packages (<user data>\0000000000000000\5451085D\00000002) with a number in `mask` (bit n =
// number n: the u16 at +8 of the package's info\catalog.dlc, as the game's mask in SaveData.dat at 0x7DC60): their
// names from the package's own header (Headers\00000002\<package>.header, UTF-16BE at +8, read even when the
// package's files are locked), shortened ("WWE SmackDown vs. Raw 2011 - Vol02" -> "Vol02"). A missing pack is
// usually not installed: then the game's own packs by their fixed numbers (KnownDlcName: "Vol02 (Lex Luger, ...)"),
// and "DLC <n>" for a number that is neither. One name per number.
std::vector<std::string> DlcNames(const std::filesystem::path& installed, uint32_t mask);
// The game's own DLC packs by their number (empty for another): 1 Fan Axxess, 2 Vol02, 3 Vol03, with what is in them.
std::string KnownDlcName(uint32_t number);

}  // namespace svr2011::save_safe
