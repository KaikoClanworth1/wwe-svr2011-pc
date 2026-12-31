// The game's frame rate - see frame_rate.h.
//
// The timing block at 0x82EDDBE8 (written by sub_826E1AE8 SetFrameRate):
//   +8  int   fps                  +28 float 1/fps (Havok's step)
//   +32 float fps                  +36 float 1000/fps     +40 int 1000/fps
//   +60 float 60/fps (the step in 60 Hz frames, what most code scales by)
//   +64 float fps/60
// It only knows 25 / 30 / 50 / 60, and much of the game steps by whole
// frames or tells 30 from 60 only - so it stays at the game's own 60 here,
// and the frame rate is made by how often the world update runs.
//
// The game's loop (logic thread, sub_821595D8): wait for the render thread,
// then the world update sub_8269D768 - task list upkeep (sub_8269D3F0) and
// the task manager sub_8269C728(manager):
//   update pass: the systems' slot 1 (input among them), then group by group
//     (the scheduler +68's slot 4 allows the group) every live task's slot 1;
//   draw pass:   the systems' slot 2, the render kick (sub_826A6018 /
//     sub_826A6080), list upkeep, the systems' slot 3.
// Here the update pass runs once per 60 Hz tick of real time, the draw pass
// once a frame. A frame always gets at least one update (the menus are drawn
// in it), so the game draws at most 60 frames a second; the frame clock (the
// guest vblank, guest_vblank_hz) runs at the chosen rate up to 60. At 30 fps,
// or when the PC can't make 60, a frame runs two (up to four) updates; the
// extra ones repeat the controller reading and leave the characters' job to
// the frame's last update (below). Online lockstep: one update a frame.
#include "coarse_clock.h"
#include "universe_edit.h"
#include "frame_rate.h"
#include "cae_attire.h"
#include "cae_steps.h"
#include "match_box.h"
#include "match_record.h"
#include "match_diag.h"
#include "free_cam.h"
#include "net_stats.h"
#include "thread_cpu.h"
#include "fast_loads.h"
#include "fast_start.h"
#include "pad_icons.h"
#include "pad_map.h"
#include "pad_types.h"

#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>
#endif

#include <algorithm>
#include <atomic>
#include <map>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>
#include <rex/ui/presenter.h>
#include <rex/thread.h>

#include "arena_mods.h"
#include "caw_limits.h"
#include "generated/default/svr2011_init.h"
#include "jukebox.h"
#include "iquit.h"
#include "match_types.h"
#include "menu_panel.h"
#include "random_pick.h"
#include "rtwm_streak.h"
#include "native/native_renderer.h"
#include "online_overlay.h"
#include "backstage_access.h"
#include "backstage_choice.h"
#include "practice_access.h"
#include "online_rules.h"
#include "players.h"
#include "android_perf.h"
#include "mem_trace.h"
#include "ring_rules.h"
#include "report_page.h"
#include "superstar_mods.h"
#include "../modmaker/svrfmt/bytes.h"
#if SVR2011_DEBUG_SUITE
#include "debug_suite/debug_suite.h"
#endif

REXCVAR_DEFINE_INT32(frame_rate, 60, "GPU", "Frames a second: 30 or 60");
REXCVAR_DEFINE_BOOL(full_speed, true, "GPU",
                    "Keep the game at full speed when frames are slower than 60 (extra world updates); off: one "
                    "update a frame, as the console (slower when the device can't make 60)");

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t kTiming = 0x82EDDBE8;
constexpr uint32_t kMatchFrames = 0x82E3CD0C;  // the match's frame count (its clock: / fps)
constexpr uint32_t kChars = 0x82E3CC50;        // the wrestlers

uint8_t* g_base = nullptr;            // the guest's memory
rex::memory::Memory* g_memory = nullptr;  // (the thread dump: readable pages)
std::atomic<bool> g_scene_thirty{false};  // an entrance at the original's 30 fps
std::atomic<bool> g_lockstep{false};      // online: one world update per frame at 60
std::atomic<bool> g_in_match{false};      // 30 fps applies in matches only
std::atomic<void (*)()> g_match_start{nullptr};  // armed match start (ArmMatchStart)

using svrfmt::Rd32, svrfmt::RdF, svrfmt::Wr32, svrfmt::WrF;

// The frame clock: the frames the game draws a second. 30 fps (in a match,
// or an entrance at the original's 30) with the native renderer: the game
// still runs at 60 Hz, one world update a frame, and every other frame isn't
// shown or drawn (native::SetHalfFrames) - two updates a frame made the
// characters' job step two frames at a time, so game checks waiting for one
// animation frame (a pin's count, a move's hit) could miss it. In progress:
// only with the test aid SVR2011_TEST_HALF_30=1 for now (else 30 fps as
// before, two updates a frame).
// ONLINE (lockstep: one update a frame at 60 Hz, nothing else) FRAME RATE 30 is this way always, in matches and their
// entrances: the pads are exchanged and the world is updated 60 times a second as on the other side, only this
// machine's drawing is halved (a Switch's GPU took 24 ms a frame: both sides slowed down to it).
void SetFrameClock() {
  const bool online_half = g_lockstep && g_in_match && svr2011::TargetFrameRate() == 30 && svr2011::native::Enabled();
  const int fps = online_half ? 30 : g_lockstep ? 60 : g_scene_thirty ? 30 : svr2011::FrameRateNow();
  static const bool half_30 = std::getenv("SVR2011_TEST_HALF_30") != nullptr;
  const bool half = online_half || (fps == 30 && half_30 && svr2011::native::Enabled());
  svr2011::native::SetHalfFrames(half);
  rex::cvar::SetFlagByName("guest_vblank_hz", std::to_string(half ? 60 : fps));
  static int last = -1;
  if (int(half) * 1000 + fps != last) {
    last = int(half) * 1000 + fps;
    REXLOG_INFO("frame rate: the game draws {}{}", fps, half ? " (60 Hz, every other frame shown)" : "");
  }
}

void StartDeveloperAids(uint8_t* base);

}  // namespace

namespace svr2011 {

int TargetFrameRate() {
  return REXCVAR_GET(frame_rate) == 30 ? 30 : 60;  // (older settings' 120 / 144 / 240: 60)
}

int FrameRateNow() {
  // (test aid: SVR2011_TEST_IN_MATCH=1 - the chosen rate everywhere, e.g. the training ring)
  static const bool always = std::getenv("SVR2011_TEST_IN_MATCH") != nullptr;
  if (!REXCVAR_GET(full_speed)) return 60;  // (30 needs two updates a frame)
  return g_in_match || always ? TargetFrameRate() : 60;
}

void SetFrameRateInMatch(bool on) {
  if (!on) g_match_start = nullptr;
  if (g_in_match.exchange(on) != on) SetFrameClock();
}

bool InMatch() { return g_in_match.load(); }

void ArmMatchStart(void (*on_start)()) { g_match_start = on_start; }

void InstallFrameRate(rex::memory::Memory* memory) {
  if (!memory) return;
  g_memory = memory;
  g_base = memory->virtual_membase();
  SetFrameClock();
  REXLOG_INFO("frame rate: {} fps (the game draws {})", TargetFrameRate(), FrameRateNow());
  StartDeveloperAids(g_base);
}

// The timing block for `fps` frames a second.
void WriteTiming(uint8_t* base, int fps) {
  uint8_t* t = base + kTiming;
  Wr32(t + 8, uint32_t(fps));
  WrF(t + 28, 1.0f / float(fps));
  WrF(t + 32, float(fps));
  WrF(t + 36, 1000.0f / float(fps));
  Wr32(t + 40, uint32_t(1000 / fps));
  WrF(t + 60, 60.0f / float(fps));
  WrF(t + 64, float(fps) / 60.0f);
}

void ApplyFrameRate(uint8_t* base) { WriteTiming(base, 60); }

bool Lockstep() { return g_lockstep.load(); }

void SetLockstep(bool on) {
  if (g_lockstep.exchange(on) == on) return;
#if defined(__SWITCH__)
  // (denormals as on PC and Android: flushed in the vector code. Offline the Switch keeps them, a change of the mode costs time)
  rex::ppc::FPSCRRegister::flush_denormals = on;
#endif
  SetFrameClock();
  REXLOG_INFO("frame rate: online lockstep {}", on ? "on (one world update a frame, 60 Hz)" : "off");
  OnlineStepsTold(!on);  // (net_stats.h)
}

void SetSceneThirtyFps(bool on) {
  if (g_scene_thirty.exchange(on) != on) SetFrameClock();
}

// GRAPHICS -> FRAME RATE: the chosen rate, now.
void SetTargetFrameRate(int fps) {
  rex::cvar::SetFlagByName("frame_rate", std::to_string(fps));
  SetFrameClock();
  REXLOG_INFO("frame rate: {} fps (GRAPHICS; the game draws {})", TargetFrameRate(), FrameRateNow());
}

}  // namespace svr2011

// -- The world at 60 Hz ------------------------------------------------------

namespace {

Clock::time_point g_world_last;
double g_world_acc = 0;  // 60 Hz ticks of real time not yet run
int g_world_ticks = 1;   // update passes this frame
int g_world_passes = 1;  // (the passes run: 0 while the free camera holds the match)
// The next frame's updates, decided a frame early (report d3e211): the frame draws the poses the characters' job
// made in the frame before, so the job steps by the coming frame's updates - the poses then trail the world by one
// update in every frame. (Stepping by this frame's own updates, the gap was the next frame's count: with frames of
// 1 and 2 updates mixed - a phone at ~52 fps - bodies, faces, legs and the weapons in hand fell back on each
// 2-update frame and jumped ahead on the next.) 0: not planned (the frame's own updates, the old way).
int g_world_next = 0;

constexpr int kMaxTicks = 2;  // (below 30 fps the game slows down rather than racing: 3-4 updates a frame - a
                               // window in the background, tabbing out - crashed a worker thread, sub_8281F5F0)

// (with the host offset of guest addresses from 0xE0000000 up, as the game's own loads: a task or system in a physical fallback block was
// read a page early and its "vtable" was other data - the crashes at lr 8269D7B4 with heap 12's and heap 29's small blocks there)
uint32_t G32(uint8_t* base, uint32_t a) { return Rd32(base + a + REX_PHYS_HOST_OFFSET(a)); }

}  // namespace

int svr2011::WorldPassesThisFrame() { return g_world_passes; }

bool svr2011::GuestReadable(uint32_t a) {
  if (!g_memory) return false;
  auto* heap = g_memory->LookupHeap(a);
  return heap && heap->QueryRangeAccess(a, a + 3) != rex::memory::PageAccess::kNoAccess;
}

namespace {
void P32(uint8_t* base, uint32_t a, uint32_t v) { Wr32(base + a + REX_PHYS_HOST_OFFSET(a), v); }

// What the world update is running: a watchdog logs it when the update is
// stuck (a wait that a frame with two updates would never see end).
std::atomic<uint32_t> g_dbg_obj{0}, g_dbg_fn{0}, g_dbg_pass{0};
std::atomic<rex::system::KernelState*> g_kernel{nullptr};

// Every guest thread: id, name, where it is (lr) and its call stack (the
// back chain from r1: saved lr at each frame's -8) - for a stuck update. Only
// reads inside the thread's own stack (its PCR: +0x70 base, high; +0x74 end,
// low), and stops at the first link that leaves it or doesn't go up.

void DumpGuestThreads(uint8_t* base) {
  auto* kernel = g_kernel.load();
  if (!kernel || !g_memory) return;
  // (a stack's range can hold pages never mapped - its untouched end: each
  // word is read only from a readable page)
  const auto readable = [](uint32_t a) {
    auto* heap = g_memory->LookupHeap(a);
    return heap && heap->QueryRangeAccess(a, a + 3) != rex::memory::PageAccess::kNoAccess;
  };
  for (auto& t : kernel->object_table()->GetObjectsByType<rex::system::XThread>()) {
    if (!t || !t->is_guest_thread() || !t->thread_state() || !t->pcr_ptr()) continue;
    const PPCContext* c = t->thread_state()->context();
    const uint32_t hi = Rd32(base + t->pcr_ptr() + 0x70), lo = Rd32(base + t->pcr_ptr() + 0x74);
    const auto in_stack = [&](uint32_t a) { return lo < hi && a >= lo && a + 4 <= hi && readable(a); };
    std::string chain = fmt::format("{:08X}", uint32_t(c->lr));
    uint32_t sp = c->r1.u32;
    for (int i = 0; i < 16 && in_stack(sp); ++i) {
      const uint32_t prev = Rd32(base + sp);
      if (prev <= sp || !in_stack(prev) || !in_stack(prev - 8)) break;
      chain += fmt::format(" {:08X}", Rd32(base + prev - 8));
      sp = prev;
    }
    // (r3: in a wait - RtlEnterCriticalSection, a wait for an object - what it waits on)
    REXLOG_WARN("frame rate: thread {:08X} '{}' at {} (r3 {:08X})", t->thread_id(), t->name(), chain, c->r3.u32);
  }
  // The game's heap locks held (a critical section per heap, 28 bytes each from 0x82EC55B0: +0x10 lock count,
  // +0x14 recursion, +0x18 the owner's KTHREAD): a stuck update waiting on one (2.1.7 reports 228dce / 9ce92b: the
  // world update freeing in sub_8269B2D0 -> sub_8269AAD8, RtlEnterCriticalSection, after a match) shows its owner.
  // A busy one with no owner too (lock count not -1: 2.1.8 report 73e349 - the world update held heap 1 and waited
  // on a lock no thread was listed as holding).
  std::string held;
  for (uint32_t h = 0; h < 64; ++h) {
    const uint32_t cs = 0x82EC55B0 + h * 28, owner = Rd32(base + cs + 0x18);
    int32_t waiting = 0;  // (the lock count is the host's own int, updated atomically - not big-endian)
    std::memcpy(&waiting, base + cs + 0x10, 4);
    if ((!owner && waiting == -1) || base[cs] != 1) continue;  // (free; or not a critical section's event header)
    uint32_t id = 0;
    for (auto& t : kernel->object_table()->GetObjectsByType<rex::system::XThread>())
      if (t && owner && t->guest_object() == owner) id = t->thread_id();
    held += fmt::format(" [heap {} at {:08X}: thread {:08X} (KTHREAD {:08X}), lock count {}, recursion {}]", h, cs, id,
                        owner, waiting, int32_t(Rd32(base + cs + 0x14)));
  }
  REXLOG_WARN("frame rate: heap locks held:{}", held.empty() ? std::string(" none") : held);
}
std::atomic<int64_t> g_dbg_since{0};

// The motion fast-forward, sub_8239A6B0(obj) (its own code): while the object's +1316 is set it steps the motion -
// vtable[21](obj, 0) - until a step returns non-zero (the motion at its end), puts its time (+272) back, clears
// +1316 and runs one real step, vtable[21](obj, 1). A motion that never reaches its end kept that loop going for
// ever: the logic thread at a full core and a black screen (report be776c: a Universe triple threat, before the
// 3rd entrance). The steps are capped here - past the cap the rest of that motion is skipped, as if it had ended,
// and a line names it (its id +260, x +264, y +268). Test aids: SVR2011_TEST_FF_CAP=<steps> (0: no cap, the
// game's own loop), SVR2011_TEST_FF_LOG=1 (a line for every fast-forward).
constexpr uint32_t kFfCap = 20000;  // (normal ones: 1 or 2 steps in entrances and matches, 8 Nov tests)
std::atomic<uint32_t> g_ff_obj{0}, g_ff_key{0}, g_ff_steps{0};

uint32_t FfCap() {
  static const uint32_t cap = [] {
    const char* v = std::getenv("SVR2011_TEST_FF_CAP");
    return v ? uint32_t(std::strtoul(v, nullptr, 10)) : kFfCap;
  }();
  return cap;
}

uint32_t MotionKey(uint8_t* base, uint32_t obj) {
  return (G32(base, obj + 260) & 0xFFFF) << 16 | (G32(base, obj + 264) & 0xFF) << 8 | (G32(base, obj + 268) & 0xFF);
}

std::string MotionText(uint32_t key) {
  return fmt::format("{} x {} y {}", key >> 16, (key >> 8) & 0xFF, key & 0xFF);
}

void MotionStep(PPCContext& ctx, uint8_t* base, uint32_t obj, uint32_t r4) {  // obj->vtable[21](obj, r4)
  ctx.r3.u64 = obj;
  ctx.r4.u64 = r4;
  ctx.ctr.u64 = G32(base, G32(base, obj) + 84);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
}

// obj->vtable[slot](obj, r4, r5)
void Virt(PPCContext& ctx, uint8_t* base, uint32_t obj, int slot, uint32_t r4 = 0, uint32_t r5 = 0) {
  g_dbg_obj = obj;
  g_dbg_fn = G32(base, G32(base, obj) + slot * 4);
  g_dbg_since = svr2011::CoarseSteadyNs();  // (once per object: coarse_clock.h)
  ctx.r3.u64 = obj;
  ctx.r4.u64 = r4;
  ctx.r5.u64 = r5;
  ctx.ctr.u64 = G32(base, G32(base, obj) + slot * 4);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
}

// Test aid (Windows): SVR2011_TEST_HW_WATCH=<hex guest address> - a hardware write breakpoint (DR0, 4 bytes) on that
// guest word in every thread of the game (threads made later armed within a second): each write logs the new value
// and the writing thread's host calls, symbolized - the recompiled guest functions (sub_XXXXXXXX) that wrote it. For
// the INFERNO's system AED0F740, whose first word turns FFFFFFFF while it's still listed.
#if defined(_WIN32)
uint8_t* g_hw_watch = nullptr;  // (the watched word's host address)
LONG CALLBACK HwWatchHandler(EXCEPTION_POINTERS* e) {
  if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(e->ContextRecord->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
  e->ContextRecord->Dr6 = 0;
  static std::atomic<int> hits{0};
  if (const int n = ++hits; n <= 40) {
    static std::mutex mu;
    std::lock_guard lock(mu);
    static const bool sym = [] {
      SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
      return SymInitialize(GetCurrentProcess(), nullptr, TRUE) != FALSE;
    }();
    void* frames[24];
    const USHORT count = RtlCaptureStackBackTrace(0, 24, frames, nullptr);
    std::string calls;
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 128] = {};
    auto* s = reinterpret_cast<SYMBOL_INFO*>(buf);
    s->SizeOfStruct = sizeof(SYMBOL_INFO), s->MaxNameLen = 127;
    for (USHORT i = 1; i < count; ++i) {  // (0: this handler)
      DWORD64 d = 0;
      if (sym && SymFromAddr(GetCurrentProcess(), DWORD64(frames[i]), &d, s)) calls += fmt::format(" {}+{:X}", s->Name, d);
      else calls += fmt::format(" {:X}", uintptr_t(frames[i]));
      if (calls.size() > 900) break;
    }
    const uint32_t v = svrfmt::Rd32(g_hw_watch);
    REXLOG_WARN("frame rate: hw watch #{} - the word is now {:08X} (host thread {}, rip {:X}):{}", n, v,
                GetCurrentThreadId(), e->ContextRecord->Rip, calls);
  }
  return EXCEPTION_CONTINUE_EXECUTION;
}

void HwWatchAt(uint8_t* base, uint32_t guest) {
  static std::once_flag once;
  std::call_once(once, [base, guest] {
    g_hw_watch = base + guest;
    AddVectoredExceptionHandler(1, HwWatchHandler);
    REXLOG_INFO("frame rate: hw watch on guest {:08X} (host {:X})", guest, uintptr_t(g_hw_watch));
    std::thread([] {
      std::vector<DWORD> armed;
      const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
      for (;;) {
        if (HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); snap != INVALID_HANDLE_VALUE) {
          THREADENTRY32 te{sizeof(te)};
          for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == self ||
                std::find(armed.begin(), armed.end(), te.th32ThreadID) != armed.end())
              continue;
            HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
            if (!t) continue;
            bool set = false;  // (nothing allocated while it's suspended: it may hold the heap's lock)
            if (SuspendThread(t) != DWORD(-1)) {
              CONTEXT c{};
              c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
              if (GetThreadContext(t, &c)) {
                c.Dr0 = DWORD64(g_hw_watch);
                c.Dr7 = (c.Dr7 & ~0xF0003ull) | 1 | (1ull << 16) | (3ull << 18);  // (L0; write; 4 bytes)
                set = SetThreadContext(t, &c) != FALSE;
              }
              ResumeThread(t);
            }
            if (set) armed.push_back(te.th32ThreadID);
            CloseHandle(t);
          }
          CloseHandle(snap);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
      }
    }).detach();
  });
}

