// Ring Kit, game side (arenas branch). See ring_rules.h.
//
// The ring is defined once, in a block of constants the ring code and the
// wrestlers' moves share (0x82D9D700): mat height -12 (+0x0C), edge 31.3
// (+0x08), size 64 (+0x04), rope spacing 4.2 (+0x1C), the four corner posts
// at (+-31.7, -12, +-31.7) (+0x80). Start-up code (0x82D35DD0-0x82D36100)
// derives globals from it; the bottom rope's height is one of them
// (0x82E354E4 = -12 - 3.4). Rope k (0 = bottom) is at that height minus
// k * 4.2. Units: 1 = 10 cm, y points down.
#include "util.h"
#include "ring_rules.h"
#include "backstage_access.h"
#include "cae_steps.h"
#include "caw_limits.h"
#include "fps_overlay.h"
#include "frame_rate.h"
#include "match_types.h"
#include "superstar_mods.h"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <thread>
#include <cstdint>
#include <set>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <map>
#include <chrono>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/hook.h>
#include <rex/logging.h>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <spdlog/sinks/base_sink.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>

#include "generated/default/svr2011_init.h"
#include "../modmaker/svrfmt/bytes.h"

namespace {

rex::memory::Memory* g_memory = nullptr;
std::mutex g_mutex;

constexpr uint32_t kRingConstants = 0x82D9D700;
constexpr uint32_t kRopeGap = 0x82D9D71C;   // 4.2
constexpr uint32_t kRopeBase = 0x82E354E4;  // -15.4 (= -12 - 3.4)
constexpr float kGameGap = 4.2f, kGameBase = 3.4f, kMatY = -12.0f;

struct Rules {
  bool ropes[3] = {true, true, true};
  float rope_base = kGameBase, rope_gap = kGameGap;
};
Rules g_rules;
std::atomic<bool> g_no_ropes{false};  // every rope left out: rope gameplay off

bool NoRopes(const Rules& r) { return !r.ropes[0] && !r.ropes[1] && !r.ropes[2]; }

using svrfmt::Rd32, svrfmt::Wr32, svrfmt::RdF, svrfmt::WrF;

Rules Parse(const std::string& text) {
  Rules r;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    std::istringstream vs(v);
    if (k == "ring.ropes") {
      for (bool& b : r.ropes) { int x = 1; vs >> x; b = x != 0; }
    } else if (k == "ring.rope_base") {
      r.rope_base = std::strtof(v.c_str(), nullptr);
    } else if (k == "ring.rope_gap") {
      r.rope_gap = std::strtof(v.c_str(), nullptr);
    }
  }
  // keep the top rope under the posts (25.1 above the floor, 13.1 above the mat)
  if (r.rope_base < 1.0f || r.rope_base > 8.0f) r.rope_base = kGameBase;
  if (r.rope_gap < 1.5f || r.rope_gap > 6.0f || r.rope_base + 2 * r.rope_gap > 12.5f) r.rope_gap = kGameGap;
  return r;
}

void Apply(const Rules& r) {
  if (!g_memory) return;
  uint8_t* base = g_memory->virtual_membase();
  WrF(base + kRopeGap, r.rope_gap);
  WrF(base + kRopeBase, kMatY - r.rope_base);
}

// Test aid (SVR2011_TEST_STATE_LOG=<offsets>, e.g. "212,216"): a fighter's
// words at those offsets and its position (+288), whenever one changes.
std::vector<uint32_t> g_log_fields;
bool g_log_scan = false;  // SVR2011_TEST_STATE_LOG=scan

void LogFighter(uint8_t* base, uint32_t f) {
  constexpr uint32_t kChars = 0x82E3CC50;
  int i = 0;
  while (i < 6 && Rd32(base + kChars + i * 4) != f) ++i;
  if (i == 6) return;
  if (g_log_scan) {
    // every small-int word of the first 4 KB (not counters) for fighter 0
    static uint32_t prev[1024];
    static bool primed = false;
    if (i != 0) return;
    std::string changed;
    for (uint32_t k = 0; k < 1024; ++k) {
      const uint32_t v = Rd32(base + f + 4 * k);
      const uint32_t o = prev[k];
      prev[k] = v;
      if (!primed || v == o || v > 4096 || o > 4096 || v == o + 1) continue;
      changed += fmt::format(" +{}: {}->{}", 4 * k, o, v);
    }
    primed = true;
    static int calls = 0;
    if (++calls % 600 == 1)
      REXLOG_INFO("[svr2011] ring scan: call {} fighter {:08X} +212 {} +0 {:08X}", calls, f, Rd32(base + f + 212),
                  Rd32(base + f));
    if (!changed.empty())
      REXLOG_INFO("[svr2011] ring scan: at ({:.1f} {:.1f} {:.1f}){}", RdF(base + f + 288), RdF(base + f + 292),
                  RdF(base + f + 296), changed);
    return;
  }
  static std::vector<uint32_t> last[6];
  auto& l = last[i];
  l.resize(g_log_fields.size());
  std::string changed;
  for (size_t k = 0; k < g_log_fields.size(); ++k) {
    const uint32_t v = Rd32(base + f + g_log_fields[k]);
    if (v == l[k]) continue;
    changed += fmt::format(" +{}: {} -> {}", g_log_fields[k], l[k], v);
    l[k] = v;
  }
  if (!changed.empty())
    REXLOG_INFO("[svr2011] ring state: {} at ({:.1f} {:.1f} {:.1f}){}", i, RdF(base + f + 288), RdF(base + f + 292),
                RdF(base + f + 296), changed);
}

}  // namespace

// The rope draw (once a frame in a match).
// Test aid (SVR2011_TEST_HEAP_LOG=1): the game's heaps (table at
// *0x82EC5F48, 36 bytes each: start, end) once, and every failed allocation
// (sub_8269A8D8(size, align) for the thread's heap, sub_8269A478).
bool g_heap_log = false;
int g_heap_watch = -1;  // (SVR2011_TEST_HEAP_LOG=<heap 2-53>: every allocation in that heap too)
// (and its live blocks: ptr -> size, the caller that asked - sub_826A4128's or sub_8269BA30's caller when one of them
// asked - logged every 10 s; frees from sub_8269B2D0's hook)
std::mutex g_watch_mutex;
std::map<uint32_t, std::pair<uint32_t, uint32_t>> g_watch_live;
thread_local uint32_t t_watch_outer = 0;
void WatchNew(uint32_t ptr, uint32_t size, uint32_t caller) {
  std::lock_guard lock(g_watch_mutex);
  g_watch_live[ptr] = {size, t_watch_outer ? t_watch_outer : caller};
  // (the most it ever held, blocks' headers not counted: a line for each 32 KB more, at once - a match's effects load in 2 s)
  static uint64_t most = 0;
  uint64_t held = 0;
  for (const auto& [p, v] : g_watch_live) held += v.first;
  if (held >= most + 32 * 1024) {
    most = held;
    REXLOG_INFO("[svr2011] heap {} most in use so far: {} KB in {} blocks", g_heap_watch, held / 1024, g_watch_live.size());
  }
  static auto last = std::chrono::steady_clock::now();
  if (std::chrono::steady_clock::now() - last < std::chrono::seconds(10)) return;
  last = std::chrono::steady_clock::now();
  std::map<uint32_t, std::pair<uint32_t, uint64_t>> by;  // caller -> count, bytes
  uint64_t bytes = 0;
  for (const auto& [p, v] : g_watch_live) ++by[v.second].first, by[v.second].second += v.first, bytes += v.first;
  std::string s;
  for (const auto& [c, v] : by) s += fmt::format(" | {:08X} x{} {} KB", c, v.first, v.second / 1024);
  REXLOG_INFO("[svr2011] heap {} live: {} blocks, {} KB{}", g_heap_watch, g_watch_live.size(), bytes / 1024, s);
}

