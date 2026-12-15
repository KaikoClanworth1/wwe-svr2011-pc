// An install-only run for the launcher's Preinstall button (user, 15 Dec 2026: "to allow users to install all
// selected mods without launching the game").
//
// The launcher starts the game with SVR2011_PREINSTALL=<progress file> (and SVR2011_WINDOW_HIDDEN=1,
// SVR2011_AUDIO_MUTE=1: no window, no sound). The start-up runs its own steps - the same code a normal start
// runs, so what it prepares is what the next start finds up to date - and reports them (startup_pump.h) as lines
// appended to that file:
//   start
//   step<TAB>done<TAB>total<TAB>step name<TAB>item name      (total 0: the step has no count)
//   failed<TAB>name: reason                                 (an item that could not be prepared; the run goes on)
//   done | cancelled                                        (the last line; then the process ends)
// The process ends before the game's own code starts: no save is opened by the game, nothing goes online.
// Cancel: the launcher makes <progress file>.cancel; the run sees it within a quarter second at its next beat
// (KeepWindowAlive) and ends there. That is no safer than the player closing the game at that moment - every
// step has to stand a stop anywhere (its stamp written last), which the hard-stop tests check.
#pragma once

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#if defined(_WIN32)
#include <windows.h>
#endif

#include <rex/logging.h>

#include "startup_pump.h"

namespace svr2011::preinstall {

inline std::filesystem::path& File() {
  static std::filesystem::path file;
  return file;
}
inline bool On() { return !File().empty(); }

inline void Line(const std::string& line) {
  std::ofstream out(File(), std::ios::binary | std::ios::app);
  out << line << "\n";
}

[[noreturn]] inline void End() {
  rex::FlushLogging();
#if defined(_WIN32)
  TerminateProcess(GetCurrentProcess(), 0);  // (as the window's close: svr2011_app.cpp OnClosing)
#endif
  std::_Exit(0);
}

// Before the start-up steps.
inline void Begin() {
  const char* v = std::getenv("SVR2011_PREINSTALL");
  if (!v || !*v) return;
  File() = std::filesystem::u8path(v);
  Line("start");
  REXLOG_INFO("[svr2011] preinstall: an install-only run - the start-up's steps, then the process ends before the "
              "game's code starts (progress in {})", File().string());
}

// Every change of the report (the app's sink).
inline void Report(const StartupProgress& p) {
  if (!On() || p.step.empty()) return;
  Line("step\t" + std::to_string(p.done) + "\t" + std::to_string(p.total) + "\t" + p.step + "\t" + p.item);
}

// The startup thread's beat (in place of the loading bar's paint): the launcher's Cancel.
inline void Tick() {
  using clock = std::chrono::steady_clock;
  static clock::time_point last;
  const auto now = clock::now();
  if (now - last < std::chrono::milliseconds(250)) return;
  last = now;
  std::error_code ec;
  std::filesystem::path cancel = File();
  cancel += ".cancel";
  if (!std::filesystem::exists(cancel, ec)) return;
  REXLOG_INFO("[svr2011] preinstall: cancelled by the launcher ({})", StartupProgressText(StartupProgressNow()));
  Line("cancelled");
  End();
}

// After the last step: the failed items, "done", and the process ends - before LaunchModule.
[[noreturn]] inline void Finish() {
  const StartupProgress p = StartupProgressNow();
  size_t at = 0, failed = 0;
  while (at < p.failed.size()) {
    size_t end = p.failed.find('\n', at);
    if (end == std::string::npos) end = p.failed.size();
    Line("failed\t" + p.failed.substr(at, end - at));
    ++failed;
    at = end + 1;
  }
  REXLOG_INFO("[svr2011] preinstall: done ({} failed) - ending before the game's code starts", failed);
  Line("done");
  End();
}

}  // namespace svr2011::preinstall