void HwWatchStart(uint8_t* base) {
  const char* v = std::getenv("SVR2011_TEST_HW_WATCH");
  if (const uint32_t guest = v ? uint32_t(std::strtoul(v, nullptr, 16)) : 0u) HwWatchAt(base, guest);
}
#else
void HwWatchAt(uint8_t*, uint32_t) {}
void HwWatchStart(uint8_t*) {}
#endif

// A system entry that can't be an object (a small number, an unreadable address): skipped, said once with where it was
// and what it held - report 7c294c: an entry of 7, the draw read an object at guest 7 (its writer not found yet: the
// line names the list place next time).
// An entry the frame manager's walks would call (a system's slot 1 / 2 / 3, a task's slot 1, the scheduler's 4): an
// object, its vtable in the game's image, the slot a function there. Not so - skipped, said once a match with the
// list, its place, the object, the vtable word and the slot. Reports 7c294c / c0dcff (systems, vtable -1: the read of
// slot 2 went to guest 7 - the 3 Nov Inferno case, sub_8224CAB8 reset a person record past its table of 6 over the
// next heap block) and f44896 / 6b3770 / c4857a (a task's slot read 0 / 0x10000, as the next entrant's entrance
// began). One page look-up an entry (the object); the vtable and the function by their range.
bool CallOkImpl(uint8_t* base, const char* list, uint32_t at, uint32_t o, int slot);
// (test aid SVR2011_TEST_NET_COST=1: the checks' time and count, logged every 10 s - what the net costs a frame)
bool CallOk(uint8_t* base, const char* list, uint32_t at, uint32_t o, int slot) {
  static const bool cost = std::getenv("SVR2011_TEST_NET_COST") != nullptr;
  if (!cost) return CallOkImpl(base, list, at, o, slot);
  static uint64_t ns = 0, calls = 0;
  static auto last = Clock::now();
  const auto t0 = Clock::now();
  const bool ok = CallOkImpl(base, list, at, o, slot);
  ns += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count()), ++calls;
  if (Clock::now() - last >= std::chrono::seconds(10)) {
    REXLOG_INFO("[svr2011] frame: test - the net checked {} entries in 10 s, {:.0f} ns each, {:.3f} ms a second", calls,
                calls ? double(ns) / calls : 0.0, double(ns) / 1e7);
    ns = calls = 0, last = Clock::now();
  }
  return ok;
}
bool CallOkImpl(uint8_t* base, const char* list, uint32_t at, uint32_t o, int slot) {
  uint32_t vt = 0, fn = 0;
  if (o >= 0x10000 && svr2011::GuestReadable(o)) {
    vt = G32(base, o);
    if (vt >= 0x82000000u && vt < 0x83000000u - 4 * uint32_t(slot)) {
      fn = G32(base, vt + 4 * uint32_t(slot));
      if (fn >= 0x82000000u && fn < 0x83000000u) return true;
    }
  }
  static std::atomic<uint32_t> told{0xFFFFFFFFu};
  const uint32_t match = G32(base, 0x82EDEB48);
  if (told.exchange(match) != match)
    REXLOG_ERROR("[svr2011] frame: {} entry at {:08X} holds {:08X} (vtable word {:08X}, slot {} -> {:08X}) - no callable "
                 "object, skipped (said once a match)", list, at, o, vt, slot, fn);
  return false;
}

// The manager's systems (list +0..+8, then +68): their slot `slot`.
void Systems(PPCContext& ctx, uint8_t* base, uint32_t m, int slot, bool scheduler_first) {
  HwWatchStart(base);  // (test aid, above)
  {  // (report 7c294c: where the system list lives - a line each time the manager or its storage moves; rare)
    static uint32_t last_m = 0, last_begin = 0;
    const uint32_t begin = G32(base, m + 0);
    if (m != last_m || begin != last_begin) {
      last_m = m, last_begin = begin;
      REXLOG_INFO("[svr2011] frame: the systems' list - manager {:08X}, entries {:08X}..{:08X} ({} slots, +4 {:08X})", m,
                  begin, G32(base, m + 8), (G32(base, m + 8) - begin) / 4, G32(base, m + 4));
    }
  }
  // (as the original: list ends read once before each loop, +68 read when used)
  if (scheduler_first)
    if (const uint32_t o = G32(base, m + 68); o && CallOk(base, "the systems scheduler", m + 68, o, slot)) Virt(ctx, base, o, slot);
  for (uint32_t p = G32(base, m + 0), end = G32(base, m + 8); p != end; p += 4) {
    const uint32_t o = G32(base, p);
    if (o != 0xFFFFFFFF && CallOk(base, "a systems list", p, o, slot)) Virt(ctx, base, o, slot);
  }
  if (!scheduler_first)
    if (const uint32_t o = G32(base, m + 68); o && CallOk(base, "the systems scheduler", m + 68, o, slot)) Virt(ctx, base, o, slot);
}

// Drops the removed (-1) entries of the list at `l` (begin +0, end +8, dirty +12).
void Compact(uint8_t* base, uint32_t l) {
  if (G32(base, l + 12) == 0) return;
  uint32_t out = G32(base, l);
  for (uint32_t p = G32(base, l); p != G32(base, l + 8); p += 4)
    if (const uint32_t v = G32(base, p); v != 0xFFFFFFFF) P32(base, out, v), out += 4;
  P32(base, l + 8, out);
  P32(base, l + 12, 0);
}

// Research aid (with SVR2011_TEST_LOST_TRACE): a watched guest word (the
// pin judge's count, set by its hook) - each task or system call that
// changes it is logged.
bool g_extra_update = false;  // (see below: an extra update of this frame)
// A pin's count is on: the pin judge's hook (sub_822446E0) sets it each update - the pinner's +516 is 2 and the
// referee is in his count motion (190).
std::atomic<bool> g_pin_counting{false};
std::atomic<bool> g_pin_cpu{false};  // (the man pinned is a CPU: one update a frame while counted - see the judge's hook)
std::atomic<uint32_t> g_pin_cpu_frame{0};
std::atomic<uint32_t> g_pin_cpu_pad{0};  // (that CPU's controller, its +2584: see sub_8221D148's hook)  // (the match frame the judge last saw it: a judge gone quiet after a 3 ends the rule)
// The frames the world-update hook has started (g_frame_serial) and the one in which the judge last saw a CPU's count
// (g_pin_cpu_serial). The one-update rule holds only while the judge keeps running: a 3 that ends the match leaves
// the judge silent with g_pin_counting / g_pin_cpu still set, and the match clock then stands (the replay, the
// highlights) or starts again at 0 (the menus' match, the next match) - "clock <= the pin's frame + 2" stayed true,
// every frame below 60 fps held to one update: slow motion after the pin, in the replays, the menus and the next
// match until its clock passed the old pin's frame (report 752e29, Android 2.2.2).
std::atomic<uint64_t> g_frame_serial{0}, g_pin_cpu_serial{0};

// The characters' job's hand-offs, the last 512 (all threads), dumped with a
// stuck world update - for the "stuck in pass 20" freeze (Android, 4+ people
// at 2 updates a frame). Kinds: F frame (a ticks), R/r round run/skipped (a
// job +92, b +104), P/p paused round run/skipped, E/e its second half, J job
// run (a ticks), W/w job wait in/out (a idx, b flag), O owed round before
// the draw (a 1 round, 0 paused).
struct JobEvent {
  uint32_t frame;
  char kind;
  uint8_t pass, extra, thread;
  uint32_t a, b;
};
JobEvent g_job_events[512];
std::atomic<uint32_t> g_job_event_next{0};
std::atomic<uint32_t> g_job_frame{0};
std::atomic<int> g_dbg_pass_now{0};
void JobEv(char kind, uint32_t a = 0, uint32_t b = 0, uint8_t thread = 0) {
  const uint32_t i = g_job_event_next.fetch_add(1) % 512;
  g_job_events[i] = {g_job_frame.load(), kind, uint8_t(g_dbg_pass_now.load()), uint8_t(g_extra_update), thread, a, b};
}
void DumpJobEvents() {
  const uint32_t end = g_job_event_next.load();
  std::string line;
  for (uint32_t i = end > 160 ? end - 160 : 0; i < end; ++i) {
    const JobEvent& e = g_job_events[i % 512];
    line += fmt::format(" {}{}{}:{}/{:X}/{:X}", e.frame % 1000, e.kind, e.extra ? "x" : "", e.pass, e.a, e.b);
    if (line.size() > 900) {
      REXLOG_WARN("frame rate: job events{}", line);
      line.clear();
    }
  }
  if (!line.empty()) REXLOG_WARN("frame rate: job events{}", line);
}
std::atomic<uint32_t> g_watch{0};
uint32_t g_watch_last = 0;
void WatchCheck(uint8_t* base, const char* where, uint32_t obj, uint32_t fn) {
  const uint32_t a = g_watch.load();
  if (!a) return;
  const uint32_t v = Rd32(base + a);
  if (v == g_watch_last) return;
  REXLOG_INFO("lost trace: watch {:08X} {} -> {} in {} (object {:08X} function {:08X}), frame {}{}", a, int32_t(g_watch_last),
              int32_t(v), where, obj, fn, Rd32(base + kMatchFrames), g_extra_update ? " (extra update)" : "");
  g_watch_last = v;
}

void UpdatePass(PPCContext& ctx, uint8_t* base, uint32_t m) {
  WatchCheck(base, "before the update", 0, 0);
  Systems(ctx, base, m, 1, false);
  WatchCheck(base, "the systems' slot 1", 0, 0);
  P32(base, m + 96, 1);
  const uint32_t groups = (G32(base, m + 40) - G32(base, m + 32)) >> 4;
  for (uint32_t g = 0; g < groups; ++g) {
    if (const uint32_t scheduler = G32(base, m + 68); scheduler && CallOk(base, "the scheduler", m + 68, scheduler, 4)) {
      Virt(ctx, base, scheduler, 4, g, G32(base, m + 80));
      if (ctx.r3.u32 == 0) continue;
    }
    const uint32_t list = G32(base, m + 32) + g * 16;
    for (uint32_t p = G32(base, list), end = G32(base, list + 8); p != end; p += 4) {
      const uint32_t t = G32(base, p);
      if (t != 0xFFFFFFFF && CallOk(base, "a group task list", p, t, 1) && G32(base, t + 8) != 0) {
        Virt(ctx, base, t, 1);
        WatchCheck(base, "a task", t, g_dbg_fn.load());
      }
    }
  }
  ctx.r3.u64 = m;
  sub_8269C648(ctx, base);  // (the groups' lists)
  P32(base, m + 96, 0);
}

void DrawPass(PPCContext& ctx, uint8_t* base, uint32_t m) {
  Systems(ctx, base, m, 2, false);
  P32(base, m + 100, 1);
  constexpr uint32_t kRenderQueue = 0x82ED6030;
  ctx.r3.u64 = G32(base, kRenderQueue);
  sub_826A6018(ctx, base);
  ctx.r3.u64 = G32(base, kRenderQueue);
  sub_826A6080(ctx, base);
  P32(base, m + 100, 0);
  ctx.r3.u64 = m;
  sub_8269C6B8(ctx, base);
  Compact(base, m + 16);
  Systems(ctx, base, m, 3, true);
}

// The controllers are read in the update pass (a system's slot 1 ->
// sub_826CA070 -> XamInputGetState through sub_82905058), and some menus look
// at the presses after the update. With two updates in a frame a press would
// be new in the first and held in the second - lost to those menus - so all
// but the last update of a frame (an extra update) see the previous reading
// again (no change): a press arrives in the frame's last update.

std::atomic<uint64_t> g_lat_drawn{0};  // (latency test aid: frames drawn)
// Render-thread commands the logic thread queued this frame (see
// sub_8269B2D0 below).
std::vector<uint32_t> g_frame_commands;
std::atomic<std::thread::id> g_logic_thread{};  // (the thread running the world update)
// The characters' job's round (sub_8216F4C8, below) or its paused round
// (sub_8216ED38 + sub_8216E458) an extra update left, for the frame's last
// update - or, when that one reached neither, for before the draw.
enum class JobOwed { kNone, kRound, kPaused };
JobOwed g_job_owed = JobOwed::kNone;
uint32_t g_job_paused_obj = 0;   // (sub_8216ED38's r3)
bool g_job_paused_e458 = false;  // (sub_8216E458 followed it)
struct InputReading {
  bool valid = false;
  uint32_t result = 0;
  uint8_t state[16] = {};  // XINPUT_STATE
};
InputReading g_input[8];

// Test aid: SVR2011_TEST_MATCH_TIME=<s> - 20 s into a match its time jumps to
// <s> (a timed match then ends on its own).
void TestMatchTime(uint8_t* base) {
  static const double test_time = [] {
    const char* v = std::getenv("SVR2011_TEST_MATCH_TIME");
    return v ? std::atof(v) : 0.0;
  }();
  if (test_time <= 0) return;
  static uint32_t last = 0;
  static bool jumped = false;
  const uint32_t frames = G32(base, kMatchFrames);
  if (frames < last) jumped = false;  // (a new match)
  last = frames;
  if (!jumped && frames > 20 * 60 && frames < test_time * 60) {
    jumped = true;
    P32(base, kMatchFrames, uint32_t(test_time * 60));
    REXLOG_INFO("frame rate: test - match time set to {} s", test_time);
  }
}

}  // namespace

void svr2011::HwWatchOn(uint8_t* base, uint32_t guest) { HwWatchAt(base, guest); }

REX_EXTERN(__imp__sub_8239A6B0);
REX_HOOK_RAW(sub_8239A6B0) {
  const uint32_t obj = ctx.r3.u32;
  if (!G32(base, obj + 1316)) {  // (no fast-forward: one step, the game's own)
    __imp__sub_8239A6B0(ctx, base);
    return;
  }
  const uint32_t time = G32(base, obj + 272), key = MotionKey(base, obj), cap = FfCap();
  g_ff_key = key, g_ff_steps = 0, g_ff_obj = obj;
  const auto t0 = Clock::now();
  uint32_t steps = 0;
  bool capped = false;
  for (;;) {
    MotionStep(ctx, base, obj, 0);
    g_ff_steps = ++steps;
    if (ctx.r3.u32) break;
    if (cap && steps >= cap) {
      capped = true;
      break;
    }
  }
  g_ff_obj = 0;
  P32(base, obj + 272, time);
  P32(base, obj + 1316, 0);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
  static const bool log = std::getenv("SVR2011_TEST_FF_LOG") != nullptr;
  static uint32_t calls = 0, most = 0;  // (the test line: each new most steps, with the fast-forwards so far)
  ++calls;
  if (capped)
    REXLOG_WARN("[svr2011] motion fast-forward: object {:08X} motion {} (now {}) not at its end after {} steps ({} ms)"
                " - the rest of it skipped", obj, MotionText(key), MotionText(MotionKey(base, obj)), steps, ms);
  else if (log && steps > most)
    REXLOG_INFO("[svr2011] motion fast-forward: object {:08X} motion {} (now {}): {} steps ({} ms) - the most so far,"
                " fast-forward {}", obj, MotionText(key), MotionText(MotionKey(base, obj)), steps, ms, calls);
  if (steps > most) most = steps;
  MotionStep(ctx, base, obj, 1);
}

