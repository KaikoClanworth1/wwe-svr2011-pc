#pragma once

#include <rex/logging.h>

// Public builds keep error and warning diagnostics. Private builds also log
// detailed Universe booking, menu and match state for playtesting.
#if defined(SVR2011_PUBLIC_BETA)
#define UNIVERSE_LOG_INFO(...) do { if constexpr (false) REXLOG_INFO(__VA_ARGS__); } while (false)
#else
#define UNIVERSE_LOG_INFO(...) REXLOG_INFO(__VA_ARGS__)
#endif
