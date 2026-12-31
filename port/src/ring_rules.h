// Ring Kit, game side (arenas branch): the ring settings a custom arena's
// manifest asks for (ring.* keys, written by the Mod Maker), applied to the
// game's ring constants while that arena is the one being played.
// Findings: docs/ARENA_MOD_MAKER_PLAN.md ("Ring code").
#pragma once

#include <string>

#include <rex/ppc.h>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

void InstallRingRules(rex::memory::Memory* memory);

// The manifest text of the custom arena that will be played (empty: none,
// back to the game's ring).
void SetRingRules(const std::string& manifest);

// Test aid SVR2011_TEST_HEAP_LOG=<heap>: the heaps' delete (frame_rate.cpp sub_8269B2D0) was asked to free ptr - the
// watched heap's live blocks (allocated, not yet freed) are logged every 10 s by the caller that asked for them.
void HeapWatchFree(uint32_t ptr);

// One log line, how full the stage's heap (caw_limits.h kStageHeap) is and what of the stage lies in the fallback memory instead. `moment`: when - "the
// match is placed" (match_types.cpp) or "the match is over" (replays.cpp), so that a match that lets it grow shows.
void NoteStageHeap(const char* moment);
// A fallback block is about to be freed: no longer the stage's (its address can be given to another heap next).
void NoteStageBlockFreed(uint32_t ptr);

// A pad as the game reads it this frame (frame_rate.cpp): kept for the line that says what ended an entrance.
void NoteEntrancePad(uint32_t user, uint16_t buttons);
// A motion of the scenes before the bell (32100-32119) set on somebody: a log line with who asked (superstar_mods.cpp).
void NoteSceneBeforeBell(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t motion);
// Each motion set on somebody (superstar_mods.cpp's hook of sub_82395E10): whether such a scene runs - from its motion to the
// same person's next one. No guest memory is read for it: safe to ask at any time.
void NoteMotionSet(uint32_t object, uint32_t motion);
bool SceneBeforeBellRuns();
// How the entrances stand (the queue, the entrance playing, the pads), for a log line; "" without entrances.
std::string EntranceNowText(uint8_t* base);
}  // namespace svr2011