// The world update, once a frame of the game's loop: how many 60 Hz ticks
// this frame runs (at least one).
REX_EXTERN(__imp__sub_8269D768);
REX_HOOK_RAW(sub_8269D768) {
  svr2011::PerfHintThread();  // (android_perf.h: the world update's thread in the phone's hint session)
  if (!g_kernel) g_kernel = REX_KERNEL_STATE();  // (for the stuck-update thread dump)
  svr2011::CommBanksFrame(ctx, base);  // (a match's missing commentary banks asked for again: superstar_mods.h)
  // Test aid: SVR2011_TEST_GUEST_FAULT=<seconds> - that long after the first world update, one write to guest
  // address 0 (unmapped: a fault no handler takes) - proves guest_faults.cpp: one log line with the place, then a
  // crash report and the game closes (Android: no endless retry).
  static const int fault_secs = [] { const char* v = std::getenv("SVR2011_TEST_GUEST_FAULT"); return v ? std::atoi(v) : 0; }();
  if (fault_secs > 0) {
    static const auto first = std::chrono::steady_clock::now();
    if (std::chrono::steady_clock::now() - first >= std::chrono::seconds(fault_secs)) {
      REXLOG_WARN("frame rate: SVR2011_TEST_GUEST_FAULT - writing guest address 0 now");
      rex::FlushLogging();
      *reinterpret_cast<volatile uint32_t*>(base) = 0x0DEFACED;
    }
  }
  // Test aid: SVR2011_TEST_HEAP_LOCK_SHOW=<heap> (with SVR2011_TEST_DUMP_AT=<s>): from 2 s before the dump to 2 s
  // after it, that heap's lock names this thread (the world update's) as its owner - the lock itself left free, so a
  // real taker just writes its own - and the dump's "heap locks held" line shows it.
  if (static const char* v = std::getenv("SVR2011_TEST_HEAP_LOCK_SHOW"); v && *v) {
    static const int dump_at = [] { const char* d = std::getenv("SVR2011_TEST_DUMP_AT"); return d ? std::atoi(d) : 0; }();
    static const auto t0 = Clock::now();
    static int state = 0;  // (0 before, 1 shown, 2 done)
    const uint32_t cs = 0x82EC55B0 + uint32_t(std::atoi(v)) * 28;
    const auto at = std::chrono::duration<double>(Clock::now() - t0).count();
    if (state == 0 && dump_at > 2 && at > dump_at - 2) {
      state = 1;
      const uint32_t me = rex::system::XThread::GetCurrentThread()->guest_object();
      for (int k = 0; k < 4; ++k) base[cs + 0x18 + k] = uint8_t(me >> (24 - 8 * k));
      REXLOG_WARN("frame rate: test - heap {}'s lock shown as owned by this thread (KTHREAD {:08X})", std::atoi(v), me);
    } else if (state == 1 && at > dump_at + 2) {
      state = 2;
      for (int k = 0; k < 4; ++k) base[cs + 0x18 + k] = 0;
    }
  }
  // Test aid: SVR2011_TEST_SLOW_MS=<ms> - a slow PC (each frame that much longer).
  static const int slow_ms = [] { const char* v = std::getenv("SVR2011_TEST_SLOW_MS"); return v ? std::atoi(v) : 0; }();
  // (SVR2011_TEST_SLOW_IN_MATCH=1: only while a match runs - the menus at speed for the scripted route)
  // (=2: only while the match's clock runs - the highlights and replays at speed)
  static const char* slow_in_match = std::getenv("SVR2011_TEST_SLOW_IN_MATCH");
  static uint32_t slow_clock = 0;
  const bool clock_runs = G32(base, kMatchFrames) != slow_clock;
  slow_clock = G32(base, kMatchFrames);
  if (slow_ms > 0 && (!slow_in_match || (*slow_in_match == '2' ? clock_runs : g_in_match.load())))
    std::this_thread::sleep_for(std::chrono::milliseconds(slow_ms));
  const auto now = Clock::now();
  if (g_world_last == Clock::time_point{}) g_world_last = now - std::chrono::microseconds(16667);
  g_world_acc += std::chrono::duration<double>(now - g_world_last).count() * 60.0;
  g_world_last = now;
  int measured = std::clamp(int(g_world_acc), 1, kMaxTicks);
  g_world_acc = std::clamp(g_world_acc - measured, -0.5, 1.0);
  // Test aid: SVR2011_TEST_TICK_PATTERN=1,1,1,1,2 - in a match, the world updates per frame follow that pattern
  // whatever the frame took (a phone's ~52 fps without its timing; frame shots don't change it). Report d3e211.
  static const std::vector<int> tick_pattern = [] {
    std::vector<int> v;
    if (const char* p = std::getenv("SVR2011_TEST_TICK_PATTERN"))
      for (const char* c = p; *c; ++c)
        if (*c >= '1' && *c <= '9') v.push_back(std::min(*c - '0', kMaxTicks));
    return v;
  }();
  if (!tick_pattern.empty() && g_in_match.load() && !g_lockstep) {
    static size_t at = 0;
    measured = tick_pattern[at++ % tick_pattern.size()], g_world_acc = 0;
  }
  // The updates measured now run in the next frame; this frame runs those measured in the last (g_world_next, see
  // its note: the same updates in all, a frame later). Test aid SVR2011_TEST_JOB_TICKS_OLD=1: 2.2.3's way (this
  // frame's own, the job by them).
  static const bool ticks_old = std::getenv("SVR2011_TEST_JOB_TICKS_OLD") != nullptr;
  if (ticks_old) {
    g_world_ticks = measured, g_world_next = 0;
  } else {
    g_world_ticks = g_world_next > 0 ? g_world_next : 1;
    g_world_next = measured;
  }
  if (g_lockstep || !REXCVAR_GET(full_speed)) g_world_ticks = 1, g_world_acc = 0, g_world_next = 0;
  // (Test aid SVR2011_TEST_PIN_ONE_UPDATE=1: a pin's count at one update a frame - 2.2.0's way, which slowed the
  // world down below 60 fps. The count's lost step is put right at its cause now: sub_822EB8D8, below.)
  if (static const bool one = std::getenv("SVR2011_TEST_PIN_ONE_UPDATE") != nullptr; one && g_pin_counting.load())
    g_world_ticks = 1, g_world_acc = 0;
  // A CPU pinned: one update a frame while the count runs (report bead2e; see the judge's hook). The count is then
  // slower in real time below 60 fps - only while a CPU is pinned; a human pinned keeps full speed.
  // (the judge seen in this frame or the last two: else the count is over, whatever the flags last said. Test aid
  // SVR2011_TEST_PIN_RULE_STALE=1: 2.2.2's way, the clock test alone)
  static const bool stale_way = std::getenv("SVR2011_TEST_PIN_RULE_STALE") != nullptr;
  const uint64_t serial = ++g_frame_serial;
  const bool judge_quiet = serial > g_pin_cpu_serial.load() + 2;
  const bool judge_live = stale_way || !judge_quiet;
  if (g_pin_counting.load() && g_pin_cpu.load() && judge_quiet) {
    if (!stale_way) {
      g_pin_counting = false, g_pin_cpu = false;  // (the judge went quiet: the count is over)
      static int told = 0;
      if (++told <= 20 || told % 100 == 0)
        REXLOG_INFO("pin count: the judge went quiet (match frame {}, the pin's {}) - one-update rule over ({} times)",
                    G32(base, kMatchFrames), g_pin_cpu_frame.load(), told);
    } else if (g_world_ticks > 1 && G32(base, kMatchFrames) <= g_pin_cpu_frame.load() + 2) {
      static uint64_t held = 0;  // (the old way: frames held to one update with no count going)
      if (++held == 1 || held % 600 == 0)
        REXLOG_INFO("pin count: test (2.2.2's way) - {} frames held to one update with the judge quiet (match frame "
                    "{}, the pin's {})", held, G32(base, kMatchFrames), g_pin_cpu_frame.load());
    }
  }
  // (2.2.2-2.2.5's way, off now: the CPU's AI steps once a frame in the count instead - sub_8221D148's hook. Test
  // aid SVR2011_TEST_PIN_CPU_RULE=1 brings the rule back)
  if (static const bool on = std::getenv("SVR2011_TEST_PIN_CPU_RULE") != nullptr;
      on && g_pin_counting.load() && g_pin_cpu.load() && g_world_ticks > 1 && judge_live &&
      G32(base, kMatchFrames) <= g_pin_cpu_frame.load() + 2) {
    static uint32_t told_frame = 0, told = 0;
    if (const uint32_t f = G32(base, kMatchFrames); f > told_frame + 300 && (++told <= 20 || told % 100 == 0)) {
      told_frame = f;
      REXLOG_INFO("pin count: a CPU is pinned - one update a frame until the count ends (was {}; {} times)",
                  g_world_ticks, told);
    }
    g_world_ticks = 1, g_world_acc = 0;
  }
#if SVR2011_DEBUG_SUITE
  if (const int n = svr2011::dbg::SpeedTicks(); n && !g_lockstep) g_world_ticks = n, g_world_acc = 0;  // (dbg_speed)
#endif
  if (const int n = svr2011::MatchReplayPasses(); n > 0)
    g_world_ticks = n, g_world_acc = 0, g_world_next = 0;  // (a replay: as recorded - the job by the frame's own)
  // (a static loading / info screen: fast_loads.h)
  if (const int n = svr2011::FastLoadsTicks(base); n > 1 && !g_lockstep && !g_in_match.load())
    g_world_ticks = n, g_world_acc = 0;
  // 30 fps at 60 Hz (SetHalfFrames): while frames take two updates (a PC that
  // can't keep 60 Hz) every frame is shown - as 30 fps did before - and every
  // other one again once it keeps up (a running average of the updates).
  {
    static double avg_ticks = 1.0;
    static bool suspended = false;
    avg_ticks = avg_ticks * 0.95 + g_world_ticks * 0.05;
    const bool want = suspended ? avg_ticks > 1.1 : avg_ticks > 1.3;
    if (want != suspended) {
      suspended = want;
      svr2011::native::SetHalfSuspended(want);
      static int count = 0;
      if (svr2011::native::HalfFrames() && (++count <= 10 || count % 100 == 0))
        REXLOG_INFO("frame rate: 30 fps at 60 Hz - {} ({:.2f} updates a frame)",
                    want ? "every frame shown (the world can't keep 60 Hz)" : "every other frame shown again", avg_ticks);
    }
  }
  svr2011::HctpBeforeFrame(base);  // (match_types.h: a door's placements held)
  svr2011::RtwmBeforeFrame(base);  // (rtwm_streak.h: test aids)
  __imp__sub_8269D768(ctx, base);
#if SVR2011_DEBUG_SUITE
  svr2011::dbg::BootFrame(ctx, base);  // (dbg_boot: debug_suite.h)
  svr2011::dbg::ClockFrame();          // (dbg_state_clock)
  svr2011::dbg::TestFrame(base);       // (dbg_test: controlled tests - the end after the last)
#endif
  TestMatchTime(base);
  svr2011::MatchTypesUpdate(ctx, base);  // (match_types.h: the lumberjacks, Slobber Knocker)
  svr2011::HctpRoomUpdate(ctx, base);    // (match_types.h: an HCTP backstage room's gimmicks)
  svr2011::JukeboxUpdate(ctx, base);     // (jukebox.h: a song stopped, skipped or previewed)
  // An armed match start (ArmMatchStart): once the match's frame count has
  // gone up 30 updates running. Online the updates that wait for a slower player's input stand between them: up to
  // half a second of them doesn't start the count again (the faster game never got to 30, m35's row SLOW: no match
  // layout on a touch screen, no full width, no chosen frame rate for the whole match).
  static uint32_t last_frames = 0;
  static int counting = 0, standing = 0;
  const uint32_t frames = G32(base, kMatchFrames);
  const bool goes = frames > last_frames;
  if (goes) ++counting, standing = 0;
  else if (frames < last_frames || ++standing > (g_lockstep ? 30 : 0)) counting = 0;
  last_frames = frames;
  if (goes && counting >= 30)
    if (auto start = g_match_start.exchange(nullptr)) start();

}

// The task manager: the update pass per tick, the draw pass once (see top).
// The frame manager's lists have a fixed size ({begin, limit, end, dirty}): an add to a full one drops the new entry
// silently - a system made but never updated (sub_8269CA80: the systems' list), a task in no group (sub_8269C340 /
// sub_8269C450: the group lists at +32 / +44). More weapons and big arenas add objects: a drop is said once a match,
// and each list's fullest point of the match is logged when the next match's first add comes (limits research).
namespace {
struct ListFill {
  uint32_t peak = 0, cap = 0;
  bool dropped = false;
};
std::mutex g_fill_mutex;
std::map<uint32_t, ListFill> g_fill;  // list -> this match's fill
uint32_t g_fill_match = 0xFFFFFFFFu;
void NoteListAdd(uint8_t* base, uint32_t list, const char* what) {
  const uint32_t begin = G32(base, list), limit = G32(base, list + 4), end = G32(base, list + 8);
  if (limit < begin || end < begin) return;
  const uint32_t match = G32(base, 0x82EDEB48), cap = (limit - begin) / 4, n = (end - begin) / 4;
  std::lock_guard lock(g_fill_mutex);
  if (match != g_fill_match) {
    if (g_fill_match != 0xFFFFFFFFu) {
      std::string s;
      for (const auto& [l, f] : g_fill)
        if (f.cap && f.peak * 4 >= f.cap * 3) s += fmt::format(" {:08X} {}/{}{}", l, f.peak, f.cap, f.dropped ? " FULL" : "");
      if (!s.empty()) REXLOG_INFO("[svr2011] frame: lists 3/4 full or more last match (list fill/size):{}", s);
    }
    g_fill.clear(), g_fill_match = match;
  }
  ListFill& f = g_fill[list];
  f.cap = cap, f.peak = std::max(f.peak, std::min(n + 1, cap));
  if (n >= cap && !f.dropped) {
    f.dropped = true;
    REXLOG_ERROR("[svr2011] frame: {} {:08X} is full ({} entries) - the new one is dropped (never updated)", what, list, cap);
  }
}
}  // namespace
// A person record reset (sub_8224CAB8(table, index): 36-byte records from table + 8, six of them) - an index of 6 or
// more writes past the table into the next heap block (-1 at +28 / +40). The 3 Nov Inferno case: that block was a
// listed system, and the draw then read guest 7 (frame_rate's Systems) - the signature of reports 7c294c, c0dcff,
// 6b3770, c4857a, f44896 (lr 8269D7B4). Said once a match with its caller, for the cause (an ally's run-in? a
// lumberjack?); the write itself still happens (skipping it moved the crash elsewhere on 3 Nov).
REX_EXTERN(__imp__sub_8224CAB8);
REX_HOOK_RAW(sub_8224CAB8) {
  const int32_t index = ctx.r4.s32;
  if (index >= 6) {
    static std::atomic<uint32_t> told{0xFFFFFFFFu};
    const uint32_t match = G32(base, 0x82EDEB48);
    if (told.exchange(match) != match)
      REXLOG_ERROR("[svr2011] frame: person record {} reset in a table of 6 ({:08X}, caller {:08X}) - it writes past the "
                   "table (the 3 Nov Inferno crash; 7c294c is not proven)", index, ctx.r3.u32, uint32_t(ctx.lr));
  }
  __imp__sub_8224CAB8(ctx, base);
}

REX_EXTERN(__imp__sub_8269CA80);
REX_HOOK_RAW(sub_8269CA80) {  // (a system made: added to the manager's systems' list)
  if (const uint32_t m = G32(base, 0x82EC5F94)) NoteListAdd(base, m, "the systems' list");
  __imp__sub_8269CA80(ctx, base);
}
REX_EXTERN(__imp__sub_8269C340);
REX_HOOK_RAW(sub_8269C340) {  // (r3 the manager, r4 the group)
  NoteListAdd(base, G32(base, ctx.r3.u32 + 32) + ctx.r4.u32 * 16, "a group's task list (+32)");
  __imp__sub_8269C340(ctx, base);
}
REX_EXTERN(__imp__sub_8269C450);
REX_HOOK_RAW(sub_8269C450) {
  NoteListAdd(base, G32(base, ctx.r3.u32 + 44) + ctx.r4.u32 * 16, "a group's list (+44)");
  __imp__sub_8269C450(ctx, base);
}

REX_EXTERN(__imp__sub_8269C728);
REX_HOOK_RAW(sub_8269C728) {
  g_logic_thread = std::this_thread::get_id();
  svr2011::NoteThreadRole("logic");  // (thread_cpu.h)
  const auto saved = ctx;
  const uint32_t m = ctx.r3.u32;
  constexpr uint32_t kOwner = 0x82EC5F94;
  const uint32_t owner = G32(base, kOwner);
  ctx.r3.u64 = owner + 108;
  REX_CALL_INDIRECT_FUNC(0x82D4753Cu);  // (RtlEnterCriticalSection)
  P32(base, owner + 136, 1);
  g_job_owed = JobOwed::kNone;
  g_frame_commands.clear();  // (last frame's ran at the barrier)
  g_job_frame.fetch_add(1);
  JobEv('F', uint32_t(g_world_ticks));
  // (free camera F8: the match held - no update passes, the frame drawn as it was; free_cam.h)
  const int passes = svr2011::FreeCamPaused() && !g_lockstep && svr2011::InMatch() ? 0 : g_world_ticks;
  g_world_passes = passes;
  for (int i = 0; i < passes; ++i) {
    if (i > 0 && svr2011::HctpInRoom()) {  // (HCTP rooms only: a slow frame's updates each have the room's - the last one's comes after the frame)
      const auto before = ctx;
      svr2011::HctpRoomUpdate(ctx, base);
      svr2011::HctpBeforeFrame(base);
      ctx = before;
    }
    g_dbg_pass_now = 10 + i;
    g_dbg_pass = 10 + i;
    g_extra_update = i + 1 < passes;
    UpdatePass(ctx, base, m);
  }
  g_extra_update = false;
  svr2011::FreeCamFrame(base);  // (free_cam.h)
  if (g_job_owed != JobOwed::kNone) {  // (only an extra update reached the job this frame)
    const auto before = ctx;
    const bool round = g_job_owed == JobOwed::kRound;
    g_dbg_pass_now = 19;
    JobEv('O', round ? 1 : 0);
    if (round) {
      sub_8216F4C8(ctx, base);
    } else {
      ctx.r3.u64 = g_job_paused_obj;
      sub_8216ED38(ctx, base);
      if (g_job_paused_e458) {
        ctx.r3.u64 = g_job_paused_obj;
        sub_8216E458(ctx, base);
      }
    }
    g_job_owed = JobOwed::kNone;
    ctx = before;
    static int late[2] = {};
    const int n = ++late[round];
    if (n == 1 || n % 100 == 0)
      REXLOG_INFO("frame rate: the characters' job {} ran before the draw ({} times)", round ? "round" : "paused round", n);
  }
  // Test aid: SVR2011_TEST_STUCK=1 - one update 5 s long, 60 s into the run
  // (the stuck-update log and its thread dump).
  static const bool test_stuck = std::getenv("SVR2011_TEST_STUCK") != nullptr;
  static const auto started = Clock::now();
  static bool stuck_done = false;
  if (test_stuck && !stuck_done && Clock::now() - started > std::chrono::seconds(60)) {
    stuck_done = true;
    g_dbg_pass = 20;
    g_dbg_since = Clock::now().time_since_epoch().count();
    std::this_thread::sleep_for(std::chrono::seconds(5));
  }
  g_dbg_pass = 20;
  g_dbg_pass_now = 20;
  DrawPass(ctx, base, m);
  ++g_lat_drawn;
  g_dbg_pass = 0;
  g_dbg_since = Clock::now().time_since_epoch().count();
  static std::once_flag watchdog;
  // Test aid: SVR2011_TEST_HITCH_MS=<ms> - an update or draw pass running
  // longer than that: every guest thread's back chain (once per pass; what a
  // stutter waits on).
  static std::once_flag hitch;
  std::call_once(hitch, [] {
    const char* v = std::getenv("SVR2011_TEST_HITCH_MS");
    const int ms = v ? std::atoi(v) : 0;
    if (ms <= 0) return;
    std::thread([ms] {
      rex::thread::set_current_thread_name("frame pacing test");
      int64_t logged_for = -1;
      for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        const int64_t s = g_dbg_since.load();
        const auto since = Clock::time_point(Clock::duration(s));
        if (g_dbg_pass != 0 && s != logged_for && g_base && Clock::now() - since > std::chrono::milliseconds(ms)) {
          logged_for = s;
          REXLOG_WARN("frame rate: test - pass {} over {} ms - object {:08X} function {:08X}", g_dbg_pass.load(), ms,
                      g_dbg_obj.load(), g_dbg_fn.load());
          DumpGuestThreads(g_base);
        }
      }
    }).detach();
  });
  std::call_once(watchdog, [] {
    std::thread([] {
      rex::thread::set_current_thread_name("frame watchdog");
      // (test aid: SVR2011_TEST_DUMP_AT=<s> - every guest thread's back chain once, <s> s after the start)
      static const int dump_at = [] { const char* v = std::getenv("SVR2011_TEST_DUMP_AT"); return v ? std::atoi(v) : 0; }();
      const auto started = Clock::now();
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        svr2011::MatchDiagTick(g_base, g_in_match.load());  // (wrestlers who stopped: match_diag.h)
        static bool dumped = false;
        if (dump_at > 0 && !dumped && g_base && Clock::now() - started > std::chrono::seconds(dump_at)) {
          dumped = true;
          REXLOG_INFO("frame rate: test - thread dump");
          DumpGuestThreads(g_base);
        }
        const auto since = Clock::time_point(Clock::duration(g_dbg_since.load()));
        if (g_dbg_pass != 0 && Clock::now() - since > std::chrono::seconds(3)) {
          std::string jobs;
          if (uint8_t* b = g_base) {
            const uint32_t q = Rd32(b + 0x82ED6030);
            const uint32_t n = q ? Rd32(b + q + 8) : 0;
            for (uint32_t i = 0; i < n && i < 16; ++i) {
              const uint32_t w = Rd32(b + Rd32(b + q + 4) + i * 4);
              if (w)
                jobs += fmt::format(" [{}: {:08X} sync {} fn {:08X} n {} +24 {:08X} +28 {:08X} +32 {:08X} +44 {:08X} +48 {:08X}]",
                                    i, w, Rd32(b + w + 20), Rd32(b + w + 52), Rd32(b + w + 16), Rd32(b + w + 24),
                                    Rd32(b + w + 28), Rd32(b + w + 32), Rd32(b + w + 44), Rd32(b + w + 48));
            }
          }
          REXLOG_WARN("frame rate: world update stuck {} s in pass {} (1x: update x+1, 20: draw) - object {:08X} "
                      "function {:08X}; jobs{}",
                      std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - since).count(),
                      g_dbg_pass.load(), g_dbg_obj.load(), g_dbg_fn.load(), jobs);
          if (const uint32_t ff = g_ff_obj.load())
            REXLOG_WARN("frame rate: in a motion fast-forward - object {:08X} motion {} (now {}), {} steps so far", ff,
                        MotionText(g_ff_key.load()), g_base ? MotionText(MotionKey(g_base, ff)) : std::string("?"),
                        g_ff_steps.load());
          static int64_t dumped_for = -1;  // (once per stuck update)
          if (dumped_for != g_dbg_since.load() && g_base) {
            dumped_for = g_dbg_since.load();
            DumpGuestThreads(g_base);
            DumpJobEvents();
            if (g_in_match.load()) svr2011::LogMatchState(g_base, "world update stuck"), svr2011::MatchBoxLog("world update stuck");
          }
        }
      }
    }).detach();
  });
  const uint32_t owner_now = G32(base, kOwner);
  ctx.r3.u64 = owner_now + 108;
  REX_CALL_INDIRECT_FUNC(0x82D4754Cu);  // (RtlLeaveCriticalSection)
  P32(base, owner_now + 136, 0);
  ctx.r1 = saved.r1;
  ctx.lr = saved.lr;
}

