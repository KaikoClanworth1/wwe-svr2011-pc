#include "universe_tournaments.h"

namespace svr2011 {
bool CommitTournamentCreation(uint8_t*,uint32_t,TournamentBracket,bool,uint32_t,std::string&){return false;}
bool CommitTournamentUpdate(uint8_t*,uint32_t,size_t,TournamentBracket,bool,uint32_t,std::string&){return false;}
bool CommitTournamentCancellation(uint8_t*,uint32_t,size_t,std::string&){return false;}
bool UniverseTournamentParticipantElsewhere(uint32_t,std::optional<size_t>){return false;}
std::string UniverseTournamentEventName(uint32_t){return {};}
std::map<uint32_t,TournamentPpvEdit> UniverseTournamentPpvEdits(){return {};}
void InstallUniverseTournaments(const std::filesystem::path&){}
void UniverseTournamentsReset(bool){}
void UniverseTournamentsLoaded(uint32_t){}
void UniverseTournamentsAfterSave(uint32_t){}
bool UniverseTournamentsReady(){return false;}
bool UniverseTournamentCanManage(size_t){return false;}
bool UniverseTournamentDemoEnabled(){return false;}
bool UniverseTournamentHasDemo(){return false;}
void UniverseTournamentSetDemo(TournamentBracket){}
TournamentArchive UniverseTournamentsSnapshot(){return {};}
bool IsTournamentParticipant(uint32_t){return false;}
std::vector<TournamentScheduledBout> UniverseTournamentBouts(uint32_t,uint32_t,bool){return {};}
bool UniverseTournamentAwaitingFinal(uint32_t){return false;}
bool UniverseTournamentRecordResult(uint32_t,uint32_t,std::array<uint32_t,2>,uint32_t){return false;}
bool IsTournamentGuest(uint32_t,uint32_t,uint32_t){return false;}
bool IsKingOfTheRing(uint32_t,uint32_t){return false;}
}
