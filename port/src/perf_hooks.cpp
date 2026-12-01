// WWE SmackDown vs. Raw 2011 - CPU savings in the game's D3D library.
//
// The render thread waits for the GPU (ring-buffer space, and so the frame
// rate and vsync) in a poll loop: the caller calls sub_82919F18 until it
// returns 0, hundreds of thousands of times a frame. On the Xbox 360 each call
// first idles the hardware thread (8 x db16cyc); recompiled, those are gone and
// the loop spins a whole host core flat out - a core the game's simulation,
// audio and emulated GPU threads need on 4-core PCs, the Steam Deck and
// phones (and heat that lowers clocks on laptops and phones). Here a wait
// yields the core: a pause per poll, and after a short spin the thread gives
// its time slice away, then sleeps briefly on long waits.

#include "perf_hooks.h"

#include <atomic>
#include <algorithm>
#include <vector>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#endif

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"

REXCVAR_DEFINE_BOOL(gpu_wait_yield, true, "GPU",
                    "Let the render thread's GPU waits yield the CPU core instead of spinning");
REXCVAR_DEFINE_INT32(process_priority, 1, "GPU",
                     "The game's CPU priority: 0 normal, 1 above normal (busy PCs: background programs at normal "
                     "priority no longer take the game's cores)");
REXCVAR_DEFINE_BOOL(native_memcpy, true, "GPU",
                    "The game's own memory copy routine runs as the PC's (the same bytes, less CPU time)");

#if defined(SVR2011_PGO_GEN_BUILD)
// An instrumented (profile-collecting) build: test games are stopped, not closed, so the profile's own write at
// exit never runs - a thread writes it every 20 s instead. The file name's %m merges each write into the file, so
// the counters are cleared after a write: without that every write adds the whole run so far again (the first
// profile's counts were inflated that way - still good enough to show a gain).
extern "C" int __llvm_profile_write_file(void);
extern "C" void __llvm_profile_reset_counters(void);
#endif

namespace svr2011 {

// The process's CPU priority (perf_hooks.h).
void InstallPerfSettings() {
#if defined(SVR2011_PGO_GEN_BUILD)
  std::thread([] {
    for (;;) {
      std::this_thread::sleep_for(std::chrono::seconds(20));
      if (__llvm_profile_write_file() == 0) __llvm_profile_reset_counters();
    }
  }).detach();
#endif
#if defined(_WIN32)
  // (on by default from 2.2.8: on a busy PC the game's threads otherwise wait behind background programs. Our own
  // hidden test games stay at normal priority - they run beside the user's own games.)
  if (REXCVAR_GET(process_priority) >= 1 && !std::getenv("SVR2011_WINDOW_HIDDEN"))
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
#endif
}

}  // namespace svr2011

namespace {

inline void CpuPause() {
#if defined(__x86_64__) || defined(_M_X64)
  _mm_pause();
#elif defined(__aarch64__)
  __asm__ __volatile__("yield");
#endif
}

// Polls in the current wait on this thread, when it began and the last poll.
thread_local uint32_t t_polls = 0;
thread_local std::chrono::steady_clock::time_point t_wait_start, t_last_poll;

// Sleeps about `us` microseconds (Windows: a high-resolution timer; Sleep's
// granularity is a millisecond, too coarse to wait for a vsync).
void ShortSleep(int us) {
#if defined(_WIN32)
  thread_local HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                     TIMER_ALL_ACCESS);
  if (timer) {
    LARGE_INTEGER due;
    due.QuadPart = -int64_t(us) * 10;  // (relative, 100 ns units)
    if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
      WaitForSingleObject(timer, INFINITE);
      return;
    }
  }
  SwitchToThread();
#else
  std::this_thread::sleep_for(std::chrono::microseconds(us));
#endif
}

}  // namespace

#ifndef SVR2011_D3D_TRACE  // (the census build hooks it to count calls)
// GPU wait poll: r3 = 1 while the GPU hasn't caught up (keep waiting), 0 to
// give up (a GPU hang).
REX_EXTERN(__imp__sub_82919F18);
REX_HOOK_RAW(sub_82919F18) {
  __imp__sub_82919F18(ctx, base);
  if (ctx.r3.u32 != 1 || !REXCVAR_GET(gpu_wait_yield)) {
    t_polls = 0;
    return;
  }
  // A new wait: the caller's loop stops calling once the GPU catches up, so a
  // gap between polls starts the next one.
  const auto now = std::chrono::steady_clock::now();
  if (t_polls == 0 || now - t_last_poll > std::chrono::microseconds(500)) {
    t_polls = 0;
    t_wait_start = now;
  }
  ++t_polls;
  for (int i = 0; i < 8; ++i) CpuPause();  // (the console's db16cyc idle)
  if (t_polls >= 64) {                      // short waits: stay on the core
    if (now - t_wait_start < std::chrono::microseconds(300)) {
      std::this_thread::yield();            // give other ready threads the core
    } else {
      ShortSleep(100);                      // a long wait (vsync, a busy GPU)
    }
  }
  t_last_poll = std::chrono::steady_clock::now();
}
#endif

