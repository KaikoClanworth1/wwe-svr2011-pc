// WWE SmackDown vs. Raw 2011 - the replay worker never loses a command.
//
// The replay system's worker thread (sub_82167A28, its object in r31) waits
// on a work event (*(obj+56), sub_8215A8C0), takes ONE command from its queue
// (head +172, count +176, up to 2), runs it, sets the command's result slot
// and goes back to waiting. The submit (sub_82167458) queues a command and
// sets the event - but an event is a flag, not a counter: two submits before
// the worker wakes leave one wake for two commands, and the second waits
// forever. On the 360 (and on PC) the worker wakes before a second submit; on
// a phone (and a Steam Deck) it can be slower, and a won match never ended -
// the match end waits for that command's result (a Steel Cage escape, ...).
// So the worker's wait returns at once while its queue still holds commands,
// as a counting semaphore would.

#include "caller_nv.h"
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <thread>

#include <fmt/format.h>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"

namespace {
constexpr uint32_t kWorkerWaitReturn = 0x82167A7C;  // (after the worker's bl sub_8215A8C0)
constexpr uint32_t kQueueCount = 176;               // worker object: commands queued

uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
bool g_back_to_back = false;  // (worker thread only: its wait returned at once with a command still queued)
}  // namespace

// sub_8215A8C0(handle, timeout): wait for an object (0 = signaled).
REX_EXTERN(__imp__sub_8215A8C0);
REX_HOOK_RAW(sub_8215A8C0) {
  // (test aid SVR2011_TEST_REPLAY_HOLD=<ms>: the worker naps before each wait, so submits pile up - two commands
  // queued at one wake, the players' case)
  if (static const int hold = [] { const char* v = std::getenv("SVR2011_TEST_REPLAY_HOLD"); return v ? std::atoi(v) : 0; }();
      hold > 0 && uint32_t(ctx.lr) == kWorkerWaitReturn)
    std::this_thread::sleep_for(std::chrono::milliseconds(hold));
  if (uint32_t(ctx.lr) == kWorkerWaitReturn && SVR_CALLER_NV(ctx, r31) &&
      int32_t(Rd32(base + SVR_CALLER_NV(ctx, r31) + kQueueCount)) > 0) {
    static uint32_t logged = 0;
    if (logged++ < 8) {
      REXLOG_INFO("[svr2011] replay worker: {} command(s) still queued - running them without waiting",
                  Rd32(base + SVR_CALLER_NV(ctx, r31) + kQueueCount));
    }
    ctx.r3.u64 = 0;  // (signaled)
    g_back_to_back = true;
    return;
  }
  __imp__sub_8215A8C0(ctx, base);
}

// Research aid (reports 8a93e6 / 9e916b / 373ff4, log only): all four block-heap free crashes came on this
// worker's thread 0-5 ms after "still queued", and the overrun was already there when the second command started.
// The worker's only command, sub_821677E8(worker, cmd): the stream cmd+4 is read into cmd+0, cmd+16 bytes (the
// submitter sub_821DA5B0 passes one half of its double buffer, this + half*748, and its +1540 as the size).
// Logged: each command run back to back (with the one before it), the first 12 of a session, and any command
// after which the block after its buffer's block no longer links back (the buffer was overrun by this command).
// Every command of the three kinds (1 sub_821677E8, 2 sub_82167908, 3 sub_821A07F8 - the first hold run: a kind
// 2 or 3 command came just before a kind 1 one at a wake) is noted, and the whole block heap is checked before and
// after it: a command after which it no longer holds is named ("broke the block heap").
namespace {
struct Cmd {
  uint32_t dest = 0, stream = 0, cb = 0, arg = 0, size = 0, id = 0;
};
Cmd ReadCmd(const uint8_t* base, uint32_t c) {
  return {Rd32(base + c), Rd32(base + c + 4), Rd32(base + c + 8), Rd32(base + c + 12), Rd32(base + c + 16),
          Rd32(base + c + 32)};
}
// The block-heap block whose data holds `p` (header {next, prev, size, align, handle}, data at +20): tried at
// p-20 and below (alignment), it must link both ways. 0 if not found.
uint32_t BlockOf(const uint8_t* base, uint32_t p) {
  if (p < 0x40000000u) return 0;
  for (uint32_t h = p - 20; h + 64 >= p && h > 20; h -= 4) {
    const uint32_t next = Rd32(base + h), prev = Rd32(base + h + 4);
    if (next > p && next - h < 0x01000000u && Rd32(base + next + 4) == h && (!prev || Rd32(base + prev) == h)) return h;
  }
  return 0;
}
std::string CmdText(const uint8_t* base, const Cmd& c) {
  const uint32_t b = BlockOf(base, c.dest);
  // (the submitter sub_821DA5B0's r5..r8, r4: +0 this + half*748, +4 its stream +1524, +8 +1536, +12 +1532, +16 +1540)
  return fmt::format("id {} buffer {:08X} stream {:08X} +8 {:08X} +12 {:08X} +16 {:08X} - buffer {}", c.id, c.dest,
                     c.stream, c.cb, c.arg, c.size,
                     b ? fmt::format("in block {:08X} handle {:08X} ({} bytes to the next block)", b, Rd32(base + b + 16),
                                     Rd32(base + b) - c.dest)
                       : std::string("not in the block heap"));
}
}  // namespace