// A failed allocation the hooks below had no fallback for: logged once per heap and caller (every one with the
// test aid) - a player's crash report then names it (27 Oct: an Extreme Rules weapon load wrote to such a 0 at
// lr 8215A008, now and then). The file cache's heap (16) fails on purpose while it frees old files: only with the aid.
namespace {
// Heap 12 (4.5 MB): what a match load allocates - the crowd sign bank twice (2 x 1,476,096 bytes for the game's 437
// signs, lr 821EA528; superstar mods' and packs' signs make it bigger), the people's tables (sub_82173708) and more.
// 54 superstar mods' signs (487 in all, a 1,660 KB bank) filled it at every match load (2.1.7 report ce0353): when
// it's full, a block comes from the fallback memory as the stage's and weapons' heaps do (ring_rules hooks below).
constexpr uint32_t kMatchLoadHeap = 12;
// Only its big blocks (the sign bank's copies, 1.4 MB+) take fallback memory: the small ones are the match's own
// objects, and with all of them in the physical fallback (SVR2011_TEST_HEAP_FAIL=12@0) the match crashed in its update pass
// (2.1.8 release test N1: that pass read them a page early, frame_rate.cpp G32, as any hook of ours does that reads base + address
// without the offset of guest addresses from 0xE0000000 up). The small ones take the CPU's fallback memory, which has no such offset,
// as the stage's and the weapons' objects do.
constexpr uint32_t kMatchLoadFallbackMin = 64 * 1024;
// Heap 12 is made bigger instead (2.1.8 report ca9157: 39 packs, 117 superstar mods, 52 custom arenas - 2176 bytes
// failed at lr 82392444, a match's motion object, with 150 MB of guest memory free). The game reserves one physical
// block, ending at 0x0F000000, of the size in its request (0x0B600000, 182 MB: sub_8258ED50 -> sub_821581A8, which
// steps down 64 KB while the reservation fails) and splits it top down into 54 heaps by the (heap, KB) table at
// 0x82DAC2F8 (sub_8269AD08), heap 53 the rest. The block's request and heap 12's KB both grow by the same amount:
// every other heap keeps its size, heaps 0-11 their addresses too. SVR2011_TEST_HEAP12_MB=<MB> (4.5 / 0: the game's).
constexpr uint32_t kHeapSizes = 0x82DAC2F8, kGameHeap12Kb = 4608;  // (pairs, not one a heap: heap 12's is looked up)
constexpr uint32_t kGameBlock = 0x0B600000;
uint32_t g_heap12_extra = 0;  // (bytes the block grows by - heap 12's and heap 41's; 0 when the table isn't the game's)
// The game's heaps (table at *0x82EC5F48, 36 bytes each: start, end).
void LogHeapTable(const uint8_t* base) {
  const uint32_t table = Rd32(base + 0x82EC5F48);
  if (!table) return;
  for (int i = 0; i < 54; ++i) {
    const uint32_t a = Rd32(base + table + i * 36), b = Rd32(base + table + i * 36 + 4);
    if (a || b) REXLOG_INFO("[svr2011] heap {}: {:08X}-{:08X} ({:.1f} MB)", i, a, b, (b - a) / 1048576.0);
  }
}

// A heap the game can't do without when it's full: heap 12 (4.5 MB) failed three 4-byte allocations
// in sub_82173708 at a match load and the game wrote to the 0 it got (2.1.7 report c9e6c5: a raw access violation
// at lr 821738C4, after many arena previews). Such a failure now ends the game here, before the caller uses the 0:
// the heaps and the failure in the log, the "out of game memory" notice, then a crash report (abort). Other
// threads that fail meanwhile wait for the end. (Any size: a forced failure of a 1.4 MB block there, lr 821EA528,
// was written to as well.)
// Heap 41 too (0.3 MB, grown below): its 88-byte blocks for the loader thread (sub_821593A8 -> sub_826A1D38 /
// sub_826A41xx) - with 104 superstar + 55 arena mods it was full after some matches and the game read the 0 it got
// (2.2.1 reports c92f5a, PC: lr 826A416C, the crash after quitting a match; 0c22ef, Android: the same thread).
// 2.2.3 report 8da1ac (190 superstar mods, 109 move packs, 22 arenas; Universe, then CREATE A MOVE-SET): the grown
// heap (2092 KB) was full too - 88 bytes at lr 826A416C, abort. What it holds: the game's text (*0x82E3CD48, the
// "NONE" table): sub_823940C8 reads a PACH of string databases ("sdb", 7-80 KB each), each one an 88-byte stream
// (sub_826A4128 -> sub_826A40A0) and a copy of its file (sub_826A3E30, sub_8269BBA0 64-byte aligned, lr 8269BC0C),
// all in heap 41. A screen's set is freed by the next (SVR2011_TEST_HEAP_LOG=41: one block left at each load, in
// menus, CAM, two Universe matches, with 33 mods too) - what filled the player's isn't known. A failed allocation
// there now takes CPU fallback memory (LoaderFallback, given back by the delete hook), the abort only after that.
constexpr uint32_t kLoaderHeap = 41, kGameHeap41Kb = 300;
uint32_t LoaderFallback(uint32_t size, uint32_t align, uint32_t caller) {
  const uint32_t p = svr2011::FallbackBlock(size, true, std::max<uint32_t>(16, align));
  static std::atomic<int> told{0};
  if (const int n = ++told; p && (n <= 5 || n % 200 == 0))
    REXLOG_WARN("[svr2011] heap 41 (the game's text) full - {} bytes from the fallback memory at {:08X} (lr {:08X}, "
                "{} so)", size, p, caller, n);
  return p;
}
// Heap 40 (4 MB): the particle effects' packs, each effect unpacked into it. An HCTP room's set with 167 effects (149 before) filled it
// as the match loaded, and sub_823DEF00 wrote to the 0 it got (24 Dec, HCTP set mods_b47: 3168 bytes, lr 8269BC0C). In such a room a
// failed allocation there takes physical fallback memory (as the heap's own; given back by the delete hook). Elsewhere: as it was.
// Heap 11 (4 MB) too: a backstage room's motion bank (GMGB entry 0 part 5: sub_824B6D28, sub_825743C0) and four of the game's own
// (sub_822B23D8 and its like). An HCTP room's bank grows with each weapon type's set of motions, 2963 KB with all seven (25 Dec).
constexpr uint32_t kEffectHeap = 40, kRoomBankHeap = 11;
uint32_t EffectFallback(uint32_t heap, uint32_t size, uint32_t caller) {
  if ((heap != kEffectHeap && heap != kRoomBankHeap) || !svr2011::HctpInRoomLoaded()) return 0;
  const uint32_t p = heap == kRoomBankHeap ? svr2011::FallbackBlock(size, true) : svr2011::FallbackBlock(size);
  static std::atomic<int> told{0};
  static std::atomic<uint32_t> sum{0};
  if (!p) return 0;
  const uint32_t all = sum += size;
  if (const int n = ++told; n <= 5 || n % 50 == 0)
    REXLOG_INFO("[svr2011] heap {} ({}) full - {} bytes from the fallback memory at {:08X} (lr {:08X}, {} so, {} bytes in all)", heap,
                heap == kRoomBankHeap ? "the room's motions" : "the effects", size, p, caller, n, all);
  return p;
}
// Heaps 29-34 (600 KB each): 29 + the person, six of them - what a person of a match needs besides the model's vertices: the
// person is made in it (sub_821AEA10), and each part of the model (sub_82224AA0 -> sub_826E84D0) keeps four 64-byte matrices and
// a word for every bone there (sub_826E75A8: +176, +180, +184, +196, +188). The game's own models have up to 102 bones, 95 KB of
// matrices in all their parts; a WWE 2K24 model with 225 (face, hair) 210 KB: heap 29 full, 14400 bytes FAILED at lr 821513EC,
// the copy into the 0 at lr 826E785C a crash (28 Dec). A failed allocation there takes the CPU's fallback memory - objects too,
// which the port's hooks read by base + address (heap 12's note above; physical ones crashed the forced test on 28 Dec); the matrices reach
// the GPU as constants, copied by the CPU. Many hooks take a person below 0x40000000 for none, so a person's own things should stay in the
// heap: the matrix tables of a model with more bones than the game's own go to the fallback memory from the start (PersonBoneTable). Its blocks are freed one by one by the heaps' delete (sub_826E7DE8, sub_826E5328), whose hook gives them back -
// the game empties only heaps from 43 up as a whole (sub_8258EFA0). No fallback memory either: the notice below, not a crash.
bool PersonHeap(uint32_t heap) { return heap >= 29 && heap <= 34; }
constexpr uint32_t kStockBones = 102;
thread_local bool t_bone_tables = false;  // (sub_826E75A8 runs)
uint32_t PersonBoneTable(PPCContext& ctx, uint8_t* base, uint32_t size) {
  if (!t_bone_tables || size <= kStockBones * 64 || !svr2011::BigModelMemory()) return 0;
  const auto saved = ctx;
  sub_8269A478(ctx, base);
  const uint32_t heap = ctx.r3.u32;
  ctx = saved;
  if (!PersonHeap(heap)) return 0;
  const uint32_t p = svr2011::FallbackBlock(size, true);
  static std::atomic<int> told{0};
  if (const int n = ++told; p && (n <= 5 || n % 200 == 0))
    REXLOG_INFO("[svr2011] model memory: a model of {} bones in a person's heap ({}) - {} bytes of matrices from the fallback memory ({} so)",
                size / 64, heap, size, n);
  return p;
}
constexpr uint32_t kExhaustedHeaps[] = {kMatchLoadHeap, kLoaderHeap, 29, 30, 31, 32, 33, 34};
void HeapExhausted(const uint8_t* base, uint32_t heap, uint32_t size, uint32_t lr) {
  static std::atomic<bool> ending{false};
  if (ending.exchange(true))
    for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
  LogHeapTable(base);
  REXLOG_ERROR("[svr2011] out of game memory: heap {} has no room for {} bytes (lr {:08X}) - the game can't "
               "go on; ending it (crash report)", heap, size, lr);
  rex::FlushLogging();
  svr2011::ShowNotice(PersonHeap(heap) ? "Out of game memory: a superstar's model is too detailed for this match. "
                                         "The game will close - use simpler superstar mods, or fewer of them in one match."
                                       : "Out of game memory: the game ran out of room for its menus and match data. "
                                         "The game will close - use fewer mods / custom arenas in one session.", 10.0f);
  std::this_thread::sleep_for(std::chrono::seconds(10));
  std::abort();  // (the crash reporter writes the report, the log carries the line above)
}

// What failed around CREATE AN ENTRANCE's stage (reports a81bee, e72063, 362944: a back-out or a crash at its load, no
// trace in the players' logs; a phone short of memory or slow storage would look so): the allocations NoteFailed sees
// and the files the runtime couldn't open, counted from one "entrance state" line to the next (CaeFailsTake). The
// opens every start fails (the season's crowd chants, the DLC catalogue) aren't counted.
std::mutex g_cae_fails_mutex;
int g_cae_fail_allocs = 0, g_cae_fail_opens = 0;
std::string g_cae_fail_alloc, g_cae_fail_open;
void CaeFailNote(bool open, std::string what) {
  std::lock_guard lock(g_cae_fails_mutex);
  (open ? g_cae_fail_opens : g_cae_fail_allocs)++;
  (open ? g_cae_fail_open : g_cae_fail_alloc) = std::move(what);
}
std::string CaeFailsTake() {
  std::lock_guard lock(g_cae_fails_mutex);
  std::string out = !g_cae_fail_allocs && !g_cae_fail_opens
                        ? std::string("nothing failed")
                        : fmt::format("{} allocation(s) failed{}, {} file(s) not opened{}", g_cae_fail_allocs,
                                      g_cae_fail_allocs ? " (last " + g_cae_fail_alloc + ")" : std::string(),
                                      g_cae_fail_opens, g_cae_fail_opens ? " (last " + g_cae_fail_open + ")" : std::string());
  g_cae_fail_allocs = g_cae_fail_opens = 0;
  g_cae_fail_alloc.clear(), g_cae_fail_open.clear();
  return out;
}
class CaeOpenSink final : public spdlog::sinks::base_sink<std::mutex> {
 protected:
  void sink_it_(const spdlog::details::log_msg& msg) override {
    const std::string_view text(msg.payload.data(), msg.payload.size());
    const size_t at = text.find("FAILED: path='");
    if (at == std::string_view::npos) return;
    const std::string_view path = text.substr(at + 14, text.find('\'', at + 14) - (at + 14));
    if (path.find("SeasonVO") != std::string_view::npos || path.find("catalog") != std::string_view::npos) return;
    CaeFailNote(true, std::string(path));
  }
  void flush_() override {}
};
// The memory now, cheaply (the game's thread: not the 30 s line's smaps_rollup) - the process's resident and swapped
// memory and what the system has left (Linux / Android), the system's free memory (Windows).
#if defined(__SWITCH__)
}  // namespace
namespace svr2011::nx {
std::string MemoryText();  // (switch/nx_stubs.cpp)
}
namespace {
#endif
std::string QuickMemory() {
#if defined(__SWITCH__)
  return "memory: " + svr2011::nx::MemoryText();
#elif defined(_WIN32)
  MEMORYSTATUSEX m = {sizeof m};
  return GlobalMemoryStatusEx(&m) ? fmt::format("memory: system {:.0f} MB available of {:.0f}", m.ullAvailPhys / 1048576.0,
                                                m.ullTotalPhys / 1048576.0)
                                  : std::string("memory: ?");
#else
  auto kb = [](const char* file, const char* key) {
    long v = -1;
    if (FILE* f = std::fopen(file, "r")) {
      char line[256];
      const size_t n = std::strlen(key);
      while (std::fgets(line, sizeof line, f))
        if (!std::strncmp(line, key, n)) {
          v = std::atol(line + n);
          break;
        }
      std::fclose(f);
    }
    return v;
  };
  return fmt::format("memory: RSS {} MB, swap {} MB; system {} MB available of {}", kb("/proc/self/status", "VmRSS:") / 1024,
                     kb("/proc/self/status", "VmSwap:") / 1024, kb("/proc/meminfo", "MemAvailable:") / 1024,
                     kb("/proc/meminfo", "MemTotal:") / 1024);
#endif
}
// The person whose entrance CREATE AN ENTRANCE edits: the entrance slots' first key (superstar_mods.cpp's kSlotTable -
// id * 100 + attire * 10), and the mod's folder.
std::string CaePersonText(const uint8_t* base) {
  constexpr uint32_t kSlotTable = 0x82E3DDFC, kSlotsAt = 132, kSlotKey = 16;
  const uint32_t table = Rd32(base + kSlotTable);
  const uint32_t key = table ? Rd32(base + table + kSlotsAt + kSlotKey) : 0;
  if (!key) return "person 0 not set yet";
  const std::string folder = svr2011::SuperstarModFolder(key / 100);
  return fmt::format("person 0 id {} attire {}{}", key / 100, key / 10 % 10 + 1, folder.empty() ? "" : " (mod " + folder + ")");
}

// The wrestlers' model heaps: 17 + the person, six of them. 17-20 only (the four people of most matches) left the
// fifth and sixth without the fallback - report dba538 (Android, 2.2.7.1): an Elimination Chamber's select screen with
// big superstar mods, "heap 21" (person 4) / "heap 22" (person 5): 65664 bytes FAILED at lr 826A14DC, then the
// decoder (sub_826AEF10) wrote to the 0 it got.
bool ModelHeap(uint32_t heap) { return heap >= 17 && heap <= 22; }

void NoteFailed(const uint8_t* base, uint32_t heap, uint32_t size, uint32_t lr) {
  static std::mutex m;
  static std::set<uint64_t> seen;
  if (heap == 16 && !g_heap_log) return;
  bool told = true;
  {
    std::lock_guard lock(m);
    if ((!g_heap_log || heap == 16) && !seen.insert(uint64_t(heap) << 32 | lr).second) told = false;  // (the file cache's retries: thousands a second)
  }
  if (told) REXLOG_WARN("[svr2011] heap {}: allocation of {} bytes FAILED (lr {:08X})", heap, size, lr);
  CaeFailNote(false, fmt::format("heap {}, {} bytes, lr {:08X}", heap, size, lr));
  if (std::find(std::begin(kExhaustedHeaps), std::end(kExhaustedHeaps), heap) != std::end(kExhaustedHeaps))
    HeapExhausted(base, heap, size, lr);
}

// Test aid SVR2011_TEST_HEAP_FAIL=<heap>@<seconds>: that heap's allocations fail from that many seconds after start. Not a person himself
// (142,556 bytes: the first block of his heap, empty then).
bool ForcedFail(uint32_t heap, uint32_t size) {
  if (PersonHeap(heap) && size >= 128 * 1024) return false;
  static const auto cfg = [] {
    std::pair<int, int> c{-1, 0};
    if (const char* v = std::getenv("SVR2011_TEST_HEAP_FAIL"); v && *v) {
      c.first = std::atoi(v);
      if (const char* at = std::strchr(v, '@')) c.second = std::atoi(at + 1);
    }
    return c;
  }();
  static const auto t0 = std::chrono::steady_clock::now();
  return cfg.first >= 0 && int(heap) == cfg.first && std::chrono::steady_clock::now() - t0 >= std::chrono::seconds(cfg.second);
}
}  // namespace

