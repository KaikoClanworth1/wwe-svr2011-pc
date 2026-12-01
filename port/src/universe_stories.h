#pragma once
#include <span>
#include "universe_story_model.h"
#include "universe_calendar_model.h"
#include <filesystem>
struct PPCContext;
namespace rex::memory {class Memory;}
namespace svr2011 {
void InstallUniverseStories(rex::memory::Memory*,const std::filesystem::path&);
void UniverseStoriesLoaded(uint8_t*);
void UniverseStoriesReset();
void UniverseStoriesTick(uint8_t*,const UniverseCalendarSnapshot&,uint32_t card,uint32_t count);
StoryState UniverseStoryState();
std::vector<StoryEvent> UniverseStoryEvents();
std::vector<StoryPerson> UniverseStoryRoster(PPCContext&,uint8_t*,uint32_t brand=3,bool include_other_brands=false);
uint32_t UniverseStoryPersonId(const std::string&);
bool UniverseStorySave(PPCContext&,uint8_t*,StoryRivalry,std::string&);
bool UniverseStoryDelete(uint32_t,std::string&);
bool UniverseStoryAutomatic(bool,std::string&);
void UniverseStoryValidate(PPCContext&,uint8_t*);
struct NxtBookingPolicy;
bool UniverseNoCPlan(PPCContext&,uint8_t*,uint32_t hosts,uint32_t count,StoryPlan&,std::string& error,uint32_t* maximum=nullptr,bool feasible_only=false);
void UniverseStoryPrepare(PPCContext&,uint8_t*,uint32_t day,uint32_t show,uint32_t hosts,uint32_t count,const NxtBookingPolicy* rotation=nullptr,bool adaptive_ppv=false);
bool UniverseStoryDescriptor(PPCContext&,uint8_t*,uint32_t object,uint32_t entry,uint32_t index);
void UniverseStoryValidateBooking(PPCContext&,uint8_t*,uint32_t object);
void UniverseStoryBookingEnd();
void UniverseStoryReorder(uint32_t day,uint32_t show,std::span<const uint8_t> order);
StoryPlan UniverseRoadExtraPlan(PPCContext&,uint8_t*,uint32_t day,uint32_t count,uint32_t hosts,const std::vector<uint32_t>& reserved,const std::vector<uint32_t>& defended);
void UniverseWrestlemaniaWorld(PPCContext&,uint8_t*,uint32_t object);
bool UniverseWrestlemaniaWorldDescriptor(uint8_t*,uint32_t object,uint32_t entry,uint32_t index);
uint32_t UniverseStoryPlannedCount();
uint32_t UniverseStoryAdoptPpvCount();
bool UniverseStoryPlanned(uint32_t index);
int32_t UniverseStoryPlannedTitle(uint32_t index);
uint32_t UniverseStoryCandidateTitle();
std::string UniverseStoryStatus();
}
