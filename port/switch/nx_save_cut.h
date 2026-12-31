// A save cut short on purpose, once, never the player's own (tests; nx_main.cpp calls this from its file functions).
//
// With a folder Saves_cut_test on the card (a copy of Saves) the game takes its saves from there, and the first time it
// writes SaveData.dat over a save that is there it writes half and ends, as if it had been closed. The next start has to come
// up with a whole save (port/src/save_safe.h). cut_done.txt in the folder: it was done, no second time.
//
// Which file: by its whole path, compared again right before the write, and only the file opened under that path. No
// console code here, so a PC test can run it (tests/savecut/savecut.cpp).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace nx_save_cut {

class SaveCut {
 public:
  // `saves`: the test's folder, whole path, no / at its end.
  void Arm(const char* saves) {
    const int n = std::snprintf(mount_, sizeof(mount_), "%s/.mount/SaveData.dat/", saves);
    armed_ = saves[0] == '/' && n > 0 && n < int(sizeof(mount_)) && std::strstr(saves, "/Saves_cut_test") != nullptr;
  }
  bool armed() const { return armed_; }

  void Opened(int fd, const char* path, bool writes) {
    if (!armed_) return;
    std::lock_guard lock(mutex_);
    if (fd == fd_) fd_ = -1;  // (the number is another file's now)
    if (!writes || !Ours(path)) return;
    // Since the save was put in place: 1 is the copy the runtime makes for the game, 2 the game itself.
    ++opens_;
    fd_ = fd;
    std::snprintf(path_, sizeof(path_), "%s", path);
  }
  void Closed(int fd) {
    if (!armed_) return;
    std::lock_guard lock(mutex_);
    if (fd == fd_) fd_ = -1;
  }
  // The runtime moves the file from .mount over the save: a whole one is in place.
  void Renamed(const char* from) {
    if (!armed_) return;
    std::lock_guard lock(mutex_);
    if (Ours(from)) stored_ = true, opens_ = 0;
  }
  // Right before a write of n bytes: cut this one? True once.
  bool CutHere(int fd, size_t n) {
    if (!armed_) return false;
    std::lock_guard lock(mutex_);
    if (fd < 0 || fd != fd_ || !Ours(path_) || !stored_ || opens_ < 2 || n < 4096) return false;
    return armed_.exchange(false);
  }

 private:
  bool Ours(const char* path) const {
    if (!std::strncmp(path, "sdmc:", 5)) path += 5;
    return mount_[0] && !std::strncmp(path, mount_, std::strlen(mount_)) && !std::strstr(path, "..") && std::strlen(path) < sizeof(path_);
  }

  std::atomic<bool> armed_{false};
  std::mutex mutex_;
  char mount_[256] = {}, path_[512] = {};
  int fd_ = -1, opens_ = 0;
  bool stored_ = false;
};

}  // namespace nx_save_cut