// A heap-42 ask with no room: who asked, once per pair. The allocator's caller is often the heap's own new
// (sub_8269BBA0) - its caller then, from its frame's back chain and saved lr. Report c04831: "lr 8269BC0C" said
// nothing about the 36 MB ask.
static void NoteHeap42Ask(const PPCContext& ctx, const uint8_t* base, uint32_t size, uint32_t caller) {
  const auto rd = [&](uint32_t a) {
    const uint8_t* q = base + a;
    return uint32_t(q[0]) << 24 | q[1] << 16 | q[2] << 8 | q[3];
  };
  const uint32_t chain = ctx.r1.u32 >= 0x40000000u && ctx.r1.u32 < 0x80000000u ? rd(ctx.r1.u32) : 0;
  const uint32_t outer = chain >= 0x40000000u && chain < 0x80000000u ? rd(chain - 8) : 0;
  static std::mutex m;
  static std::set<uint64_t> told;
  {
    std::lock_guard lock(m);
    if (told.size() >= 32 || !told.insert(uint64_t(caller) << 32 | outer).second) return;
  }
  REXLOG_WARN("[svr2011] heap 42: {} bytes asked for with no room (caller {:08X} < {:08X})", size, caller, outer);
}

// (for NoteStageHeap: the fallback blocks the stage's heap was given)
namespace {
std::mutex g_stage_fallback_mutex;
std::set<uint32_t> g_stage_fallback;
std::atomic<const uint8_t*> g_heaps_base{nullptr};  // (the guest memory, from the first block asked for)
void NoteStageFallback(uint32_t heap, uint32_t p) {
  if (heap != svr2011::kStageHeap) return;
  std::lock_guard lock(g_stage_fallback_mutex);
  g_stage_fallback.insert(p);
}
}  // namespace

