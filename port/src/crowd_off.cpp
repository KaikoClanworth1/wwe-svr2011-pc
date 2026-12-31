#include "crowd_off.h"

#include "arena_mods.h"
#include "frame_rate.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/thread.h>

#include "modmaker/svrfmt/jboy.h"
#include "modmaker/svrfmt/pac.h"

REXCVAR_DEFINE_STRING(arena_crowd, "auto", "GPU",
                      "The arena crowd: on, medium (about half the people), quarter (about a quarter), off (no people in the "
                      "seats: weak phones), "
                      "auto (off in Mali mode)");

namespace svr2011::crowd {
namespace fs = std::filesystem;
using svrfmt::Bytes;

namespace {

// The crowd's people: nested packs 0x4E20 and 0x4E2A of the stage index.
bool IsCrowd(uint32_t id) { return id == 0x4E20 || id == 0x4E2A; }

// A model's meshes down to one vertex and no triangles (as the Mod Maker's
// empty arena - the game still finds the model).
bool Empty(svrfmt::Model& m) {
  bool any = false;
  for (auto& s : m.meshes) {
    if (s.verts.size() <= 1) continue;
    s.verts.resize(1);
    s.uvs.resize(1);
    for (auto& w : s.weights) w.resize(1);
    for (auto& st : s.strips) st.indices.clear();
    const auto& p = s.verts[0].pos;
    s.sphere = {p[0], p[1], p[2], 0.0f};
    any = true;
  }
  return any;
}

// The arena file without its crowd (false: not an arena / nothing to do).
bool Strip(const Bytes& in, Bytes& out, int& emptied, bool half) {
  svrfmt::Epac epac;
  if (!svrfmt::EpacRead(in, epac)) return false;
  for (auto& g : epac.groups)
    for (auto& entry : g.entries) {
      if (!svrfmt::IsPach(entry.data)) continue;
      std::vector<svrfmt::PachEntry> entries;
      if (!svrfmt::PachRead(entry.data, entries)) return false;
      for (auto& e : entries) {
        if (!IsCrowd(e.id)) continue;
        const bool packed = svrfmt::IsBpe(e.data);
        std::vector<svrfmt::PachEntry> people;
        if (!svrfmt::PachRead(svrfmt::Unpack(e.data), people)) continue;
        int index = 0;
        for (auto& person : people) {
          if (half && index++ % 2 == 0) continue;  // (medium: every other person stays)
          const Bytes raw = svrfmt::Unpack(person.data);
          svrfmt::Model m;
          if (!svrfmt::IsJboy(raw) || !svrfmt::JboyRead(raw, m) || !Empty(m)) continue;
          const Bytes w = svrfmt::JboyWrite(m);
          person.data = svrfmt::IsBpe(person.data) ? svrfmt::BpeEncode(w) : w;
          ++emptied;
        }
        const Bytes pach = svrfmt::PachWrite(people);
        e.data = packed ? svrfmt::BpeEncode(pach) : pach;
      }
      if (!emptied) return false;
      entry.data = svrfmt::PachWrite(entries);
      out = svrfmt::EpacWrite(epac);
      return true;  // (one stage index an arena)
    }
  return false;
}

// "<size> <time>" of a file: a copy is redone when its original changes.
std::string Stamp(const fs::path& p) {
  std::error_code e1, e2;
  const auto size = fs::file_size(p, e1);
  const auto time = fs::last_write_time(p, e2).time_since_epoch().count();
  return e1 || e2 ? "" : std::to_string(uint64_t(size)) + " " + std::to_string(int64_t(time));
}

std::string ReadText(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

struct Job {
  fs::path source, copy;
  std::function<void()> ready;
};
std::mutex g_mutex;
std::condition_variable g_wake;
std::deque<Job> g_jobs;
std::vector<fs::path> g_queued;  // (copies being made)
bool g_worker = false;

void Make(const Job& job) {
  const auto t0 = std::chrono::steady_clock::now();
  // (in one read: a stream iterator reads 1 KB at a time - on the Switch each one a request to the card)
  std::ifstream f(job.source, std::ios::binary | std::ios::ate);
  const std::streamoff size = f ? std::streamoff(f.tellg()) : 0;
  Bytes in(size > 0 ? size_t(size) : 0);
  f.seekg(0);
  if (!in.empty()) f.read(reinterpret_cast<char*>(in.data()), std::streamsize(in.size()));
  if (!f) in.clear();
  Bytes out;
  int emptied = 0;
  std::error_code ec;
  fs::create_directories(job.copy.parent_path(), ec);
  const fs::path stamp = job.copy.string() + ".stamp";
  const bool half = Level() == 1;
  if (!Strip(in, out, emptied, half) || out.size() > in.size()) {
    // (no crowd, or the copy would not fit the game's arena memory: the original)
    REXLOG_INFO("[svr2011] crowd: {} kept as is ({})", job.source.filename().string(),
                emptied ? "the copy came out bigger" : "no crowd in it");
    std::ofstream(stamp, std::ios::binary) << Stamp(job.source) << " original";
    return;
  }
  const fs::path tmp = job.copy.string() + ".tmp";
  std::ofstream(tmp, std::ios::binary).write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
  fs::rename(tmp, job.copy, ec);
  if (ec) return;
  std::ofstream(stamp, std::ios::binary) << Stamp(job.source);
  REXLOG_INFO("[svr2011] crowd: {} {} ({} people emptied, {} -> {} KB, {:.1f} s)",
              job.source.filename().string(), half ? "with half its crowd" : "without its crowd", emptied, in.size() / 1024, out.size() / 1024,
              std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
  if (job.ready) job.ready();
}

void Worker() {
  rex::thread::set_current_thread_name("crowd off");
  for (;;) {
    Job job;
    {
      std::unique_lock lock(g_mutex);
      g_wake.wait(lock, [] { return !g_jobs.empty(); });
      job = std::move(g_jobs.front());
      g_jobs.pop_front();
    }
    Make(job);
    std::lock_guard lock(g_mutex);
    g_queued.erase(std::remove(g_queued.begin(), g_queued.end(), job.copy), g_queued.end());
  }
}

}  // namespace

// Mali, known before the GPU is opened: auto's crowd is chosen at the start (the arenas come through their copies
// from the first file the game opens), and the GPU report's own check (backend_vulkan.cpp: vendor 0x13B5 turns
// mali_alpha on) comes seconds later - so a phone started without the launcher's Mali mode (test configs, a home
// screen shortcut, settings reset) kept the whole crowd while the page said LOW. On Android the Mali driver's
// GLES library names it; vulkan_simulate_mali (a PC test of the Mali paths) counts as the GPU report counts it.
bool MaliAtStart(const char** why) {
  if (rex::cvar::GetFlagByName("mali_alpha") == "true") return *why = "mali_alpha", true;
  if (rex::cvar::GetFlagByName("vulkan_simulate_mali") == "true") return *why = "vulkan_simulate_mali", true;
#if defined(__ANDROID__)
  for (const char* lib : {"/vendor/lib64/egl/libGLES_mali.so", "/vendor/lib/egl/libGLES_mali.so",
                          "/system/vendor/lib64/egl/libGLES_mali.so", "/system/lib64/egl/libGLES_mali.so"}) {
    std::error_code e;
    if (fs::exists(lib, e)) return *why = "a Mali GPU driver", true;
  }
#endif
  return false;
}

int Level() {
  static const int level = [] {
    const std::string v = REXCVAR_GET(arena_crowd);
    if (v == "off") return 0;
    if (v == "medium" || v == "quarter") return 1;
    if (v == "on") return 2;
    const char* why = "";
    const bool mali = MaliAtStart(&why);
    REXLOG_INFO("[svr2011] crowd: auto - {}", mali ? std::string("off (") + why + ")" : std::string("everyone"));
    return mali ? 0 : 2;
  }();
  return level;
}

bool Quarter() {
  static const bool quarter = REXCVAR_GET(arena_crowd) == "quarter";
  return quarter;
}

bool UsesCopies() { return Level() != 2; }

fs::path Serve(const fs::path& source, const fs::path& cache_dir, std::function<void()> ready) {
  if (!UsesCopies()) return source;
  // (one copy per original: a custom arena's file is named after its folder too)
  std::string key = std::string(Level() == 1 ? "half_" : "") + source.parent_path().filename().string() + "_" +
                    source.filename().string();
  const fs::path copy = cache_dir / key;
  const std::string want = Stamp(source);
  const std::string have = ReadText(copy.string() + ".stamp");
  std::error_code ec;
  if (!want.empty() && have == want && fs::exists(copy, ec)) return copy;
  if (!want.empty() && have == want + " original") return source;  // (nothing to strip)
  std::lock_guard lock(g_mutex);
  if (std::find(g_queued.begin(), g_queued.end(), copy) == g_queued.end()) {
    g_queued.push_back(copy);
    g_jobs.push_back({source, copy, std::move(ready)});
    if (!g_worker) {
      g_worker = true;
      std::thread(Worker).detach();
    }
    g_wake.notify_one();
  }
  return source;
}

size_t Pending() {
  std::lock_guard lock(g_mutex);
  return g_queued.size();
}

}  // namespace svr2011::crowd

// The crowd's people drawn: sub_82180BE0 (from the stage's draw, sub_82181320) makes, on the logic thread, each of
// the 20 crowd sections' commands - sub_821809F8(stage, section): its texture, then for each person in view his
// constants, his vertices and his draw (sub_826DE248). With CROWD OFF the people are meshes without triangles and
// every one of them was still made and run - up to 2,400 empty draws a frame in a wide shot, a weak phone's CPU at
// 12-16 fps there (report 98aeb0). OFF: no section is made. (The rest of sub_82180BE0 - its states, the second
// section pass, the constant it resets - runs as always.)
// MEDIUM (and QUARTER): a section is one person model in three levels of detail - the stage (guest 0x82DE9CE0) + section
// x 28 + level x 560: +780 points at the model's index count (its draw: a strip of count - 2). MEDIUM's copies empty
// half the people (every other model); a section whose three models all have no indices draws nothing and isn't
// made - one with any indices always is, so the picture stays MEDIUM's. QUARTER: only sections 0, 4, 8, 12 and 16 (about a
// quarter of the people). Test aid SVR2011_TEST_CROWD_DRAWS=1: every section made as before. SVR2011_NATIVE_CENSUS:
// each section's index counts and what it got, logged when they change.
namespace {
uint32_t G32(const uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, base + a, 4);
  return (v >> 24) | ((v >> 8) & 0xFF00) | ((v << 8) & 0xFF0000) | (v << 24);
}
#ifdef SVR2011_DEBUG_SUITE
// Test aid, debug suite only, reads only: SVR2011_TEST_CROWD_SEATS=<folder> - the far crowd's seat list as the game has it
// (port/docs K24_SUPPORT_PLAN.md 9.9 / 9.13 on the wwe2k24 branch: for a mod's own seats later). The draw's block is
// 0x82D61290 + [0x82E35380] x 0x1E00C: +0 points at the seats (16 bytes each, section s at s x 0x3000), +4 at the 20 counts,
// +8 at a float a seat. The first time a section is asked for in a run of matches and once more 600 frames on: one log
// line (the index, the three pointers, the counts, the 16 bytes before the seats - the block's own header if it has one)
// and one file seats_<arena>_<n>.bin: "SEAT", the arena, the 20 counts, then 20 x 0x3000 bytes from the seats' pointer as
// they are (a page that cannot be read is left zero and said in the line). What it is for: who the 16 bytes are, how much
// room a section really has (768?), and whether two arenas have the same list.
void CrowdSeatsAid(const uint8_t* base) {
  static const char* const dir = std::getenv("SVR2011_TEST_CROWD_SEATS");
  if (!dir || !*dir) return;
  static std::atomic<int> dumps{0};
  static std::atomic<uint32_t> first{0};
  const uint32_t frame = G32(base, 0x82E3CD0Cu);
  int n = dumps.load();
  if (n >= 2 || (n == 1 && frame - first.load() < 600u) || !dumps.compare_exchange_strong(n, n + 1)) return;
  if (n == 0) first = frame;
  const uint32_t index = G32(base, 0x82E35380u), block = 0x82D61290u + (index & 1u) * 0x1E00Cu;
  const uint32_t seats = G32(base, block), counts = G32(base, block + 4), floats = G32(base, block + 8);
  const uint32_t arena = G32(base, 0x82E3DE00u + 64);
  const auto good = [](uint32_t p) { return p >= 0x10000u && !(p & 3) && svr2011::GuestReadable(p); };
  std::string line = fmt::format("[svr2011] crowd seats: arena {} frame {} index {} block {:08X} seats {:08X} counts {:08X} floats {:08X} |",
                                 arena, frame, index, block, seats, counts, floats);
  std::vector<uint8_t> out(4 + 4 + 80 + 20 * 0x3000, 0);
  std::memcpy(out.data(), "SEAT", 4);
  out[4] = uint8_t(arena >> 24), out[5] = uint8_t(arena >> 16), out[6] = uint8_t(arena >> 8), out[7] = uint8_t(arena);
  if (good(counts) && svr2011::GuestReadable(counts + 79)) {
    std::memcpy(out.data() + 8, base + counts, 80);
    for (uint32_t s = 0; s < 20; ++s) line += fmt::format(" {}", G32(base, counts + 4 * s));
  } else {
    line += " counts not readable";
  }
  uint32_t unread = 0;
  if (good(seats)) {
    if (svr2011::GuestReadable(seats - 16)) {
      line += " | before the seats:";
      for (uint32_t k = 0; k < 4; ++k) line += fmt::format(" {:08X}", G32(base, seats - 16 + 4 * k));
    }
    for (uint32_t at = 0; at < 20u * 0x3000u; at += 0x1000u) {  // (a page at a time: the block may be smaller than 20 full sections)
      if (svr2011::GuestReadable(seats + at) && svr2011::GuestReadable(seats + at + 0xFFFu)) std::memcpy(out.data() + 88 + at, base + seats + at, 0x1000);
      else ++unread;
    }
  } else {
    line += " | seats not readable";
  }
  if (unread) line += fmt::format(" | {} of 60 pages not readable (left zero)", unread);
  const std::string file = std::string(dir) + "/seats_" + std::to_string(arena) + "_" + std::to_string(n) + ".bin";
  std::ofstream f(file, std::ios::binary | std::ios::trunc);
  f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
  REXLOG_INFO("{} | {} {}", line, f ? "written" : "NOT written:", file);
}
#endif
}  // namespace
REX_EXTERN(__imp__sub_821809F8);
REX_HOOK_RAW(sub_821809F8) {
#ifdef SVR2011_DEBUG_SUITE
  CrowdSeatsAid(base);
#endif
  static const bool old = std::getenv("SVR2011_TEST_CROWD_DRAWS") != nullptr;
  static const bool census = std::getenv("SVR2011_NATIVE_CENSUS") != nullptr;
  const int level = svr2011::crowd::Level();
  if (!old && level == 0) return;
  // A custom arena with every crowd stand off (its crowd parts): the far crowd isn't made either (report f3dd4f -
  // the game's own seats, the same in every arena, floated where a port has no stock bowl under them).
  const bool all_off = !old && svr2011::ArenaCrowdAllOff();
  static bool was_off = false;  // (logged once each time it starts)
  if (all_off != was_off && (was_off = all_off))
    REXLOG_INFO("[svr2011] crowd: skipped - all stands off (the custom arena's crowd parts)");
  if (all_off) return;
  const uint32_t section = ctx.r4.u32;
  if (level == 1 && section < 20) {
    const uint32_t stage = G32(base, 0x82DE9CE0u);
    uint32_t counts[3] = {};
    bool empty = stage >= 0x10000;
    for (uint32_t lod = 0; lod < 3 && stage >= 0x10000; ++lod) {
      const uint32_t at = G32(base, stage + section * 28 + lod * 560 + 780);
      counts[lod] = at >= 0x10000 ? G32(base, at) : 0;
      if (counts[lod]) empty = false;
    }
    const bool quarter_cut = svr2011::crowd::Quarter() && section % 4 != 0;
    const bool skip = !old && (empty || quarter_cut);
    if (census) {
      static uint32_t logged[20][4] = {};
      const uint32_t was = skip ? 1 : 2;
      if (logged[section][0] != counts[0] || logged[section][1] != counts[1] || logged[section][2] != counts[2] ||
          logged[section][3] != was) {
        logged[section][0] = counts[0], logged[section][1] = counts[1], logged[section][2] = counts[2];
        logged[section][3] = was;
        REXLOG_INFO("[svr2011] crowd: section {} - indices {} / {} / {} - {}", section, counts[0], counts[1], counts[2],
                    skip ? (empty ? "empty, not made" : "quarter, not made") : (empty ? "empty, made (test aid)" : "made"));
      }
    }
    if (skip) return;
  }
  __imp__sub_821809F8(ctx, base);
}
