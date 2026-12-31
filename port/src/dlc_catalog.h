// WWE SmackDown vs. Raw 2011 - the installed DLC packages' info\catalog.dlc files the port writes (dlc.cpp calls
// these at start, before the game mounts the packages).
//
// The game gives each package a number from its catalog.dlc (u16 at +8) and a save keeps a bit per number of the
// packages that were there when it was saved (SaveData.dat 0x7DC60): a save naming a number no mounted package has
// isn't loaded ("Some save data cannot be used as Downloadable Content appears to be missing or damaged") and the
// game's first save writes a new game over it. So a catalog.dlc must never be left cut short: the port writes them
// (the Fan Axxess grant, the unlock_everything option) under a temporary name and renames it at the end, and
// Repair puts a whole one back at the next start when a write was cut short anyway.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace svr2011::dlc_catalog {

using Log = std::function<void(int level, const std::string& text)>;  // level 0 info, 1 warning, 2 error

// The port's own Fan Axxess package (hex "SVR2011PCFANAXXESSKEY").
constexpr char kFanPackage[] = "53565232303131504346414E4158584553534B4559";

// A whole catalog: "DLCC", its entries all inside the file.
bool Good(const std::filesystem::path& catalog);
// Written under <file>.svrtmp, renamed over <file> at the end: a cut write never stands as the file.
bool WriteWhole(const std::filesystem::path& file, const std::vector<uint8_t>& data);
// An entry of this type in the catalog (8 = FAN_AXXESS).
bool HasItemType(const std::filesystem::path& catalog, uint16_t type);

// At start, before the grant and the option (title_root = <user data>\0000000000000000\5451085D):
//  - leftovers of a cut write (*.svrtmp in a package's info) removed;
//  - a catalog.dlc that is gone, short, or doesn't start with DLCC gets its whole catalog.dlc.unlocks back (the
//    unlock option's copy, renamed: the option takes the keys out again if it is off);
//  - with neither whole: the port's own package's catalog written anew (it is known); a player's own package is
//    left as it is (logged) - never touched beyond putting back its .unlocks copy;
//  - a .unlocks copy that isn't whole beside a whole catalog: the port's own written anew, a player's removed
//    (putting it back would cut the catalog);
//  - the port's own header gone or not its 332 bytes: written anew.
// Returns how many packages were repaired.
int Repair(const std::filesystem::path& title_root, uint32_t title_id, const Log& log);

// The port's own Fan Axxess package when no installed one has FAN_AXXESS (catalog and header written whole).
void GrantFanAxxess(const std::filesystem::path& title_root, uint32_t title_id, const Log& log);

// unlock_everything off: the unlock keys (type 5) taken out of the catalogs with no files (Fan Axxess), the whole
// catalog kept as catalog.dlc.unlocks; on: put back. Each file written whole; a cut run is finished at the next.
void ApplyUnlockChoice(const std::filesystem::path& installed, bool all, const Log& log);

}  // namespace svr2011::dlc_catalog