void svr2011::NoteStageBlockFreed(uint32_t ptr) {
  std::lock_guard lock(g_stage_fallback_mutex);
  g_stage_fallback.erase(ptr);
}

void svr2011::NoteStageHeap(const char* moment) {
  const auto blocks = FallbackBlockList();
  std::lock_guard lock(g_stage_fallback_mutex);
  const uint8_t* base = g_heaps_base.load(std::memory_order_relaxed);
  if (!base) return;
  std::set<uint32_t> still;
  uint32_t bytes = 0;
  for (const auto& [p, size] : blocks)
    if (g_stage_fallback.count(p)) still.insert(p), bytes += size;
  g_stage_fallback = still;
  const uint32_t table = Rd32(base + 0x82EC5F48), at = table + kStageHeap * 36;
  const uint32_t start = table ? Rd32(base + at) : 0, units = start ? (Rd32(base + at + 4) - start) >> 4 : 0;
  uint32_t free = 0, biggest = 0, steps = 0;
  for (uint32_t cur = units ? Rd32(base + start + 8) : 0; cur && cur < units && ++steps < 100000;) {  // (its free list, by address)
    const uint32_t next = Rd32(base + start + (cur << 4)) & 0x0FFFFFFF, link = Rd32(base + start + (cur << 4) + 8);
    if (next > cur && next <= units) free += next - cur, biggest = std::max(biggest, next - cur);
    if (link <= cur) break;
    cur = link;
  }
  REXLOG_INFO("[svr2011] model memory: {} - the stage's heap has {} of {} KB in use (free: {} KB, the biggest piece {} KB), {} KB more "
              "of the stage in the fallback memory ({} blocks)", moment, (units - free) / 64, units / 64, free / 64, biggest / 64, bytes / 1024, still.size());
}

// (a model's bones: five tables, four of them 64-byte matrices)
REX_EXTERN(__imp__sub_826E75A8);
REX_HOOK_RAW(sub_826E75A8) {
  t_bone_tables = true;
  __imp__sub_826E75A8(ctx, base);
  t_bone_tables = false;
}

REX_EXTERN(__imp__sub_8269A8D8);
REX_HOOK_RAW(sub_8269A8D8) {
  const uint32_t size = ctx.r3.u32, caller = uint32_t(ctx.lr);  // (the caller: ctx.lr after the call can be the allocator's own)
  const uint32_t align = ctx.r4.u32;
  g_heaps_base.store(base, std::memory_order_relaxed);
  if (const uint32_t p = PersonBoneTable(ctx, base, size)) {
    ctx.r3.u64 = p;
    return;
  }
  __imp__sub_8269A8D8(ctx, base);
  if (static const bool aid = std::getenv("SVR2011_TEST_HEAP_FAIL") != nullptr; aid && ctx.r3.u32) {
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    if (ForcedFail(heap, size)) ctx.r3.u64 = 0;
  }
  if (ctx.r3.u32 == 0 && size) {  // (the CAW editor's part heap full: caw_limits.h)
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    if (heap == 42) {
      NoteHeap42Ask(ctx, base, size, caller);
      if (const uint32_t p = svr2011::CawHeapFallback(size)) {
        ctx.r3.u64 = p;
        return;
      }
    }
    // (the stage's heap full - an arena with more 3D detail than the game's own: caw_limits.h kStageHeap; the
    // match's weapons' heap - OPTIONS -> WEAPONS picks: kWeaponHeap; heap 12, kMatchLoadHeap - physical: the sign
    // bank's textures are copied into it; a wrestler's model heap 17-22 (ModelHeap), its small blocks - physical as its big ones,
    // sub_8269BA30's hook: a Created Superstar with many parts filled 17 in Road to WrestleMania and the story's copy of
    // 337 bytes, sub_823C6858, wrote to the 0 it got: report c85461)
    if (heap == kLoaderHeap)  // (the game's text: LoaderFallback)
      if (const uint32_t p = LoaderFallback(size, align < 4096 ? align : 16, caller)) {
        ctx.r3.u64 = p;
        return;
      }
    if (const uint32_t p = EffectFallback(heap, size, caller)) {
      ctx.r3.u64 = p;
      return;
    }
    const bool model_heap = ModelHeap(heap), person = PersonHeap(heap);
    const bool physical = model_heap || (heap == kMatchLoadHeap && size >= kMatchLoadFallbackMin);
    if ((heap == svr2011::kStageHeap || heap == svr2011::kWeaponHeap || model_heap || person || heap == kMatchLoadHeap) &&
        svr2011::BigModelMemory())
      if (const uint32_t p = svr2011::FallbackBlock(size, !physical)) {
        ctx.r3.u64 = p;
        NoteStageFallback(heap, p);
        static int told = 0;
        if (told++ < 5 || told % 200 == 0)
          REXLOG_INFO("[svr2011] model memory: the {} heap ({}) full - {} bytes from the fallback memory ({} so)",
                      heap == svr2011::kStageHeap ? "stage's" : person ? "person's" : model_heap ? "model" : heap == kMatchLoadHeap ? "match load" : "weapons'", heap,
                      size, told);
        return;
      }
  }
  if (ctx.r3.u32 == 0 && size) {
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    NoteFailed(base, heap, size, caller);
  }
  if (!g_heap_log) return;
  if (g_heap_watch >= 0 && ctx.r3.u32) {
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    if (int(heap) == g_heap_watch) {
      REXLOG_INFO("[svr2011] heap {}: {} bytes at {:08X} (lr {:08X}{})", heap, size, ctx.r3.u32, caller,
                  t_watch_outer ? fmt::format(" < {:08X}", t_watch_outer) : std::string());
      WatchNew(ctx.r3.u32, size, caller);
    }
  }
  static bool listed = false;
  if (!listed && Rd32(base + 0x82EC5F48)) {
    listed = true;
    LogHeapTable(base);
  }
}

