#pragma once
namespace rex::memory {class Memory;}
struct PPCContext;
#include <cstdint>
#include "universe_appearance.h"
namespace svr2011 {
void UniverseScheduleFrameBegin(uint32_t owner);
bool DrawUniverseTickerText(PPCContext&,uint8_t*,uint32_t,uint32_t);bool DrawUniverseMatchAppearance(PPCContext&,uint8_t*,uint32_t,uint32_t,uint32_t);bool DrawUniverseWeeklyLogo(PPCContext&,uint8_t*,uint32_t,uint32_t);void DrawUniverseSaturdayPpvs(PPCContext&,uint8_t*,uint32_t,uint32_t);void InstallUniverseScheduleNative(rex::memory::Memory*);}
