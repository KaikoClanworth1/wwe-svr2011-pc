// WWE SmackDown vs. Raw 2011 - Recomp Achievements (RecompLauncher).
//
// Started from RecompLauncher (it sets RL_SESSION), the game tells it the Xbox 360 achievements it has, each one as
// it is unlocked, and what the player is doing (the "now playing" line on their profile), over a local pipe; the
// launcher does the accounts, the leaderboards and the unlock message (the game's own is hidden while it does).
// Started any other way nothing runs: no thread, no connection. The library: third_party/recomp-achievements.
//
// Its calls are made on one thread of our own, so the game never waits for the launcher. No SDK headers here: the
// file builds alone (tools/dev/recomp_achievements_test.py).

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace svr2011::recomp_launcher {

struct Achievement {
  uint32_t id = 0;
  std::string title, description;
  uint32_t gamerscore = 0;
  bool unlocked = false;  // (before this start: kept, but never Ranked)
};

// Once, when the achievements and the saved unlocks are read. False: not started from RecompLauncher.
bool Start(std::vector<Achievement> achievements, const char* version);
// Any thread; nothing when not started. They keep their order.
void Unlocked(uint32_t id);
void SaveLoaded();
void Casual(const char* reason);    // from now on nothing counts as Ranked (told once a reason)
void Presence(const char* text);    // (also before Start: the last one is sent then)
bool HidesOurToast();               // the launcher shows the unlock message
// The game closes: what is left is sent (a moment at most).
void Stop();

}  // namespace svr2011::recomp_launcher