// The characters' job ('CHPH': the wrestlers' poses and the physics world, on
// its own thread). sub_8216F4C8, from the update's group gate, waits for the
// job the last update started, takes its results and starts the next one;
// the job (sub_82171940 a run) steps by the timing block's 1/60. The job and
// the frame's draw depend on each other (double-buffered poses), so it runs
// once a frame, as the game expects, in the frame's last update: extra updates
// leave it, and the job does the work of every tick since it was last started
// (sub_82171940 that many times on the job thread). The update's gate runs
// either the round or, while the game's world is held (a finisher's
// cinematic, a match's end), the paused round (sub_8216ED38, sub_8216E458) -
// which starts the job too: both count as the frame's one start. Only when
// the frame's last update reached neither does what an extra update left run
// before the draw (which waits for the job). (2.0.1-2.0.2 ran a left round
// before the draw even after the last update's paused round - two starts: a
// draw frozen on job 826DFD40, a match end that never came. Running the round
// in an extra update itself freezes that update - sub_8243C568 waits for the
// draw.)
namespace {
std::atomic<int> g_job_ticks{1};  // ticks the next / running job stands for
int g_job_pending = 0;            // ticks since the job was last started
}  // namespace

REX_EXTERN(__imp__sub_8216F4C8);
REX_HOOK_RAW(sub_8216F4C8) {
  ++g_job_pending;
  // Research aid: SVR2011_TEST_JOB_EVERY=1 - the round in every update (the
  // deadlock it gives, with the stuck-update thread dump).
  static const bool every = std::getenv("SVR2011_TEST_JOB_EVERY") != nullptr;
  {
    const uint32_t j = G32(base, 0x82DE9C88);
    JobEv(g_extra_update && !every ? 'r' : 'R', j ? G32(base, j + 92) : 0xFFFF, j ? G32(base, j + 104) : 0xFFFF);
  }
  if (g_extra_update && !every) {  // (an extra update of this frame)
    g_job_owed = JobOwed::kRound;
    return;
  }
  g_job_owed = JobOwed::kNone;
  // (the running job must be done before its tick count changes: waited for
  // as the game does just after - the event stays set for it)
  constexpr uint32_t kJob = 0x82DE9C88;
  const auto saved = ctx;
  sub_8216E750(ctx, base);
  const uint32_t job = G32(base, kJob);
  if (ctx.r3.u32 == 0 && job && G32(base, job + 104) == 0 && G32(base, job + 92) != 0) {
    ctx.r3.u64 = G32(base, job + 276);
    ctx.r4.u64 = uint64_t(-1);
    sub_8215A8C0(ctx, base);
  }
  ctx = saved;
  // The job steps by the next frame's updates (g_world_next): the poses it makes are drawn then. `lead` is the
  // updates it has run ahead of the world's rounds (0 or 1) - kept so the poses trail the world by one update.
  static int lead = 0;
  int ticks = g_job_pending;
  if (g_world_next > 0) {
    ticks = std::clamp(g_job_pending + (g_world_next - 1) - lead, 1, kMaxTicks);
    lead = std::clamp(lead + ticks - g_job_pending, 0, kMaxTicks - 1);
  } else {
    lead = 0;
  }
  // Test aid: SVR2011_TEST_POSE_LAG_LOG=1 - how many updates the poses drawn this frame (the job that just ended)
  // trail the world's rounds, counted every 600 rounds (one value all along: smooth; 1 and 2 mixed: the shake).
  if (static const bool lag_log = std::getenv("SVR2011_TEST_POSE_LAG_LOG") != nullptr; lag_log) {
    static uint64_t rounds = 0, posed = 0, posed_next = 0, n = 0, count[4] = {};
    rounds += g_job_pending;
    posed = posed_next;  // (the job that just ended: its poses are this frame's)
    ++count[std::min<uint64_t>(rounds - posed, 3)];
    posed_next = posed + uint64_t(std::clamp(ticks, 1, kMaxTicks));
    if (++n % 600 == 0) {
      REXLOG_INFO("frame rate: test - poses drawn trail the world by 0/1/2/3+ updates: {}/{}/{}/{} rounds",
                  count[0], count[1], count[2], count[3]);
      count[0] = count[1] = count[2] = count[3] = 0;
    }
  }
  g_job_ticks = std::clamp(ticks, 1, kMaxTicks);
  g_job_pending = 0;
  __imp__sub_8216F4C8(ctx, base);
}

// The paused round (see above). Test aid SVR2011_TEST_JOB_LAST=1: 2.0.2's way
// (paused rounds in every update; a left round still runs before the draw).
REX_EXTERN(__imp__sub_8216ED38);
REX_HOOK_RAW(sub_8216ED38) {
  static const bool old_way = std::getenv("SVR2011_TEST_JOB_LAST") != nullptr;
  JobEv(g_extra_update && !old_way ? 'p' : 'P', ctx.r3.u32);
  if (g_extra_update && !old_way) {
    g_job_owed = JobOwed::kPaused, g_job_paused_obj = ctx.r3.u32, g_job_paused_e458 = false;
    return;
  }
  if (!old_way) g_job_owed = JobOwed::kNone;
  svr2011::ThreeStagesCinematic();  // (the world held: a finisher's / signature's cinematic - match_types.h)
#if SVR2011_DEBUG_SUITE
  svr2011::dbg::OnWorldHeld();  // (dbg_burst)
#endif
  // Research aid: SVR2011_TEST_PAUSE_LOG=1 - when the world starts being
  // held (a move's cinematic, a match's end), with the match frame.
  if (static const bool pause_log = std::getenv("SVR2011_TEST_PAUSE_LOG") != nullptr; pause_log) {
    static uint32_t last_frame = 0;
    const uint32_t f = g_job_frame.load();
    if (f > last_frame + 2) REXLOG_INFO("frame rate: test - the world is held from match frame {}", Rd32(base + kMatchFrames));
    last_frame = f;
  }
  __imp__sub_8216ED38(ctx, base);
}

REX_EXTERN(__imp__sub_8216E458);
REX_HOOK_RAW(sub_8216E458) {
  static const bool old_way = std::getenv("SVR2011_TEST_JOB_LAST") != nullptr;
  JobEv(g_extra_update && !old_way ? 'e' : 'E', ctx.r3.u32);
  if (g_extra_update && !old_way) {
    if (g_job_owed == JobOwed::kPaused) g_job_paused_e458 = true;
    return;
  }
  __imp__sub_8216E458(ctx, base);
}

REX_EXTERN(__imp__sub_82171940);
REX_HOOK_RAW(sub_82171940) {
  const auto saved = ctx;
  const int ticks = g_job_ticks.load();
  JobEv('J', uint32_t(ticks), 0, 1);
  for (int i = 0; i < ticks; ++i) {
    ctx = saved;
    __imp__sub_82171940(ctx, base);
  }
}

// How often a button or a trigger went down on any pad the game reads (exhib_story.cpp asks: a scene nobody touches).
static uint32_t g_pad_presses = 0;
namespace svr2011 {
uint32_t PadPresses() { return g_pad_presses; }
}

// XamInputGetState(user, state) for the game: sub_82905058.
REX_EXTERN(__imp__sub_82905058);
REX_HOOK_RAW(sub_82905058) {
  ctx.r3.u64 = ctx.r3.u32 + svr2011::PadUserOffset();  // (pads 5-8: players.h)
  const uint32_t user = ctx.r3.u32, out = ctx.r4.u32;
  InputReading* r = user < 8 ? &g_input[user] : nullptr;
#if SVR2011_DEBUG_SUITE
  // (dbg_test, controlled tests: their steps once a world update - as pad 1 is read, extra updates too - and their
  // pads, connected, in place of every reading below)
  if (user == 0) svr2011::dbg::TestTick(ctx, base);
  if (out && svr2011::dbg::TestPad(user, base + out)) {
    ctx.r3.u64 = 0;
    return;
  }
#endif
  if (g_extra_update && r && r->valid && out) {
    std::memcpy(base + out, r->state, sizeof(r->state));
    ctx.r3.u64 = r->result;
    return;
  }
  __imp__sub_82905058(ctx, base);
  if (out && ctx.r3.u32 == 0) svr2011::FreeCamPad(user, base + out);  // (flying: the game gets no input - free_cam.h)
  if (user == 0 && out && ctx.r3.u32 == 0) {
    svr2011::FastStartInput(base, out);  // (the start skips: fast_start.h)
#if SVR2011_DEBUG_SUITE
    svr2011::dbg::BootInput(base, out);  // (dbg_boot: a booted match's entrances skipped)
#endif
    // (the online overlay's BACK + RB never reaches the game: online_overlay.h)
    uint16_t b = svr2011::OnlineOverlayPad(uint16_t(base[out + 4] << 8 | base[out + 5]));
    b = svr2011::MenuPanelPad(b);  // (a match row's panel: LB / RB / X - menu_panel.h)
    b = svr2011::RtwmModsPanelPad(b);  // (VS. UNDERTAKER's MODS panel: DOWN / UP / A - rtwm_streak.h)
    base[out + 4] = uint8_t(b >> 8), base[out + 5] = uint8_t(b);
    svr2011::OnlineRulesPad(b);  // (LB / RB: the PORT RULES row - online_rules.h)
    svr2011::BackstageChoicePad(b);  // (LB / RB: the match card's BACKSTAGE ACCESS row - backstage_choice.h)
    svr2011::PracticeAccessPad(b);   // (LB / RB: the practice ring's - practice_access.h)
  }
  if (out && ctx.r3.u32 == 0) svr2011::HctpTestPad(user, base + out);  // (test aid: match_types.h)
  if (out && ctx.r3.u32 == 0) {
    svr2011::ReportPagePad(base, base + out);  // (the pause menu's REPORT A PROBLEM: report_page.h)
  }
  if (out && ctx.r3.u32 == 0) svr2011::RandomPickPad(user, base + out);  // (character select: BACK - random_pick.h)
  if (out && ctx.r3.u32 == 0) svr2011::PadIconsInput(user, base + out);  // (who pressed last: pad_icons.h)
  if (user == 0 && out && ctx.r3.u32 == 0) svr2011::CaeStepsPad(base + out);  // (CREATE AN ENTRANCE: cae_steps.h)
  if (user == 0 && out && ctx.r3.u32 == 0) svr2011::CaeAttirePad(base + out);  // (its attire row: cae_attire.h)
  if (user == 0) svr2011::AttireSaveWatch();  // (its save of attire 2-4: superstar_mods.h)
  if (user == 0) svr2011::CaePopupSpriteDump(base);  // (test aid: its popup's sprites)
  if (user == 0) svr2011::CaeAttireSprites(base);  // (its ATTIRE row: the game's own sprites)
  if (out && ctx.r3.u32 == 0) svr2011::PadMapApply(base, user, base + out);  // (the player's layout, in play: pad_map.h)
  if (out) {  // (a replay: the recording's pad this frame - match_record.h)
    uint32_t result = ctx.r3.u32;
    if (svr2011::MatchReplayPad(user, result, base + out)) ctx.r3.u64 = result;
  }
  // (EDIT UNIVERSE in the Universe hub - universe_edit.h: before the reading is kept, so a button it takes is gone)
  if (user == 0 && out) svr2011::UniverseEditTick(base, ctx.r3.u32 == 0 ? base + out : nullptr, &ctx);
  if (r && out) {
    r->valid = true;
    r->result = ctx.r3.u32;
    if (ctx.r3.u32 == 0) {
      static uint32_t s_down[8] = {};
      const uint8_t* q = base + out;
      const uint32_t down = uint32_t(q[4]) << 8 | q[5] | (q[6] > 0x40 ? 0x10000u : 0) | (q[7] > 0x40 ? 0x20000u : 0);
      if (down & ~s_down[user]) ++g_pad_presses;
      s_down[user] = down;
    }
    std::memcpy(r->state, base + out, sizeof(r->state));
    svr2011::ArenaSelectPad(user, ctx.r3.u32 == 0 ? uint16_t((base[out + 4] << 8 | base[out + 5]) & ~0xC00 |
                                                             (base[out + 6] > 0x40 ? 0x400 : 0) |
                                                             (base[out + 7] > 0x40 ? 0x800 : 0))
                                                : 0);  // (arena_mods.h: LB/RB, LT/RT as 0x400/0x800)
    if (user == 0) svr2011::CheckModProfiles(base);  // (superstar_mods.h)
    if (user == 0) svr2011::CcListTest(ctx, base);  // (test aid SVR2011_TEST_CC_LIST)
    svr2011::MatchRecordPad(user, ctx.r3.u32, base + out);  // (the match's inputs.bin: match_record.h)
    svr2011::NoteEntrancePad(user, ctx.r3.u32 == 0 ? uint16_t(base[out + 4] << 8 | base[out + 5]) : 0);  // (ring_rules.h)
    // (I QUIT's buttons, iquit.h: after the recording, so a replay asks and answers the same)
    if (ctx.r3.u32 == 0 && svr2011::IQuitPad(base, user, base + out)) std::memcpy(r->state, base + out, sizeof(r->state));
  }
}

// A CPU's controller word (the AI's virtual pad): sub_82811B98(Y) hands the
// word at *(*(Y + 20) + 12) (high half the stick, low half the buttons) to
// its controller (Y + 16, through sub_827F4238 -> sub_8221D480: +72 the
// pressed edges = new & ~previous) and clears it, each update. With two
// updates a frame the characters' job sees only the last one's state, so a
// press the AI made in an extra update was an edge there and a held button
// (or nothing) in the last: the CPU often didn't start a run - it walked, or
// stood, where at 60 it ran (a player's report, 2.0.6, at 30 fps). Now, as
// with the players' pads (the XamInputGetState repeat above): an extra update
// gets the word the last update delivered again, and its own buttons wait
// for the frame's last update, delivered with that one's.
// (Test aids: SVR2011_TEST_CPU_PAD_OLD=1 the old way; SVR2011_TEST_CPU_PAD_LOG=1
// counts the words with buttons in extra / last updates, every 10 s.)
namespace {
struct CpuPad {
  uint32_t vpad = 0;       // (guest address of the word: one per CPU)
  uint32_t frame = 0;      // (g_job_frame when last seen)
  uint32_t last = 0;       // the word delivered in the last update of a frame
  uint16_t buttons = 0;    // the extra updates' buttons, for the last update
  uint16_t stick = 0;      // the extra updates' latest stick
  bool has_stick = false;
};
CpuPad g_cpu_pads[12];
}  // namespace
REX_EXTERN(__imp__sub_82811B98);
REX_HOOK_RAW(sub_82811B98) {
  static const bool old_way = std::getenv("SVR2011_TEST_CPU_PAD_OLD") != nullptr;
  static const bool log = std::getenv("SVR2011_TEST_CPU_PAD_LOG") != nullptr;
  const uint32_t y = ctx.r3.u32, links = y ? Rd32(base + y + 20) : 0, vpad = links ? Rd32(base + links + 12) : 0;
  if (old_way || !vpad || std::this_thread::get_id() != g_logic_thread.load()) {
    __imp__sub_82811B98(ctx, base);
    return;
  }
  const uint32_t frame = g_job_frame.load(), w = Rd32(base + vpad);
  CpuPad* e = nullptr;
  for (CpuPad& c : g_cpu_pads)
    if (c.vpad == vpad) e = &c;
  if (!e) {  // (a new one: the oldest's place)
    e = &g_cpu_pads[0];
    for (CpuPad& c : g_cpu_pads)
      if (c.frame < e->frame) e = &c;
    *e = CpuPad{vpad};
  }
  if (frame - e->frame > 2) e->last = 0, e->buttons = 0, e->has_stick = false;  // (not seen for a while: a new match)
  e->frame = frame;
  if (log && (w & 0xFFFF)) {
    static uint32_t counts[2];
    static int64_t at = 0;
    ++counts[g_extra_update];
    if (const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
        now - at > 10000) {
      at = now;
      REXLOG_INFO("frame rate: CPU pad words with buttons - {} in extra updates, {} in last updates", counts[1], counts[0]);
    }
  }
  if (g_extra_update) {
    e->buttons |= uint16_t(w);
    if (w >> 16) e->stick = uint16_t(w >> 16), e->has_stick = true;
    Wr32(base + vpad, e->last);  // (the controller sees last frame's word again: no new edge)
  } else {
    const uint32_t stick = (w >> 16) ? (w >> 16) : e->has_stick ? e->stick : 0;
    const uint32_t word = stick << 16 | uint16_t(w | e->buttons);
    Wr32(base + vpad, word);
    e->last = word;
    e->buttons = 0, e->has_stick = false;
  }
  __imp__sub_82811B98(ctx, base);
}

// -- Developer aids ----------------------------------------------------------

