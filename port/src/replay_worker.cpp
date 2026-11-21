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
  const uint32_t room = b ? Rd32(base + b) - c.dest : 0;
  return fmt::format("id {} dest {:08X} size {} stream {:08X} cb {:08X} arg {:08X} - {}", c.id, c.dest, c.size,
                     c.stream, c.cb, c.arg,
                     b ? fmt::format("block {:08X} handle {:08X}, {} bytes to the next block{}", b, Rd32(base + b + 16),
                                     room, c.size > room ? " (SIZE PAST THE BLOCK)" : "")
                       : std::string("not a block-heap block"));
}
}  // namespace

REX_EXTERN(__imp__sub_821677E8);
REX_HOOK_RAW(sub_821677E8) {
  static Cmd last;
  static uint32_t runs = 0, b2b = 0, overruns = 0;
  const Cmd c = ReadCmd(base, ctx.r4.u32);
  const bool back = g_back_to_back;
  g_back_to_back = false;
  ++runs;
  if (back && b2b++ < 200)
    REXLOG_WARN("[svr2011] replay worker: back-to-back command (run {}): {} | the one before: {}", runs,
                CmdText(base, c), CmdText(base, last));
  else if (runs <= 12)
    REXLOG_INFO("[svr2011] replay worker: command (run {}): {}", runs, CmdText(base, c));
  const uint32_t b = BlockOf(base, c.dest), next = b ? Rd32(base + b) : 0;
  __imp__sub_821677E8(ctx, base);
  if (next && Rd32(base + next + 4) != b && overruns++ < 50)
    REXLOG_ERROR("[svr2011] replay worker: the block after command {}'s buffer no longer links back (header now "
                 "{:08X} {:08X} {:08X}) - this command overran it{}: {}",
                 c.id, Rd32(base + next), Rd32(base + next + 4), Rd32(base + next + 8), back ? " (back to back)" : "",
                 CmdText(base, c));
  last = c;
}
