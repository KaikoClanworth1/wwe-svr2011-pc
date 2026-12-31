// The Mod Maker on Android: the file dialogs (the Windows build's IFileDialog). Each call answers before it returns,
// like the Windows dialogs, so the pages' "pick, then go on" code stays as it is (shell.h RunModal).
// Plain paths in shared storage, not Android's document picker: that one hides a .svrmod until the media scanner has
// seen it and hands out content URIs the format code cannot open by name.
#pragma once

#include <string>
#include <vector>

namespace mm::android {

struct PickOptions {
  std::string title;
  // "*.png;*.jpg" as in a Windows filter row; "" or "*.*" = every file. Several rows: joined with ';'.
  std::string pattern;
  std::string start;     // the folder to open in ("" = the last one used, else Download)
  std::string name;      // save: the name offered
  std::string extension; // save: added when the typed name has none ("pac", without the dot)
};

std::string PickOpen(const PickOptions& o);                // "" = cancelled
std::vector<std::string> PickOpenMany(const PickOptions& o);
std::string PickSave(const PickOptions& o);                // asks before replacing a file
std::string PickFolder(const PickOptions& o);

}  // namespace mm::android