REX_EXTERN(__imp__sub_8269BA30);
REX_HOOK_RAW(sub_8269BA30) {
  const uint32_t units = ctx.r3.u32, caller = uint32_t(ctx.lr);  // 16-byte units; the caller (as sub_8269A8D8's)
  const uint32_t outer = t_watch_outer;
  if (g_heap_watch >= 0 && !outer) t_watch_outer = caller;
  g_heaps_base.store(base, std::memory_order_relaxed);  // (NoteStageHeap: a plain match asks this way only)
  if (const uint32_t p = PersonBoneTable(ctx, base, units * 16)) {
    ctx.r3.u64 = p;
    return;
  }
  __imp__sub_8269BA30(ctx, base);
  t_watch_outer = outer;
  if (static const bool aid = std::getenv("SVR2011_TEST_HEAP_FAIL") != nullptr; aid && ctx.r3.u32) {
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    if (ForcedFail(heap, units * 16)) ctx.r3.u64 = 0;
  }
  if (ctx.r3.u32 == 0 && units) {  // (the CAW editor's part heap full: caw_limits.h)
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    if (heap == 42) {
      NoteHeap42Ask(ctx, base, units * 16, caller);
      if (const uint32_t p = svr2011::CawHeapFallback(units * 16)) {
        ctx.r3.u64 = p;
        return;
      }
    }
    // (the match's weapons' heap full - OPTIONS -> WEAPONS picks: caw_limits.h kWeaponHeap; the stage's heap too:
    // an arena about 5x the game's own 3D detail (654k vertices) asked it for 322,752 bytes this way, lr 8215140C -
    // 0, the decoder then wrote to it from the arena load, sub_821878A0; and heap 53 - the game's 25 MB rest, where a
    // character file is read whole (sub_826A1420, lr 826A14EC): a 547k-vertex superstar's 27 MB ch.pac didn't fit)
    // (and the wrestlers' model heaps 17-22 - ModelHeap: the 547k-vertex superstar's model asked one for 28.7 MB this way - GPU
    // data, so the physical fallback, as model_mem.cpp's model-heap one)
    if (heap == kLoaderHeap)  // (the game's text: LoaderFallback)
      if (const uint32_t p = LoaderFallback(units * 16, 16, caller)) {
        ctx.r3.u64 = p;
        return;
      }
    if (const uint32_t p = EffectFallback(heap, units * 16, caller)) {
      ctx.r3.u64 = p;
      return;
    }
    const bool model_heap = ModelHeap(heap), person = PersonHeap(heap);
    const bool physical = model_heap || (heap == kMatchLoadHeap && units * 16 >= kMatchLoadFallbackMin);
    if ((heap == svr2011::kWeaponHeap || heap == svr2011::kStageHeap || heap == 53 || model_heap || person || heap == kMatchLoadHeap) &&
        svr2011::BigModelMemory())
      if (const uint32_t p = svr2011::FallbackBlock(units * 16, !physical)) {
        ctx.r3.u64 = p;
        NoteStageFallback(heap, p);
        static int told = 0;
        if (told++ < 5 || told % 200 == 0)
          REXLOG_INFO("[svr2011] model memory: the {} heap ({}) full - {} bytes from the fallback memory ({} so)",
                      heap == svr2011::kStageHeap ? "stage's" : heap == 53 ? "file" : person ? "person's" : model_heap ? "model"
                      : heap == kMatchLoadHeap ? "match load" : "weapons'", heap,
                      units * 16, told);
        return;
      }
  }
  if (g_heap_log && ctx.r3.u32 && (units * 16 >= 256 * 1024 || g_heap_watch >= 0)) {
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    if (units * 16 >= 256 * 1024 || int(heap) == g_heap_watch)
      REXLOG_INFO("[svr2011] heap {}: {} bytes at {:08X} (lr {:08X})", heap, units * 16, ctx.r3.u32, caller);
    if (int(heap) == g_heap_watch) WatchNew(ctx.r3.u32, units * 16, caller);  // (files come this way: half of heap 40)
  }
  if (ctx.r3.u32 == 0 && units) {
    const auto saved = ctx;
    sub_8269A478(ctx, base);
    const uint32_t heap = ctx.r3.u32;
    ctx = saved;
    NoteFailed(base, heap, units * 16, caller);
  }
}

// The entrances' state object (*0x82EDE664, 12,872 bytes): its owner makes it (sub_82323748) when the entrances'
// stage starts and removes it in its destructor (sub_823236D0), when the entrances end and just before the match
// loads ("match:" comes 0.4 s later). sub_82769338, an entrances' per-frame update (a float of the person's, +32 ->
// +292), asks it for the state (sub_8274FD98 -> sub_8275DA50 reads +0x14) without checking it's there: an update
// still in the task list after the removal read 0x14 as the match started - reports ea268d (2.1.9) and a0a0ff
// (2.1.8), Android. No update without the object: the entrances are over and the float isn't used again.
// Test aid SVR2011_TEST_MATCH_STATE_LATE: 1 an update runs right after the removal, 2 and without this check.
constexpr uint32_t kEntranceState = 0x82EDE664;
int MatchStateLateAid() {
  static const int aid = [] {
    const char* v = std::getenv("SVR2011_TEST_MATCH_STATE_LATE");
    return v ? std::atoi(v) : 0;
  }();
  return aid;
}
uint32_t g_last_update_arg = 0;

// (CREATE AN ENTRANCE backing out for some mods on Android - reports a81bee / 9d32ce: the object made and removed
// 0.14 s later, before the editor's lists. Each removal logs how long after it was made and who removed it: the
// guest call chain - lr, then the saved LRs up the stack's back chain (each frame's LR at its caller's frame - 8).)
std::atomic<int64_t> g_state_made_at{0};
std::atomic<uint32_t> g_state_made_frame{0};  // (the world frame it was made in: frame_rate.h WorldFrame)
std::string GuestCallChain(PPCContext& ctx, uint8_t* base, int depth) {
  std::string s = fmt::format("{:08X}", uint32_t(ctx.lr));
  uint32_t sp = ctx.r1.u32;
  // (only inside the thread's own stack: its block r13, +0x70 the high end, +0x74 the low one. Nothing is mapped above it - m40,
  // 30 Dec: the main thread's last frame lies right under it, and an entrance's end asked for more callers than there were)
  const uint32_t pcr = ctx.r13.u32, high = pcr >= 0x10000 ? Rd32(base + pcr + 0x70) : 0, low = high ? Rd32(base + pcr + 0x74) : 0;
  for (int k = 0; k < depth; ++k) {
    if (sp < low || sp < 0x10000 || sp > high || high - sp < 4) break;
    const uint32_t back = Rd32(base + sp);
    if (back <= sp || back - sp < 8 || back >= high) break;
    s += fmt::format(" < {:08X}", Rd32(base + back - 8));
    sp = back;
  }
  return s;
}

