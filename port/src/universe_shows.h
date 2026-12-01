#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <span>
#include <vector>
struct PPCContext;
namespace rex::memory { class Memory; }
namespace svr2011 {
struct UniverseCardEditSnapshot {
 uint32_t day=100000,show=0,count=0;
 std::array<uint8_t,12*88> records{};
};
bool UniverseReadEditableCard(PPCContext&,uint8_t*,UniverseCardEditSnapshot&,std::string&);
bool UniverseSaveCardOrder(PPCContext&,uint8_t*,const UniverseCardEditSnapshot&,
                           std::span<const uint8_t>,uint32_t screen,std::string&);
bool UniverseBeginCardParticipantEdit(PPCContext&,uint8_t*,uint32_t slot,bool full=false);
void UniverseCancelCardParticipantEdit();
bool UniverseHasPendingPreviewStakes();
bool UniverseSavePendingPreviewStakes(PPCContext&,uint8_t*,uint32_t slot);
void UniverseDiscardPendingPreviewStakes();
bool UniverseSaveCustomCardPreview(PPCContext&,uint8_t*,uint32_t slot);
std::string UniverseCardParticipantNotice();
uint32_t UniverseRankPositionFactor(PPCContext&,uint8_t*,uint32_t slot,std::array<uint16_t,6>& winners);
std::string UniverseCardMatchType(PPCContext&,uint8_t*,uint8_t rule);
std::string UniverseCardStakesLabel(PPCContext&,uint8_t*,uint32_t day,uint32_t show,uint32_t slot);
void InstallUniverseShows(rex::memory::Memory*, const std::filesystem::path&);
void UniverseShowsLoaded(uint8_t*);
void UniverseShowsReset();
bool UniverseRemoveWeeklyShow(PPCContext&,uint8_t*,uint32_t show,std::string& error);
void UniverseShowsTick(uint8_t*);
void UniverseShowsBeforeSave(uint8_t*);
void UniverseCommitVacantTitleMatch(PPCContext&, uint8_t*);
std::string UniverseTournamentCardLabel(uint32_t day,uint32_t show,const uint8_t* record);
bool UniverseSerializeProtectedCard(uint8_t*,uint32_t object,uint32_t record,uint32_t index);
void UniverseResultWritten(uint8_t*,uint32_t show,uint32_t week,uint32_t slot,bool success,uint32_t second_title=255);
bool UniverseResetMode(PPCContext&,uint8_t*,std::string&);
bool UniverseTitleCardsCheck(uint8_t*,uint32_t brands,uint32_t& prepared,std::string& error);
struct TournamentBracket;
void UniverseCancelTournamentCards(PPCContext&,uint8_t*,const TournamentBracket&);
bool UniverseTournamentSetCardRule(PPCContext&,uint8_t*,uint32_t slot,uint8_t rule);
void UniverseTitleCardsRebook(PPCContext&,uint8_t*,uint32_t brands);
void UniverseRankingCardsRebook(PPCContext&,uint8_t*,uint32_t title);
uint32_t UniverseWeeklyShowOn(uint32_t day);
bool UniverseWeeklyTitleBooked(uint8_t*,uint32_t title,uint32_t from,uint32_t before);
uint32_t UniverseRecentAppearances(uint8_t*,uint32_t id);
std::array<uint32_t,512> UniverseWeeklyOpponents(uint8_t*,uint32_t brand,uint32_t day,
                                               std::array<uint32_t,2> contender);
std::string UniverseWeeklyBookingNotice(uint32_t day,uint32_t show);
uint32_t UniverseShowString(uint32_t,uint32_t caller=0);
uint32_t UniverseShowArenaForComparison(uint32_t, uint32_t);
void UniverseShowDecoded(uint8_t*, uint32_t);
}
