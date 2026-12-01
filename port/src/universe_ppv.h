#pragma once
#include "universe_ppv_model.h"
#include <filesystem>
struct PPCContext;
namespace rex::memory {class Memory;}
namespace svr2011 {
void InstallUniversePpv(rex::memory::Memory*,const std::filesystem::path&);
void UniversePpvLoaded(uint8_t*);
void UniversePpvReset();
bool UniversePpvNativeRoadEvent(uint8_t*);
void UniverseRoadSeed(bool active);
bool UniverseRoadStoredRecord(uint8_t*,uint32_t object,uint32_t output,uint32_t index);
void UniverseRoadRumbleResult(uint8_t*);
uint32_t UniverseRoadWinner(uint8_t*,uint32_t date);
uint32_t UniverseRoadCount(uint8_t*,uint32_t object);
void UniverseRoadRecoverCurrent(PPCContext&,uint8_t*,uint32_t root);
void UniverseRoadFinish(PPCContext&,uint8_t*,uint32_t object);
bool UniverseRoadDescriptor(uint8_t*,uint32_t object,uint32_t entry,uint32_t index);
void UniversePpvResetCalendar();
bool UniversePpvRemoveBrand(uint32_t removed,uint32_t replacement,uint32_t remaining,uint32_t current,std::string& error);
struct UniverseCalendarConfig;
void UniversePpvTick(uint8_t*,const std::vector<UniverseCalendarConfig>&);
void UniversePpvBeforeSave(uint8_t*);
void UniversePpvRecoverPending(PPCContext&,uint8_t*,uint32_t universe_owner);
std::vector<UniversePpvSetting> UniversePpvSettings();
std::vector<UniversePpvSetting> UniversePpvSettingsWithoutTournament(uint32_t day);
std::vector<uint32_t> UniversePpvReadyDays();
uint32_t UniversePpvNextBrandEvent(uint32_t after,uint32_t brand,uint32_t through);
bool UniverseMinorRetire(uint32_t weekday,std::string& error);
bool UniverseMinorSubmit(uint32_t current_day,const UniversePpvSetting&,std::string&);
const UniversePpvSetting* UniverseMinorAt(uint32_t day);
std::string UniversePpvRosterError(PPCContext&,uint8_t*,const UniversePpvSetting&);
bool UniversePpvRetire(uint8_t*,uint32_t day,std::string&);
struct TournamentPpvEdit;
bool UniversePpvApplyTournament(uint8_t*,uint32_t today,uint32_t date,uint32_t hosts,bool annual,
                               bool replace,uint32_t match_limit,TournamentPpvEdit&,std::string&);
bool UniversePpvKeepHistoricalTournament(uint8_t*,uint32_t today,const TournamentPpvEdit&,TournamentPpvEdit&,std::string&);
bool UniversePpvRestoreTournament(uint8_t*,uint32_t today,const TournamentPpvEdit&,std::string&);
bool UniversePpvSubmit(uint32_t current_day,const UniversePpvSetting&,std::string&,PPCContext* context=nullptr);
struct UniversePpvReply {bool pending=false,ok=false;std::string message;};
UniversePpvReply UniversePpvGetReply();
uint32_t UniversePpvResolveShow(uint32_t day,uint32_t native_show);
void UniversePpvRepairTitleCard(PPCContext&,uint8_t*,uint32_t,uint32_t);
void UniversePpvDescriptor(uint8_t*,uint32_t descriptor,uint32_t id,uint32_t week);
bool UniversePpvBookerCard(uint8_t*,uint32_t object,uint32_t& address,uint32_t& count,bool& dated);
void UniversePpvBookingBegin(PPCContext&,uint8_t*,uint32_t object,bool preserve=false);
bool UniversePpvCurrentCard(uint8_t*,uint32_t& address,uint32_t& count);
bool UniversePpvJournalCard(uint8_t*,uint32_t day,uint32_t saved_count,uint32_t& address,uint32_t& count);
void UniversePpvBookingEnd(PPCContext&,uint8_t*,uint32_t object);
bool UniversePpvWantsRotation();
uint32_t UniversePpvBookingHosts();
bool UniversePpvSurvivorElimination(uint8_t*,uint32_t rule);
bool UniversePpvCandidateAllowed(PPCContext&,uint8_t*,uint32_t id,uint32_t title=255);
bool UniversePpvTitleCardsCheck(uint8_t*,uint32_t brands,uint32_t& prepared,std::string& error);
void UniversePpvTitleCardsRebook(uint8_t*,uint32_t brands);
void UniversePpvRankingCardsRebook(uint8_t*,uint32_t brands,uint32_t title,uint32_t defense_day);
}