namespace svr2011 {
std::string BlockHeapFirstBad(uint8_t* base);  // (reel_save.cpp)
}

namespace {
std::string g_last_kind;  // (worker thread only: the last command, any kind, for the next back-to-back line)
// Around each command: the kind's own note before, the block heap's state before and after.
template <typename F>
void AroundCommand(uint8_t* base, int kind, const std::string& what, F&& run) {
  static uint32_t n = 0, broke = 0, b2b = 0;
  const bool back = g_back_to_back;
  g_back_to_back = false;
  ++n;
  if (kind != 1 && back && b2b++ < 200)
    REXLOG_WARN("[svr2011] replay worker: back-to-back command, kind {} (command {}): {} | the one before: {}", kind, n,
                what, g_last_kind);
  else if (kind != 1 && n <= 24)
    REXLOG_INFO("[svr2011] replay worker: command, kind {} (command {}): {}", kind, n, what);
  const std::string before = svr2011::BlockHeapFirstBad(base);
  run();
  if (before.empty()) {
    const std::string after = svr2011::BlockHeapFirstBad(base);
    if (!after.empty() && broke++ < 20)
      REXLOG_ERROR("[svr2011] replay worker: command kind {} broke the block heap{}: {} - {}", kind,
                   back ? " (back to back)" : "", what, after);
  } else if (broke++ < 20) {
    REXLOG_ERROR("[svr2011] replay worker: the block heap was already broken before command kind {}: {}", kind, before);
  }
  g_last_kind = fmt::format("kind {}: {}", kind, what);
}
}  // namespace

// (kind 2: sub_82167908(worker, cmd))
REX_EXTERN(__imp__sub_82167908);
REX_HOOK_RAW(sub_82167908) {
  const uint32_t c = ctx.r4.u32;
  const std::string what = fmt::format("cmd {:08X} {:08X} {:08X} {:08X} {:08X} lr {:08X}", Rd32(base + c), Rd32(base + c + 4),
                                       Rd32(base + c + 8), Rd32(base + c + 12), Rd32(base + c + 16), uint32_t(ctx.lr));
  AroundCommand(base, 2, what, [&] { __imp__sub_82167908(ctx, base); });
}

// (kind 3: sub_821A07F8(cmd+4, cmd+36, cmd+40, cmd+44) - only from the worker's dispatch, 82167B44)
REX_EXTERN(__imp__sub_821A07F8);
REX_HOOK_RAW(sub_821A07F8) {
  if (uint32_t(ctx.lr) != 0x82167B48) { __imp__sub_821A07F8(ctx, base); return; }
  const std::string what = fmt::format("{:08X} {:08X} {:08X} {:08X}", ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
  AroundCommand(base, 3, what, [&] { __imp__sub_821A07F8(ctx, base); });
}

REX_EXTERN(__imp__sub_821677E8);
REX_HOOK_RAW(sub_821677E8) {
  static uint32_t runs = 0, b2b = 0, overruns = 0;
  const Cmd c = ReadCmd(base, ctx.r4.u32);
  const bool back = g_back_to_back;
  g_back_to_back = false;
  ++runs;
  if (back && b2b++ < 200)
    REXLOG_WARN("[svr2011] replay worker: back-to-back command (run {}): {} | the one before: {}", runs,
                CmdText(base, c), g_last_kind);
  else if (runs <= 12)
    REXLOG_INFO("[svr2011] replay worker: command (run {}): {}", runs, CmdText(base, c));
  const uint32_t b = BlockOf(base, c.dest), next = b ? Rd32(base + b) : 0;
  g_back_to_back = back;  // (AroundCommand reads it too)
  AroundCommand(base, 1, CmdText(base, c), [&] { __imp__sub_821677E8(ctx, base); });
  if (next && Rd32(base + next + 4) != b && overruns++ < 50)
    REXLOG_ERROR("[svr2011] replay worker: the block after command {}'s buffer no longer links back (header now "
                 "{:08X} {:08X} {:08X}) - this command overran it{}: {}",
                 c.id, Rd32(base + next), Rd32(base + next + 4), Rd32(base + next + 8), back ? " (back to back)" : "",
                 CmdText(base, c));
}
