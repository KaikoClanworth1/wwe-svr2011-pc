#pragma once

#include "universe_tournament_model.h"
#include "universe_ppv_model.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>

namespace svr2011 {

struct TournamentPpvEdit {
 UniversePpvSetting applied;
 std::optional<UniversePpvSetting> original;
 std::optional<UniversePpvSetting> continuation;
 bool operator==(const TournamentPpvEdit&)const=default;
};

inline std::array<uint32_t,8> TournamentWeekendDates(uint32_t month_start){
 std::array<uint32_t,8> dates{};
 for(uint32_t i=0;i<dates.size();++i)dates[i]=month_start+7*(i/2)+5+i%2;
 return dates;
}

// Keep the original exact entry and, for a one-off, bridge any inherited
// configuration back into the next year after the new entry expires.
inline std::optional<TournamentPpvEdit> PlanTournamentPpv(
    const std::vector<UniversePpvSetting>& settings,uint32_t date,uint32_t hosts,bool annual,bool replace,
    uint32_t limit=kUniversePpvMax){
 if(date%7<5 || PpvProtectedDate(date))return std::nullopt;
 const auto existing=PpvAt(settings,date);
 if((existing && existing->template_month==kMinorShowTemplate) || replace!=bool(existing || date%28==27) || (!replace && date%28!=26))
  return std::nullopt;
 TournamentPpvEdit edit;
 const auto exact=std::ranges::find(settings,date,&UniversePpvSetting::day);
 if(exact!=settings.end())edit.original=*exact;
 edit.applied={date,kPpvDefaultTemplate,std::min(limit,existing?existing->matches:6u),hosts};
 if(!annual && date+336<100000){
  edit.applied.stop_day=date+336;
  if(existing && existing->stop_day>date+336 &&
      std::ranges::find(settings,date+336,&UniversePpvSetting::day)==settings.end()){
   edit.continuation=*existing;
   edit.continuation->day=date+336;
  }
 }
 if(!PpvSettingValid(edit.applied) || (edit.continuation && !PpvSettingValid(*edit.continuation)))
  return std::nullopt;
 return edit;
}

inline bool TournamentPpvOverlap(const TournamentPpvEdit& edit,uint32_t day,bool annual){
 return edit.applied.day%336==day%336 &&
        day<edit.applied.stop_day && (annual || day>=edit.applied.day ||
                                       day+336>edit.applied.day);
}

inline void ApplyTournamentPpv(std::vector<UniversePpvSetting>& settings,const TournamentPpvEdit& edit){
 std::erase_if(settings,[&](const auto& event){return event.day==edit.applied.day;});
 settings.push_back(edit.applied);
 if(edit.continuation)settings.push_back(*edit.continuation);
 std::ranges::sort(settings,{},&UniversePpvSetting::day);
}

inline bool RestoreTournamentPpv(std::vector<UniversePpvSetting>& settings,const TournamentPpvEdit& edit){
 if(std::ranges::find(settings,edit.applied)==settings.end() ||
    (edit.continuation && std::ranges::find(settings,*edit.continuation)==settings.end()))return false;
 std::erase(settings,edit.applied);
 if(edit.continuation)std::erase(settings,*edit.continuation);
 if(edit.original)settings.push_back(*edit.original);
 std::ranges::sort(settings,{},&UniversePpvSetting::day);
 return true;
}
struct TournamentArchive {
 std::vector<TournamentBracket> tournaments;
 TournamentKings kings;
 std::map<uint32_t,TournamentPpvEdit> ppvs;
};

inline void WriteTournamentArchive(std::ostream& out,uint64_t hash,uint32_t day,const TournamentArchive& archive){
 const auto* king=archive.kings.CurrentKing(day);
 out<<"SVRTOURN3 "<<hash<<' '<<day<<' '<<(king?king->id:UINT32_MAX)<<' '
    <<archive.tournaments.size()<<' '<<archive.kings.history.size()<<'\n';
 for(const auto& bracket:archive.tournaments){
  const auto& r=bracket.rules;
  out<<std::quoted(bracket.name)<<' '<<bracket.cancelled<<' '<<unsigned(r.type)<<' '<<unsigned(r.division)
     <<' '<<unsigned(r.scope)<<' '<<unsigned(r.schedule)<<' '<<r.title.value_or(255)
     <<' '<<r.size<<' '<<r.brands<<' '<<r.shared_semis<<' '<<r.locked<<' '<<r.annual_month.value_or(255)<<' '<<r.cross_brand_first;
  for(auto quota:r.quotas)out<<' '<<quota;
  for(const auto& round:r.rounds)out<<' '<<round.show.value_or(UINT32_MAX)<<' '<<unsigned(round.stipulation);
  out<<'\n';
  for(const auto& entry:bracket.seeds)
   out<<entry.id<<' '<<entry.brand<<' '<<entry.registered_team<<' '
      <<(entry.members?(*entry.members)[0]:UINT32_MAX)<<' '<<(entry.members?(*entry.members)[1]:UINT32_MAX)<<'\n';
  for(const auto& match:bracket.matches)
   out<<unsigned(match.state)<<' '<<match.entrants[0].value_or(UINT32_MAX)<<' '
      <<match.entrants[1].value_or(UINT32_MAX)<<' '<<match.winner.value_or(UINT32_MAX)<<' '
      <<(match.date?match.date->day:UINT32_MAX)<<' '<<(match.date?match.date->show:0)<<' '<<match.host_brand.value_or(255)<<'\n';
 }
 for(const auto& entry:archive.kings.history)
  out<<entry.id<<' '<<entry.year<<' '<<entry.brand<<' '<<entry.crowned<<' '<<entry.expires<<'\n';
 out<<archive.ppvs.size()<<'\n';
 const auto event=[&](const UniversePpvSetting& v){
  out<<v.day<<' '<<v.template_month<<' '<<v.matches<<' '<<v.hosts<<' '<<v.stop_day<<'\n';
 };
 for(const auto& [date,e]:archive.ppvs){
  event(e.applied);
  out<<bool(e.original)<<' '<<bool(e.continuation)<<'\n';
  if(e.original)event(*e.original);
  if(e.continuation)event(*e.continuation);
 }
}

enum class TournamentLoadStatus { Loaded, HashMismatch, Invalid };

inline TournamentLoadStatus ReadTournamentArchive(std::istream& in,uint64_t expected,TournamentArchive& archive){
 constexpr auto invalid=TournamentLoadStatus::Invalid;
 std::string magic;
 uint64_t hash=0;
 uint32_t day=0,king=0,count=0,kings=0;
 if(!(in>>magic>>hash>>day>>king>>count>>kings) || (magic!="SVRTOURN1" && magic!="SVRTOURN2" && magic!="SVRTOURN3") || !hash ||
    day>=100000 || count>512 || kings>512)return invalid;
 if(hash!=expected)return TournamentLoadStatus::HashMismatch;
 TournamentArchive parsed;
 std::vector<TournamentRules> active;
 for(uint32_t i=0;i<count;++i){
  TournamentRules r;
  std::string name;
  uint32_t cancelled,type,division,scope,schedule,title,semis,locked,month;
  if(!(in>>std::quoted(name)>>cancelled>>type>>division>>scope>>schedule>>title>>r.size>>r.brands>>semis>>locked>>month) ||
     name.size()>80 || cancelled>1 || type>4 || division>2 || scope>2 || schedule>1 || semis>1 || locked>1)return invalid;
  r.type=TournamentType(type);r.division=TournamentDivision(division);r.scope=TournamentScope(scope);
  r.schedule=TournamentTemplate(schedule);r.shared_semis=semis!=0;r.locked=locked!=0;
  if(title!=255)r.title=title;
  if(month!=255)r.annual_month=month;
  if(magic=="SVRTOURN3"){
   uint32_t cross;
   if(!(in>>cross) || cross>1)return invalid;
   r.cross_brand_first=cross!=0;
  }
  for(auto& quota:r.quotas)if(!(in>>quota))return invalid;
  for(auto& round:r.rounds){
   uint32_t show,rule;
   if(!(in>>show>>rule) || rule>255)return invalid;
   if(show!=UINT32_MAX)round.show=show;
   round.stipulation=uint8_t(rule);
  }
  if(!TournamentValidRules(r,true))return invalid;
  std::vector<TournamentEntrant> seeds(r.size);
  for(auto& entry:seeds){
   uint32_t team,a,b;
   if(!(in>>entry.id>>entry.brand>>team>>a>>b) || team>1 || ((a==UINT32_MAX)!=(b==UINT32_MAX)))return invalid;
   entry.division=r.division;entry.registered_team=team!=0;
   if(a!=UINT32_MAX)entry.members=std::array{a,b};
  }
  auto bracket=CreateTournamentBracket(r,seeds,true);
  if(!bracket)return invalid;
  bracket->name=std::move(name);bracket->cancelled=cancelled!=0;
  std::set<uint32_t> opening;
  const auto seed_valid=[&](uint32_t seed){return seed==UINT32_MAX || seed<r.size;};
  for(auto& node:bracket->matches){
   uint32_t state,a,b,winner,date,show;
   if(!(in>>state>>a>>b>>winner>>date>>show) || state>2 ||
      !seed_valid(a) || !seed_valid(b) || !seed_valid(winner) ||
      (date!=UINT32_MAX && (date>=100000 || !show)))return invalid;
   if(node.round==0){
    if(a>=r.size || b>=r.size || !opening.insert(a).second || !opening.insert(b).second)return invalid;
    if(r.scope==TournamentScope::BrandVsBrand &&
       (seeds[a].brand!=seeds[*node.entrants[0]].brand || seeds[b].brand!=seeds[*node.entrants[1]].brand))
     return invalid;
   }else if(a!=bracket->matches[*node.sources[0]].winner.value_or(UINT32_MAX) ||
            b!=bracket->matches[*node.sources[1]].winner.value_or(UINT32_MAX))return invalid;
   node.state=TournamentMatchState(state);
   node.entrants={a==UINT32_MAX?std::nullopt:std::optional(a),b==UINT32_MAX?std::nullopt:std::optional(b)};
   if(date!=UINT32_MAX)node.date=TournamentDate{date,show};
   if(magic=="SVRTOURN3"){
    uint32_t host;
    if(!(in>>host) || (host!=255 && (host>=3 || !node.date || show!=(1u<<host) ||
       !(r.brands&(1u<<host)))))return invalid;
    if(host!=255)node.host_brand=host;
   }else if(node.date && r.type==TournamentType::KingOfTheRing && (show==1 || show==2 || show==4))
     node.host_brand=std::countr_zero(show);
   if(state!=0 && (!node.date || !node.entrants[0] || !node.entrants[1]))return invalid;
   if(state==2){
    if(winner>=r.size || (winner!=a && winner!=b))return invalid;
    node.winner=winner;
   }else if(winner!=UINT32_MAX || (cancelled && (state!=0 || (node.date && node.placement!=TournamentPlacement::MainEvent))))return invalid;
  }
  if(cancelled && TournamentComplete(*bracket))return invalid;
  if(!cancelled && !TournamentComplete(*bracket)){
   if(!TournamentCanAdd(active,r))return invalid;
   active.push_back(r);
  }
  parsed.tournaments.push_back(std::move(*bracket));
 }
 for(uint32_t i=0;i<kings;++i){
  TournamentKing entry;
  if(!(in>>entry.id>>entry.year>>entry.brand>>entry.crowned>>entry.expires) ||
     entry.crowned>=100000 || entry.brand>=3 || entry.year!=entry.crowned/336+1 ||
     entry.expires!=entry.crowned+364 ||
     (!parsed.kings.history.empty() && parsed.kings.history.back().crowned>=entry.crowned))return invalid;
  parsed.kings.history.push_back(entry);
 }

 if(magic!="SVRTOURN1"){
  uint32_t count;
  if(!(in>>count) || count>parsed.tournaments.size())return invalid;
  const auto event=[&](UniversePpvSetting& v){
   return bool(in>>v.day>>v.template_month>>v.matches>>v.hosts>>v.stop_day) && PpvSettingValid(v);
  };
  for(uint32_t i=0;i<count;++i){
   TournamentPpvEdit edit;
   uint32_t prior,next;
   if(!event(edit.applied) || !(in>>prior>>next) || prior>1 || next>1)return invalid;
   const auto date=edit.applied.day;
   if(edit.applied.template_month!=kPpvDefaultTemplate || PpvProtectedDate(date) ||
      !std::ranges::any_of(parsed.tournaments,[&](const auto& bracket){
       return bracket.matches.back().date==TournamentDate{date,5} &&
              bracket.rules.brands==edit.applied.hosts;
      }))return invalid;
   if(prior && (!event(edit.original.emplace()) || edit.original->day!=date))return invalid;
   if(next && (!event(edit.continuation.emplace()) || edit.continuation->day!=date+336))return invalid;
   if(!parsed.ppvs.emplace(date,edit).second)return invalid;
  }
 }
 const auto* current=parsed.kings.CurrentKing(day);
 if(king!=(current?current->id:UINT32_MAX))return invalid;
 in>>std::ws;
 if(!in.eof())return invalid;
 archive=std::move(parsed);
 return TournamentLoadStatus::Loaded;
}

inline bool SaveTournamentArchive(const std::filesystem::path& file,uint64_t hash,uint32_t day,
                                  const TournamentArchive& archive){
 if(!hash || day>=100000)return false;
 std::error_code error;
 std::filesystem::create_directories(file.parent_path(),error);
 if(error)return false;
 auto temporary=file;temporary+=".tmp";
 std::ofstream out(temporary,std::ios::trunc);
 WriteTournamentArchive(out,hash,day,archive);
 out.close();
 if(!out)return false;
 std::filesystem::rename(temporary,file,error);
 return !error;
}

bool CommitTournamentCreation(uint8_t*,uint32_t today,TournamentBracket,bool replace,uint32_t match_limit,std::string&);
bool CommitTournamentCancellation(uint8_t*,uint32_t today,size_t index,std::string&);
bool CommitTournamentUpdate(uint8_t*,uint32_t today,size_t index,TournamentBracket,bool replace,uint32_t match_limit,std::string&);
bool UniverseTournamentParticipantElsewhere(uint32_t id,std::optional<size_t> except);
std::string UniverseTournamentEventName(uint32_t day);
std::map<uint32_t,TournamentPpvEdit> UniverseTournamentPpvEdits();

void InstallUniverseTournaments(const std::filesystem::path& saves);
void UniverseTournamentsReset(bool loaded=false);
void UniverseTournamentsLoaded(uint32_t day);
void UniverseTournamentsAfterSave(uint32_t day);
bool UniverseTournamentsReady();
bool UniverseTournamentCanManage(size_t index);
bool UniverseTournamentDemoEnabled();
bool UniverseTournamentHasDemo();
void UniverseTournamentSetDemo(TournamentBracket bracket);
TournamentArchive UniverseTournamentsSnapshot();
bool IsTournamentParticipant(uint32_t id);
struct TournamentScheduledBout {
 std::array<uint32_t,2> people;
 std::string label;
 TournamentPlacement placement;
};
std::vector<TournamentScheduledBout> UniverseTournamentBouts(uint32_t day,uint32_t show,bool include_played=false);
bool UniverseTournamentAwaitingFinal(uint32_t day);
bool UniverseTournamentRecordResult(uint32_t day,uint32_t show,std::array<uint32_t,2> people,uint32_t winner);
bool IsTournamentGuest(uint32_t id,uint32_t day,uint32_t show);
bool IsKingOfTheRing(uint32_t id,uint32_t day);

}
