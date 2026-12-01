#pragma once
#include <cstdint>
struct PPCContext;
namespace rex::memory {class Memory;}
namespace svr2011 {
void InstallUniverseMenu(rex::memory::Memory*);
void RefreshUniverseMenuAfterReset(PPCContext&,uint8_t*);
}
