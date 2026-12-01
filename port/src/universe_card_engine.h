#pragma once
#include <cstdint>
struct PPCContext;
namespace rex::memory {class Memory;}
namespace svr2011 {
void InstallUniverseCardEngine(rex::memory::Memory*);
void InstallUniverseCardMenu(rex::memory::Memory*);
void UniverseCardEngineReset();
bool UniverseWideCardsEnabled(uint8_t* base);
bool UniverseEnsureBookerRecords(uint32_t object);
uint32_t UniverseBookerRecord(uint32_t object,uint32_t index);
uint32_t UniverseMenuRecordCache(uint32_t self);
uint32_t UniverseMenuRowMap(uint32_t self);
void UniverseWideBooker(PPCContext&,uint8_t*);
void UniverseWideSerialize(PPCContext&,uint8_t*);
int32_t UniverseNativeSceneTemplateRow(PPCContext&, uint8_t*, uint32_t universe_ref, uint32_t show, uint32_t logical_row);
void UniverseWideMerge(PPCContext&,uint8_t*);
void UniverseWideAccess(PPCContext&,uint8_t*);
void UniverseWideSimulateAction(PPCContext&,uint8_t*);
}
