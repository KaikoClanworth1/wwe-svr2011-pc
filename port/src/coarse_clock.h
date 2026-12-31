// A cheap "now" for stamps that are only compared with seconds (watchdogs, "last seen" notes).
// On some phones every read of the precise clock is a kernel call (Galaxy A51, Exynos 9611, kernel 4.14: the
// clock's fast path is off, and a read costs microseconds) - a stamp per object update or per draw then costs
// more than the work it stamps. The kernel's coarse clock (a few milliseconds a step) never needs that call.
// Same epoch and unit as std::chrono::steady_clock (nanoseconds).
#pragma once

#include <chrono>
#include <cstdint>
#if defined(__ANDROID__)
#include <time.h>
#endif

namespace svr2011 {

inline int64_t CoarseSteadyNs() {
#if defined(__ANDROID__)
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC_COARSE, &ts);
  return int64_t(ts.tv_sec) * 1000000000 + ts.tv_nsec;
#else
  return std::chrono::steady_clock::now().time_since_epoch().count();
#endif
}

}  // namespace svr2011
