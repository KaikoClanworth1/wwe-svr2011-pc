// WWE SmackDown vs. Raw 2011 - Recomp Achievements (see recomp_launcher.h).

#include "recomp_launcher.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

#if defined(SVR2011_RECOMP_ACHIEVEMENTS)
#include <rl_achievements.h>
#endif

namespace svr2011::recomp_launcher {

#if defined(SVR2011_RECOMP_ACHIEVEMENTS)

namespace {

constexpr const char* kCatalogId = "wwe-svr2011-pc";  // recomplauncher.com/game/wwe-svr2011-pc

std::mutex g_mutex;
std::condition_variable g_wake, g_ended;
std::deque<std::function<void()>> g_jobs;
std::set<std::string> g_casual;  // reasons told
std::string g_presence;          // the last text, sent when the thread is up
bool g_running = false, g_stop = false, g_done = false;
std::atomic<bool> g_hide_toast{false};

void Post(std::function<void()> job) {
  {
    std::lock_guard lock(g_mutex);
    if (!g_running || g_stop) return;
    g_jobs.push_back(std::move(job));
  }
  g_wake.notify_one();
}

void Run(std::vector<Achievement> list, std::string version) {
  rl_ach_set_info(kCatalogId, version.c_str());
  for (const Achievement& a : list)
    rl_ach_native_define(a.id, a.title.c_str(), a.description.c_str(), a.gamerscore);
  rl_ach_init("x360", nullptr, nullptr);  // (may wait a moment for a busy pipe; keeps trying after)
  for (const Achievement& a : list)
    if (a.unlocked) rl_ach_native_earlier(a.id);
  std::unique_lock lock(g_mutex);
  for (;;) {
    // (about 60 a second: the library counts these as the game's frames)
    g_wake.wait_for(lock, std::chrono::milliseconds(16), [] { return g_stop || !g_jobs.empty(); });
    while (!g_jobs.empty()) {
      auto job = std::move(g_jobs.front());
      g_jobs.pop_front();
      lock.unlock();
      job();
      lock.lock();
    }
    const std::string presence = g_presence;
    const bool stop = g_stop;
    lock.unlock();
    if (!presence.empty()) rl_ach_presence(presence.c_str());  // (sends a change only, and again after a reconnect)
    rl_ach_frame();
    g_hide_toast = rl_ach_connected() && rl_ach_quiet_toasts();
    if (stop) break;
    lock.lock();
  }
  rl_ach_shutdown();  // (what waits goes out: 250 ms at most)
  g_hide_toast = false;
  lock.lock();
  g_done = true;
  g_ended.notify_all();
}

bool Has(const char* name) {
  const char* v = std::getenv(name);
  return v && *v;
}

}  // namespace

bool Start(std::vector<Achievement> achievements, const char* version) {
#if !defined(__ANDROID__)  // (Android: the session comes with the intent, which the library reads)
  if (!Has("RL_SESSION") && !Has("RL_ACH_TEST")) return false;  // (RL_ACH_TEST: the library's own Test Mode)
#endif
  {
    std::lock_guard lock(g_mutex);
    if (g_running) return true;
    g_running = true;
  }
  std::thread(Run, std::move(achievements), std::string(version)).detach();
  return true;
}

void Unlocked(uint32_t id) {
  Post([id] { rl_ach_native(id); });
}

void SaveLoaded() {
  Post([] { rl_ach_save_loaded(); });
}

void Casual(const char* reason) {
  {
    std::lock_guard lock(g_mutex);
    if (!g_running || !g_casual.insert(reason).second) return;
  }
  Post([r = std::string(reason)] { rl_ach_casual(r.c_str()); });
}

void Presence(const char* text) {
  std::lock_guard lock(g_mutex);
  g_presence = text;
}

bool HidesOurToast() { return g_hide_toast; }

void Stop() {
  std::unique_lock lock(g_mutex);
  if (!g_running || g_stop) return;
  g_stop = true;
  g_wake.notify_one();
  g_ended.wait_for(lock, std::chrono::milliseconds(500), [] { return g_done; });
}

#else  // (no library in this build: the Switch)

bool Start(std::vector<Achievement>, const char*) { return false; }
void Unlocked(uint32_t) {}
void SaveLoaded() {}
void Casual(const char*) {}
void Presence(const char*) {}
bool HidesOurToast() { return false; }
void Stop() {}

#endif

}  // namespace svr2011::recomp_launcher