namespace {

void StartDeveloperAids(uint8_t* base) {
  // SVR2011_FPS_PROBE=1 logs, every second, the match frames (60 a second at
  // the game's speed), the frames shown and wrestler 1's position.
  if (const char* v = std::getenv("SVR2011_FPS_PROBE"); v && (*v == '1' || *v == '2')) {
    std::thread([base, v] {
      rex::thread::set_current_thread_name("fps probe");
      uint32_t last = Rd32(base + kMatchFrames);
      uint64_t last_presents = rex::ui::HostPresentCount(), last_new = rex::ui::HostNewGuestFramePresentCount();
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const uint32_t frames = Rd32(base + kMatchFrames);
        const uint32_t ch = Rd32(base + kChars), ch2 = Rd32(base + kChars + 4);
        const float x = ch ? RdF(base + ch + 288) : 0, z = ch ? RdF(base + ch + 296) : 0;
        const float x2 = ch2 ? RdF(base + ch2 + 288) : 0, z2 = ch2 ? RdF(base + ch2 + 296) : 0;
        const uint64_t presents = rex::ui::HostPresentCount(), shown = rex::ui::HostNewGuestFramePresentCount();
        REXLOG_INFO("fps probe: {} game frames/s, {} shown ({} presents), wrestler 1 at ({:.1f}, {:.1f}), 2 at "
                    "({:.1f}, {:.1f})",
                    frames - last, shown - last_new, presents - last_presents, x, z, x2, z2);
        if (*v == '2') {  // (SVR2011_FPS_PROBE=2: all six, x y z)
          std::string all;
          for (uint32_t i = 0; i < 6; ++i)
            if (const uint32_t c = Rd32(base + kChars + i * 4))
              all += fmt::format(" {}:({:.0f},{:.0f},{:.0f} ai {})", i, RdF(base + c + 288), RdF(base + c + 292),
                                 RdF(base + c + 296), Rd32(base + c + 2572) ? Rd32(base + Rd32(base + c + 2572) + 168) : 99);
          REXLOG_INFO("fps probe: all{}", all);
        }
        last = frames;
        last_presents = presents;
        last_new = shown;
      }
    }).detach();
  }
  // SVR2011_FPS_DUMP=<file> appends, every 100 ms, the real time, the match
  // frames and the first 64 KB of wrestlers 1 and 2 (tools/rate_diff.py
  // compares two runs).
  if (const char* path = std::getenv("SVR2011_FPS_DUMP"); path && *path) {
    std::thread([base, file = std::string(path)] {
      rex::thread::set_current_thread_name("fps dump");
      constexpr uint32_t kSize = 0x10000;
      const auto t0 = Clock::now();
      for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const uint32_t a = Rd32(base + kChars), b = Rd32(base + kChars + 4);
        if (!a || !b) continue;
        if (FILE* f = std::fopen(file.c_str(), "ab")) {
          const double t = std::chrono::duration<double>(Clock::now() - t0).count();
          const uint32_t frames = Rd32(base + kMatchFrames);
          std::fwrite(&t, 8, 1, f);
          std::fwrite(&frames, 4, 1, f);
          std::fwrite(&a, 4, 1, f);
          std::fwrite(&b, 4, 1, f);
          std::fwrite(base + a, 1, kSize, f);
          std::fwrite(base + b, 1, kSize, f);
          std::fclose(f);
        }
      }
    }).detach();
  }
}

}  // namespace


// A frame's callbacks for another thread (sub_826E0F78 queues them,
// sub_826E1260 runs them once a frame): with two updates in a frame each one
// is queued twice, and the second update may let go of what the first one's
// entry points at. sub_8217A718 (queued by sub_8217BC90 with the object at
// *0x82DEA30C) takes the object's part at +156 - crashed on a PC at 30 fps
// (2.0.2) when it was already gone: without it there is nothing to do.
REX_EXTERN(__imp__sub_8217A718);
REX_HOOK_RAW(sub_8217A718) {
  if (ctx.r3.u32 == 0 || Rd32(base + ctx.r3.u32 + 156) == 0) {
    static int skipped = 0;
    if (++skipped == 1 || skipped % 100 == 0)
      REXLOG_INFO("frame rate: a queued callback's object was gone - skipped ({} times)", skipped);
    return;
  }
  __imp__sub_8217A718(ctx, base);
}

// The replay recorder's callbacks: sub_8217BC90 (the replay object at
// *0x82DEA30C, each update) queues two (sub_826E0F78(queue, fn, fn2, obj,
// kind)): 0x8217AF30/0x8217AF38 (sub_8217AC50 records a frame or steps the
// playback, sub_8217AB58 the playback's side) and 0x827ACA10/0x8217A718 (the
// handshake with the update's side, sub_821DA3F0). With two updates in a
// frame both were queued twice and run back to back - the recorder and the
// playback lost step with the handshake: at 30 fps the replays showed the
// match's first moments, nearly still, and the highlights had one clip (a
// player's report, 2.0.4). Queued once a frame, in its last update, as at 60
// (the recording then holds a frame per frame drawn).
// Played back so, a recording made at two updates a frame (a slow PC, or 30
// fps) ran twice as fast once the replay itself kept 60 (two players'
// reports, 2.1.3). The recorder runs the same way for both (+92, its mode,
// stays 1), so: while the match's clock runs, it records - the updates each
// recorded frame stood for are counted; while it stands (the highlights, a
// replay), the playback steps once per that many updates. At 60 nothing
// changes (one update a frame, a step each).
static bool g_replay_step = true;  // (this frame's step: its two callbacks queued)
REX_EXTERN(__imp__sub_826E0F78);
REX_HOOK_RAW(sub_826E0F78) {
  const uint32_t obj = ctx.r6.u32;
  if ((ctx.r5.u32 == 0x8217AF38 || ctx.r5.u32 == 0x8217A718) && obj && obj == Rd32(base + 0x82DEA30C) &&
      std::this_thread::get_id() == g_logic_thread.load()) {
    if (g_extra_update) {
      static int skipped = 0;
      if (++skipped == 1 || skipped % 1000 == 0)
        REXLOG_INFO("frame rate: the replay recorder's callbacks queued once a frame ({} skipped)", skipped);
      return;
    }
    if (ctx.r5.u32 == 0x8217AF38) {  // (the first of the two, once a frame)
      static double rec_updates = 0, rec_frames = 0;  // (the recording: updates, frames)
      static double play_acc = 0;
      static int play_frames = 0, play_steps = 0;  // (for the log)
      static uint32_t last_clock = 0;
      static int phase = -1;  // 1 recording, 0 playing
      const uint32_t clock = G32(base, kMatchFrames);
      if (clock < last_clock) rec_updates = rec_frames = 0;  // (a new match)
      const int now = clock != last_clock ? 1 : 0;
      last_clock = clock;
      const double per = std::clamp(rec_frames > 0 ? rec_updates / rec_frames : 1.0, 1.0, double(kMaxTicks));
      if (now != phase) {
        const uint32_t part = Rd32(base + obj + 156);
        REXLOG_INFO("frame rate: replay recorder {} ({:.0f} frames recorded, {:.2f} updates each; {} steps in {} "
                    "frames played; mode {} part {})",
                    now ? "recording" : "playing", rec_frames, per, play_steps, play_frames, Rd32(base + obj + 92),
                    part ? Rd32(base + part + 1504) : 0);
#if SVR2011_DEBUG_SUITE
        if (now && rec_frames == 0) svr2011::dbg::OnMatchStarted();  // (a new match's first recording: the cues' zero)
#endif
        phase = now;
        play_acc = 0;
        play_frames = play_steps = 0;
      }
      if (now) {
        rec_updates += g_world_ticks;
        rec_frames += 1;
        g_replay_step = true;
      } else {
        play_acc += g_world_ticks;
        g_replay_step = play_acc >= per - 0.01;
        if (g_replay_step) play_acc -= per, ++play_steps;
        if (++play_frames % 600 == 0)
          REXLOG_INFO("frame rate: replay recorder playing - {} steps in {} frames", play_steps, play_frames);
      }
    }
    if (!g_replay_step) return;  // (playing: this frame shows the last one again)
  }
  __imp__sub_826E0F78(ctx, base);
}

// Its sibling sub_8217AB58 (the same object, +96 its state 1-5) also reads
// +156's part (+1504, or +1496 at states 2-3) unchecked - crashed so in a
// match at 60 fps (2.0.5 tests, guest read of 0x5E0); its other paths skip a
// missing part, so without it there is nothing to do here either.
REX_EXTERN(__imp__sub_8217AB58);
REX_HOOK_RAW(sub_8217AB58) {
  if (ctx.r3.u32 == 0 || Rd32(base + ctx.r3.u32 + 156) == 0) {
    static int skipped = 0;
    if (++skipped == 1 || skipped % 100 == 0)
      REXLOG_INFO("frame rate: a queued callback's object was gone - skipped ({} times, AB58)", skipped);
    return;
  }
  __imp__sub_8217AB58(ctx, base);
}

// A pure virtual call (sub_828F3F38, the runtime's _purecall: error R6025,
// the game quits): with two updates in a frame the second may destroy an
// object the first queued for the render thread (render command 24,
// sub_826DE6B0: obj->vtable[6] there), its vtable then the base class's - a
// PC at 30 fps crashed so (2.0.2). The call on the destroyed object is
// skipped instead (the caller's lr and object logged).
REX_EXTERN(__imp__sub_828F3F38);
REX_HOOK_RAW(sub_828F3F38) {
  static int count = 0;
  if (++count <= 20)
    REXLOG_WARN("frame rate: a pure virtual call skipped (caller {:08X}, object {:08X}) - {} so far", uint32_t(ctx.lr),
                ctx.r3.u32, count);
  ctx.r3.u64 = 0;
}

// The job system's "wait for job idx" (sub_8216A450(jobs, idx): if job
// idx's pending flag (+(idx+14)*4) is set, wait on its event (+(idx+5)*4)
// for ever, then clear the flag). In an extra update a task may wait so for
// the characters' job, which only the frame's last update starts: a world
// update stuck for ever (a player tabbing out of fullscreen - long frames,
// 3-4 updates each - froze in pass 12, function 82225508, c27d191). There
// the wait is at most 50 ms: a running job ends well within it, as before;
// one not started, the flag stays for the frame's last update or the draw.
REX_EXTERN(__imp__sub_8216A450);
//
// The lost request (the "stuck in pass 20" freeze: Fold, PC rumble): a job
// is asked for by sub_8216A3A8(jobs, character): its event (+(idx+5)*4)
// reset, the wait flag (+(idx+14)*4) 1, the request flag (+(idx+23)*4) 0
// and the worker's wake event (+16) set. The worker (sub_8216E098) runs each
// slot whose request flag is 0, sets its event - then the request flag 1.
// Between those two steps the waiter can wake, and the slot be asked for
// again: the worker's late "1" then wipes that new request - nobody runs it
// and the next wait is for ever (more likely with two updates a frame). So a
// wait here is in 200 ms slices: no event yet but the request flag 1 (the
// worker thinks it done) - it's asked for again (flag 0, wake the worker).
REX_HOOK_RAW(sub_8216A450) {
  if (!g_extra_update || std::this_thread::get_id() != g_logic_thread.load()) {
    const uint32_t jobs = ctx.r3.u32, idx = ctx.r4.u32;
    const bool logic = std::this_thread::get_id() == g_logic_thread.load();
    const uint32_t flag = jobs + (idx + 14) * 4, request = jobs + (idx + 23) * 4;
    JobEv('W', idx, Rd32(base + flag), logic ? 0 : 2);
    if (Rd32(base + flag) != 0) {
      const auto saved = ctx;
      for (;;) {
        ctx.r3.u64 = Rd32(base + jobs + (idx + 5) * 4);
        ctx.r4.u64 = 200;  // (ms)
        sub_8215A8C0(ctx, base);
        if (ctx.r3.u32 == 0) break;  // (signalled: done)
        if (Rd32(base + request) != 0) {  // (the worker took no request: it was lost)
          Wr32(base + request, 0);
          ctx.r3.u64 = Rd32(base + jobs + 16);
          sub_8215ADE0(ctx, base);
          static int lost = 0;
          if (++lost <= 20 || lost % 100 == 0)
            REXLOG_WARN("frame rate: job {} was asked for but lost - asked again ({} times)", idx, lost);
          JobEv('L', idx, 0, logic ? 0 : 2);
        }
      }
      ctx = saved;
      Wr32(base + flag, 0);
    }
    JobEv('w', idx, Rd32(base + flag), logic ? 0 : 2);
    return;
  }
  JobEv('W', ctx.r4.u32, Rd32(base + ctx.r3.u32 + (ctx.r4.u32 + 14) * 4));
  const uint32_t jobs = ctx.r3.u32, idx = ctx.r4.u32;
  const uint32_t flag = jobs + (idx + 14) * 4;
  if (Rd32(base + flag) == 0) return;
  const auto saved = ctx;
  ctx.r3.u64 = Rd32(base + jobs + (idx + 5) * 4);
  ctx.r4.u64 = 50;  // (ms)
  sub_8215A8C0(ctx, base);
  const uint32_t status = ctx.r3.u32;
  ctx = saved;
  if (status == 0) {  // (signalled: done)
    base[flag] = base[flag + 1] = base[flag + 2] = base[flag + 3] = 0;
    return;
  }
  static int count = 0;
  if (++count == 1 || count % 1000 == 0)
    REXLOG_INFO("frame rate: an extra update didn't wait for job {} (not done yet; {} times)", idx, count);
}

// -- Latency test aid (SVR2011_TEST_LATENCY=1) -------------------------------
//
// Frames drawn (the draw pass) against frames the native renderer published
// (PublishFrame, in order: one per game swap) = frames in flight from the
// game's draw to the renderer's hand-over; then the time from a publish to
// the presenter's next new game frame (a 1 ms poll). Once a second.
namespace {
std::atomic<uint64_t> g_lat_published{0}, g_lat_swapped{0};
std::atomic<int64_t> g_lat_publish_at{0};
}  // namespace

namespace svr2011 {
void LatencyOnSwap() { ++g_lat_swapped; }
void LatencyOnPublish() {
  static const bool on = std::getenv("SVR2011_TEST_LATENCY") != nullptr;
  if (!on) return;
  ++g_lat_published;
  g_lat_publish_at = Clock::now().time_since_epoch().count();
  static std::once_flag started;
  std::call_once(started, [] {
    std::thread([] {
      rex::thread::set_current_thread_name("frame times");
      uint64_t seen = rex::ui::HostNewGuestFramePresentCount();
      double sum_ms = 0, max_ms = 0;
      int n = 0;
      int64_t min_inflight = INT64_MAX, max_inflight = INT64_MIN;
      auto last_log = Clock::now();
      for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        const uint64_t shown = rex::ui::HostNewGuestFramePresentCount();
        const int64_t inflight = int64_t(g_lat_drawn.load()) - int64_t(g_lat_published.load());
        min_inflight = std::min(min_inflight, inflight), max_inflight = std::max(max_inflight, inflight);
        if (shown != seen) {
          seen = shown;
          const auto at = Clock::time_point(Clock::duration(g_lat_publish_at.load()));
          const double ms = std::chrono::duration<double, std::milli>(Clock::now() - at).count();
          sum_ms += ms, max_ms = std::max(max_ms, ms), ++n;
        }
        if (Clock::now() - last_log >= std::chrono::seconds(1)) {
          last_log = Clock::now();
          REXLOG_INFO("frame rate: latency - drawn {} swapped {} published {}: drawn-published {}..{}, swapped-published "
                      "{}; publish -> shown avg {:.1f} ms, max {:.1f} ms ({} new frames shown)",
                      g_lat_drawn.load(), g_lat_swapped.load(), g_lat_published.load(), min_inflight, max_inflight,
                      int64_t(g_lat_swapped.load()) - int64_t(g_lat_published.load()), n ? sum_ms / n : 0.0, max_ms, n);
          sum_ms = max_ms = 0, n = 0, min_inflight = INT64_MAX, max_inflight = INT64_MIN;
        }
      }
    }).detach();
  });
}
}  // namespace svr2011

// The game's render-thread commands: sub_826DFFA0(queue, ?) hands out a
// command record (+0 type); type 24 (sub_826DE6B0, "set texture") calls its
// object's (+20) vtable[6] on the render thread, which runs the queue at the
// frame barrier. With two world updates in a frame the second may free that
// object first: the render thread then calls into freed memory - a pure
// virtual call (c36b4fd skips those) or, the memory reused, garbage (a weak
// PC crashed so, 2ac47b9). So the logic thread's commands of the frame are
// noted, and a free (operator delete: sub_8269B2D0(ptr, ?)) of a block
// holding a pending type-24 command's object turns that command into type 0
// (nothing). The free itself is made as always.
namespace {
uint32_t g_queue = 0;  // (the queue: its buffers and size read by sub_826DFFA0's hook)
std::atomic<uint32_t> g_queue_peak{0};  // (the fullest thread part since RenderQueuePeakTake, %)
}  // namespace
// Test aid (report 207688, SVR2011_NATIVE_CENSUS): which logic-thread code made a draw command - the queue's allocator (sub_826DFFA0) noted with its
// caller chain by the command's address, read back on the render thread
// while that command runs (DrawMakerChain: the native census's beam draws).
namespace {
const bool g_maker_census = std::getenv("SVR2011_NATIVE_CENSUS") != nullptr;
std::mutex g_maker_mutex;
std::unordered_map<uint32_t, std::string> g_makers;
void NoteMaker(uint8_t* base, uint32_t cmd, uint32_t lr, uint32_t sp) {
  std::string s = fmt::format(" {:08X}", lr);
  const uint32_t top = sp + 0x40000;
  for (int k = 0; k < 9 && sp >= 0x70000000 && sp < 0x80000000 && svr2011::GuestReadable(sp); ++k) {
    const uint32_t back = Rd32(base + sp);
    if (back <= sp || back >= top || !svr2011::GuestReadable(back - 8)) break;
    s += fmt::format(" < {:08X}", Rd32(base + back - 8));
    sp = back;
  }
  std::lock_guard lock(g_maker_mutex);
  if (g_makers.size() > 200000) g_makers.clear();
  g_makers[cmd] = std::move(s);
}
}  // namespace
// LIGHT BEAMS off (report 207688): the beams weren't faster - only their draws were left out on the render thread
// (native_renderer.cpp: additive, depth-tested draws in a match), and the game still made all their commands (state,
// constants, the draw) on its logic thread and ran them on its render thread, ~190 a frame in an entrance. The beams
// are arena objects of their own: each drawn through its vtable[27] (+108), sub_826FDBD0(object), from the stage's
// draw (sub_82186500) - sub_826F75C8 makes the object's commands. Which objects are beams is learned: while LIGHT
// BEAMS is off, a command made inside sub_826FDBD0 is noted with its object (by the command's address, sub_826DFFA0's
// hook), and the render thread tells what each draw is as it runs (BeamDrawSeen). An object seen with beam draws
// only (3 or more, nothing else) isn't drawn again: sub_826FDBD0 returns 0, as when it has nothing to draw. Learned
// again every 10 s and at each match. (An object with any other draw - a shadow, an opaque part - is kept.)
namespace {
struct CmdObj {
  std::atomic<uint32_t> cmd{0}, obj{0};
};
constexpr uint32_t kCmdSlots = 1u << 16, kBeamSlots = 1u << 14;
CmdObj g_cmd_obj[kCmdSlots];               // (the made commands' objects; written by the logic thread)
std::atomic<uint32_t> g_beam_obj[kBeamSlots];  // (the beam-only objects; written by the render thread)
thread_local uint32_t g_obj_now = 0;       // (the object sub_826FDBD0 is drawing, on this thread)
std::atomic<uint32_t> g_run_cmd{0};        // (the command the render thread runs: sub_826E02A8's hook)
std::atomic<uint32_t> g_beams_cut{0};      // (objects left out since the last perf line - the census)
uint32_t CmdSlot(uint32_t cmd) { return (cmd >> 4) & (kCmdSlots - 1); }
uint32_t BeamSlot(uint32_t obj) { return ((obj >> 4) ^ (obj >> 18)) & (kBeamSlots - 1); }
}  // namespace

