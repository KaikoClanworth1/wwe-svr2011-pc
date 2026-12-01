#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <iomanip>
#include <istream>
#include <map>
#include <ostream>
#include <set>
#include <string>
#include <vector>
namespace svr2011 {
enum class StoryPhase:uint32_t {Start,BuildUp,Escalation,FinalPending,Review,Complete,Suspended};
inline const char* StoryPhaseName(StoryPhase p){constexpr const char* n[]={"START","BUILD UP","ESCALATION","FINAL PENDING","FINAL PLAYED - REVIEW","COMPLETED","SUSPENDED"};return uint32_t(p)<7?n[uint32_t(p)]:"INVALID";}
struct StoryEvent {uint32_t day=0,hosts=3;bool bookable=true;};
inline bool StoryHosts(uint32_t hosts,uint32_t brand){return brand<3 && (hosts&(1u<<brand));}
struct StoryPerson {uint32_t id=512,brand=7;bool woman=false;std::string key,name;};
struct StoryRivalry {
 uint32_t id=0,brand=0;std::array<std::string,2> people;
 int32_t title=-1;uint32_t start=0,target=0,last_direct=100000,last_day=100000,last_slot=0;
 StoryPhase phase=StoryPhase::Start;bool automatic=false;std::string note;
};
struct StoryState {uint32_t day=0,next_id=1;bool auto_titles=true;std::vector<StoryRivalry> rivalries;};
inline bool StoryLive(const StoryRivalry& f){return f.phase!=StoryPhase::Complete && f.phase!=StoryPhase::Suspended && f.phase!=StoryPhase::Review;}
inline uint32_t StoryTitleImportance(uint32_t title,bool world,uint32_t base,uint32_t day,uint32_t hosts,const std::vector<StoryRivalry>& rivalries){
 uint32_t strongest=0;
 for(const auto& f:rivalries)if(f.title==int32_t(title) && StoryLive(f) && f.start<=day && (!f.target || f.target>=day) && StoryHosts(hosts,f.brand)){
  // No native numeric heat field exists here. Use saved progression first,
  // then duration, ignoring completed/suspended or expired stories.
  const auto intensity=std::min(4u,uint32_t(f.phase)+1);
  const auto age=std::min(99999u,day-f.start);
  strongest=std::max(strongest,intensity*10000000u+age*100u);
 }
 return (world?1000000000u:0u)+strongest+base;
}
inline uint32_t StoryNextEvent(const std::vector<StoryEvent>& events,uint32_t after,uint32_t brand){
 uint32_t next=100000;for(auto e:events)if(e.bookable && e.day>after && StoryHosts(e.hosts,brand))next=std::min(next,e.day);return next;
}
inline bool StoryValidate(const StoryRivalry& f,std::string& error){
 if(f.brand>1 || f.people[0].empty() || f.people[1].empty() || f.people[0]==f.people[1])error="Choose two distinct Superstars from this show.";
 else if(f.title < -1 || f.title>=14 || f.start>=100000 || f.target>=100000 || uint32_t(f.phase)>6)error="Unsupported rivalry settings.";
 else if(f.target && f.target<f.start)error="The final PPV must follow the rivalry start.";
 else return true;return false;
}
inline void StoryAdvance(StoryRivalry& f,uint32_t day,const std::vector<StoryEvent>& events){
 if(!StoryLive(f) || f.phase==StoryPhase::Review)return;
 if(!f.target){const auto next=StoryNextEvent(events,day,f.brand);if(next<100000)f.target=next;}
 const auto event=std::find_if(events.begin(),events.end(),[&](auto e){return e.day==f.target;});
 if(f.target && (event==events.end() || !event->bookable || !StoryHosts(event->hosts,f.brand))){f.phase=StoryPhase::Suspended;f.note="Final event is unavailable or no longer hosts this show.";return;}
 if(f.target && day>=f.target){f.phase=StoryPhase::FinalPending;f.note=day>f.target?"Final not observed. Select another PPV or complete after review.":"Final scheduled for this event.";}
 else if(f.target && f.target-day<=7)f.phase=StoryPhase::Escalation;
 else if(day>=f.start+7)f.phase=StoryPhase::BuildUp;
}
struct StoryRace {uint32_t title=14,role=0,brands=0;std::array<uint32_t,2> holders{512,512};std::vector<std::array<uint32_t,2>> contenders;uint32_t vacancy_days=100000;};
struct StoryMatch {std::vector<uint32_t> people;int32_t title=-1;uint32_t brand=0,rivalry=0,priority=0,billing=0;bool free_for_all=false;uint32_t protected_title=255;bool tournament=false;};
struct StoryPlan {std::vector<StoryMatch> matches;std::vector<std::string> notices;};
inline bool StoryTagCardHasRoom(const StoryPlan& plan,size_t replacing,uint32_t count,const std::vector<StoryPerson>& roster,const std::vector<uint32_t>& tag_people,bool allow_short_card=false){
 std::set<uint32_t> used(tag_people.begin(),tag_people.end());if(tag_people.size()!=4 || used.size()!=4 || !count)return false;
 uint32_t retained=0;
 for(size_t i=0;i<plan.matches.size();++i){
  const auto& m=plan.matches[i];if(i==replacing || m.people.empty())continue;
  const bool overlap=std::any_of(m.people.begin(),m.people.end(),[&](auto id){return std::find(tag_people.begin(),tag_people.end(),id)!=tag_people.end();});
  // Overlapping ordinary fillers are removed by the caller, titles and specials stay.
  if(overlap && m.title<0 && !m.rivalry && m.billing<200)continue;
  for(auto id:m.people)if(!used.insert(id).second)return false;
  ++retained;
 }
 if(retained+1>count)return false;
 uint32_t men=0,women=0;std::set<uint32_t> counted;
 for(const auto& p:roster)if(p.id<512 && !used.contains(p.id) && counted.insert(p.id).second)(p.woman?women:men)++;
 return retained+1+men/2+women/2>=(allow_short_card?std::min(count,3u):count);
}
inline uint32_t StoryDefenseEvent(const StoryRace& race,const std::vector<StoryEvent>& events,uint32_t day){
 uint32_t best=100000,score=100000;
 for(auto e:events)if(e.bookable && e.day/28==day/28){
  uint32_t eligible=0;for(unsigned b=0;b<3;++b)if((race.brands&(1u<<b))&&StoryHosts(e.hosts,b))eligible|=1u<<b;
  if(!eligible)continue;
  const auto hosts=e.hosts&7;
  // Prefer the brand's own event; prefer a joint event for a shared belt.
  const uint32_t cost=(hosts==race.brands?0u:1000u)+e.day%28;
  if(cost<score){score=cost;best=e.day;}
 }return best;
}
inline uint32_t StoryBilling(const StoryMatch& m,const std::vector<StoryRace>& races){
 if(m.billing)return m.billing;
 if(m.title<0)return m.rivalry?80u:m.priority;
 const auto race=std::find_if(races.begin(),races.end(),[&](const auto& r){return int32_t(r.title)==m.title;});
 const auto role=race==races.end()?1u:race->role;
 return (role==0?100u:role==1?70u:role==2?60u:50u)+(m.rivalry?(role==0?20u:10u):0u);
}
inline void StoryOrderPpv(StoryPlan& plan,const std::vector<StoryRace>& races,uint32_t theme){

 for(auto& m:plan.matches)m.billing=StoryBilling(m,races);
 std::stable_sort(plan.matches.begin(),plan.matches.end(),[](const auto& a,const auto& b){return a.billing<b.billing;});
}
inline StoryPlan BuildStoryPpv(uint32_t day,uint32_t hosts,uint32_t count,const std::vector<StoryPerson>& roster,
 const std::vector<StoryRace>& races,const std::vector<StoryRivalry>& feuds,const std::vector<StoryEvent>& events,uint32_t theme=100,bool allow_short_card=false){
 StoryPlan plan;std::set<uint32_t> used,titles,finalists;std::map<uint32_t,unsigned> appearances;std::set<std::vector<uint32_t>> encounters;bool allow_repeat=theme==6;
 const auto person=[&](uint32_t id)->const StoryPerson*{for(const auto& p:roster)if(p.id==id)return &p;return nullptr;};
 const auto can=[&](const StoryMatch& m){
  if(plan.matches.size()>=count || (m.people.size()!=2 && m.people.size()!=4))return false;
  std::set<uint32_t> own;bool gender=false;bool first=true;
  for(auto id:m.people){const auto p=person(id);
   if(m.title>=0 && p){const auto race=std::find_if(races.begin(),races.end(),[&](const auto& r){return r.title==uint32_t(m.title);});if(race!=races.end() && !(race->brands&(1u<<p->brand)))return false;}
   const auto defending=std::find_if(races.begin(),races.end(),[&](const auto& r){return int32_t(r.title)==m.title && (r.holders[0]==id || r.holders[1]==id);})!=races.end();
   if(!p || !StoryHosts(hosts,p->brand) || (used.contains(id)&&(!allow_repeat||!defending||appearances[id]>=2||finalists.contains(id))) || !own.insert(id).second)return false;
   if(first){gender=p->woman;first=false;}else if(gender!=p->woman)return false;
   // Separate brands share an event, not their ordinary opponents. Shared
   // tag championships retain their explicit visitor exception.
   const auto first_person=person(m.people.front());
   const auto race=std::find_if(races.begin(),races.end(),[&](const auto& r){return int32_t(r.title)==m.title;});
   const bool shared_tag=race!=races.end() && race->role==2 && (race->brands&(race->brands-1));
   if(first_person && p->brand!=first_person->brand && !shared_tag && m.billing!=200)return false;
  }
  if(m.title>=0){const auto race=std::find_if(races.begin(),races.end(),[&](const auto& r){return r.title==uint32_t(m.title);});
   if(race!=races.end() && race->role==2){auto eligible=roster;std::erase_if(eligible,[&](const auto& p){return !StoryHosts(hosts,p.brand);});if(!StoryTagCardHasRoom(plan,plan.matches.size(),count,eligible,m.people,allow_short_card))return false;}
  }
  auto key=m.people;std::sort(key.begin(),key.end());return !encounters.contains(key)&&(m.title<0 || !titles.contains(uint32_t(m.title)));
 };
 const auto add=[&](StoryMatch m){if(!can(m))return false;for(auto id:m.people){used.insert(id);++appearances[id];if(m.rivalry)finalists.insert(id);}auto key=m.people;std::sort(key.begin(),key.end());encounters.insert(key);if(m.title>=0)titles.insert(m.title);plan.matches.push_back(std::move(m));return true;};
 // Explicit finals reserve participants before automatic defenses and fillers.
 for(const auto& f:feuds)if(StoryLive(f)&&f.phase!=StoryPhase::Review&&f.target==day&&StoryHosts(hosts,f.brand)){
  if(theme==6 && f.title<0)continue;
  StoryMatch m;m.title=f.title;m.brand=f.brand;m.rivalry=f.id;m.priority=110;
  for(const auto& key:f.people){auto p=std::find_if(roster.begin(),roster.end(),[&](const auto& p){return p.key==key;});if(p!=roster.end())m.people.push_back(p->id);}
  if(!add(m))plan.notices.push_back("Rivalry "+std::to_string(f.id)+": final conflicts with roster or another reservation.");
 }
 auto ordered=races;std::stable_sort(ordered.begin(),ordered.end(),[](auto a,auto b){const bool ad=a.holders[0]>=512 && a.vacancy_days>=28 && a.vacancy_days<100000,bd=b.holders[0]>=512 && b.vacancy_days>=28 && b.vacancy_days<100000;return ad!=bd?ad:(a.role==0?0:a.role+1)<(b.role==0?0:b.role+1);});
 for(const auto& race:ordered){
  if(titles.contains(race.title))continue;
  bool assigned=false;for(const auto& f:feuds)if(StoryLive(f)&&f.title==int32_t(race.title)&&f.target){assigned=true;break;}
  const bool hosted=(race.brands&(hosts&7u))!=0;
  const bool due= race.holders[0]>=512 && race.vacancy_days>=28 && race.vacancy_days<100000;
  if(!hosted || (!due && theme!=6 && (assigned || StoryDefenseEvent(race,events,day)!=day)))continue;
  const auto champion=person(race.holders[0]);
  if(race.holders[0]<512 && (!champion || !StoryHosts(hosts,champion->brand))){plan.notices.push_back("Title "+std::to_string(race.title)+": champion outside hosts; no forced transfer.");continue;}
  if(!champion && race.vacancy_days<28)continue;
  const bool tag=race.role==2;StoryMatch base;base.title=int32_t(race.title);base.priority=race.role==0?100:race.role==1?70:race.role==2?60:50;
  if(!champion && race.vacancy_days>=28 && race.vacancy_days<100000)base.priority=120;
  base.brand=champion?champion->brand:(race.brands&hosts&1)?0:(race.brands&hosts&2)?1:2;
  if(champion){base.people.push_back(race.holders[0]);if(tag)base.people.push_back(race.holders[1]);}
  allow_repeat=theme==6;
  for(size_t a=0;a<race.contenders.size();++a){auto m=base;
   m.people.push_back(race.contenders[a][0]);if(tag)m.people.push_back(race.contenders[a][1]);
   if(!champion){bool booked=false;for(size_t c=a+1;c<race.contenders.size();++c){auto vacant=m;vacant.people.push_back(race.contenders[c][0]);if(tag)vacant.people.push_back(race.contenders[c][1]);if(add(vacant)){booked=true;break;}}if(booked)break;continue;}
   if(add(m))break;
  }
 }
 allow_repeat=false;
 if(theme==6)for(const auto& race:races)if((race.brands&(hosts&7u)) && !titles.contains(race.title))
   plan.notices.push_back("Night of Champions: no eligible defense for title "+std::to_string(race.title)+"; check champion, contenders and roster.");
 if(theme==9 && (hosts&3)==3){ // a joint Bragging Rights brand-versus-brand showcase
   StoryMatch m;m.priority=40;m.billing=200;
   for(uint32_t brand=0;brand<2;++brand){unsigned picked=0;for(const auto& p:roster)if(p.brand==brand&&!p.woman&&!used.contains(p.id)&&picked<2){m.people.push_back(p.id);++picked;}}
   add(m);
 }
 // Prefer fresh participants, then allow at most two different appearances
 // when a small roster cannot otherwise fill the requested card.
 if(!roster.empty())for(size_t a=0;a<roster.size()&&plan.matches.size()<count;++a){
  const auto& p=roster[(a+day)%roster.size()];if(used.contains(p.id)||!StoryHosts(hosts,p.brand))continue;
  for(size_t b=a+1;b<roster.size();++b){const auto& q=roster[(b+day)%roster.size()];
   StoryMatch m{{p.id,q.id},-1,p.brand,0,0};
   // Save direct rivalry encounters for their assigned event, unless this is it.
   bool reserved=false;for(const auto& f:feuds)if(StoryLive(f)&&f.phase!=StoryPhase::Review && f.target!=day)
    reserved|=(f.people[0]==p.key&&f.people[1]==q.key)||(f.people[1]==p.key&&f.people[0]==q.key);
   if(!reserved&&add(m))break;
  }
 }
 StoryOrderPpv(plan,races,theme);
 if(plan.matches.size()<count)plan.notices.push_back("Not enough distinct eligible participants for the requested card.");
 return plan;
}
inline bool ObserveStoryResult(StoryRivalry& f,uint32_t day,uint32_t slot,const uint8_t* record,uint32_t a,uint32_t b){
 if(!StoryLive(f)||f.phase==StoryPhase::Review||a>=512||b>=512||record[2]!=2||record[3]!=2||(f.last_day==day&&f.last_slot==slot))return false;
 const auto first=uint32_t(record[16])<<8|record[17],second=uint32_t(record[28])<<8|record[29];
 if(!((first==a&&second==b)||(first==b&&second==a)))return false;
 f.last_direct=f.last_day=day;f.last_slot=slot;
 if(f.target==day && (f.title<0 || ((record[4]&1)&&record[1]==f.title))){f.phase=StoryPhase::Review;f.note="Final played. Review the finish; COMPLETE or choose another PPV.";}
 return true;
}
inline void WriteStory(std::ostream& out,uint64_t hash,const StoryState& state){
 out<<"SVRFEUDS1 "<<hash<<' '<<state.day<<' '<<state.next_id<<' '<<state.auto_titles<<' '<<state.rivalries.size()<<'\n';
 for(const auto& f:state.rivalries)out<<f.id<<' '<<f.brand<<' '<<std::quoted(f.people[0])<<' '<<std::quoted(f.people[1])<<' '<<f.title<<' '<<f.start<<' '<<f.target<<' '<<uint32_t(f.phase)<<' '<<f.automatic<<' '<<f.last_direct<<' '<<f.last_day<<' '<<f.last_slot<<' '<<std::quoted(f.note)<<'\n';
}
inline bool ReadStory(std::istream& in,uint64_t hash,uint32_t day,StoryState& state){
 std::string magic,extra;uint64_t anchor=0;uint32_t count=0,auto_titles=0;StoryState next;
 if(!(in>>magic>>anchor>>next.day>>next.next_id>>auto_titles>>count)||magic!="SVRFEUDS1"||anchor!=hash||next.day!=day||!next.next_id||count>128||auto_titles>1)return false;
 next.auto_titles=auto_titles!=0;std::set<uint32_t> ids;
 for(uint32_t i=0;i<count;++i){StoryRivalry f;uint32_t phase,automatic;
  if(!(in>>f.id>>f.brand>>std::quoted(f.people[0])>>std::quoted(f.people[1])>>f.title>>f.start>>f.target>>phase>>automatic>>f.last_direct>>f.last_day>>f.last_slot>>std::quoted(f.note))||phase>6||automatic>1||!f.id||f.id>=next.next_id||!ids.insert(f.id).second||f.people[0].size()>260||f.people[1].size()>260||f.note.size()>512)return false;
  f.phase=StoryPhase(phase);f.automatic=automatic!=0;std::string error;if(!StoryValidate(f,error))return false;next.rivalries.push_back(std::move(f));
 }
 if(in>>extra)return false;state=std::move(next);return true;
}
}
