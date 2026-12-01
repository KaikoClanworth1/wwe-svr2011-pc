#pragma once

#include "universe_titles_model.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <set>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <tuple>
#include <vector>

namespace svr2011 {

enum class TournamentType { VacantChampionship, Contender, ChampionshipFinal, KingOfTheRing, PrestigeCup };
enum class TournamentDivision { Men, Women, TagTeam };
enum class TournamentScope { SingleBrand, BrandVsBrand, Mixed };
enum class TournamentTemplate { Standard, Express };
enum class TournamentMatchState { Tbd, Booked, Played };
enum class TournamentManageAction { RescheduleMatch, DeclareWinner, EditRoundRules, CancelTournament };
enum class TournamentPlacement { Card, SemiMain, MainEvent };

struct TournamentEntrant {
 uint32_t id=0,brand=0;
 TournamentDivision division=TournamentDivision::Men;
 bool eligible=true,registered_team=false;
 std::optional<std::array<uint32_t,2>> members;
};

struct TournamentRound {
 std::optional<uint32_t> show;
 uint8_t stipulation=0;
};

struct TournamentRules {
 TournamentType type=TournamentType::PrestigeCup;
 TournamentDivision division=TournamentDivision::Men;
 TournamentScope scope=TournamentScope::SingleBrand;
 TournamentTemplate schedule=TournamentTemplate::Standard;
 std::optional<uint32_t> title;
 uint32_t size=8,brands=1;
 std::array<uint32_t,3> quotas{};
 std::array<TournamentRound,4> rounds{};
 bool shared_semis=false,locked=true,cross_brand_first=true;
 std::optional<uint32_t> annual_month;
};

struct TournamentDate {
 uint32_t day=0,show=0;
 bool operator==(const TournamentDate&) const=default;
};

struct TournamentShow {
 TournamentDate date;
 uint32_t brands=0,free_slots=0,tournament_matches=0;
 bool ppv=false;
 std::vector<uint32_t> unavailable;
};

struct TournamentMatch {
 uint32_t round=0,index=0;
 TournamentPlacement placement=TournamentPlacement::Card;
 TournamentMatchState state=TournamentMatchState::Tbd;
 std::array<std::optional<uint32_t>,2> sources{},entrants{};
 std::optional<uint32_t> winner;
 std::optional<TournamentDate> date;
 std::optional<uint32_t> host_brand;
};

struct TournamentBracket {
 TournamentRules rules;
 std::vector<TournamentEntrant> seeds;
 std::vector<TournamentMatch> matches;
 std::string name;
 bool cancelled=false;
 std::string notice;
};

inline bool TournamentHasTitle(TournamentType type){
 return type==TournamentType::VacantChampionship || type==TournamentType::Contender ||
        type==TournamentType::ChampionshipFinal;
}

inline bool TournamentCanAdd(std::span<const TournamentRules> active,const TournamentRules& rules){
 return active.size()<3 && (!rules.title || std::none_of(active.begin(),active.end(),[&](const auto& entry){
  return entry.title==rules.title;
 }));
}

inline bool TournamentValidEntrant(const TournamentRules& rules,const TournamentEntrant& entry){
 return entry.eligible && entry.division==rules.division && entry.brand<3 && (rules.brands&(1u<<entry.brand)) &&
        (rules.division==TournamentDivision::TagTeam?
          entry.registered_team && entry.members && (*entry.members)[0]!=(*entry.members)[1]:
          !entry.members);
}

inline bool TournamentValidRules(const TournamentRules& rules,bool legacy=false){
 if(rules.size!=4 && rules.size!=8 && rules.size!=16)return false;
 if(!rules.brands || (rules.brands&~7u) || rules.title.has_value()!=TournamentHasTitle(rules.type) ||
    (rules.title && *rules.title>=14))return false;
 if(rules.title && (UniverseTitleTag(*rules.title)!=(rules.division==TournamentDivision::TagTeam) ||
                   UniverseTitleWomen(*rules.title)!=(rules.division==TournamentDivision::Women)))return false;
 if(rules.annual_month && (rules.type!=TournamentType::KingOfTheRing || *rules.annual_month>=12))return false;
 const auto brands=std::popcount(rules.brands);
 if(rules.scope==TournamentScope::SingleBrand && brands!=1)return false;
 if(rules.scope==TournamentScope::BrandVsBrand && brands!=2)return false;
 if(rules.scope==TournamentScope::Mixed){
  uint32_t total=0;
  if(brands<2)return false;
  for(uint32_t brand=0;brand<3;++brand){
   const auto quota=rules.quotas[brand];
   if(quota>rules.size || (bool(quota)!=bool(rules.brands&(1u<<brand))) ||
      (rules.type==TournamentType::KingOfTheRing && quota==1))return false;
   total+=quota;
  }
  if(total!=rules.size)return false;
 }
 return rules.type!=TournamentType::KingOfTheRing ||
        ((rules.size==8 || rules.size==16) && (legacy || rules.scope!=TournamentScope::SingleBrand) && rules.division!=TournamentDivision::TagTeam);
}

inline std::vector<uint32_t> TournamentSeedOrder(uint32_t size){
 if(size!=2 && size!=4 && size!=8 && size!=16)return {};
 std::vector<uint32_t> order{0,1};
 for(uint32_t round_size=4;round_size<=size;round_size*=2){
  std::vector<uint32_t> next;
  for(auto seed:order){next.push_back(seed);next.push_back(round_size-1-seed);}
  order=std::move(next);
 }
 return order;
}

inline std::optional<TournamentBracket> CreateTournamentBracket(const TournamentRules& rules,
                                                                std::span<const TournamentEntrant> ranked,bool legacy=false){
 if(!TournamentValidRules(rules,legacy) || ranked.size()!=rules.size)return std::nullopt;
 std::array<std::vector<uint32_t>,3> by_brand;
 std::set<uint32_t> ids,members;
 for(uint32_t i=0;i<ranked.size();++i){
  const auto& entrant=ranked[i];
  if(!TournamentValidEntrant(rules,entrant) || !ids.insert(entrant.id).second)return std::nullopt;
  if(entrant.members)
   for(auto id:*entrant.members)if(!members.insert(id).second)return std::nullopt;
  by_brand[entrant.brand].push_back(i);
 }
 std::vector<uint32_t> order;
 if(rules.scope==TournamentScope::BrandVsBrand){
  for(uint32_t brand=0;brand<3;++brand){
   if(!(rules.brands&(1u<<brand)))continue;
   if(by_brand[brand].size()!=rules.size/2)return std::nullopt;
   for(auto seed:TournamentSeedOrder(rules.size/2))order.push_back(by_brand[brand][seed]);
  }
 }else{
  if(rules.scope==TournamentScope::Mixed)
   for(uint32_t brand=0;brand<3;++brand)if(by_brand[brand].size()!=rules.quotas[brand])return std::nullopt;
  order=TournamentSeedOrder(rules.size);
  if(rules.scope==TournamentScope::Mixed && rules.cross_brand_first && rules.type==TournamentType::KingOfTheRing){
   // Keep seed order on the first side and swap opponents only when the
   // total of interbrand pairs improves. A same-brand pair always has a
   // compatible swap unless that brand already occupies a strict majority.
   for(uint32_t i=0;i<order.size();i+=2){
    const auto brand=ranked[order[i]].brand;
    if(brand!=ranked[order[i+1]].brand)continue;
    for(uint32_t j=0;j<order.size();j+=2){
     if(ranked[order[j]].brand==brand || ranked[order[j+1]].brand==brand)continue;
     std::swap(order[i+1],order[j+1]);break;
    }
   }
  }
  if(rules.type==TournamentType::KingOfTheRing && rules.scope==TournamentScope::Mixed && rules.size==16){
   std::array<std::vector<uint32_t>,2> weeks;
   std::array<uint32_t,3> same_brand{};
   std::vector<uint32_t> flexible;
   for(uint32_t i=0;i<order.size();i+=2){
    const auto brand=ranked[order[i]].brand;
    if(brand!=ranked[order[i+1]].brand){flexible.push_back(i);continue;}
    weeks[same_brand[brand]++%2].push_back(i);
   }
   if(weeks[0].size()<=4 && weeks[1].size()<=4){
    for(auto i:flexible)weeks[weeks[0].size()<4?0:1].push_back(i);
    std::vector<uint32_t> distributed;
    for(auto& week:weeks){
     std::ranges::sort(week);
     for(auto i:week){distributed.push_back(order[i]);distributed.push_back(order[i+1]);}
    }
    order=std::move(distributed);
   }
  }
 }
 TournamentBracket bracket{rules,{ranked.begin(),ranked.end()}, {}, {}, false, {}};
 const auto rounds=uint32_t(std::countr_zero(rules.size));
 for(uint32_t round=0,count=rules.size/2,previous=0;count;++round,count/=2){
  const auto start=uint32_t(bracket.matches.size());
  for(uint32_t index=0;index<count;++index){
   TournamentMatch match;
   match.round=round;match.index=index;
   if(round==0)match.entrants={order[index*2],order[index*2+1]};
   else match.sources={previous+index*2,previous+index*2+1};
   if(round+1==rounds)match.placement=TournamentPlacement::MainEvent;
   else if(round+2==rounds)match.placement=TournamentPlacement::SemiMain;
   bracket.matches.push_back(match);
  }
  previous=start;
 }
 return bracket;
}

inline bool SwapTournamentSeedPositions(TournamentBracket& bracket,uint32_t first,uint32_t second){
 const auto size=bracket.rules.size;
 if(first>=size || second>=size || bracket.matches.size()!=size-1 ||
    std::any_of(bracket.matches.begin(),bracket.matches.end(),[](const auto& match){
     return match.state!=TournamentMatchState::Tbd || match.date;
    }))return false;
 auto& a=bracket.matches[first/2].entrants[first%2];
 auto& b=bracket.matches[second/2].entrants[second%2];
 if(!a || !b || (bracket.rules.scope==TournamentScope::BrandVsBrand &&
                bracket.seeds[*a].brand!=bracket.seeds[*b].brand))return false;
 std::swap(a,b);
 return true;
}

inline bool TournamentMatchFinished(const TournamentMatch& match){
 return match.state==TournamentMatchState::Played;
}

inline bool TournamentComplete(const TournamentBracket& bracket){
 return !bracket.matches.empty() && TournamentMatchFinished(bracket.matches.back());
}

inline bool ParticipantLocked(const TournamentBracket& bracket,uint32_t id){
 if(bracket.cancelled || TournamentComplete(bracket))return false;
 for(const auto& match:bracket.matches){
  if(TournamentMatchFinished(match))continue;
  for(const auto seed:match.entrants){
   if(!seed)continue;
   const auto& entry=bracket.seeds[*seed];
   if(entry.members?std::ranges::find(*entry.members,id)!=entry.members->end():entry.id==id)return true;
  }
 }
 return false;
}

inline bool TournamentStarted(const TournamentBracket& bracket){
 return std::ranges::any_of(bracket.matches,TournamentMatchFinished);
}

inline bool TournamentConfigurationLocked(const TournamentBracket& bracket,uint32_t today){
 return !TournamentComplete(bracket) && (TournamentStarted(bracket) ||
     std::ranges::any_of(bracket.matches,[&](const auto& match){
      return match.date && match.date->day<=today;
     }));
}

inline bool TournamentSeedPlayed(const TournamentBracket& bracket,uint32_t seed){
 return std::ranges::any_of(bracket.matches,[&](const auto& match){
  return TournamentMatchFinished(match) && std::ranges::find(match.entrants,seed)!=match.entrants.end();
 });
}

inline bool ReplaceTournamentSeed(TournamentBracket& bracket,uint32_t position,const TournamentEntrant& entrant){
 if(position>=bracket.rules.size || !TournamentValidEntrant(bracket.rules,entrant))return false;
 const auto seed=bracket.matches[position/2].entrants[position%2];
 if(!seed || TournamentSeedPlayed(bracket,*seed) ||
    (bracket.rules.scope!=TournamentScope::SingleBrand && bracket.seeds[*seed].brand!=entrant.brand) ||
    std::ranges::any_of(bracket.seeds,[&](const auto& e){return e.id==entrant.id;}))return false;
 bracket.seeds[*seed]=entrant;
 return true;
}

inline std::string TournamentMatchLabel(const TournamentBracket& bracket,const TournamentMatch& match,
                                        std::string_view brand_name={}){
 const auto& rules=bracket.rules;
 std::string label=rules.division==TournamentDivision::Women?"QUEEN OF THE RING - ":"KING OF THE RING - ";
 const auto remaining=rules.size>>match.round;
 if(remaining==2)return label+"FINAL";
 if(remaining==4 && rules.scope==TournamentScope::BrandVsBrand && !brand_name.empty())
  return label+std::string(brand_name)+" FINAL";
 if(rules.scope==TournamentScope::BrandVsBrand && rules.size==8 && remaining==8)
  return label+(brand_name.empty()?std::string{}:std::string(brand_name)+" ")+"SEMIFINAL "+std::to_string(match.index%2+1);
 label+=remaining==4?"SEMIFINAL ":remaining==8?"QUARTERFINAL ":"ROUND OF 16 #";
 return label+std::to_string(match.index+1);
}

inline bool TournamentGuest(const TournamentBracket& bracket,uint32_t id,uint32_t day,uint32_t show){
 if(bracket.cancelled || bracket.rules.scope!=TournamentScope::Mixed || show==5)return false;
 for(const auto& match:bracket.matches){
  if(match.date!=TournamentDate{day,show} || !match.host_brand ||
     TournamentMatchFinished(match) || !match.entrants[0] || !match.entrants[1])continue;
  for(const auto seed:match.entrants)
   if(bracket.seeds[*seed].id==id && bracket.seeds[*seed].brand!=*match.host_brand)return true;
 }
 return false;
}

inline bool TournamentHasEdition(std::span<const TournamentBracket> brackets){
 return std::ranges::any_of(brackets,[](const auto& bracket){
  return bracket.rules.type==TournamentType::KingOfTheRing && !bracket.cancelled &&
        (!TournamentComplete(bracket) || bracket.rules.annual_month);
 });
}

inline bool CancelTournament(TournamentBracket& bracket){
 if(bracket.cancelled || TournamentComplete(bracket))return false;
 bracket.cancelled=true;
 bracket.notice.clear();
 for(auto& match:bracket.matches)if(!TournamentMatchFinished(match)){
  match.date.reset();match.host_brand.reset();
  match.state=TournamentMatchState::Tbd;
 }
 return true;
}

struct TournamentKing {
 uint32_t id=0,year=0,brand=0,crowned=0,expires=0;
};

struct TournamentKings {
 std::vector<TournamentKing> history;

