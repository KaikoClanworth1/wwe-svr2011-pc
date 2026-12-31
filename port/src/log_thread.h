// The log file is written by a thread of its own (log_thread.cpp).
#pragma once

namespace svr2011 {

// Once, when logging is up and before any game thread: every logger's file sink is replaced by a queue.
void InstallLogThread();

}  // namespace svr2011
