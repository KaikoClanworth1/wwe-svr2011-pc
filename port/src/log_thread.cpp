// The log file is written by a thread of its own. The SDK's file sink writes and flushes every line on the thread that logs it, under one
// lock: on a hard disk that stalls now and then (0.5 to 2 s seen), the game stood still with it - 14 of 84 readings with a long frame with the
// log on such a disk, 1 of 83 with it on an SSD (hctp-baseline, 25 Dec 2026).
// A line is copied into a queue; the thread hands the lines to the SDK's own sink, so the file, its pattern and its rotation stay as they
// were. The loggers no longer flush at each line; rex::FlushLogging() (crash reports, every way the game ends) waits until all is written.
// SVR2011_LOG_DIRECT=1: as before, for comparing.
#include "log_thread.h"

#include <rex/logging.h>

#include <spdlog/sinks/sink.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <typeinfo>

namespace svr2011 {
namespace {

constexpr size_t kMostLines = 50000;  // (waiting; past it lines are left out and counted - the game never waits)
constexpr auto kLongestWait = std::chrono::seconds(3);

struct Line {
  spdlog::log_clock::time_point time;
  spdlog::level::level_enum level = spdlog::level::info;
  size_t thread = 0;
  std::string name, text;
};

class QueueSink final : public spdlog::sinks::sink {
 public:
  explicit QueueSink(spdlog::sink_ptr file) : file_(std::move(file)) { std::thread([this] { Run(); }).detach(); }

  void log(const spdlog::details::log_msg& msg) override {
    Line l;
    l.time = msg.time, l.level = msg.level, l.thread = msg.thread_id;
    l.name.assign(msg.logger_name.data(), msg.logger_name.size());
    l.text.assign(msg.payload.data(), msg.payload.size());
    {
      std::lock_guard lock(mutex_);
      if (lines_.size() >= kMostLines) {
        ++left_out_;
        return;
      }
      lines_.push_back(std::move(l));
      added_.fetch_add(1, std::memory_order_release);
    }
    wake_.notify_one();
  }

  // (only rex::FlushLogging comes here. No lock taken: a crash may have happened under it)
  void flush() override {
    if (std::this_thread::get_id() == writer_.load()) return;
    const uint64_t want = added_.load(std::memory_order_acquire);
    const auto until = std::chrono::steady_clock::now() + kLongestWait;
    while (written_.load(std::memory_order_acquire) < want && std::chrono::steady_clock::now() < until)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  void set_pattern(const std::string& pattern) override { file_->set_pattern(pattern); }
  void set_formatter(std::unique_ptr<spdlog::formatter> f) override { file_->set_formatter(std::move(f)); }

 private:
  void Write(const Line& l) {
    spdlog::details::log_msg msg;
    msg.time = l.time, msg.level = l.level, msg.thread_id = l.thread;
    msg.logger_name = spdlog::string_view_t(l.name.data(), l.name.size());
    msg.payload = spdlog::string_view_t(l.text.data(), l.text.size());
    try {
      file_->log(msg);
    } catch (...) {  // (a full disk: the line is lost, the game goes on)
    }
  }

  void Run() {
    writer_ = std::this_thread::get_id();
    std::deque<Line> now;
    for (;;) {
      uint64_t left_out = 0;
      {
        std::unique_lock lock(mutex_);
        wake_.wait(lock, [&] { return !lines_.empty(); });
        now.swap(lines_);
        std::swap(left_out, left_out_);
      }
      for (const Line& l : now) Write(l);
      if (left_out) {
        Line l = now.back();
        l.level = spdlog::level::warn, l.text = "log: " + std::to_string(left_out) + " lines left out here, the disk was too slow";
        Write(l);
      }
      try {
        file_->flush();
      } catch (...) {
      }
      written_.fetch_add(now.size(), std::memory_order_release);
      now.clear();
    }
  }

  spdlog::sink_ptr file_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<Line> lines_;
  uint64_t left_out_ = 0;
  std::atomic<uint64_t> added_{0}, written_{0};
  std::atomic<std::thread::id> writer_{};
};

}  // namespace

void InstallLogThread() {
  static bool done = false;
  if (done) return;
  done = true;
  if (const char* v = std::getenv("SVR2011_LOG_DIRECT"); v && *v == '1') return;
  // (the SDK has one file sink, in every logger. Never freed: its thread runs until the process ends)
  static auto& queue = *new std::shared_ptr<QueueSink>;
  spdlog::sink_ptr file;
  for (const auto& entry : rex::GetAllCategories()) {
    if (!entry.logger) continue;
    for (auto& s : entry.logger->sinks()) {
      if (!s) continue;
      const spdlog::sinks::sink& ref = *s;
      if (s != file && std::string(typeid(ref).name()).find("rotating_file_sink") == std::string::npos) continue;
      if (file && s != file) continue;
      if (!queue) file = s, queue = std::make_shared<QueueSink>(s);
      s = queue;
      entry.logger->flush_on(spdlog::level::off);
    }
  }
  if (!queue) return;
  std::atexit([] { rex::FlushLogging(); });
  REXLOG_INFO("[svr2011] log: written by a thread of its own");
}

}  // namespace svr2011