// The entrances' current entry (sub_8275DA50: the state + 12 + 416 * its +4) keeps the index of the person whose
// entrance plays at +12, and a 16-slot table of them from +288. Five of its readers (sub_8275B1C8, B1F8, B230, B268,
// B2F0) take index 16 and up - no one - as "the slot at address 0" and read guest page 0, which isn't mapped (PC or
// Android): report 16504a / 289ab9 (Android 2.2.3, every time, a match starting after a run of entrance scenes)
// crashed in sub_8275B230 reading guest 0xC, asked by the match's start (sub_825FE498 -> sub_82757308 ->
// sub_827535C0) for person 6. How the index got past 15 isn't known. Here such a slot is an all-zero one (its record
// count 0, its records an empty list): the callers see "no one" - sub_827535C0's -1.
// Test aid SVR2011_TEST_ENTRY_NONE=<n>: the nth sub_827535C0 call from sub_82757308 finds the index 16.
namespace {
uint32_t g_zero_slot = 0;  // (guest: a zeroed slot - +12 its record at +64, zero too)
bool EntryNone(uint8_t* base, uint32_t entry) {
  if (!entry || !g_memory) return false;
  const uint32_t person = Rd32(base + entry + 12);
  // (report 4c49f9, Android 2.2.6, CREATE AN ENTRANCE's preview restarting: the same crash with the person below 16 -
  // that person's slot at +288 is 0, and sub_8275B230 read 0 + 12. An empty slot names no one too.)
  if (person < 16 && Rd32(base + entry + 288 + person * 4)) return false;
  if (!g_zero_slot && (g_zero_slot = g_memory->SystemHeapAlloc(256, 16))) {
    std::memset(base + g_zero_slot, 0, 256);
    Wr32(base + g_zero_slot + 12, g_zero_slot + 64);
  }
  if (!g_zero_slot) return false;
  static std::atomic<int> told{0};
  if (const int n = told.fetch_add(1); n < 4 || n % 1000 == 0)
    REXLOG_WARN("[svr2011] entrance state: the current entry names no one (person {}{}) - an empty slot instead of page 0 "
                "({} times) - frame {}, {} update(s)", person, person < 16 ? ", its slot 0" : "", n + 1,
                svr2011::WorldFrame(), svr2011::WorldPassesThisFrame());
  return true;
}
}  // namespace
REX_EXTERN(__imp__sub_8275B1C8);
REX_HOOK_RAW(sub_8275B1C8) {  // (the slot's record)
  if (EntryNone(base, ctx.r3.u32)) {
    ctx.r3.u64 = g_zero_slot + 64;
    return;
  }
  __imp__sub_8275B1C8(ctx, base);
}
#define SVR2011_ENTRY_READER(fn)                      REX_EXTERN(__imp__##fn);                            REX_HOOK_RAW(fn) {                                    if (EntryNone(base, ctx.r3.u32)) {                    ctx.r3.u64 = 0;                                     return;                                           }                                                   __imp__##fn(ctx, base);                           }
SVR2011_ENTRY_READER(sub_8275B1F8)  // (the record count: 0)
SVR2011_ENTRY_READER(sub_8275B268)  // (a record found: none)
SVR2011_ENTRY_READER(sub_8275B2F0)  // (the nth such: none)
#undef SVR2011_ENTRY_READER
// The match's start asks sub_827535C0 (via sub_82757308) for each person's entrance part: -1 when there is none,
// which the game handles. With no one in the current entry, that answer.
REX_EXTERN(__imp__sub_827535C0);
REX_HOOK_RAW(sub_827535C0) {
  if (!Rd32(base + kEntranceState)) {  // (no state object: the game's own way)
    __imp__sub_827535C0(ctx, base);
    return;
  }
  const auto saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 0x100;
  sub_8274FD38(ctx, base);  // (the current entry, as sub_827535C0 gets it)
  const uint32_t entry = ctx.r3.u32;
  ctx = saved;
  static const int aid = std::atoi(svr2011::Env("SVR2011_TEST_ENTRY_NONE").c_str());
  static std::atomic<int> via_person_call{0};  // (calls from sub_82757308, the report's path)
  if (aid && entry && uint32_t(saved.lr) == 0x82757320u && Rd32(base + entry + 12) < 16) {
    if (++via_person_call == aid) {
      // (sub_827535C0 takes one argument, r3 - the caller's object, not a person number)
      REXLOG_WARN("[svr2011] entrance state: test - the current entry's person {} made 16 (asked with object {:08X})",
                  Rd32(base + entry + 12), ctx.r3.u32);
      Wr32(base + entry + 12, 16);
    }
  }
  // (test aid SVR2011_TEST_ENTRY_SLOT0=<n>: on the nth such call the current person's slot reads 0 for that call -
  // report 4c49f9's case)
  static const int aid0 = std::atoi(svr2011::Env("SVR2011_TEST_ENTRY_SLOT0").c_str());
  static std::atomic<int> via_person_call0{0};
  uint32_t slot_at = 0, slot_was = 0;
  if (aid0 && entry && uint32_t(saved.lr) == 0x82757320u && Rd32(base + entry + 12) < 16 && ++via_person_call0 == aid0) {
    slot_at = entry + 288 + Rd32(base + entry + 12) * 4;
    slot_was = Rd32(base + slot_at);
    REXLOG_WARN("[svr2011] entrance state: test - the current entry's person {} slot made 0 for one call",
                Rd32(base + entry + 12));
    Wr32(base + slot_at, 0);
  }
  if (EntryNone(base, entry)) {
    ctx.r3.u64 = 0xFFFFFFFFu;
    if (slot_at) Wr32(base + slot_at, slot_was);
    return;
  }
  __imp__sub_827535C0(ctx, base);
  if (slot_at) Wr32(base + slot_at, slot_was);
}
// sub_82769A18 (an entrance part's per-person update: sub_8276A170 < 8276A678 < 8276B500 < 8276AEC8 < 8276B3C8, the
// task manager's draw) asks the current entry for its record (sub_8275B268) and reads its item count at +24 with no
// check. With no one in the current entry that record is "none" (0, above), so it read guest 0x18: reports 362944
// (Android 2.2.9, Mali-G52, CREATE AN ENTRANCE with a Created Superstar, every time) and e72063's 11 Dec crash file
// (Adreno 650) - in both the four "names no one" lines come just before. Then it has nothing to mark: it returns.
REX_EXTERN(__imp__sub_82769A18);
REX_HOOK_RAW(sub_82769A18) {
  if (Rd32(base + kEntranceState)) {
    const auto saved = ctx;
    ctx.r1.u64 = saved.r1.u32 - 0x100;
    sub_8274FD38(ctx, base);  // (the current entry, as sub_82769A18 gets it)
    const uint32_t entry = ctx.r3.u32;
    ctx = saved;
    if (EntryNone(base, entry)) return;
  }
  __imp__sub_82769A18(ctx, base);
}
REX_EXTERN(__imp__sub_8275B230);
REX_HOOK_RAW(sub_8275B230) {  // (the records: an empty list)
  if (EntryNone(base, ctx.r3.u32)) {
    ctx.r3.u64 = g_zero_slot + 128;
    return;
  }
  __imp__sub_8275B230(ctx, base);
}

REX_EXTERN(__imp__sub_82323748);
REX_HOOK_RAW(sub_82323748) {
  __imp__sub_82323748(ctx, base);
  g_state_made_at = std::chrono::steady_clock::now().time_since_epoch().count();
  g_state_made_frame = svr2011::WorldFrame();
  // (the frame and its world updates: a back-out under 60 fps may come from two updates in one frame - reports e72063,
  // 362944, as CREATE A MOVE-SET's empty ring, bdac454f)
  REXLOG_INFO("[svr2011] entrance state: object made ({:08X}) - frame {}, {} update(s) in it; {}; {}; since the last "
              "entrance state line: {}", Rd32(base + kEntranceState), svr2011::WorldFrame(),
              svr2011::WorldPassesThisFrame(), CaePersonText(base), QuickMemory(), CaeFailsTake());
}
REX_EXTERN(__imp__sub_82769338);
REX_HOOK_RAW(sub_82769338) {
  g_last_update_arg = ctx.r3.u32;
  if (!Rd32(base + kEntranceState) && MatchStateLateAid() != 2) {
    static std::atomic<int> skipped{0};
    if (const int n = skipped.fetch_add(1); n == 0 || n == 1000)
      REXLOG_WARN("[svr2011] entrance state: no object - an entrance update skipped ({} so)", n + 1);
    return;
  }
  __imp__sub_82769338(ctx, base);
}
REX_EXTERN(__imp__sub_823236D0);
REX_HOOK_RAW(sub_823236D0) {
  const uint32_t was = Rd32(base + kEntranceState);
  const std::string chain = was ? GuestCallChain(ctx, base, 6) : std::string();
  __imp__sub_823236D0(ctx, base);
  if (!was) return;
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch() -
                                                    std::chrono::steady_clock::duration(g_state_made_at.load())).count();
  REXLOG_INFO("[svr2011] entrance state: object removed ({:08X}) {:.2f} s ({} frames) after it was made - frame {}, {} "
              "update(s) in it - by {}; {}; since it was made: {}", was, secs,
              svr2011::WorldFrame() - g_state_made_frame.load(), svr2011::WorldFrame(), svr2011::WorldPassesThisFrame(),
              chain, QuickMemory(), CaeFailsTake());
  svr2011::CaeStepsLeave("its entrance scene ended");  // (CREATE AN ENTRANCE's editor: cae_steps.h)
  if (MatchStateLateAid() && g_last_update_arg) {
    const auto saved = ctx;
    ctx.r3.u64 = g_last_update_arg;
    sub_82769338(ctx, base);
    ctx = saved;
  }
}

// What ended each entrance ("only one entrance played": the second was over after 3 s on 30 Dec with no pad touched).
// The entrance playing is an object of its own at state + 12832 (sub_82752070 makes it, sub_82751F88 removes it): +16
// its script (+32: the script says it is done), +80 its length and +84 its place, +124 it has begun, +128 it is
// ending, +132 a pad skipped it (sub_8276AF28), +136 the whole scene is being left (online), +140 it ran to its end.
// The queue (state + 16): +4 the entry now, +8 the count, the entries from +12, 416 bytes each: +4 phase, +8 kind,
// +12 person. One line as each is removed; offline and online alike, nothing is changed.
namespace {
std::atomic<int64_t> g_entrance_at{0};
std::atomic<uint32_t> g_entrance_frame{0};
struct EntrancePad {
  std::atomic<uint16_t> now{0}, last{0};  // (its buttons at the last read; the last ones that were not 0)
  std::atomic<uint32_t> last_frame{0};    // (when that was: WorldFrame)
};
EntrancePad g_entrance_pads[8];

std::string EntrancePadsText() {
  std::string s;
  for (int i = 0; i < 4; ++i) {
    const EntrancePad& p = g_entrance_pads[i];
    s += fmt::format("{}{}:{:04X}", i ? " " : "", i, p.now.load());
    if (p.last) s += fmt::format(" (last {:04X}, {} frames ago)", p.last.load(), svr2011::WorldFrame() - p.last_frame.load());
  }
  return s;
}
}  // namespace
namespace svr2011 {
void NoteEntrancePad(uint32_t user, uint16_t buttons) {
  if (user >= 8) return;
  EntrancePad& p = g_entrance_pads[user];
  p.now = buttons;
  if (buttons) p.last = buttons, p.last_frame = WorldFrame();
}

std::string EntranceNowText(uint8_t* base) {
  const uint32_t state = Rd32(base + kEntranceState);
  if (!state) return {};
  const uint32_t now = Rd32(base + state + 20), entry = state + 28 + 416 * (now & 15);
  std::string s = fmt::format("entry {} of {} (phase {}, kind {}, person {})", now, Rd32(base + state + 24),
                              Rd32(base + entry + 4), Rd32(base + entry + 8), int(Rd32(base + entry + 12)));
  if (const uint32_t part = Rd32(base + state + 12832)) {
    const uint32_t script = Rd32(base + part + 16);
    s += fmt::format(", place {} of {}, begun {}, ending {}, skipped by a pad {}, scene left {}, ran to its end {}, "
                     "script done {}", Rd32(base + part + 84), Rd32(base + part + 80), Rd32(base + part + 124),
                     Rd32(base + part + 128), Rd32(base + part + 132), Rd32(base + part + 136), Rd32(base + part + 140),
                     script ? int(Rd32(base + script + 32)) : -1);
  }
  return s + "; pads " + EntrancePadsText();
}
}  // namespace svr2011