// The game's memory copy, sub_8215A000(dst, src, bytes) -> dst: 4-8% of the game-logic threads' time in a match
// or an entrance (recompiled, every word is byte-swapped in and out again). The same bytes land with the host's
// memcpy - for ranges that lie apart. Overlapping ranges stay with the game's own code, either way round: its
// forward copy repeats bytes when the target starts inside the source, and its large-copy path clears the target's
// cache lines ahead of itself, so a source just after the target is not moved as memmove would (the check below
// found 645 such differences in 4,000 random copies before this rule). So does a copy that crosses the E0000000
// line (the host offset changes there).
// Test aids: SVR2011_TEST_NO_NATIVE_MEMCPY=1 (off); SVR2011_TEST_MEMCPY_CHECK=1 - the first copy of 8 KB or more
// lends its target for 4,000 random copies (odd sizes, every alignment, overlaps both ways) done by the game's code
// and by ours, compared byte for byte; then every 64th real copy is done both ways and compared too.
REX_EXTERN(__imp__sub_8215A000);

namespace {

// True when the copy was done here.
inline bool NativeCopy(uint8_t* base, uint32_t dst, uint32_t src, uint32_t n) {
  const auto crosses = [n](uint32_t a) { return a < 0xE0000000u && uint64_t(a) + n > 0xE0000000u; };
  if ((dst > src ? dst - src : src - dst) < n || crosses(dst) || crosses(src) || uint64_t(dst) + n > 0x100000000ull ||
      uint64_t(src) + n > 0x100000000ull)
    return false;
  if (n) std::memcpy(base + dst + REX_PHYS_HOST_OFFSET(dst), base + src + REX_PHYS_HOST_OFFSET(src), n);
  return true;
}

void GameCopy(PPCContext& ctx, uint8_t* base, uint32_t dst, uint32_t src, uint32_t n) {
  PPCContext c = ctx;
  c.r3.u64 = dst;
  c.r4.u64 = src;
  c.r5.u64 = n;
  __imp__sub_8215A000(c, base);
}

std::atomic<int> g_copy_checks{0}, g_copy_diffs{0};

// [dst, dst+n) is about to be overwritten by the caller's copy: random copies inside it, both ways.
void CopySelfTest(PPCContext& ctx, uint8_t* base, uint32_t area, uint32_t size) {
  uint8_t* host = base + area + REX_PHYS_HOST_OFFSET(area);
  std::vector<uint8_t> start(size), game(size);
  uint32_t seed = 0x2011u;
  const auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
  for (uint32_t i = 0; i < size; ++i) start[i] = uint8_t(rnd());
  int diffs = 0, native = 0, kept = 0;
  for (int t = 0; t < 4000; ++t) {
    const uint32_t len = t < 1000 ? rnd() % 40 : t < 3000 ? rnd() % 700 : rnd() % (size / 2);
    const uint32_t s = rnd() % (size - len), d = (t & 1) ? rnd() % (size - len)
                                                          : uint32_t(std::min<int64_t>(size - len, std::max<int64_t>(0, int64_t(s) + int64_t(rnd() % 129) - 64)));
    std::memcpy(host, start.data(), size);
    GameCopy(ctx, base, area + d, area + s, len);
    std::memcpy(game.data(), host, size);
    std::memcpy(host, start.data(), size);
    if (NativeCopy(base, area + d, area + s, len)) ++native; else { ++kept; continue; }
    if (std::memcmp(game.data(), host, size) != 0) {
      if (++diffs <= 5) REXLOG_WARN("memcpy check: DIFFERENT - dst +{} src +{} bytes {}", d, s, len);
    }
  }
  REXLOG_INFO("memcpy check: 4000 random copies in {} bytes at {:08X}: {} done natively, {} left to the game's code "
              "(overlapping ranges), {} different", size, area, native, kept, diffs);
  g_copy_diffs += diffs;
}

}  // namespace

REX_HOOK_RAW(sub_8215A000) {
  static const bool off = std::getenv("SVR2011_TEST_NO_NATIVE_MEMCPY") != nullptr || !REXCVAR_GET(native_memcpy);
  static const bool check = std::getenv("SVR2011_TEST_MEMCPY_CHECK") != nullptr;
  const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32, n = ctx.r5.u32;
  if (off) {
    __imp__sub_8215A000(ctx, base);
    return;
  }
  if (check) {
    static std::atomic<bool> tested{false};
    if (n >= 8192 && n <= (1u << 20) && dst < 0xE0000000u && uint64_t(dst) + n <= 0xE0000000u && !tested.exchange(true))
      CopySelfTest(ctx, base, dst, n);
    static std::atomic<uint32_t> calls{0};
    if ((++calls & 63) == 0 && n && n <= (1u << 20)) {
      uint8_t* host = base + dst + REX_PHYS_HOST_OFFSET(dst);
      std::vector<uint8_t> before(host, host + n);
      if (NativeCopy(base, dst, src, n)) {
        std::vector<uint8_t> ours(host, host + n);
        std::memcpy(host, before.data(), n);
        GameCopy(ctx, base, dst, src, n);
        const bool same = std::memcmp(ours.data(), host, n) == 0;
        if (!same) ++g_copy_diffs;
        const int done = ++g_copy_checks;
        if (!same || done == 1 || done % 20000 == 0)
          REXLOG_INFO("memcpy check: {} real copies compared, {} different (last: {} bytes {:08X} <- {:08X})", done,
                      g_copy_diffs.load(), n, dst, src);
        ctx.r3.u64 = dst;
        return;
      }
    }
  }
  if (!NativeCopy(base, dst, src, n)) {
    __imp__sub_8215A000(ctx, base);
    return;
  }
  ctx.r3.u64 = dst;
}