namespace svr2011 {
void BeamDrawSeen(bool beam, bool in_match) {
  struct Seen {
    uint32_t beam = 0, other = 0;
  };
  static std::unordered_map<uint32_t, Seen> seen;  // (the render thread's)
  static bool was_match = false;
  static uint32_t calls = 0;
  static auto learned_at = std::chrono::steady_clock::now();
  bool fresh = in_match != was_match;
  was_match = in_match;
  if (!fresh && (++calls & 4095) == 0 && std::chrono::steady_clock::now() - learned_at > std::chrono::seconds(10))
    fresh = true;
  if (fresh) {
    seen.clear();
    for (auto& b : g_beam_obj) b.store(0, std::memory_order_relaxed);
    learned_at = std::chrono::steady_clock::now();
  }
  if (!in_match) return;
  const uint32_t cmd = g_run_cmd.load(std::memory_order_relaxed);
  const CmdObj& e = g_cmd_obj[CmdSlot(cmd)];
  const uint32_t obj = e.obj.load(std::memory_order_acquire);
  if (!cmd || !obj || e.cmd.load(std::memory_order_acquire) != cmd) return;
  Seen& n = seen[obj];
  ++(beam ? n.beam : n.other);
  std::atomic<uint32_t>& slot = g_beam_obj[BeamSlot(obj)];
  if (n.other) {
    uint32_t was = obj;
    slot.compare_exchange_strong(was, 0);
  } else if (n.beam >= 3 && slot.load(std::memory_order_relaxed) == 0) {
    slot.store(obj, std::memory_order_release);
  }
}
uint32_t BeamObjectsCutTake() { return g_beams_cut.exchange(0); }
}  // namespace svr2011

REX_EXTERN(__imp__sub_826FDBD0);
REX_HOOK_RAW(sub_826FDBD0) {
  const uint32_t obj = ctx.r3.u32;
  if (!svr2011::native::LightBeamsCut()) {
    __imp__sub_826FDBD0(ctx, base);
    return;
  }
  if (obj && g_beam_obj[BeamSlot(obj)].load(std::memory_order_acquire) == obj) {
    g_beams_cut.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.u64 = 0;  // (as when it has nothing to draw)
    return;
  }
  const uint32_t was = g_obj_now;
  g_obj_now = obj;
  __imp__sub_826FDBD0(ctx, base);
  g_obj_now = was;
}

// (each part's use of its size - for the log)
static std::string QueueFill(const uint8_t* base, uint32_t queue) {
  const uint32_t recs = Rd32(base + queue + 76);
  std::string s;
  for (uint32_t k = 0; recs && k < std::min(Rd32(base + queue + 108), 9u); ++k) {
    const uint32_t r = recs + k * 36, start = Rd32(base + r + 16);
    if (Rd32(base + r + 8) > start) s += fmt::format("; part {}: {} of {}", k, Rd32(base + r + 4) - start, Rd32(base + r + 8) - start);
  }
  return s;
}
// A part near its end: draws are left out before it is full - none of the 35 makers of commands (reserve sub_826DFFA0,
// write, commit sub_826E0060) looks whether the reserve gave 0, and 22 of them reserve without their command (r4 = 0):
// the game checks no size then, so they run past the part's end. Under kKept units left (or an eighth of a smaller
// part), in this part and frame:
// - left out: the draws (15) and what is set anew for each: vertex declaration 5, indices 12, vertex buffer 14, texture 25,
//   shader constants 18-22 - all of them, so no draw runs with another's;
// - everything else goes on into the kept room. It must: the end markers (54 / 55: playback, sub_826E0B38, stops only
//   there), callbacks (45: one clears a busy flag, sub_828C8D00), releases (32 / 33 / 40), textures made for a waiting
//   caller (46 / 47), render and sampler states (3 / 4: the game remembers what it set and won't set it again), shaders.
// Only with the kept room used up as well is such a command lost (said in the log; the markers have the last units).
// A command the reserve can't judge is written to its thread's piece of g_queue_scrap and judged at the commit: copied
// into the part, or left out. Drawing only.
namespace {
constexpr uint32_t kKept = 4096, kMarkKept = 16, kScrapThreads = 4, kScrapBytes = 1u << 18;
std::atomic<uint32_t> g_queue_scrap{0};    // (guest: made with the queue; kScrapBytes a thread)
std::atomic<uint32_t> g_left_types[56];    // (commands left out in this match, by type)
std::atomic<uint32_t> g_left_parts[9];     // (... by part)
std::atomic<uint32_t> g_left_lost{0};      // (... of them commands that are no draw)
enum class Scrap : uint8_t { kNone, kOut, kJudge };
thread_local Scrap g_in_scrap = Scrap::kNone;  // (this thread's command now being made is in its scrap)
struct PartRoom {
  uint32_t rec = 0, part = 0, left = 0, kept = 0, scrap = 0;  // (rec 0: not to be judged)
};
}  // namespace
REX_EXTERN(sub_826A5ED8);
static bool DrawCommand(uint32_t type) {
  return type == 5 || type == 12 || type == 14 || type == 15 || (type >= 18 && type <= 22) || type == 25;
}
// The room in this thread's part.
static PartRoom RoomInPart(PPCContext& ctx, uint8_t* base, uint32_t queue) {
  PartRoom room;
  const uint32_t scrap = g_queue_scrap.load(std::memory_order_relaxed);
  if (!scrap) return room;
  const uint64_t r3 = ctx.r3.u64, r4 = ctx.r4.u64, lr = ctx.lr;
  sub_826A5ED8(ctx, base);  // (the thread's object: +24 its number)
  const uint32_t thread = ctx.r3.u32 ? Rd32(base + ctx.r3.u32 + 24) : 0;
  ctx.r3.u64 = r3, ctx.r4.u64 = r4, ctx.lr = lr;
  if (thread >= kScrapThreads) return room;
  const uint32_t part = Rd32(base + Rd32(base + queue + 132) + thread * 4);
  if (int32_t(part) < 0) return room;
  room.rec = Rd32(base + queue + 76) + part * 36, room.part = part;
  const uint32_t used = Rd32(base + room.rec + 4), end = Rd32(base + room.rec + 8);
  room.left = end > used ? end - used : 0;
  room.kept = std::min(kKept, (end - Rd32(base + room.rec + 16)) / 8);
  room.scrap = scrap + thread * kScrapBytes;
  return room;
}
static bool LeaveOut(const PartRoom& room, uint32_t type, uint32_t units) {
  if (type == 54 || type == 55) return false;
  return DrawCommand(type) ? room.left < room.kept : room.left < units + kMarkKept;
}
// Said once a match, at its first one (which part, how full all are), and at its end how much it was in all.
static void SayLeftOut(const uint8_t* base, uint32_t queue, uint32_t type, uint32_t part) {
  if (type < 56) ++g_left_types[type];
  const bool lost = !DrawCommand(type), first_lost = lost && g_left_lost++ == 0;
  if (g_left_parts[std::min(part, 8u)]++ == 0 || first_lost)
    REXLOG_WARN("frame rate: render command queue full in part {} - {} (type {}); {} units a buffer{}", part,
                lost ? "a command that is no draw LOST" : "draws left out", type, Rd32(base + queue + 20), QueueFill(base, queue));
}
// At a frame's start (sub_826DFAA8): the match over, or another one - what the last one left out.
static void SayLeftOutTotal(const uint8_t* base) {
  static uint32_t match = 0;
  const uint32_t now = svr2011::InMatch() ? Rd32(base + 0x82EDEB48) : 0;
  if (now == match) return;
  match = now;
  std::string parts, types;
  for (uint32_t k = 0; k < 9; ++k)
    if (const uint32_t c = g_left_parts[k].exchange(0)) parts += fmt::format(" {}: {}", k, c);
  for (uint32_t t = 0; t < 56; ++t)
    if (const uint32_t c = g_left_types[t].exchange(0)) types += fmt::format(" {}x{}", t, c);
  const uint32_t lost = g_left_lost.exchange(0);
  if (!parts.empty())
    REXLOG_WARN("frame rate: render command queue - left out since the last match change, by part{}; by type{}; no draws: {}", parts, types, lost);
}
// The port's own notes on a command in the buffer: the object it's for, the frame's list (the reserve's, and the commit's
// for one that came through the scrap).
static void NoteCommand(uint32_t cmd) {
  if (svr2011::native::LightBeamsCut()) {  // (LIGHT BEAMS off: the object it's for)
    CmdObj& e = g_cmd_obj[CmdSlot(cmd)];
    if (g_obj_now) {
      e.cmd.store(0, std::memory_order_relaxed);
      e.obj.store(g_obj_now, std::memory_order_release);
      e.cmd.store(cmd, std::memory_order_release);
    } else if (e.cmd.load(std::memory_order_relaxed) == cmd) {
      e.cmd.store(0, std::memory_order_relaxed);
    }
  }
  if (std::this_thread::get_id() == g_logic_thread.load() && g_frame_commands.size() < 100000) g_frame_commands.push_back(cmd);
}
REX_EXTERN(__imp__sub_826E0060);
REX_HOOK_RAW(sub_826E0060) {
  const Scrap in = g_in_scrap;
  g_in_scrap = Scrap::kNone;
  if (in == Scrap::kOut) return;
  if (in == Scrap::kJudge) {
    const uint32_t queue = ctx.r3.u32, desc = ctx.r4.u32;
    const PartRoom room = RoomInPart(ctx, base, queue);
    const uint32_t type = Rd32(base + desc), units = Rd32(base + desc + 8) + 1;
    if (!room.rec || units > kScrapBytes / 16 || LeaveOut(room, type, units)) {
      SayLeftOut(base, queue, type, room.part);
      return;
    }
    const uint32_t to = Rd32(base + room.rec) + Rd32(base + room.rec + 4) * 16;
    std::memcpy(base + to, base + room.scrap, size_t(units) * 16);
    NoteCommand(to);
  }
  __imp__sub_826E0060(ctx, base);
}

REX_EXTERN(__imp__sub_826DFFA0);
REX_HOOK_RAW(sub_826DFFA0) {
  const uint32_t queue = ctx.r3.u32, desc = ctx.r4.u32;
  g_in_scrap = Scrap::kNone;
  if (const PartRoom room = RoomInPart(ctx, base, queue); room.rec) {
    if (desc && Rd32(base + desc + 8) < kScrapBytes / 16 && LeaveOut(room, Rd32(base + desc), Rd32(base + desc + 8) + 1)) {
      SayLeftOut(base, queue, Rd32(base + desc), room.part);
      g_in_scrap = Scrap::kOut;
    } else if (!desc && room.left < room.kept) {
      g_in_scrap = Scrap::kJudge;
    }
    if (g_in_scrap != Scrap::kNone) {
      ctx.r3.u64 = room.scrap;
      return;
    }
  }
  const uint32_t maker_lr = uint32_t(ctx.lr), maker_sp = ctx.r1.u32;
  __imp__sub_826DFFA0(ctx, base);
  if (!ctx.r3.u32) {  // (a thread's part of the buffer full: the caller writes to the 0 - logged)
    static std::atomic<uint32_t> full{0};
    if (const uint32_t n = ++full; n <= 5)
      REXLOG_WARN("frame rate: render command queue {:08X} full ({} units a buffer, a command of {} units{})", queue,
                  Rd32(base + queue + 20), desc ? Rd32(base + desc + 8) + 1 : 0, QueueFill(base, queue));
  }
  // (how full the buffer gets in a match: its record 0 - +0 buffer, +4 units used, +8 units - every 64th command;
  // in menus and loads the records are laid out otherwise)
  static std::atomic<uint32_t> calls{0};
  if (queue == g_queue && ((++calls & 63) == 0 || !ctx.r3.u32) && svr2011::InMatch()) {
    const uint32_t rec = Rd32(base + queue + 76);
    const uint32_t used = rec ? Rd32(base + rec + 4) : 0, cap = rec ? Rd32(base + rec + 8) : 0;
    if (cap) {
      const uint32_t pct = uint32_t(std::min<uint64_t>(uint64_t(used) * 100 / cap, 100));
      for (uint32_t was = g_queue_peak.load(); pct > was && !g_queue_peak.compare_exchange_weak(was, pct);) {
      }
      static std::atomic<uint32_t> step{0};  // (a new 10% step of the run: logged)
      if (uint32_t was = step.load(); pct / 10 > was && step.compare_exchange_strong(was, pct / 10))
        REXLOG_INFO("frame rate: render command queue {}% full in a match ({} of {} units)", pct, used, cap);
    }
  }
  if (g_maker_census && ctx.r3.u32) NoteMaker(base, ctx.r3.u32, maker_lr, maker_sp);
  if (ctx.r3.u32) NoteCommand(ctx.r3.u32);
}

uint32_t svr2011::RenderQueuePeakTake() { return g_queue_peak.exchange(0); }

// The queue's parts. At each frame's start sub_826DFAA8(queue) lays the buffer out anew: whole (record 0), or - with a
// table at +112 (0x82D9FF60, set by the match's state, sub_82314678 / sub_82314690) - in +108 parts, one a drawing
// thread. A table entry: thread, phase, part, weight; a part gets weight x 512 (+124) units, the last one the rest of the
// buffer. A part is a record at +76 (36 bytes): +0 buffer, +4 used up to, +8 its end, +16 its start (units in the buffer).
// A part run full gives its thread 0 to write to (24 Dec: a FATAL-4-WAY in the game's own arena 1, the camera far off).
// Logged: the table once, and with SVR2011_TEST_QUEUE_PARTS each part's highest use in a match (its thread, the frame,
// the objects in the object table), read here before the parts are laid out again.
// The game's sizes don't fit what it draws: part 5 (61,440 units) ran full with the camera far off, and the others were
// never half full. So the match's table gets sizes of our own (kQueueSizes), each at least twice the most seen in any
// test, in the same buffer. The most seen, 24 / 25 Dec (four-man with weapons, six-man, two big ported arenas, camera far
// off): 13,041 / 10,472 / 38,178 / 5,287 / 9,943 / 67,305 / 675 / 22,855 / 3,072. (Only drawing: nothing the match counts
// on.)
namespace {
constexpr uint32_t kQueueParts = 9, kQueueTable = 0x82D9FF60, kQueueUnits = 393216;
constexpr uint32_t kQueueSizes[kQueueParts] = {30720, 24576, 76800, 12288, 20480, 154624, 15360, 48640, 9728};
constexpr uint32_t QueueSizesSum() {
  uint32_t n = 0;
  for (const uint32_t k : kQueueSizes) n += k;
  return n;
}
static_assert(QueueSizesSum() == kQueueUnits);
constexpr uint32_t kBigQueue = 3;                // (with a big arena installed: sub_826DF610's hook)
// Its parts: a match's first frame draws every piece in part 2 and again in part 3 (3,894 pieces: 73,779 units in part 2, part 3 ran
// over 36,864 - 30 Dec); part 3 gets from part 5, whose most seen is 67,305.
constexpr uint32_t kBigQueueSizes[kQueueParts] = {92160, 73728, 230400, 196608, 61440, 304128, 46080, 145920, 29184};
constexpr uint32_t BigQueueSizesSum() {
  uint32_t n = 0;
  for (const uint32_t k : kBigQueueSizes) n += k;
  return n;
}
static_assert(BigQueueSizesSum() == kQueueUnits * kBigQueue);
std::atomic<uint32_t> g_queue_times{1};
struct PartPeak {
  uint32_t used = 0;
};
PartPeak g_part_peak[kQueueParts];
uint32_t PartThread(const uint8_t* base, uint32_t table, uint32_t part) {
  for (uint32_t e = table, i = 0; i < 32 && int32_t(Rd32(base + e + 8)) >= 0; e += 16, ++i)
    if (Rd32(base + e + 8) == part) return Rd32(base + e);
  return ~0u;
}
}  // namespace
REX_EXTERN(__imp__sub_826DFAA8);
REX_HOOK_RAW(sub_826DFAA8) {
  static const char* const test = std::getenv("SVR2011_TEST_QUEUE_PARTS");
  SayLeftOutTotal(base);
  const uint32_t q = ctx.r3.u32, recs = Rd32(base + q + 76);
  const uint32_t was = Rd32(base + q + 120);  // (the ended frame's table: sub_826E0C38 has put the next one at +112)
  const uint32_t parts = std::min(Rd32(base + q + 108), kQueueParts);
  if (test && recs && was && svr2011::InMatch()) {
    static uint32_t match = 0;
    if (const uint32_t m = Rd32(base + 0x82EDEB48); m != match) {
      match = m;
      for (PartPeak& k : g_part_peak) k = {};
    }
    for (uint32_t k = 0; k < parts; ++k) {
      const uint32_t r = recs + k * 36, start = Rd32(base + r + 16), end = Rd32(base + r + 8);
      const uint32_t used = Rd32(base + r + 4) - start, size = end - start;
      if (end <= start || used > size || used < g_part_peak[k].used + size / 50 + 1) continue;  // (steps of 2%)
      g_part_peak[k].used = used;
      uint32_t objects = 0;
      for (uint32_t i = 0; i < 72; ++i) objects += Rd32(base + 0x82DE0220 + i * 4) != 0;
      REXLOG_INFO("frame rate: test - draw queue part {} (thread {}): highest so far {} of {} units ({}%), frame {}, {} objects",
                  k, PartThread(base, was, k), used, size, uint64_t(used) * 100 / size, Rd32(base + 0x82E3CD0C), objects);
    }
  }
  __imp__sub_826DFAA8(ctx, base);
  // (test aid SVR2011_TEST_QUEUE_CUT=<units>: no part longer than that in a match - for the guard above)
  static const uint32_t cut = [] {
    const char* v = std::getenv("SVR2011_TEST_QUEUE_CUT");
    return v ? uint32_t(std::atoi(v)) : 0u;
  }();
  struct Cut {  // (last, when the parts are laid out)
    uint8_t* base;
    uint32_t recs, parts;
    ~Cut() {
      if (!cut || !recs || !svr2011::InMatch()) return;
      for (uint32_t k = 0; k < parts; ++k) {
        const uint32_t r = recs + k * 36, end = Rd32(base + r + 16) + cut;
        if (Rd32(base + r + 8) > end) Wr32(base + r + 8, end);
      }
    }
  } at_end{base, recs, parts};
  const uint32_t table = Rd32(base + q + 112);
  if (!table || !recs || !parts) return;
  const uint32_t total = Rd32(base + q + 20);
  static uint32_t told = 0;
  if (told != table) {
    told = table;
    std::string t;
    for (uint32_t i = 0; i < 32 && int32_t(Rd32(base + table + i * 16 + 8)) >= 0; ++i)
      t += fmt::format(" [thread {} phase {} part {} weight {}]", Rd32(base + table + i * 16), Rd32(base + table + i * 16 + 4),
                       Rd32(base + table + i * 16 + 8), Rd32(base + table + i * 16 + 12));
    REXLOG_INFO("frame rate: the draw queue in {} parts of {} units, table {:08X}:{}", parts, total, table, t);
  }
  // (test aid SVR2011_TEST_QUEUE_SIZES=<units>,<units>,... - eight, the last part has the rest; =game: the game's own)
  static const std::vector<uint32_t> sizes = [] {
    std::vector<uint32_t> v;
    const char* p = std::getenv("SVR2011_TEST_QUEUE_SIZES");
    if (p && std::strcmp(p, "game") == 0) return v;
    for (char* e; p && *p; p = *e ? e + 1 : e) {
      v.push_back(uint32_t(std::strtoul(p, &e, 10)));
      if (e == p) break;
    }
    if (!p) v.assign(kQueueSizes, kQueueSizes + kQueueParts - 1);
    return v;
  }();
  // (the game's own table and buffer only: another one's parts are laid out as it says)
  const uint32_t times = g_queue_times;
  if (table != kQueueTable || total != kQueueUnits * times || parts != kQueueParts || sizes.size() + 1 != parts) return;
  static const bool own = !std::getenv("SVR2011_TEST_QUEUE_SIZES");
  const auto size_of = [&](uint32_t k) { return own && times == kBigQueue ? kBigQueueSizes[k] : sizes[k] * times; };
  uint32_t at = 0;
  for (uint32_t k = 0; k + 1 < parts; ++k) at += size_of(k);
  if (at >= total) return;
  at = 0;
  for (uint32_t k = 0; k < parts; ++k) {
    const uint32_t r = recs + k * 36, end = k + 1 == parts ? total : at + size_of(k);
    Wr32(base + r + 4, at), Wr32(base + r + 16, at), Wr32(base + r + 8, end);
    at = end;
  }
}