// The scenes before the bell: both men in one motion of 32100-32119 between the last entrance and the bell (30 Dec: 32110
// for 16 s after a second entrance of 3.4 s, 32108 for a second in another start, none in most). sub_827F8390 asks for each
// of them by number. They look to be WWE Universe match scenes, drawn at a match's set-up while Universe is on (sub_825AAE08,
// extra_universe.cpp; EXTRA_UNIVERSE.md 43): in both runs with 32113 the second entrance was out of the queue before the first
// began. SVR2011_TEST_UNIVERSE_SCENES names the scene drawn; SVR2011_SCENE_RATE with universe_scene_rate=0 draws none.
namespace svr2011 {
static std::atomic<uint32_t> g_scene_person{0};  // (the last one put into such a motion, 0 none)
void NoteMotionSet(uint32_t object, uint32_t motion) {
  if (motion >= 32100 && motion < 32120) g_scene_person.store(object, std::memory_order_relaxed);
  else if (g_scene_person.load(std::memory_order_relaxed) == object) g_scene_person.store(0, std::memory_order_relaxed);
}
bool SceneBeforeBellRuns() { return g_scene_person.load(std::memory_order_relaxed) != 0; }
void NoteSceneBeforeBell(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t motion) {
  static std::atomic<int> told{0};
  if (told.fetch_add(1) >= 60) return;
  REXLOG_INFO("[svr2011] scene before the bell: motion {} set on {:08X} - frame {}, by {}", motion, object, WorldFrame(),
              GuestCallChain(ctx, base, 8));
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_82752070);
REX_HOOK_RAW(sub_82752070) {
  __imp__sub_82752070(ctx, base);
  g_entrance_at = std::chrono::steady_clock::now().time_since_epoch().count();
  g_entrance_frame = svr2011::WorldFrame();
}
REX_EXTERN(__imp__sub_82751F88);
REX_HOOK_RAW(sub_82751F88) {
  const uint32_t state = ctx.r3.u32;
  // (the match's entrances and an editor's previews; at most 200 lines a run)
  static std::atomic<int> told{0};
  if (state && state == Rd32(base + kEntranceState) && Rd32(base + state + 12832) && told.fetch_add(1) < 200) {
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch() -
                                                      std::chrono::steady_clock::duration(g_entrance_at.load())).count();
    REXLOG_INFO("[svr2011] entrance over after {:.2f} s ({} frames): {} - by {}", secs,
                svr2011::WorldFrame() - g_entrance_frame.load(), svr2011::EntranceNowText(base),
                GuestCallChain(ctx, base, 5));
  }
  __imp__sub_82751F88(ctx, base);
}

// The heaps' block (heap 12 bigger, above): sub_821581A8(request, out) - request +20 0x10C00000 (the block ends
// 0x1FC00000 - it), +24 the block's size; out +0 its start, +4 its size.
REX_EXTERN(__imp__sub_821581A8);
REX_HOOK_RAW(sub_821581A8) {
  const uint32_t request = ctx.r3.u32, out = ctx.r4.u32;
  const bool grow = g_heap12_extra && Rd32(base + request + 20) == 0x10C00000 && Rd32(base + request + 24) == kGameBlock;
  if (grow) {
    const uint32_t size = kGameBlock + g_heap12_extra;
    base[request + 24] = uint8_t(size >> 24), base[request + 25] = uint8_t(size >> 16),
    base[request + 26] = uint8_t(size >> 8), base[request + 27] = uint8_t(size);
  }
  __imp__sub_821581A8(ctx, base);
  if (!grow) return;
  const uint32_t start = Rd32(base + out), size = Rd32(base + out + 4);
  if (size == kGameBlock + g_heap12_extra)
    REXLOG_INFO("[svr2011] heap 12: the game's heap block {:08X}-{:08X} ({:.1f} MB, +{:.1f} for heap 12)", start,
                start + size, size / 1048576.0, g_heap12_extra / 1048576.0);
  else  // (the reservation stepped down: heap 53, the rest, is that much smaller)
    REXLOG_WARN("[svr2011] heap 12: the game's heap block {:08X}-{:08X} is {:.1f} MB, not {:.1f} - heap 53 {:.1f} MB "
                "smaller", start, start + size, size / 1048576.0, (kGameBlock + g_heap12_extra) / 1048576.0,
                (kGameBlock + g_heap12_extra - size) / 1048576.0);
}

REX_EXTERN(__imp__sub_8219A508);
REX_HOOK_RAW(sub_8219A508) {
  Apply(g_rules);  // (start-up code sets the rope height after install)
  if (svr2011::BackstageAccessAway()) return;  // (everybody is in a room beside the arena: backstage_access.cpp)
  __imp__sub_8219A508(ctx, base);
}

// -- No ropes: rope gameplay off ---------------------------------------------
//
// (static analysis: docs/ARENA_MOD_MAKER_PLAN.md "Rope gameplay")
// A running fighter reaching the rope line: sub_823091A0(fighter, quarter)
// starts the rebound (motion 60); a whipped one: sub_82309398 (62, 64 ...);
// a second path checks sub_823054F0 first. With no ropes the runner brakes
// instead: the whip bytes cleared and the game's run brake (motion 53, as
// releasing run does). Rope breaks: every pin / submission / hold asks
// sub_821BD388(fighter) "touching the ropes"; with no ropes it answers no.
namespace {

void Brake(PPCContext& ctx, uint8_t* base, const char* why) {
  const uint32_t f = ctx.r3.u32;
  REXLOG_INFO("[svr2011] ring: no ropes, {} {:08X} brakes (motion {})", why, f, Rd32(base + f + 212));
  base[f + 1286] = 0;
  base[f + 1287] = 0;
  base[f + 1290] = 0;
  ctx.r3.u64 = f;
  ctx.r4.u64 = 53;
  sub_82397228(ctx, base);
  ctx.r3.u64 = 1;
}

}  // namespace

REX_EXTERN(__imp__sub_823091A0);
REX_HOOK_RAW(sub_823091A0) {
  if (g_no_ropes) {
    Brake(ctx, base, "runner");
    return;
  }
  __imp__sub_823091A0(ctx, base);
}

REX_EXTERN(__imp__sub_82309398);
REX_HOOK_RAW(sub_82309398) {
  if (g_no_ropes) {
    Brake(ctx, base, "whipped");
    return;
  }
  __imp__sub_82309398(ctx, base);
}

REX_EXTERN(__imp__sub_823054F0);
REX_HOOK_RAW(sub_823054F0) {
  if (g_no_ropes) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_823054F0(ctx, base);
}

