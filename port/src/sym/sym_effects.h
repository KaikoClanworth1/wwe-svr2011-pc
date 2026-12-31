// What SYM's rooms need of 2011's drawing that no model file can say (docs/sym_modding/80_effects.md).
#pragma once

#include "sym/sym.h"

namespace svr2011::sym {

bool EffectsLine(const std::string& what, std::istringstream& in);  // 'glass', 'symlight', 'symflash'; -> it was one of these lines
void UpdateEffects(PPCContext& ctx, uint8_t* base);                  // (after everything that fades or swaps a prop)
void ForgetEffects();
// A ring match's men go back to the ring (RoomGame::sleep), before the arena's light is put back: the alarm's red off light set 100, what is kept of the men
// forgotten. What was read from the set stays. (Effects still playing: RoomFxOff kills them; the papers lie anew after the next arrival.)
void SleepEffects(uint8_t* base);
// The alarm's red is on light set 100 now: nobody else may take what stands there for the light's own (backstage_access.cpp, LightRoom).
bool StageTinted();
void LightHere(uint8_t* base, uint32_t f, MenLight& m);              // (the room's light, changed for where this man stands and the alarm)
void LightSetsMade(uint8_t* base, uint32_t manager);
// Light set 100 as it is drawn, the one every still stage model has (any match; 0: none).
uint32_t StageLightSet(uint8_t* base);

}  // namespace svr2011::sym
