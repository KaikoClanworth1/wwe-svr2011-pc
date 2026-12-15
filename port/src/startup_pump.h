// Keeps the game window answering Windows while the port prepares mods at
// start (move packs, arena and superstar mods): that work runs on the UI
// thread before the app's event loop, and a window that reads no messages
// for 5 s is "Not Responding" - clicking it then lets Windows close the game
// (a slow first start on a hard drive with a cold file cache looked like a
// crash). SDL_PumpEvents reads the OS messages into SDL's queue; the event
// loop handles them once it runs.
//
// The same calls mark the start-up as busy (StartupBusy): the GPU's stuck
// watch (gpu_driver.cpp) doesn't count that time as the graphics driver's.
// And a long step can say what it does (StartupNote): on Android a note the
// phone shows over the still black game - 2.1.9 report b7f723: the first
// start after adding mods merged 48 move packs for minutes with no picture,
// the player closed it every time (each start merged again from the top) and
// the launcher blamed the phone's graphics driver.
#pragma once

#include <SDL3/SDL_events.h>
#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#endif

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>

namespace svr2011 {

// The UI thread (the one that runs the Install* calls), set by the app.
inline std::thread::id& StartupThread() {
  static std::thread::id id;
  return id;
}

namespace startup_detail {
inline int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
inline std::atomic<int64_t>& BusyAt() {  // (the last KeepWindowAlive on the startup thread)
  static std::atomic<int64_t> at{0};
  return at;
}
inline std::mutex& NoteMutex() {
  static std::mutex m;
  return m;
}
inline std::string& Note() {
  static std::string note;
  return note;
}
inline int64_t& NoteShownAt() {
  static int64_t at = 0;
  return at;
}
inline int64_t& NoteSetAt() {
  static int64_t at = 0;
  return at;
}
// Set by startup_bar.h: the loading bar is installed / has been drawn. It names the step itself, and the toast lay
// right over that name (Fold, 15 Dec): so the note is only for a start without the bar.
inline std::atomic<bool>& BarInstalled() {
  static std::atomic<bool> installed{false};
  return installed;
}
inline std::atomic<bool>& BarDrawn() {
  static std::atomic<bool> drawn{false};
  return drawn;
}
// (a long toast lasts 3.5 s: shown again every 3 s while the step runs, it stays up)
inline void ShowNote(bool force) {
#if defined(__ANDROID__)
  std::lock_guard lock(NoteMutex());
  if (Note().empty()) return;
  const int64_t now = NowMs();
  if (BarDrawn()) return;
  if (force) NoteSetAt() = now;
  if (BarInstalled() && now - NoteSetAt() < 1500) return;  // (the bar comes within 0.7 s, else KeepWindowAlive asks again)
  if (!force && now - NoteShownAt() < 3000) return;
  NoteShownAt() = now;
  SDL_ShowAndroidToast(Note().c_str(), 1, -1, 0, 0);
#else
  (void)force;
#endif
}
}  // namespace startup_detail

// True while the start-up prepares mods (a KeepWindowAlive in the last 5 s).
inline bool StartupBusy() {
  const int64_t at = startup_detail::BusyAt().load();
  return at && startup_detail::NowMs() - at < 5000;
}

// What a long start-up step does, for the player ("" when it's done). Shown at once, then kept up by
// KeepWindowAlive (Android only: elsewhere the window answers and the log says it).
inline void StartupNote(std::string text) {
  {
    std::lock_guard lock(startup_detail::NoteMutex());
    startup_detail::Note() = std::move(text);
  }
  startup_detail::ShowNote(true);
}

// ---- The start-up's progress report (one report, three readers: the log, the loading bar over the still black
// window - startup_bar.h - and, in an install-only run, lines in a progress file the launcher's Preinstall view
// follows - preinstall.h).
// A step says its name and, where it really loops, how many items it has; each item says its number and name. No
// percentages are made up: a step without a count has none. Called on the startup thread; read from any.
struct StartupProgress {
  std::string step;       // "Installing mods", "" = nothing running
  std::string item;       // the item's name ("" = none)
  int done = 0, total = 0;  // item `done` of `total` (total 0: the step has no count)
  int64_t step_started_ms = 0, started_ms = 0;  // (steady clock: this step's start, the first step's)
  uint32_t serial = 0;    // (goes up at every change)
  std::string failed;     // lines "name: reason", one per failed item so far ('\n' between)
};
namespace startup_detail {
inline StartupProgress& Progress() {
  static StartupProgress p;
  return p;
}
// (set once by the app before the steps: called at every change, on the startup thread)
inline void (*&ProgressSink())(const StartupProgress&) {
  static void (*sink)(const StartupProgress&) = nullptr;
  return sink;
}
// (set by startup_bar.h: paints the window with the loading bar, on the startup thread)
inline void (*&PaintHook())() {
  static void (*paint)() = nullptr;
  return paint;
}
inline void Changed() {  // (NoteMutex held)
  StartupProgress& p = Progress();
  ++p.serial;
  if (auto* sink = ProgressSink()) sink(p);
}
// After a change, outside the lock. A new step is painted at once; items by KeepWindowAlive's 100 ms beat (a paint
// can wait for the screen's refresh: never one per item).
inline void AfterChange(bool paint_now) {
  if (std::this_thread::get_id() != StartupThread()) return;
  // (test aid: SVR2011_TEST_STARTUP_SLOW=<ms> - every change takes that long, so a short start can be looked at)
  static const int slow = [] {
    const char* v = std::getenv("SVR2011_TEST_STARTUP_SLOW");
    return v ? std::atoi(v) : 0;
  }();
  if (paint_now || slow)
    if (auto* paint = PaintHook()) paint();
  if (slow > 0) std::this_thread::sleep_for(std::chrono::milliseconds(slow));
}
}  // namespace startup_detail

inline StartupProgress StartupProgressNow() {
  std::lock_guard lock(startup_detail::NoteMutex());
  return startup_detail::Progress();
}
// "Installing mods 12 of 40: Sabu" / "Preparing movies" - the one wording every reader shows.
inline std::string StartupProgressText(const StartupProgress& p) {
  std::string t = p.step;
  if (p.total > 0) t += " " + std::to_string(p.done) + " of " + std::to_string(p.total);
  if (!p.item.empty()) t += ": " + p.item;
  return t;
}
// A step begins (total 0: no count). "" ends the report.
inline void StartupStep(std::string step, int total = 0) {
  {
  std::lock_guard lock(startup_detail::NoteMutex());
  StartupProgress& p = startup_detail::Progress();
  const int64_t now = startup_detail::NowMs();
  if (!p.started_ms) p.started_ms = now;
  p.step = std::move(step), p.item.clear(), p.done = 0, p.total = total, p.step_started_ms = now;
  startup_detail::Changed();
  }
  startup_detail::AfterChange(true);
}
// Item `done` (1-based) of the step's total begins.
inline void StartupItem(int done, std::string item = {}) {
  {
  std::lock_guard lock(startup_detail::NoteMutex());
  StartupProgress& p = startup_detail::Progress();
  p.done = done, p.item = std::move(item);
  startup_detail::Changed();
  }
  startup_detail::AfterChange(false);
}
// An item that could not be prepared (the step goes on): kept for the end of the Preinstall view.
inline void StartupFailed(const std::string& name, const std::string& reason) {
  std::lock_guard lock(startup_detail::NoteMutex());
  StartupProgress& p = startup_detail::Progress();
  const std::string line = name + ": " + reason;
  // (once each: a step that runs several times - the Custom Movies scan - names the same file every time)
  if (("\n" + p.failed + "\n").find("\n" + line + "\n") != std::string::npos) return;
  if (!p.failed.empty()) p.failed += '\n';
  p.failed += line;
  startup_detail::Changed();
}
// Cheap enough to call per file: pumps at most every 100 ms, only on the
// startup thread.
inline void KeepWindowAlive() {
  if (std::this_thread::get_id() != StartupThread()) return;
  using clock = std::chrono::steady_clock;
  static clock::time_point last;
  const auto now = clock::now();
  if (now - last < std::chrono::milliseconds(100)) return;
  last = now;
  startup_detail::BusyAt() = startup_detail::NowMs();
  SDL_PumpEvents();
  startup_detail::ShowNote(false);
  if (auto* paint = startup_detail::PaintHook()) paint();  // (the loading bar: startup_bar.h)
}

}  // namespace svr2011
