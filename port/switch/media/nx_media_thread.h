// A thread that decodes the player's music or movies on Switch (nx_stubs.cpp: <switch.h> stays out of the game's files).
#pragma once

namespace svr2011::nx {

// Called by the thread itself at its start: behind the game's own threads, on the fourth core first.
void MediaThreadStart();
// The processor time this thread has used, in seconds.
double MediaThreadSeconds();

}  // namespace svr2011::nx