 const TournamentKing* CurrentKing(uint32_t day) const {
  for(auto entry=history.rbegin();entry!=history.rend();++entry)
   if(entry->crowned<=day)return day<entry->expires?&*entry:nullptr;
  return nullptr;
 }

 bool IsKingOfTheRing(uint32_t id,uint32_t day) const {
  const auto* king=CurrentKing(day);
  return king && king->id==id;
 }
};

inline uint32_t TournamentSettingsFirst(int focused){return focused>=3?1u:0u;}

enum class AnnualTournamentPlacement { ReplacePpv, AddPpv };

inline std::optional<uint32_t> AnnualTournamentDate(uint32_t today,uint32_t month,
    AnnualTournamentPlacement placement,std::optional<uint32_t> replaced_day,
    std::span<const uint32_t> occupied){
 if(today>=100000 || month>=12)return std::nullopt;
 auto first=today/336*336+month*28;
 if(first+27<=today)first+=336;
 if(first+27>=100000)return std::nullopt;
 if(placement==AnnualTournamentPlacement::ReplacePpv){
  if(!replaced_day || (*replaced_day/28)%12!=month)return std::nullopt;
  const auto date=first+*replaced_day%28;
  return date>today?std::optional(date):std::nullopt;
 }
 // The native calendar already has a Sunday PPV. Add a separate show on
 // Saturday only when the calendar reports that date is available.
 const auto saturday=first+26;
 return std::ranges::find(occupied,saturday)==occupied.end()?std::optional(saturday):std::nullopt;
}

inline std::optional<TournamentBracket> CreateAnnualKingOfTheRing(const TournamentRules& rules,
    std::span<const TournamentEntrant> ranking,const TournamentKings& kings,uint32_t ppv_day){
 if(!TournamentValidRules(rules) || !rules.annual_month || (ppv_day/28)%12!=*rules.annual_month)
  return std::nullopt;
 std::array<uint32_t,3> quotas=rules.quotas;
 if(rules.scope!=TournamentScope::Mixed)
  for(uint32_t brand=0;brand<3;++brand)
   quotas[brand]=(rules.brands&(1u<<brand))?rules.size/std::popcount(rules.brands):0;
 std::vector<TournamentEntrant> seeds;
 const auto add=[&](const TournamentEntrant& entry){
  if(TournamentValidEntrant(rules,entry) && quotas[entry.brand] &&
     std::none_of(seeds.begin(),seeds.end(),[&](const auto& seed){return seed.id==entry.id;})){
   seeds.push_back(entry);
   --quotas[entry.brand];
  }
 };
 if(!kings.history.empty()){
  const auto& king=kings.history.back();
  if(king.year>=ppv_day/336+1)return std::nullopt;
  for(const auto& entry:ranking)
   if(entry.id==king.id && entry.brand==king.brand){add(entry);break;}
 }
 for(const auto& entry:ranking)add(entry);
 auto bracket=CreateTournamentBracket(rules,seeds);
 if(bracket)bracket->name="KING OF THE RING";
 return bracket;
}

inline bool RecordTournamentResult(TournamentBracket& bracket,uint32_t node,
                                   std::optional<uint32_t> winner_id,TournamentKings& kings){
 if(bracket.cancelled || node>=bracket.matches.size())return false;
 auto& match=bracket.matches[node];
 if(match.state!=TournamentMatchState::Booked || !match.date || !match.entrants[0] || !match.entrants[1])
  return false;
 if(!winner_id){
  bracket.notice="Universe tournament: result ignored because there is no winner";
  return false;
 }
 for(const auto entrant:match.entrants){
  const auto& winner=bracket.seeds[*entrant];
  if(winner.id!=*winner_id)continue;
  const auto date=*match.date;
  if(bracket.rules.type==TournamentType::KingOfTheRing && node+1==bracket.matches.size()){
   if(!kings.history.empty() && kings.history.back().crowned>=date.day)return false;
   kings.history.push_back({winner.id,date.day/336+1,winner.brand,date.day,date.day+364});
  }
  bracket.notice.clear();
  match.winner=entrant;
  match.state=TournamentMatchState::Played;
  for(auto& next:bracket.matches){
   for(uint32_t side=0;side<2;++side)if(next.sources[side]==node)next.entrants[side]=entrant;
   if(bracket.rules.type==TournamentType::KingOfTheRing && next.state==TournamentMatchState::Tbd && next.date && next.entrants[0] && next.entrants[1])
    next.state=TournamentMatchState::Booked;
  }
  return true;
 }
 return false;
}

enum class TournamentScheduleStatus { Scheduled, InvalidCalendar, NoCapacity };

struct TournamentScheduleRequest {
 uint32_t first_day=0,deadline=0;
 std::optional<TournamentDate> final;
 bool emergency_third_slot=false;
};

namespace tournament_detail {
inline bool SemifinalAndFinalSameDay(const TournamentBracket& bracket,const TournamentMatch& match,
                                     const TournamentMatch& prior,const TournamentShow& event,
                                     TournamentDate prior_date){
 return event.ppv && event.date==prior_date && match.placement==TournamentPlacement::MainEvent &&
        prior.placement==TournamentPlacement::SemiMain &&
        (bracket.rules.schedule==TournamentTemplate::Express || bracket.rules.type==TournamentType::KingOfTheRing);
}

inline bool CanFollow(const TournamentBracket& bracket,const TournamentMatch& match,
                      const TournamentMatch& prior,const TournamentShow& event,TournamentDate date){
 return date.day<event.date.day || SemifinalAndFinalSameDay(bracket,match,prior,event,date);
}

inline std::optional<uint32_t> ProjectedSeed(const TournamentBracket& bracket,uint32_t node){
 const auto& match=bracket.matches[node];
 if(TournamentMatchFinished(match))return match.winner;
 auto first=match.entrants[0],second=match.entrants[1];
 if(!first && match.sources[0])first=ProjectedSeed(bracket,*match.sources[0]);
 if(!second && match.sources[1])second=ProjectedSeed(bracket,*match.sources[1]);
 if(!first)return second;
 if(!second || *first<*second)return first;
 return second;
}

inline bool EntrantAvailable(const TournamentBracket& bracket,uint32_t seed,const TournamentShow& event){
 const auto& entrant=bracket.seeds[seed];
 const auto blocked=[&](auto id){return std::ranges::find(event.unavailable,id)!=event.unavailable.end();};
 return entrant.members?std::none_of(entrant.members->begin(),entrant.members->end(),blocked):!blocked(entrant.id);
}

inline uint32_t KotrLeadWeeks(const TournamentRules& rules){
 if(rules.scope==TournamentScope::BrandVsBrand)return rules.size==16?3:2;
 return 3;
}

inline std::optional<uint32_t> KotrWeeksBeforePpv(const TournamentRules& rules,const TournamentMatch& match){
 if(match.placement==TournamentPlacement::MainEvent)return {};
 if(rules.scope==TournamentScope::BrandVsBrand){
  if(rules.size==8)return match.round==0?2-match.index%2:0;
  if(match.round==0)return 3-(match.index%4)/2;
  return match.round==1?1:0;
 }
 if(rules.size==8)return match.round==0?std::optional(3-match.index):std::nullopt;
 if(match.round==0)return 3-match.index/4;
 if(match.round==1)return 1-match.index/2;
 return {};
}

inline bool KotrWeeksContiguous(std::span<const std::optional<TournamentDate>> dates,uint32_t final_day){
 std::set<uint32_t> weeks;
 for(const auto& date:dates)if(date && date->day<=final_day)weeks.insert(date->day/7);
 if(weeks.empty())return false;
 return *weeks.rbegin()==final_day/7 && weeks.size()==*weeks.rbegin()-*weeks.begin()+1;
}

inline std::array<std::optional<uint32_t>,2> ProjectedSides(const TournamentBracket& bracket,const TournamentMatch& match){
 auto sides=match.entrants;
 for(uint32_t i=0;i<2;++i)if(!sides[i] && match.sources[i])sides[i]=ProjectedSeed(bracket,*match.sources[i]);
 return sides;
}

inline bool KotrScheduleValid(const TournamentBracket& bracket,
                              std::span<const std::optional<TournamentDate>> dates,uint32_t final_day){
 if(!KotrWeeksContiguous(dates,final_day))return false;
 std::map<std::pair<uint32_t,uint32_t>,uint32_t> counts;
 std::map<std::pair<uint32_t,uint32_t>,const TournamentMatch*> participants;
 for(uint32_t i=0;i<dates.size();++i){
  if(!dates[i])return false;
  const auto date=*dates[i];
  const auto& match=bracket.matches[i];
  if(date.show!=5 && ++counts[{date.day,date.show}]>2)return false;
  for(const auto seed:match.entrants)if(seed){
   const auto [it,inserted]=participants.emplace(std::pair{date.day,*seed},&match);
   if(inserted)continue;
   if(date.day!=final_day || date.show!=5 || dates[it->second-bracket.matches.data()]->show!=5 ||
      match.placement!=TournamentPlacement::MainEvent ||
      it->second->placement!=TournamentPlacement::SemiMain)return false;
  }
 }
 return true;
}

inline bool HostAllows(const TournamentBracket& bracket,uint32_t node,const TournamentShow& event,
                       const TournamentScheduleRequest& request){
 const auto& rules=bracket.rules;
 const auto& match=bracket.matches[node];
 const auto venue=rules.rounds[match.round].show;
 const bool final=match.placement==TournamentPlacement::MainEvent;
 const bool semi=match.placement==TournamentPlacement::SemiMain;
 const bool kotr=rules.type==TournamentType::KingOfTheRing;
 if(!(event.brands&rules.brands) || (venue && event.date.show!=*venue))return false;
 if(final && request.final && event.date!=*request.final)return false;
 const bool shared_round=(final && rules.scope!=TournamentScope::SingleBrand) || (semi && rules.shared_semis);
 if(shared_round && (!event.ppv || (event.brands&rules.brands)!=rules.brands))return false;
 if(event.ppv && !kotr && !shared_round && !venue && rules.scope!=TournamentScope::SingleBrand)return false;
 if(kotr){
  if(!request.final)return false;
  const auto weeks=KotrWeeksBeforePpv(rules,match);
  if(!weeks)return event.ppv && event.date==*request.final;
  const auto final_week=request.final->day/7;
  if(event.ppv || event.date.day>=request.final->day || final_week<*weeks ||
     event.date.day/7!=final_week-*weeks)return false;
 }
 // Manual venues override mixed hosting. Brand-vs-brand halves remain on
 // their own shows until both sides meet; shared PPV rounds are exempt.
 if(!event.ppv && kotr && rules.scope==TournamentScope::Mixed){
  const auto sides=ProjectedSides(bracket,match);
  if(std::ranges::none_of(sides,[&](auto side){
   return side && (event.brands&(1u<<bracket.seeds[*side].brand));
  }))return false;
 }else if(!event.ppv && !(venue && rules.scope==TournamentScope::Mixed)){
  const auto seed=ProjectedSeed(bracket,node);
  if(seed && !(event.brands&(1u<<bracket.seeds[*seed].brand)))return false;
 }
 for(const auto entrant:match.entrants)if(entrant && !EntrantAvailable(bracket,*entrant,event))return false;
 return true;
}
}

// Events are sorted for deterministic scheduling. Dates for unresolved matches
// are provisional and have to be checked again when the real winners advance.
inline TournamentScheduleStatus ScheduleTournament(TournamentBracket& bracket,
                                                    std::span<const TournamentShow> calendar,
                                                    const TournamentScheduleRequest& request){
 if(bracket.cancelled || bracket.matches.empty() || request.first_day>request.deadline ||
    (bracket.rules.type==TournamentType::KingOfTheRing && !TournamentValidRules(bracket.rules)))return TournamentScheduleStatus::InvalidCalendar;
 std::vector<TournamentShow> shows(calendar.begin(),calendar.end());
 std::ranges::sort(shows,{},[](const auto& event){return std::pair{event.date.day,event.date.show};});
 for(uint32_t i=0;i<shows.size();++i)
  if(!shows[i].brands || (shows[i].brands&~7u) || (i && shows[i-1].date==shows[i].date))
   return TournamentScheduleStatus::InvalidCalendar;
 std::vector<uint32_t> used(shows.size());
 std::vector<std::optional<TournamentDate>> dates(bracket.matches.size());
 const auto event_index=[&](TournamentDate date){
  const auto found=std::ranges::lower_bound(shows,std::pair{date.day,date.show},{},
                                           [](const auto& event){return std::pair{event.date.day,event.date.show};});
  return found!=shows.end() && found->date==date?uint32_t(found-shows.begin()):uint32_t(shows.size());
 };
 for(uint32_t node=0;node<bracket.matches.size();++node){
  const auto& match=bracket.matches[node];
  const auto consume=[&](TournamentDate date){const auto slot=event_index(date);if(slot<used.size())++used[slot];};
  if(TournamentMatchFinished(match)){
   dates[node]=match.date;
   if(match.date)consume(*match.date);
  }
 }

 std::vector<std::vector<uint32_t>> allowed(bracket.matches.size());
 for(uint32_t node=0;node<bracket.matches.size();++node){
  const auto& match=bracket.matches[node];
  if(TournamentMatchFinished(match))continue;
  for(uint32_t slot=0;slot<shows.size();++slot){
   const auto& event=shows[slot];
   if(event.date.day<request.first_day || event.date.day>request.deadline || !event.free_slots ||
      !tournament_detail::HostAllows(bracket,node,event,request))continue;
   allowed[node].push_back(slot);
  }
  if(allowed[node].empty())return TournamentScheduleStatus::NoCapacity;
 }
 // Propagate round deadlines backwards so the search never starts with a
 // schedule that cannot feed the next round, even if the early shows fit.
 for(uint32_t node=uint32_t(dates.size());node-->0;){
  const auto& match=bracket.matches[node];
  if(TournamentMatchFinished(match))continue;
  for(auto source:match.sources){
   if(!source || TournamentMatchFinished(bracket.matches[*source]))continue;
   auto& earlier=allowed[*source];
   std::erase_if(earlier,[&](auto candidate){
    return std::none_of(allowed[node].begin(),allowed[node].end(),[&](auto successor){
     return tournament_detail::CanFollow(bracket,match,bracket.matches[*source],
                                         shows[successor],shows[candidate].date);
    });
   });
   if(earlier.empty())return TournamentScheduleStatus::NoCapacity;
  }
 }

 const auto search=[&](auto&& self,uint32_t node,uint32_t extra)->bool{
  if(node==dates.size())return true;
  const auto& match=bracket.matches[node];
  if(TournamentMatchFinished(match))return self(self,node+1,extra);
  auto candidates=allowed[node];
  if(bracket.rules.type==TournamentType::KingOfTheRing && bracket.rules.scope==TournamentScope::Mixed && candidates.size()>1){
   const auto seed=tournament_detail::ProjectedSeed(bracket,node);
   if(seed){
    const auto preferred=bracket.seeds[*seed].brand;
    const auto weight=[&](auto slot){
     const auto& event=shows[slot];
     const auto host=std::countr_zero(event.brands);
     uint32_t same_week=0,total=0;
     for(uint32_t i=0;i<node;++i)if(dates[i] && dates[i]->show==event.date.show){
      ++total;if(dates[i]->day/7==event.date.day/7)++same_week;
     }
     return std::tuple{same_week,total,host!=preferred,event.date.day};
    };
    std::stable_sort(candidates.begin(),candidates.end(),[&](auto a,auto z){return weight(a)<weight(z);});
   }
  }
  for(auto slot:candidates){
   const auto& event=shows[slot];
   const auto reserved=used[slot]+event.tournament_matches;
   const bool express=bracket.rules.schedule==TournamentTemplate::Express ||
       (bracket.rules.type==TournamentType::KingOfTheRing && request.final==event.date);
   const bool consume_extra=reserved==2 && !express;
   if(bracket.rules.type==TournamentType::KingOfTheRing && !event.ppv && reserved>=2)continue;
   if(used[slot]>=event.free_slots || reserved>=3 || (consume_extra && !extra))continue;
   const auto compatible_source=[&](auto&& compatible,std::optional<uint32_t> source)->bool{
    if(!source)return true;
    const auto& prior=bracket.matches[*source];
    if(dates[*source])return tournament_detail::CanFollow(bracket,match,prior,event,*dates[*source]);
    return std::all_of(prior.sources.begin(),prior.sources.end(),[&](auto parent){
     return compatible(compatible,parent);
    });
   };
   if(!std::all_of(match.sources.begin(),match.sources.end(),[&](auto source){
    return compatible_source(compatible_source,source);
   }))continue;
   dates[node]=event.date;++used[slot];
   if(self(self,node+1,extra-unsigned(consume_extra)))return true;
   dates[node].reset();--used[slot];
  }
  return false;
 };
 bool placed=search(search,0,0);
 if(!placed && request.emergency_third_slot)
  for(uint32_t extra=1;extra<=bracket.matches.size() && !placed;++extra)placed=search(search,0,extra);
 if(!placed || (bracket.rules.type==TournamentType::KingOfTheRing &&
    (!request.final || !tournament_detail::KotrScheduleValid(bracket,dates,request.final->day))))
  return TournamentScheduleStatus::NoCapacity;
 for(uint32_t node=0;node<bracket.matches.size();++node){
  auto& match=bracket.matches[node];
  if(TournamentMatchFinished(match))continue;
  match.date=dates[node];
  const auto& event=shows[event_index(*match.date)];
  match.host_brand=bracket.rules.type==TournamentType::KingOfTheRing && !event.ppv &&
     std::has_single_bit(event.brands) && event.date.show==event.brands?
     std::optional<uint32_t>(std::countr_zero(event.brands)):std::nullopt;
  match.state=match.entrants[0] && match.entrants[1]?TournamentMatchState::Booked:TournamentMatchState::Tbd;
 }
 return TournamentScheduleStatus::Scheduled;
}

}
