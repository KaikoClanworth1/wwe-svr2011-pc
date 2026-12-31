// WWE SmackDown vs. Raw 2011 - I QUIT (ONE ON ONE -> MORE MATCHES), based on Chanakya's match tools: the referee asks a
// wrestler who is down whether they quit - see iquit.cpp.
#pragma once

#include <cstdint>

#include <rex/ppc.h>

namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

constexpr uint32_t kIQuitRule = 0x43;  // (the game's SUBMISSION match)

// A match is set up: it is one, or not (match_types.cpp).
void IQuitSetup(bool on);
// The live rules are built (64 bytes): no disqualification, no count-out, no rope breaks.
void IQuitLive(uint8_t* live);
// Each world update.
void IQuitUpdate(PPCContext& ctx, uint8_t* base);
// This wrestler is one of the two of a question: his control (sub_82216C58, a CPU's thinking too) begins nothing meanwhile.
bool IQuitHolds(uint32_t fighter);
// Each controller reading, as the game gets it (XInput layout), last of all: true when it changed it.
bool IQuitPad(uint8_t* base, uint32_t user, uint8_t* state);
void InstallIQuitOverlay(rex::ui::ImGuiDrawer* drawer);

}  // namespace svr2011
