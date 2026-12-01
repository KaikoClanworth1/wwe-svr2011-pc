#pragma once
#include "universe_titles_model.h"
#include "universe_appearance.h"
#include <map>
#include "universe_rankings.h"
struct PPCContext;
namespace rex::memory {class Memory;}
namespace svr2011 {
void InstallUniverseTitles(rex::memory::Memory*,const std::filesystem::path&);
uint32_t UniverseTitleOwningBrands(uint32_t title);
uint32_t UniverseTitleRosterHome(PPCContext&,uint8_t*,uint32_t id);
bool UniverseTitleGenderAllows(PPCContext&,uint8_t*,uint32_t id,uint32_t title);
void UniverseTitleSanitizePendingMatch(PPCContext&,uint8_t*,uint32_t record);
// Native title presentation may not crown a contender before a result exists.
bool UniverseTitlePreparingVacant(uint32_t title);
void UniverseTitleSettleManualResult(PPCContext&,uint8_t*,uint32_t record);
bool UniverseTitleRosterAllows(PPCContext&,uint8_t*,uint32_t id,uint32_t title);
bool UniverseTitlePairAllows(PPCContext&,uint8_t*,uint32_t a,uint32_t z,uint32_t title);
bool UniverseTitleCardRosterValid(PPCContext&,uint8_t*,uint32_t address,uint32_t count);
void UniverseTitleValidateContenders(PPCContext&,uint8_t*,uint32_t title);
UniverseTitleSlots UniverseTitlesFor(uint32_t show);
bool SaveUniverseTitles(uint32_t show,const UniverseTitleSlots&,std::string& error);
bool SaveUniverseTitleDefaults(std::string& error);
int UniverseTitleClass(uint32_t title);
int UniverseTitleBrand(uint32_t title);
int UniverseTitleEnabled(uint32_t title);
uint32_t UniverseTitleContender(uint32_t title,uint32_t slot=0);
void UniverseTitlesLoaded(uint8_t*);
void UniverseTitlesStageRankingSave();
void UniverseTitlesFlushRankingSave();
void UniverseTitlesReset();
void UniverseTitlesTick(uint8_t*);
void UniverseTitlesFlushManual(PPCContext&,uint8_t*);
uint32_t UniverseTitleVacantSince(uint32_t title);
uint32_t UniverseTitleResolve(uint32_t show,uint32_t native_class,uint32_t original);
std::string UniverseTitleName(PPCContext&,uint8_t*,uint32_t title);
std::string UniverseTitleHolders(PPCContext&,uint8_t*,uint32_t title);
using UniverseTitleHolderDrafts=std::map<uint32_t,std::array<uint32_t,2>>;
bool SaveUniverseChampionships(PPCContext&,uint8_t*,uint32_t show,const UniverseTitleSlots&,const UniverseTitleHolderDrafts&,std::string& error);
uint32_t UniverseTitleRefreshMask();
uint32_t UniverseTitleFingerprint(uint32_t brands=3);
struct UniverseTitlePerson {uint32_t id;std::string name;};
std::array<uint32_t,2> UniverseTitleHolderIds(PPCContext&,uint8_t*,uint32_t title);
bool UniverseTitleVacant(PPCContext&,uint8_t*,uint32_t title);
std::string UniverseTitlePersonName(PPCContext&,uint8_t*,uint32_t id);
struct UniverseRosterPlan;
std::vector<UniverseTitlePerson> UniverseTitleCandidates(PPCContext&,uint8_t*,uint32_t title,uint32_t proposed_show=0,const UniverseRosterPlan* proposal=nullptr);
bool UniverseTitleSaveVacantHolders(PPCContext&,uint8_t*,const UniverseTitleHolderDrafts&,std::string& error);
void UniverseTitleThirdRankSelect(PPCContext&,uint8_t*,bool enabled);
void UniverseTitleThirdRankRebuild(PPCContext&,uint8_t*);
bool UniverseTitleThirdRankUnassigned(uint8_t*,uint32_t self);
void UniverseTitleRankPrepare(uint8_t*,uint32_t self);
void UniverseTitleRankRefresh(PPCContext&,uint8_t*,uint32_t self);
void UniverseTitleThirdPick(uint8_t*,uint32_t self);
bool UniverseTitleThirdEmpty();
uint32_t UniverseTitleThirdRanking(PPCContext&,uint8_t*,uint32_t title,uint32_t records,uint32_t limit,uint32_t native_count);

const UniverseNativeImage* UniverseTitlePortrait(uint32_t id,const std::string& name={});
const UniverseNativeImage* UniverseTitlePicture(uint32_t title);
const UniverseNativeImage* UniverseTitleCloseup(uint32_t title);
const UniverseNativeImage* UniverseTitleRankingPicture(uint32_t title);
int UniverseTitleRankBegin(uint8_t*,uint32_t self);
void UniverseTitleRankEnd(PPCContext&,uint8_t*,uint32_t self,int previous);
uint32_t UniverseTitleRankMap(uint32_t title);
void UniverseTitleRankPick(uint8_t*,uint32_t self);
uint32_t UniverseTitleRankingBrand(uint8_t*,uint32_t self);
UniverseRankOrder UniverseEffectiveRankOrder(PPCContext&,uint8_t*,uint32_t title);
UniverseRankEntry UniverseEarnedContender(PPCContext&,uint8_t*,uint32_t title);
uint32_t UniverseEarnedDivisionChallenger(PPCContext&,uint8_t*,uint32_t title);
UniverseRankEntry UniverseManualTopChallenger(PPCContext&,uint8_t*,uint32_t title,uint32_t brand);
bool UniverseBrandHasEarnedShot(PPCContext&,uint8_t*,uint32_t title,uint32_t brand);
UniverseRankEntry UniverseEarnedWeeklyDefense(PPCContext&,uint8_t*,uint32_t title,uint32_t day,uint32_t brand);
uint32_t UniverseWrestleManiaRankChallenger(PPCContext&,uint8_t*,uint32_t title,uint32_t day,uint32_t rumble_winner);
bool UniverseAwardPlayedContender(PPCContext&,uint8_t*,uint32_t title,UniverseRankEntry winner);
bool SaveUniverseRankOrder(PPCContext&,uint8_t*,uint32_t title,const UniverseRankOrder&,std::string& error,UniverseRankEntry replace_earned={512,512});
void UniverseRankStartRivalries(PPCContext&,uint8_t*,uint32_t day,uint32_t brand);
UniverseRankEntry UniverseProtectedChallenger(PPCContext&,uint8_t*,uint32_t title,uint32_t day,bool at_ppv);
void UniverseRankObserveMatch(const uint8_t*,uint32_t day,uint32_t slot,bool ppv,uint32_t second_title=255);
void UniverseTitleRankHeader(PPCContext&,uint8_t*,uint32_t self);
bool DrawUniverseTitleRankArt(PPCContext&,uint8_t*,uint32_t ui,uint32_t element);
uint32_t UniverseRankNextTitlePpv(PPCContext&,uint8_t*,uint32_t title,uint32_t current);
void UniverseTitleMatchLabel(PPCContext&,uint8_t*,uint32_t self,uint32_t row);
bool DrawUniverseMatchTitleArt(PPCContext&,uint8_t*,uint32_t ui,uint32_t element,uint32_t owner);
void UniverseTitleBookingShow(uint32_t show);
}
