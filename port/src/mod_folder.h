// WWE SmackDown vs. Raw 2011 - which folders in Mods/<type> are mods: every reader of them asks here.
//
// A name starting with a dot is never a mod: the Mod Maker keeps ".<mod>.new" / ".<mod>.old" there while it replaces
// one (an install that was stopped leaves them behind, whole - the old copy played beside the new one), and the
// Universe shows' ".removed". The launcher, the Mod Maker's list and Android skip the same names.
#pragma once

#include <filesystem>

namespace svr2011 {

// A mod's folder, on or off.
inline bool IsModFolder(const std::filesystem::directory_entry& e) {
  std::error_code ec;
  const auto name = e.path().filename();
  return !name.empty() && name.native()[0] != '.' && e.is_directory(ec);
}

// One that's on ("disabled" in it: switched off in the launcher's or Android's Mods page).
inline bool IsModOn(const std::filesystem::directory_entry& e) {
  std::error_code ec;
  return IsModFolder(e) && !std::filesystem::exists(e.path() / "disabled", ec);
}

}  // namespace svr2011