// The queue is made once (sub_826DF610, from sub_82578B80): r8 = its 16-byte units per buffer (393,216 on PC - 6 MB
// a buffer; two buffers, +40 / +44). In a match record 0 (+76) is the whole buffer, at times the buffer is split in
// 30,720-unit thread parts; a command takes one or more units. An arena with too many meshes ran a part full in a 6-man
// (27 Oct: bg16 x5, 1,770 meshes; the caller wrote to the 0 it got - sub_826DE130 / sub_826DE0A8): the Mod Maker's and
// the converters' mesh cap (svrfmt/arena.h kMaxArenaMeshesNew) kept arenas under it until 2.3.0. (A 3x buffer didn't help: the
// parts stayed 30,720 units.) Since 24 Dec a full part leaves draws out instead of crashing, and with an arena over that cap
// installed (BigArenaInstalled) the queue gets two buffers of its own, kBigQueue times as long, and parts to match: 3,894
// pieces overflowed three parts in a 1 v 1 (30 Dec, bg16 x11). They are in ordinary memory, not the game's 512 MB; only the
// layout above reads the size (+20) and the buffers (+40 / +44). Everybody else's queue is as it was. Logged: its size, how full it gets in a match (sub_826DFFA0's hook).
REX_EXTERN(__imp__sub_826DF610);
REX_HOOK_RAW(sub_826DF610) {
  const uint32_t q = ctx.r3.u32;
  __imp__sub_826DF610(ctx, base);
  g_queue = q;
  // (test aid SVR2011_TEST_BIG_QUEUE=0 / 1: never / always)
  const char* big = std::getenv("SVR2011_TEST_BIG_QUEUE");
  if (big && *big ? *big == '1' : svr2011::BigArenaInstalled()) {
    const uint32_t units = Rd32(base + q + 20), bytes = units * kBigQueue * 16;
    const uint32_t two = units == kQueueUnits ? REX_KERNEL_MEMORY()->SystemHeapAlloc(bytes * 2, 0x10000) : 0;
    if (two && Rd32(base + q + 40) && Rd32(base + q + 44)) {
      Wr32(base + q + 40, two), Wr32(base + q + 44, two + bytes), Wr32(base + q + 20, units * kBigQueue);
      g_queue_times = kBigQueue;
      REXLOG_INFO("frame rate: a big arena is installed - the draw queue is {} times as long", kBigQueue);
    } else {
      REXLOG_WARN("frame rate: a big arena is installed, but no longer draw queue ({} units, block {:08X})", units, two);
    }
  }
  if (!g_queue_scrap) g_queue_scrap = REX_KERNEL_MEMORY()->SystemHeapAlloc(kScrapBytes * kScrapThreads, 0x80);
  REXLOG_INFO("frame rate: render command queue {:08X}: {} units per buffer", q, Rd32(base + q + 20));
}

// And where the render thread runs them (sub_826E02A8(?, command)): a
// type-24 command whose object is gone some way the notes above miss (a
// player's crash during loading in 2026-10-05, then in most scripted test
// routes: "call to invalid function at 0x542F5745" or an access violation at
// sub_826E02A8+0x15da reading the object) is dropped there - when the
// object's address isn't a heap's, its vtable isn't in the game's image, or its
// vtable[6] isn't a game function. Logged; a live object is never skipped.
namespace {
// A guest address in the heaps or the image (where a game object can be) - or in a fallback block (caw_limits.h): a
// full stage heap's objects live in the system heap at 0x3xxxxxxx, and were skipped as gone every frame (report
// 752e29, a mod arena on Android: thousands of "object was gone (object 30E93000, vtable 00000000)" - the vtable
// never read).
bool GuestObjectAddress(uint32_t a) {
  return (a >= 0x40000000u && a < 0x60000000u) || (a >= 0x70000000u && a < 0x90000000u) || a >= 0xA0000000u ||
         (a >= 0x00010000u && a < 0x40000000u && svr2011::InFallbackBlock(a));
}
}  // namespace

namespace svr2011 {
std::string DrawMakerChain() {
  std::lock_guard lock(g_maker_mutex);
  const auto it = g_makers.find(g_run_cmd.load());
  if (it != g_makers.end()) return it->second;
  // (not a type 15 from sub_826DE248: the running command's type, and for a type 24 its object's vtable[6])
  uint8_t* const base = g_base;
  const uint32_t cmd = g_run_cmd.load();
  if (!cmd) return " (no command)";
  const uint32_t type = Rd32(base + cmd);
  std::string s = fmt::format(" (type {} command", type);
  if (type == 24) {
    const uint32_t obj = Rd32(base + cmd + 20);
    const uint32_t vt = obj && GuestObjectAddress(obj) ? Rd32(base + obj) : 0;
    s += fmt::format(", object vtable {:08X} [6] {:08X}", vt, vt >= 0x82000000u && vt < 0x83000000u ? Rd32(base + vt + 24) : 0);
  }
  return s + ")";
}
}  // namespace svr2011

REX_EXTERN(__imp__sub_826E02A8);
REX_HOOK_RAW(sub_826E02A8) {
  const uint32_t cmd = ctx.r4.u32;
  g_run_cmd.store(cmd, std::memory_order_relaxed);
  if (cmd && Rd32(base + cmd) == 24) {
    static PPCFunc* const invalid = rex::runtime::ResolveIndirectFunction(0);
    const uint32_t obj = Rd32(base + cmd + 20);
    const uint32_t vt = obj && GuestObjectAddress(obj) ? Rd32(base + obj) : 0;
    const bool image = vt >= 0x82000000u && vt < 0x83000000u;
    const uint32_t fn = image ? Rd32(base + vt + 24) : 0;
    if (!image || rex::runtime::ResolveIndirectFunction(fn) == invalid) {
      static int count = 0;
      if (++count <= 20 || count % 1000 == 0)
        REXLOG_WARN("frame rate: a render command's object was gone (object {:08X}, vtable {:08X}) - skipped ({} times)",
                    obj, vt, count);
      return;
    }
  }
  __imp__sub_826E02A8(ctx, base);
}

REX_EXTERN(__imp__sub_8269B2D0);
REX_HOOK_RAW(sub_8269B2D0) {
  const uint32_t ptr = ctx.r3.u32;
  if (svr2011::MemTraceOn()) svr2011::MemTraceDelete(ptr, uint32_t(ctx.lr));  // (test aid: mem_trace.h)
  svr2011::HeapWatchFree(ptr);  // (test aid SVR2011_TEST_HEAP_LOG=<heap>: ring_rules.h)
  if (ptr && ptr < 0x40000000u) svr2011::NoteStageBlockFreed(ptr);  // (for a log line: ring_rules.h; before the free - the address can be given out at once)
  if (svr2011::CawHeapFree(ptr)) return;  // (a CAW editor part from the fallback memory: caw_limits.h)
  // A pointer below the game heaps (0x40000000) that isn't a fallback block's start: the game's free (sub_8269AAD8)
  // reads its heap from the 16 bytes before it - garbage there, a crash (reports 752e29 / af80fa, Android 2.2.2: a
  // mod arena's stage torn down after the match, sub_826E5328, fault at guest 70310000). Skipped and logged.
  if (ptr >= 0x00010000u && ptr < 0x40000000u) {
    static int told = 0;
    if (++told <= 20 || told % 1000 == 0)
      REXLOG_WARN("[svr2011] model memory: a free of {:08X} - not a game heap's block nor a fallback block's start "
                  "({}) - skipped (lr {:08X}, {} times)", ptr,
                  svr2011::InFallbackBlock(ptr) ? "inside a fallback block" : "no fallback block holds it",
                  uint32_t(ctx.lr), told);
    return;
  }
  if (ptr && !g_frame_commands.empty() && std::this_thread::get_id() == g_logic_thread.load()) {
    constexpr uint32_t kWithin = 0x4000;  // (the object: at or just after the block's start)
    for (const uint32_t cmd : g_frame_commands) {
      if (Rd32(base + cmd) != 24) continue;
      const uint32_t obj = Rd32(base + cmd + 20);
      if (obj >= ptr && obj - ptr < kWithin) {
        Wr32(base + cmd, 0);
        static int count = 0;
        if (++count <= 20 || count % 1000 == 0)
          REXLOG_INFO("frame rate: a queued render command's object was freed - command dropped ({} times)", count);
      }
    }
  }
  __imp__sub_8269B2D0(ctx, base);
}

// -- Research aid (30 fps pins): SVR2011_TEST_LOST_TRACE=1 -------------------
// The functions that write a character's lost byte (+447), each wrapped:
// when one sets a character's lost byte, it is logged with its caller and
// the match frame.
namespace {
bool LostTraceOn() {
  static const bool on = std::getenv("SVR2011_TEST_LOST_TRACE") != nullptr;
  return on;
}
struct LostSnap {
  uint8_t lost[6] = {};
};
LostSnap SnapLost(uint8_t* base) {
  LostSnap s;
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t c = Rd32(base + kChars + i * 4)) s.lost[i] = base[c + 447];
  return s;
}
void CheckLost(uint8_t* base, const LostSnap& before, const char* fn, uint32_t lr) {
  for (uint32_t i = 0; i < 6; ++i)
    if (const uint32_t c = Rd32(base + kChars + i * 4))
      if (base[c + 447] != before.lost[i])
        REXLOG_INFO("lost trace: {} (from {:08X}) set person {} lost {} -> {} (by {}), frame {}{}", fn, lr, i,
                    before.lost[i], base[c + 447], base[c + 448], Rd32(base + kMatchFrames),
                    g_extra_update ? " (extra update)" : "");
}
}  // namespace

