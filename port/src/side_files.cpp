// The match recording was written and flushed once a second on the game's thread: on a hard disk that stalls the picture stood still with it
// (hctp-baseline, 26 Dec 2026: with the log on a thread of its own two frames of 270 ms were left in 173 readings, both at a stall).
// SVR2011_LOG_DIRECT=1: written at once by the caller, as before, for comparing (log_thread.cpp has the same switch).
#include "side_files.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

namespace svr2011 {
namespace {

enum class Kind { Write, Append, Close, Work };

struct Job {
  Kind kind = Kind::Write;
  FILE* file = nullptr;
  std::filesystem::path path;
  std::string bytes;
  std::function<void()> work = {};
};

struct Queue {
  std::mutex mutex;
  std::vector<Job> jobs;
  std::atomic<uint64_t> added{0}, done{0};
  std::atomic<bool> hurry{false};
};

void Do(const Job& j) {
  if (j.kind == Kind::Append) {
    if (FILE* f = std::fopen(j.path.string().c_str(), "ab")) std::fwrite(j.bytes.data(), 1, j.bytes.size(), f), std::fclose(f);
  } else if (j.kind == Kind::Close) {
    std::fclose(j.file);
  } else if (j.kind == Kind::Work) {
    j.work();
  } else {
    std::fwrite(j.bytes.data(), 1, j.bytes.size(), j.file);
  }
}

void Run(Queue& q) {
  // Test aid: SVR2011_TEST_SLOW_DISK=<ms> - each round of writing takes that much longer.
  static const int slow = [] { const char* v = std::getenv("SVR2011_TEST_SLOW_DISK"); return v ? std::atoi(v) : 0; }();
  std::vector<Job> now;
  for (;;) {
    for (int i = 0; i < 50 && !q.hurry.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    q.hurry = false;
    {
      std::lock_guard lock(q.mutex);
      now.swap(q.jobs);
    }
    if (slow > 0 && !now.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(slow));
    std::set<FILE*> open;
    for (const Job& j : now) {
      try {
        Do(j);
      } catch (...) {  // (a path the system refuses: this one is lost, the game goes on)
      }
      if (j.kind == Kind::Write) open.insert(j.file);
      if (j.kind == Kind::Close) open.erase(j.file);
    }
    for (FILE* f : open) std::fflush(f);  // (a hung game that is killed keeps its last second)
    q.done.fetch_add(now.size());
    now.clear();
  }
}

Queue& Files() {
  // (never freed: its thread runs until the process ends)
  static Queue& q = *[] {
    auto* made = new Queue;
    std::thread([made] { Run(*made); }).detach();
    std::atexit(SideFilesWritten);
    return made;
  }();
  return q;
}

std::atomic<Queue*> g_files{nullptr};  // (for SideFilesWritten: set once something was queued)

void Add(Job job) {
  static const bool direct = [] { const char* v = std::getenv("SVR2011_LOG_DIRECT"); return v && *v == '1'; }();
  if (direct) {
    Do(job);
    if (job.kind == Kind::Write) std::fflush(job.file);
    return;
  }
  Queue& q = Files();
  std::lock_guard lock(q.mutex);
  q.jobs.push_back(std::move(job));
  q.added.fetch_add(1);
  g_files = &q;
}

}  // namespace

void WriteLater(FILE* file, std::string bytes) {
  if (file) Add({Kind::Write, file, {}, std::move(bytes)});
}

void AppendLater(const std::filesystem::path& file, std::string bytes) { Add({Kind::Append, nullptr, file, std::move(bytes)}); }

void CloseLater(FILE* file) {
  if (file) Add({Kind::Close, file, {}, {}});
}

void DoLater(std::function<void()> work) { Add({Kind::Work, nullptr, {}, {}, std::move(work)}); }

void SideFilesWritten() {
  Queue* q = g_files.load();
  if (!q) return;
  const uint64_t want = q->added.load();
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (q->done.load() < want && std::chrono::steady_clock::now() < until) {
    q->hurry = true;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

}  // namespace svr2011