REX_EXTERN(__imp__sub_821BD388);
REX_HOOK_RAW(sub_821BD388) {
  if (g_no_ropes) {
    static int n = 0;
    if (n++ % 600 == 0) REXLOG_INFO("[svr2011] ring: no ropes, no rope break ({} asks)", n);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_821BD388(ctx, base);
}

namespace {

// Test aid (SVR2011_TEST_RUN=1): every 6 s, fighter 0 standing (motion 0 or
// 20) starts running the way it faces (sub_8220C808: motion 50), so a
// test sees rope rebounds (or brakes) without knowing the run button.
bool g_test_run = false;

void TestRun(PPCContext& ctx, uint8_t* base, uint32_t f) {
  if (Rd32(base + 0x82E3CC50) != f) return;
  static auto last = std::chrono::steady_clock::now();
  const auto now = std::chrono::steady_clock::now();
  if (now - last < std::chrono::seconds(6)) return;
  const uint32_t m = Rd32(base + f + 212);
  if (m != 0 && m != 20 && m != 20500) return;  // (20500: standing backstage)
  last = now;
  const auto saved = ctx;
  ctx.r3.u64 = f;
  sub_8220C808(ctx, base);
  ctx = saved;
  REXLOG_INFO("[svr2011] ring: test run from ({:.1f} {:.1f})", RdF(base + f + 288), RdF(base + f + 296));
}

}  // namespace

// A fighter's control, once a frame each (test aids above).
// (sub_822EE2E0(control): fighter at +32; runs the 116 control handlers at
// 0x82008790 until one takes the frame - the run handler is entry 7)
REX_EXTERN(__imp__sub_822EE2E0);
REX_HOOK_RAW(sub_822EE2E0) {
  if (!g_log_fields.empty() || g_test_run) {
    const uint32_t f = Rd32(base + ctx.r3.u32 + 32);
    if (!g_log_fields.empty()) LogFighter(base, f);
    if (g_test_run) TestRun(ctx, base, f);
  }
  __imp__sub_822EE2E0(ctx, base);
}

namespace svr2011 {

void InstallRingRules(rex::memory::Memory* memory) {
  g_memory = memory;
  rex::AddSink(std::make_shared<CaeOpenSink>());  // (files not opened, for the entrance state lines: CaeFailsTake)
  g_test_run = std::getenv("SVR2011_TEST_RUN") != nullptr;
  g_heap_log = std::getenv("SVR2011_TEST_HEAP_LOG") != nullptr;
  if (const char* v = std::getenv("SVR2011_TEST_HEAP_LOG"); v && std::atoi(v) > 1) g_heap_watch = std::atoi(v);  // (1: on)
  if (const char* v = std::getenv("SVR2011_TEST_STATE_LOG"); v && *v) {
    g_log_scan = std::string(v) == "scan";
    if (g_log_scan) g_log_fields.push_back(0);
    for (const char* p = v; *p;) {
      char* end = nullptr;
      const unsigned long off = std::strtoul(p, &end, 0);
      if (end == p) { ++p; continue; }
      g_log_fields.push_back(uint32_t(off));
      p = end;
    }
    REXLOG_INFO("[svr2011] ring: state log {} ({} fields)", g_log_scan ? "scan" : "fields", g_log_fields.size());
  }
  // the ring constants are in read-only data
  if (auto* heap = memory->LookupHeap(kRingConstants))
    heap->Protect(kRingConstants & ~0xFFFu, 0x1000,
                  rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite);
  // Test aid: SVR2011_TEST_RING=<manifest lines, ';' for new lines>
  if (const char* v = std::getenv("SVR2011_TEST_RING"); v && *v) {
    std::string s = v;
    for (char& c : s)
      if (c == ';') c = '\n';
    SetRingRules(s);
  }
  // Heap 12 to 16 MB (its KB in the size table now, the block's request when the game makes it: sub_821581A8 below)
  uint32_t kb = 16 * 1024;
  if (const char* v = std::getenv("SVR2011_TEST_HEAP12_MB"); v && *v)
    kb = std::max(uint32_t(std::atof(v) * 1024), kGameHeap12Kb);
  uint8_t* b = memory->virtual_membase();
  uint32_t heap12_kb = 0;
  for (uint32_t i = 0; i < 54 && !heap12_kb; ++i)
    if (Rd32(b + kHeapSizes + i * 8) == kMatchLoadHeap) heap12_kb = kHeapSizes + i * 8 + 4;
  if (!heap12_kb || Rd32(b + heap12_kb) != kGameHeap12Kb) {
    REXLOG_WARN("[svr2011] heap 12: the size table isn't the game's ({}) - left at its size",
                heap12_kb ? Rd32(b + heap12_kb) : 0);
  } else if (kb > kGameHeap12Kb) {
    if (auto* heap = memory->LookupHeap(kHeapSizes))
      heap->Protect(kHeapSizes & ~0xFFFu, 0x2000, rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite);
    b[heap12_kb] = uint8_t(kb >> 24), b[heap12_kb + 1] = uint8_t(kb >> 16), b[heap12_kb + 2] = uint8_t(kb >> 8),
    b[heap12_kb + 3] = uint8_t(kb);
    g_heap12_extra = (kb - kGameHeap12Kb) * 1024;
  }
  REXLOG_INFO("[svr2011] heap 12: {:.1f} MB (game's 4.5)", kb > kGameHeap12Kb && g_heap12_extra ? kb / 1024.0 : 4.5);
  // Heap 41 to 2092 KB the same way (its KB in the pairs, the block's request that much bigger; only with heap 12's grow,
  // which proved the table the game's). Test aid SVR2011_TEST_HEAP41_KB=<KB> (300: the game's).
  uint32_t kb41 = 2092;  // (300 + 1792: the extra a multiple of 64 KB - else the block's reserve steps down and every heap moves)
  if (const char* v = std::getenv("SVR2011_TEST_HEAP41_KB"); v && *v) kb41 = std::max(uint32_t(std::atoi(v)), kGameHeap41Kb);
  uint32_t heap41_kb = 0;
  for (uint32_t i = 0; i < 54 && !heap41_kb; ++i)
    if (Rd32(b + kHeapSizes + i * 8) == kLoaderHeap) heap41_kb = kHeapSizes + i * 8 + 4;
  if (!g_heap12_extra || !heap41_kb || Rd32(b + heap41_kb) != kGameHeap41Kb) {
    REXLOG_WARN("[svr2011] heap 41: left at its size ({} KB in the table)", heap41_kb ? Rd32(b + heap41_kb) : 0);
  } else if (kb41 > kGameHeap41Kb) {
    b[heap41_kb] = uint8_t(kb41 >> 24), b[heap41_kb + 1] = uint8_t(kb41 >> 16), b[heap41_kb + 2] = uint8_t(kb41 >> 8),
    b[heap41_kb + 3] = uint8_t(kb41);
    g_heap12_extra += (kb41 - kGameHeap41Kb) * 1024;  // (the block grows by both)
    REXLOG_INFO("[svr2011] heap 41: {} KB (game's {})", kb41, kGameHeap41Kb);
  }
  // Heap 40, every effect of a match (the match's own pack 1.3 MB, the area's pack on top): 4 to 8 MB the same way. HCTP's five
  // rooms in one world take 3.7 of the 4, and 168 effects filled it (24 Dec: a crash as the match loaded). EffectFallback stays
  // as the last net. Always, not only with a room mod: every player's heaps then lie alike. SVR2011_TEST_HEAP40_KB=<KB> (4096: the game's).
  constexpr uint32_t kGameHeap40Kb = 4096;
  uint32_t kb40 = 8192;  // (a multiple of 64 more, as heap 41's)
  if (const char* v = std::getenv("SVR2011_TEST_HEAP40_KB"); v && *v) kb40 = std::max(uint32_t(std::atoi(v)) & ~63u, kGameHeap40Kb);
  uint32_t heap40_kb = 0;
  for (uint32_t i = 0; i < 54 && !heap40_kb; ++i)
    if (Rd32(b + kHeapSizes + i * 8) == kEffectHeap) heap40_kb = kHeapSizes + i * 8 + 4;
  if (!g_heap12_extra || !heap40_kb || Rd32(b + heap40_kb) != kGameHeap40Kb) {
    REXLOG_WARN("[svr2011] heap 40: left at its size ({} KB in the table)", heap40_kb ? Rd32(b + heap40_kb) : 0);
  } else if (kb40 > kGameHeap40Kb) {
    b[heap40_kb] = uint8_t(kb40 >> 24), b[heap40_kb + 1] = uint8_t(kb40 >> 16), b[heap40_kb + 2] = uint8_t(kb40 >> 8),
    b[heap40_kb + 3] = uint8_t(kb40);
    g_heap12_extra += (kb40 - kGameHeap40Kb) * 1024;  // (the block grows by all three)
    REXLOG_INFO("[svr2011] heap 40: {} KB (game's {})", kb40, kGameHeap40Kb);
  }
}

void SetRingRules(const std::string& manifest) {
  std::lock_guard lock(g_mutex);
  g_rules = Parse(manifest);
  g_no_ropes = NoRopes(g_rules);
  Apply(g_rules);
  REXLOG_INFO("[svr2011] ring: ropes {}{}{}, bottom rope {:.1f} above the mat, gap {:.1f}", int(g_rules.ropes[0]),
              int(g_rules.ropes[1]), int(g_rules.ropes[2]), g_rules.rope_base, g_rules.rope_gap);
}

}  // namespace svr2011

namespace svr2011 {
void HeapWatchFree(uint32_t ptr) {
  if (g_heap_watch < 0 || !ptr) return;
  std::lock_guard lock(g_watch_mutex);
  g_watch_live.erase(ptr);
}
}  // namespace svr2011

// (test aid SVR2011_TEST_HEAP_LOG=<heap>: sub_826A4128's caller - a file's 88-byte stream object, heap 41's - as the
// live blocks' caller)
REX_EXTERN(__imp__sub_826A4128);
REX_HOOK_RAW(sub_826A4128) {
  const uint32_t outer = t_watch_outer;
  if (g_heap_watch >= 0 && !outer) t_watch_outer = uint32_t(ctx.lr);
  __imp__sub_826A4128(ctx, base);
  t_watch_outer = outer;
}