#define SVR2011_LOST_TRACE(fn)                                \
  REX_EXTERN(__imp__##fn);                                    \
  REX_HOOK_RAW(fn) {                                          \
    if (!LostTraceOn()) return __imp__##fn(ctx, base);        \
    const LostSnap before = SnapLost(base);                   \
    const uint32_t lr = uint32_t(ctx.lr);                     \
    __imp__##fn(ctx, base);                                   \
    CheckLost(base, before, #fn, lr);                         \
  }
SVR2011_LOST_TRACE(sub_82244E88)
SVR2011_LOST_TRACE(sub_82245B60)
// (sub_822473B0, the count of five, is hooked in backstage_access.cpp)
// The pin count (all frame rates). sub_822446E0(judge) judges a pin each
// update (judge +112: the pinning character's index; its +516 is 2 while the
// pin is on): at judge +100 = 3 the pin is won. +100 itself is set from the
// referee's count motion (190) by the characters' task (sub_821965D0) - and
// with two updates in a frame (30 fps, a slow PC or phone) after a frame of
// one, the step that should make a count 2 made it 0 instead: the referee
// went on counting to the end of the motion, the pin wasn't given and he
// counted again (4 of 9 pins at 30 fps; never at 60) - and once that happens
// the count stays 0. The referee's count is the same every time: 1, 2 and 3
// come 78, 140 and 210 frames into his count motion. So here, once a count
// has dropped to 0 with the referee still in the count motion and the pin
// still on, the count follows that timing. A real kick-out ends the pin
// (+516), changes the wrestlers' pin motions (the pinner's +212 and his
// opponent's, +96) or the referee's: then it's left alone. A kick-out at the
// last moment drops the count in the same window as the lost step, and not
// always with the motion change in the same update - so a drop there is first
// held (HoldFrames, the game's 0 left as it is): the pin ending or a motion
// changing in that time is a kick-out; only a pin still on in the same
// motions is the lost step (HoldFrames). The lost step's drop comes at
// 141 / 153 frames in for the 2 and 203 / 204 for the 3 (before its slap:
// left to the game there, the pin stays on and the referee counts again).
// The lost step is put right at its cause (sub_822EB8D8, below); this stays for
// what that doesn't reach (SVR2011_TEST_PIN_GATE_OFF shows it working).
namespace {
struct PinGuard {
  uint32_t judge = 0;
  int32_t count = 0;    // (the highest count seen in this count)
  uint32_t start = 0;   // (match frame the referee's count motion began)
  bool broken = false;  // (the count dropped to 0: the timing rules)
  uint32_t motions = 0; // (the pinner's and his opponent's motions at the start)
  int32_t voiced = 0;   // (the count the judge last called out: its +104 after the judge ran)
  uint32_t held = 0;    // (match frame a drop in the lost step's window was seen: held, 0 = none)
};
// How long a drop in the lost step's window is held before it's taken as the lost step (match frames: a kick-out's
// motion change comes in that time). Test aid SVR2011_TEST_PIN_HOLD=<frames>.
uint32_t HoldFrames() {
  static const uint32_t n = [] { const char* v = std::getenv("SVR2011_TEST_PIN_HOLD"); return v ? uint32_t(std::atoi(v)) : 12u; }();
  return n;
}
int32_t CountAt(uint32_t frames) { return frames >= 210 ? 3 : frames >= 140 ? 2 : frames >= 78 ? 1 : 0; }
PinGuard g_pin;

// Problem reports: each step of a pin's count as the judge leaves it (+100, its voice is played as it changes:
// sub_82165AD8, 0x20000 + count - 30863 / 30866) - count, match frame, the judge's update tick (+96), the
// referee's count motion frame, who is pinned, an extra update (two in a frame), the guard's say. (200 lines
// a session.)
struct PinLog {
  uint32_t judge = 0;
  int32_t count = -1;
  uint32_t start = 0;  // (match frame the count began: its first step)
};
PinLog g_pin_log;
// Problem reports: after a count drops to 0 with the pin on, how many frames later the pin ends or a pin motion
// changes - a kick-out shows it, the lost step doesn't (60 frames watched; 60 lines a session).
struct DropWatch {
  uint32_t judge = 0, frame = 0, motions = 0;
  int32_t was = 0;
  bool extra = false;
};
DropWatch g_drop;
void WatchDrop(uint32_t judge, int32_t before, int32_t count, bool pin_on, uint32_t motions, uint32_t frame) {
  static int lines = 0;
  if (g_drop.judge == judge && g_drop.frame) {
    const bool ended = !pin_on, moved = motions != g_drop.motions;
    if ((ended || moved || frame - g_drop.frame >= 60) && lines < 60 && ++lines)
      REXLOG_INFO("pin count: the drop from {} ({}) - {} {} frames later", g_drop.was,
                  g_drop.extra ? "in an extra update" : "in a frame's last update",
                  ended ? "the pin ended" : moved ? "a pin motion changed" : "still pinned", frame - g_drop.frame);
    if (ended || moved || frame - g_drop.frame >= 60) g_drop = DropWatch{};
    return;
  }
  if (before > 0 && count == 0 && pin_on) g_drop = DropWatch{judge, std::max<uint32_t>(frame, 1), motions, before, g_extra_update};
}
int PersonOf(uint8_t* base, uint32_t ch) {  // (the character's place in the match's list)
  for (int i = 0; i < 10; ++i)
    if (Rd32(base + kChars + uint32_t(i) * 4) == ch) return i;
  return -1;
}
void PinCountLog(uint8_t* base, uint32_t judge, uint32_t pinner, bool pin_on, uint32_t frame) {
  static int lines = 0;
  const int32_t count = int32_t(Rd32(base + judge + 100));
  if (g_pin_log.judge != judge) {
    if (count <= 0) return;  // (a judge with no count going: nothing to tell)
    g_pin_log = PinLog{judge, 0, frame};
  }
  if (count == g_pin_log.count) return;
  if (g_pin_log.count <= 0 && count > 0) g_pin_log.start = frame;
  const uint32_t pinned = pinner ? Rd32(base + pinner + 96) : 0;
  if (lines < 200 && ++lines)
    REXLOG_INFO("pin count: {} -> {} (frame {}, {} frames into the count, judge tick {}, pin {}{}{}){}",
                g_pin_log.count, count, frame, frame - g_pin_log.start, int32_t(Rd32(base + judge + 96)),
                pin_on ? "on" : "off", g_pin.broken ? ", by the guard's timing" : "",
                g_extra_update ? ", an extra update" : "",
                pinned ? fmt::format(" - person {} pinning person {}", PersonOf(base, pinner), PersonOf(base, pinned))
                       : std::string());
  g_pin_log.count = count;
  if (count <= 0) g_pin_log = PinLog{};  // (the count over: kicked out, broken, or the pin won)
}

uint32_t RefereeOf(uint8_t* base) {
  for (uint32_t i = 0; i < 9; ++i)
    if (const uint32_t c = Rd32(base + kChars + i * 4))
      if (Rd32(base + c + 2624) == 1) return c;
  return 0;
}

// A player referees (special_referee.cpp): each number of the count is his own A. What stands in for a CPU
// referee's lost press - the guard below and sub_822EB8D8's - is off then: it counted 2 and 3 for him after his first A
// (Fold, 15 Dec). Without his A the game starts the count again.
bool PlayerReferees(uint8_t* base) {
  if (!svr2011::SpecialRefereeMatch()) return false;
  const uint32_t ref = RefereeOf(base);
  return ref && Rd32(base + ref + 1152) < svr2011::kMaxPlayers;
}
}  // namespace

REX_EXTERN(__imp__sub_822446E0);
REX_HOOK_RAW(sub_822446E0) {
  const uint32_t judge = ctx.r3.u32, lr = uint32_t(ctx.lr);
  const uint32_t pinner = Rd32(base + kChars + Rd32(base + judge + 112) * 4);
  // (backstage from a ring match, the referee left at the ring: the judge counts by the clock - none of the slap's timing below)
  const bool by_clock = svr2011::BackstageAccessCounts(base, judge);
  const uint32_t ref = by_clock ? 0 : RefereeOf(base);
  const uint32_t frame = Rd32(base + kMatchFrames);
  // The pin judge reads the pinner's opponent (+96) with no null check (sub_821BD388(+96)): 0 there crashed it in a
  // Special Guest Referee match (rule 0x53, 11 Nov). With none, the nearest wrestler of another team (role +2624 0,
  // +1800) is his opponent; with no such wrestler the pin is off (+516 0) and the judge isn't run this update.
  if (pinner && !Rd32(base + pinner + 96)) {
    uint32_t nearest = 0;
    float best = 1e9f;
    const auto f32 = [&](uint32_t a) { const uint32_t v = Rd32(base + a); float x; std::memcpy(&x, &v, 4); return x; };
    for (uint32_t i = 0; i < 6; ++i) {
      const uint32_t ch = Rd32(base + kChars + i * 4);
      if (!ch || ch == pinner || ch < 0x40000000u || (ch & 3) || Rd32(base + ch + 2624) != 0 ||
          Rd32(base + ch + 1800) == Rd32(base + pinner + 1800))
        continue;
      const float dx = f32(ch + 288) - f32(pinner + 288), dz = f32(ch + 296) - f32(pinner + 296), d = dx * dx + dz * dz;
      if (d < best) best = d, nearest = ch;
    }
    static int told = 0;
    if (told++ < 5)
      REXLOG_WARN("frame rate: the pin judge's pinner (person {}) has no opponent (+96 0) - {}", Rd32(base + judge + 112),
                  nearest ? "his opponent is now the nearest wrestler of another team" : "no wrestler of another team: the pin is off");
    if (!nearest) {
      Wr32(base + pinner + 516, 0);
      ctx.r3.u64 = 0;
      return;
    }
    Wr32(base + pinner + 96, nearest);
  }
  const bool pin_on = pinner && Rd32(base + pinner + 516) == 2;
  const bool counting = ref && (Rd32(base + ref + 212) & 0x7FFF) == 190;
  g_pin_counting = pin_on && (counting || by_clock);
  // Who is pinned: the pinner's target (+96) if it is one of the match's people, else the nearest other wrestler. A
  // CPU (its player +1152 has no local controller) can only kick out at one update a frame: its AI's timed tap needs
  // every step, and the characters' job runs once a frame (report bead2e, Android 30 fps: 60 fps 4 of 4 kick-outs,
  // 30 fps none, 30 fps at one update a frame 5 of 5).
  if (g_pin_counting.load()) {
    uint32_t pinned = 0;
    const uint32_t target = Rd32(base + pinner + 96);
    float best = 1e9f;
    for (uint32_t i = 0; i < 6; ++i) {
      const uint32_t ch = Rd32(base + kChars + i * 4);
      if (!ch || ch == pinner || ch < 0x40000000u || (ch & 3)) continue;
      if (ch == target) {
        pinned = ch;
        break;
      }
      const auto f32 = [&](uint32_t a) { const uint32_t v = Rd32(base + a); float x; std::memcpy(&x, &v, 4); return x; };
      const float dx = f32(ch + 288) - f32(pinner + 288), dz = f32(ch + 296) - f32(pinner + 296), d = dx * dx + dz * dz;
      if (d < best) best = d, pinned = ch;
    }
    const uint32_t port = pinned ? Rd32(base + pinned + 1152) : 0;
    g_pin_cpu = pinned && (port >= svr2011::kMaxPlayers || svr2011::PlayerPadType(port) == svr2011::PadType::kNone);
    g_pin_cpu_pad = g_pin_cpu.load() ? Rd32(base + pinned + 2584) : 0u;
    g_pin_cpu_frame = frame;
    g_pin_cpu_serial = g_frame_serial.load();
  } else {
    g_pin_cpu = false, g_pin_cpu_pad = 0;
  }
  // (a new match - its frame count starts again, the judge object is the same: nothing from the last one's pins)
  static uint32_t last_frame = 0;
  if (frame < last_frame) g_pin = PinGuard{}, g_drop = DropWatch{}, g_pin_log = PinLog{};
  last_frame = frame;
  // Test aid: SVR2011_TEST_PIN_DROP_3=1 - once a session, a count of 2 drops to 0 in an extra update when the 3 is
  // due (as the lost step does), to try the guard's repair at the 3.
  if (static const bool drop3 = std::getenv("SVR2011_TEST_PIN_DROP_3") != nullptr; drop3 && g_extra_update && pin_on &&
      counting && g_pin.judge == judge && g_pin.count == 2 && frame - g_pin.start >= 205 &&
      Rd32(base + judge + 100) == 2) {
    static bool dropped = false;
    if (!dropped) {
      dropped = true;
      Wr32(base + judge + 100, 0);
      REXLOG_INFO("frame rate: test - the pin count of 2 dropped to 0 (SVR2011_TEST_PIN_DROP_3)");
    }
  }
  const int32_t count = int32_t(Rd32(base + judge + 100));
  const uint32_t pinned = pinner ? Rd32(base + pinner + 96) : 0;
  const uint32_t motions = pinner && pinned ? (Rd32(base + pinner + 212) << 16) ^ Rd32(base + pinned + 212) : 0;
  if (PlayerReferees(base)) {
    g_pin = PinGuard{};
  } else if (g_pin.held && g_pin.judge == judge && pin_on && motions == g_pin.motions && !counting) {
    // (held, and the referee's count motion ended with the pin still on in the same motions: the lost step at the
    // 3 - the 3 now, or he'd count again)
    g_pin.broken = true;
    g_pin.count = std::max(g_pin.count, CountAt(frame - g_pin.start));
    REXLOG_INFO("frame rate: the held pin count drop was the lost step (the referee's count ended, {} frames held) - {}",
                frame - g_pin.held, g_pin.count);
    Wr32(base + judge + 100, uint32_t(g_pin.count));
    if (g_pin.voiced > 0) Wr32(base + judge + 104, uint32_t(std::min(g_pin.voiced, g_pin.count)));
    g_pin = PinGuard{};
  } else if (!pin_on || !counting || g_pin.judge != judge || motions != g_pin.motions) {
    if (g_pin.held && g_pin.judge == judge)
      REXLOG_INFO("frame rate: the held pin count drop was a kick-out ({} after {} frames) - the game's count",
                  !pin_on ? "the pin ended" : motions != g_pin.motions ? "a pin motion changed" : "the judge changed",
                  frame - g_pin.held);
    g_pin = PinGuard{pin_on && counting ? judge : 0, pin_on && counting ? count : 0, frame, false, motions};
  } else if (count > g_pin.count) {
    g_pin.count = count;
    g_pin.held = 0;
  } else if (count == 0 && g_pin.count > 0) {
    // Only the lost step is put right: a count of 1 dropping when the 2 is due (140 frames in), or of 2 when
    // the 3 is due (210) - the same lost step one slap later, seen in an extra update (the only place it
    // happens: never at 60 fps). Left alone, the referee stayed at 2 and the pin was never given, or he
    // counted again and called "two" at his third slap (report 2026-10-21). A count dropping at any other
    // moment is the pinned man kicking out - not always with a motion change in the same update: taken as
    // broken, nobody kicked out at 30 fps (report 2026-10-17); a kick-out at the 3 still counts in a
    // frame's only (or last) update.
    const uint32_t into = frame - g_pin.start;
    const bool lost_2 = g_pin.count == 1 && into >= 128 && into <= 160;
    const bool lost_3 = g_pin.count == 2 && into >= 198 && into <= 230 && g_extra_update;
    if (!g_pin.broken && !g_pin.held && !lost_2 && !lost_3) {
      g_pin = PinGuard{};  // (a kick-out: the game's own count)
    } else if (!g_pin.broken && (!g_pin.held || frame - g_pin.held < HoldFrames())) {
      // (held: the game's 0 stays while a kick-out can still show - the pin ending or a motion changing, above)
      if (!g_pin.held) g_pin.held = std::max<uint32_t>(frame, 1);
    } else {
      if (!g_pin.broken) {
        g_pin.broken = true;
        static int fixed = 0;
        if (++fixed <= 20 || fixed % 100 == 0)
          REXLOG_INFO("frame rate: a pin count of {} dropped to 0 {} frames into the count - still pinned {} frames later: "
                      "it goes on by its timing ({} times)", g_pin.count, into, frame - g_pin.held, fixed);
      }
      g_pin.count = std::max(g_pin.count, CountAt(into));
      Wr32(base + judge + 100, uint32_t(g_pin.count));
      // The lost step also takes the count the judge last called out (+104) back to 0, every update: with only
      // +100 put back the judge saw a new count each update and said "two" again and again until the 3 - the
      // loud repeating 2-count (report 2026-10-24: up to ~70 times at a lost 2). So the count already called
      // out goes back too: the judge speaks only when the count goes up.
      if (g_pin.voiced > 0) Wr32(base + judge + 104, uint32_t(std::min(g_pin.voiced, g_pin.count)));
    }
  }
  WatchDrop(judge, g_pin_log.judge == judge ? g_pin_log.count : 0, int32_t(Rd32(base + judge + 100)), pin_on, motions, frame);
  if (!LostTraceOn()) {
    __imp__sub_822446E0(ctx, base);
    if (g_pin.judge == judge) g_pin.voiced = int32_t(Rd32(base + judge + 104));
    PinCountLog(base, judge, pinner, pin_on, frame);
    return;
  }
  const LostSnap before = SnapLost(base);
  if (!g_watch.load()) g_watch = judge + 100, g_watch_last = Rd32(base + judge + 100);
  if (pin_on)
    REXLOG_INFO("lost trace: judge +96 {} +100 {} +104 {} +116 {} char {} motion {} ref motion {} frame {}{}",
                int32_t(Rd32(base + judge + 96)), int32_t(Rd32(base + judge + 100)), int32_t(Rd32(base + judge + 104)),
                Rd32(base + judge + 116), Rd32(base + judge + 112), Rd32(base + pinner + 212),
                ref ? Rd32(base + ref + 212) : 0, frame, g_extra_update ? " (extra update)" : "");
  __imp__sub_822446E0(ctx, base);
  if (g_pin.judge == judge) g_pin.voiced = int32_t(Rd32(base + judge + 104));
  CheckLost(base, before, "sub_822446E0", lr);
  PinCountLog(base, judge, pinner, pin_on, frame);
}
// Problem reports: each count voice the pin judge plays (sub_82165AD8 called from sub_822446E0, its id
// 0x20000 + count - 30863 / 30866) - a repeated "two" shows as repeated lines (200 a session).
REX_EXTERN(__imp__sub_82165AD8);
REX_HOOK_RAW(sub_82165AD8) {
  static int lines = 0;
  if (const uint32_t lr = uint32_t(ctx.lr); lr >= 0x822446E0 && lr < 0x82244C30 && lines < 200 && ++lines)
    REXLOG_INFO("pin voice {:X} (count {} or {} by its bank), frame {}{}", ctx.r4.u32,
                int32_t(ctx.r4.u32) - 0x20000 + 30863, int32_t(ctx.r4.u32) - 0x20000 + 30866,
                Rd32(base + kMatchFrames), g_extra_update ? " (extra update)" : "");
  __imp__sub_82165AD8(ctx, base);
}
// The referee's count (sub_822EB8D8: he is in motion 190, key 1 and its frame +24). Past frame 62 he goes round for the
// next slap, or to key 3 for the last - when his controller presses a button (the gate: sub_8221CB90, the bit 0x40 of its
// +72), which his AI does on that very frame. With two updates in a frame the press often doesn't come: he runs on to the
// end of the key, into key 2, and there the handler zeroes the count with the pin still on - the lost step (a count of 2
// or 3 made 0, and a kick-out gone with it: reports 4f62f3, a2fd0a, c35ceb). 2.2.0 ran the count at one update a frame,
// which made it and what followed slow motion (report f7ad46). Here: while the pin is on, the press he should have made.
// Test aids: SVR2011_TEST_PIN_GATE_OFF=1 (the game's alone), SVR2011_TEST_PIN_STEP_LOG=1 (each update of his count).
// A CPU pinned below 60 fps (reports bead2e, 4eed91, f83b6c). Its controller's update, sub_8221D148 (r3: the
// controller +32), steps its AI (sub_827EB298) - every update; the characters' job, which acts on its presses, once
// a frame. With two updates a frame the AI's timed kick-out tap never reached the job (its pad flickered 0x80 / 0xC0
// and the tap never came): 60 fps 4 of 4 kick-outs, 30 fps none. 2.2.2-2.2.5 ran the whole world at one update a
// frame through such a count - slow motion on phones at every pin on a CPU. Now only that CPU's controller and AI
// skip the frame's earlier updates while the count runs: they step once a frame, as at 60 fps, and the world keeps
// its speed. Test aid SVR2011_TEST_PIN_AI_EVERY_UPDATE=1: the game's way.
REX_EXTERN(__imp__sub_8221D148);
REX_HOOK_RAW(sub_8221D148) {
  static const bool every = std::getenv("SVR2011_TEST_PIN_AI_EVERY_UPDATE") != nullptr;
  if (!every && g_extra_update && g_pin_counting.load() && g_pin_cpu.load()) {
    if (const uint32_t pad = g_pin_cpu_pad.load(); pad && (ctx.r3.u32 == pad + 32 || ctx.r3.u32 == pad)) {
      static uint32_t told = 0;
      if (++told <= 3 || told % 500 == 0)
        REXLOG_INFO("pin count: a CPU is pinned - its controller and AI step once a frame (controller {:08X}{}; {} "
                    "times)", pad, ctx.r3.u32 == pad ? "" : " +32", told);
      return;
    }
  }
  const uint32_t controller = ctx.r3.u32 - 32;
  __imp__sub_8221D148(ctx, base);
  svr2011::HctpPadRead(base, controller);  // (match_types.h: HCTP rooms only)
}

REX_EXTERN(__imp__sub_822EB8D8);
REX_HOOK_RAW(sub_822EB8D8) {
  static const bool off = std::getenv("SVR2011_TEST_PIN_GATE_OFF") != nullptr;
  static const bool log = std::getenv("SVR2011_TEST_PIN_STEP_LOG") != nullptr;
  constexpr uint32_t kJudge = 0x82E3BC84;
  constexpr float kPressFrame = 62.0f;  // (where his AI presses at 60 fps: the handler itself takes a press from about 30)
  const uint32_t ch = ctx.r4.u32, gate = ctx.r3.u32 ? Rd32(base + ctx.r3.u32 + 36) : 0;
  const uint32_t judge = Rd32(base + kJudge);
  const auto f32 = [&](uint32_t a) {
    const uint32_t v = Rd32(base + a);
    float x;
    std::memcpy(&x, &v, 4);
    return x;
  };
  const uint32_t y0 = Rd32(base + ch + 216);
  const float f0 = f32(ch + 24);
  const int32_t c0 = judge ? int32_t(Rd32(base + judge + 100)) : -1;
  bool pressed = false;
  uint32_t word = 0;
  if (!off && gate && judge && y0 == 1 && (Rd32(base + ch + 212) & 0x7FFF) == 190 && f0 >= kPressFrame &&
      Rd32(base + judge + 92) == 1 && !PlayerReferees(base)) {
    const uint32_t pinner = Rd32(base + kChars + Rd32(base + judge + 112) * 4);
    if (pinner && Rd32(base + pinner + 516) == 2) {
      word = Rd32(base + gate + 72);
      if (!(word & 0x00400000)) {  // (+72 is a halfword: the word's high half)
        Wr32(base + gate + 72, word | 0x00400000);
        pressed = true;
      }
    }
  }
  __imp__sub_822EB8D8(ctx, base);
  if (pressed) {
    Wr32(base + gate + 72, word);
    static int told = 0;
    if (++told <= 20 || told % 100 == 0)
      REXLOG_INFO("pin count: the referee's press for the next slap didn't come - made for him at frame {:.0f}, count {} ({} times)",
                  f0, c0, told);
  }
  if (log)
    REXLOG_INFO("pin step: clock {}{} motion {} y {} f {:.2f} count {}{} -> y {} f {:.2f} count {}", Rd32(base + kMatchFrames),
                g_extra_update ? " x" : "", Rd32(base + ch + 212), y0, f0, c0, pressed ? " pressed" : "", Rd32(base + ch + 216),
                f32(ch + 24), judge ? int32_t(Rd32(base + judge + 100)) : -1);
}

// (the count of ten, Last Man Standing: by the clock too where the referee isn't)
REX_EXTERN(__imp__sub_82245DF8);
REX_HOOK_RAW(sub_82245DF8) {
  svr2011::BackstageAccessCounts(base, ctx.r3.u32);
  if (!LostTraceOn()) {
    __imp__sub_82245DF8(ctx, base);
    return;
  }
  const LostSnap before = SnapLost(base);
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_82245DF8(ctx, base);
  CheckLost(base, before, "sub_82245DF8", lr);
}
SVR2011_LOST_TRACE(sub_82243660)
SVR2011_LOST_TRACE(sub_822EB378)
// The referee's pin count object (vtable 0x820057C4): slot 6, sub_82242C98,
// adds one (+32) and at 8 tells the pin is won.
REX_EXTERN(__imp__sub_82242C98);
REX_HOOK_RAW(sub_82242C98) {
  if (LostTraceOn())
    REXLOG_INFO("lost trace: count {} -> {} (from {:08X}), frame {}{}", Rd32(base + ctx.r3.u32 + 32),
                Rd32(base + ctx.r3.u32 + 32) + 1, uint32_t(ctx.lr), Rd32(base + kMatchFrames),
                g_extra_update ? " (extra update)" : "");
  __imp__sub_82242C98(ctx, base);
}

// The component lookup sub_8269DFB0(root, tag): walks root's tree (+20 first child, +16 next, +4 tag). Report 945792
// (PC 2.2.0, a Championship Scramble of five mods, match start): sub_825F6E08 asked each person's 'CPRO' with a root
// of 05056F13 - no object's (every root is 4-byte aligned) - and read past it: a crash. A root that isn't aligned is
// "not found" here, as for no root, which its callers already handle, and a line names the caller.
REX_EXTERN(__imp__sub_8269DFB0);
REX_HOOK_RAW(sub_8269DFB0) {
  if (ctx.r3.u32 & 3) {
    static std::atomic<int> told{0};
    if (const int n = ++told; n <= 10 || n % 1000 == 0)
      REXLOG_WARN("[svr2011] component lookup: root {:08X} isn't an object's (tag {:08X}, caller {:08X}) - not found "
                  "({} times)", ctx.r3.u32, ctx.r4.u32, uint32_t(ctx.lr), n);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_8269DFB0(ctx, base);
}

// Research aid (reports 8a93e6 / 9e916b, log only): each submit to the replay system's worker, sub_82167458(worker,
// r4..r8) - who asked, the frame and whether it came in an extra update of that frame (below 60 fps), the queue count
// (+160) after. Both players' crashes came on the worker's thread at a below-60 fps match, right after "replay
// worker: 1 command(s) still queued". The first 80 a session, then every 500th.
REX_EXTERN(__imp__sub_82167458);
REX_HOOK_RAW(sub_82167458) {
  const uint32_t w = ctx.r3.u32, lr = uint32_t(ctx.lr);
  const uint32_t a[5] = {ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32};
  const bool extra = g_extra_update;
  const uint32_t frame = g_job_frame.load(), clock = G32(base, kMatchFrames);
  __imp__sub_82167458(ctx, base);
  static std::atomic<int> n{0};
  if (const int k = ++n; k <= 80 || k % 500 == 0)
    REXLOG_INFO("frame rate: replay worker submit {} from {:08X} (frame {}{}, match clock {}): {:08X} {:08X} {:08X} "
                "{:08X} {:08X} - queued {}", k, lr, frame, extra ? ", extra update" : "", clock, a[0], a[1], a[2], a[3],
                a[4], w ? G32(base, w + 160) : 0);
}

uint32_t svr2011::WorldFrame() { return g_job_frame.load(); }
