#pragma once
#include "universe_story_model.h"
#include "universe_team_policy.h"
#include "universe_titles_model.h"
#include <filesystem>

struct PPCContext;

namespace svr2011 {
inline constexpr uint32_t kRosterNone=3, kRosterLegend=4, kRosterMinimum=8, kRosterNoTitle=255;
inline constexpr std::array<uint32_t,3> kRosterShows{1,2,4};

enum class RosterShowKind:uint32_t {Off, Minor, Major};
struct RosterShow {
  RosterShowKind kind=RosterShowKind::Off;
  uint32_t day=0, sources=3;
  UniverseTitleSlots titles{kRosterNoTitle,kRosterNoTitle,kRosterNoTitle,kRosterNoTitle};
  bool operator==(const RosterShow&) const=default;
};
using RosterMembership=std::map<std::string,uint32_t>;
struct RosterDivisions {
  bool enabled=false;
  bool combine_when_short=true;
  RosterMembership main_event;
  RosterMembership midcard;
  bool legacy_midcard=false;
  bool operator==(const RosterDivisions&) const=default;
};
enum class RosterDivision : uint32_t { MainEvent, Midcard, Unassigned };
inline constexpr uint32_t kDivisionMinimum=4;
inline constexpr uint32_t kDivisionCrossoverPercent=18;
struct UniverseRosterPlan {
  std::array<RosterShow,3> shows;
  RosterMembership moves;
  std::array<RosterDivisions,3> divisions;
  bool operator==(const UniverseRosterPlan&) const=default;
};

void CompleteMajorWeeklyPlan(StoryPlan&,const std::vector<StoryPerson>&,uint32_t brand,uint32_t day,uint32_t count,
                             const UniverseWeeklyTagPartners& partners={});
uint32_t RosterHome(const UniverseRosterPlan&,const StoryPerson&);
struct RosterCardCapacity {uint32_t men=0,women=0,maximum=0;};
std::array<RosterCardCapacity,3> UniverseRosterCardCapacities(const UniverseRosterPlan&,const std::vector<StoryPerson>&);
std::string ValidateUniverseRoster(const UniverseRosterPlan&,const std::vector<StoryPerson>&,uint32_t* invalid_brand=nullptr);
void InstallUniverseRosterRankings(uint32_t);
void InstallUniverseRosters(const std::filesystem::path&);
void ResetUniverseRosters();
void LoadUniverseRosters();
void UniverseRosterSaveUpdated();
bool UniverseThirdBrandVisible();
uint32_t UniverseWeeklyShowMask();
uint32_t UniverseMajorBrandMask();
uint32_t UniverseRosterSavedHome(uint32_t id,uint32_t fallback);
inline uint32_t UniverseRosterHomeFromNative(uint32_t native){
  return native==2?kRosterNone:native==3?kRosterLegend:native;
}
uint32_t UniverseRosterEffectiveHome(uint32_t id,uint32_t native);
std::array<RosterShow,3> UniverseRosterShows();
UniverseRosterPlan UniverseRosterDraft(const std::array<uint32_t,3>& days);
std::vector<StoryPerson> UniverseRosterPeople(PPCContext&,uint8_t*);
bool SaveUniverseRoster(const UniverseRosterPlan&,const std::vector<StoryPerson>&,
                        bool apply,std::string& error);
// Runtime-aware saves reject releasing an active champion to Free Agents.
bool UniverseRosterReconcileChampions(PPCContext&,uint8_t*,UniverseRosterPlan&,std::string&);
bool SaveUniverseRosterChecked(PPCContext&,uint8_t*,const UniverseRosterPlan&,
                              const std::vector<StoryPerson>&,bool,std::string&,bool championship_transfer=false);
void UniverseRosterRepairChampions(PPCContext&,uint8_t*);
bool UniverseRosterCanApply(const UniverseRosterPlan&,const std::array<uint32_t,3>& days);
std::vector<std::array<uint32_t,2>> UniverseRosterTagPairs(PPCContext&,uint8_t*,uint32_t,const std::vector<StoryPerson>&);
// Rankings reflect saved teams. Booking still uses its eligible personnel pool.
// Membership only: safe inside the native ranking filter; never queries rankings.
std::vector<std::array<uint32_t,2>> UniverseRosterEligibleTagPairs(PPCContext&,uint8_t*,uint32_t);
uint32_t UniverseRosterTagPartner(PPCContext&,uint8_t*,uint32_t title,uint32_t id,uint32_t preferred);
std::vector<std::array<uint32_t,2>> UniverseRosterRankedTagPairs(PPCContext&,uint8_t*,uint32_t);
std::array<uint32_t,2> UniverseDivisionChampions(PPCContext&,uint8_t*,const UniverseRosterPlan&,uint32_t brand);
void UniverseRosterEnrollCrownedChampion(PPCContext&,uint8_t*,uint32_t id,uint32_t title);
bool UniverseDivisionTitleAllows(PPCContext&,uint8_t*,const UniverseRosterPlan&,uint32_t brand,uint32_t id,uint32_t title);
RosterDivision UniverseDivisionFor(const RosterDivisions&,const StoryPerson&,const std::array<uint32_t,2>& champions);
std::vector<uint32_t> UniverseRosterDivision(PPCContext&,uint8_t*,uint32_t,const UniverseRosterPlan&,const std::vector<StoryPerson>&);
std::vector<uint32_t> UniverseRosterContenders(PPCContext&,uint8_t*,uint32_t title,
                                               uint32_t brand,const UniverseRosterPlan&,
                                               const std::vector<StoryPerson>&);
}
