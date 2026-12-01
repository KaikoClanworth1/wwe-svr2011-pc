#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct PPCContext;
namespace svr2011 {
struct UniverseMatchStakesPopup {
 std::vector<std::string> rows;
 uint32_t focus=0;
 std::string notice;
};

struct UniverseMatchStakesBanner {
 std::string championship;
 std::string suffix;
 uint8_t rule=255;
 bool edited=false;
 std::string stipulation;
 uint64_t revision=0;
 std::string participants;
 std::string contender_title;

 std::string MatchLabel(std::string rule_name) const {
  if(rule==0 && !participants.empty() && participants.size()+suffix.size()<=52)
   return participants+suffix;
  return rule_name+suffix;
 }
};

void UniverseRefreshMatchStakesCardMenu(PPCContext&,uint8_t*,uint32_t screen);
void UniverseMatchStakesPreviewFrame(PPCContext&,uint8_t*,uint32_t bar);
void UniverseMatchStakesPreviewClosed(uint32_t bar);
void UniverseMatchStakesLeavePreview(bool play);
void UniverseMatchStakesRetryAwards(PPCContext&,uint8_t*);
UniverseMatchStakesBanner UniverseMatchStakesPreviewBanner();
UniverseMatchStakesBanner UniverseMatchStakesFallbackBanner();
void UniverseMatchStakesNativeBannerDrawn(uint64_t revision);
void UniverseSimulateMatchStakes(PPCContext&,uint8_t*,void (*simulate)(PPCContext&,uint8_t*));
UniverseMatchStakesPopup UniverseMatchStakesMenu();
bool UniverseMatchStakesAvailable();
bool UniverseSuppressPlayedRankingReplay(uint32_t slot,uint32_t caller);
bool UniverseAlreadySettledPlayedTitle(uint8_t*,uint32_t record,uint32_t belt,uint32_t caller);
bool UniverseMatchStakesSuppressSecondSettlement(uint32_t record,uint32_t belt,uint32_t caller);
bool UniverseMatchStakesCompletedContender(uint8_t*,uint32_t slot,const uint8_t* record);
void UniverseMatchStakesRequest();
bool UniverseMatchStakesHoldsInput();
void UniverseMatchStakesInputReleased();
void UniverseMatchStakesInput(int movement,bool confirm,bool keep);
std::string UniverseEditorChampionshipLabel(std::string name);
}
