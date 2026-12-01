#include "universe_tournaments.h"
#include "universe_edit_transaction.h"
#include "universe_card_plan.h"
#include "universe_title_roster_policy.h"
#include "universe_card_limits.h"
#include "universe_card_engine.h"
#include "universe_logging.h"
#include "universe_ppv_theme_model.h"
#include "universe_stories.h"
#include <optional>
#include "universe_shows.h"
#include "universe_match_stakes.h"
#include "universe_minor_model.h"
#include "universe_rosters.h"
#include "universe_mods.h"
#include "nxt_booking_policy.h"
#include "universe_titles.h"
#include "universe_ppv.h"
#include "universe_title_booking_model.h"
#include "superstar_mods.h"
#include "big_roster.h"
#include "svr2011_pch.h"
#include <rex/system/xmemory.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <mutex>
#include <set>
#include <fstream>
#include <sstream>
#include <cstring>
#include <tuple>
REX_EXTERN(sub_828B8038);
REX_EXTERN(sub_828B6950);
REX_EXTERN(sub_828C1288);
REX_EXTERN(sub_828B7E70);
REX_EXTERN(sub_828BD9D0);
REX_EXTERN(sub_825B75A8);
REX_EXTERN(sub_825B05E8);
REX_EXTERN(sub_825AC1E8);
REX_EXTERN(sub_825AC248);
REX_EXTERN(sub_825BCD08);
REX_EXTERN(sub_825B6098);
REX_EXTERN(sub_825BCE08);
REX_EXTERN(sub_825CE258);
REX_EXTERN(sub_825ABAD0);
REX_EXTERN(sub_825ABE98);
REX_EXTERN(sub_825CAA18);
REX_EXTERN(sub_825C6B78);
REX_EXTERN(__imp__sub_825C7848);
REX_EXTERN(__imp__sub_825C7A48);
namespace svr2011 {
namespace {
std::recursive_mutex story_mutex;
thread_local uint32_t candidate_title=255;
rex::memory::Memory* story_memory=nullptr;
std::filesystem::path story_folder,story_save;
StoryState state;
std::vector<StoryEvent> events;
std::string status;
bool ready=false,writable=true,dirty=false,awaiting_reset_save=false;
std::filesystem::file_time_type seen_save{};
uint64_t anchor=0;
uint32_t tools=0,templates_heap=0,result_descriptor=0;
thread_local StoryPlan plan;
thread_local bool adaptive_ppv_card=false;
thread_local uint32_t plan_day=100000,plan_show=0,plan_count=0;
thread_local bool planned_weekly_card=false;
thread_local bool building_descriptor=false;
thread_local std::vector<uint32_t> weekly_tag;
thread_local UniverseWeeklyTagPartners weekly_tag_partners;
thread_local bool weekly_booking=false;
uint32_t Read(const uint8_t* b,uint32_t p){return uint32_t(b[p])<<24|uint32_t(b[p+1])<<16|uint32_t(b[p+2])<<8|b[p+3];}
void Write(uint8_t* b,uint32_t p,uint32_t v){b[p]=v>>24;b[p+1]=v>>16;b[p+2]=v>>8;b[p+3]=v;}
uint32_t Day(uint8_t* b){auto root=Read(b,0x82E407B4);return root?Read(b,root+0x364B4+23696):100000;}
uint64_t Hash(){std::ifstream in(story_save,std::ios::binary);if(!in)return 0;uint64_t h=14695981039346656037ull;char buf[8192];while(in){in.read(buf,sizeof(buf));for(std::streamsize i=0;i<in.gcount();++i)h=(h^uint8_t(buf[i]))*1099511628211ull;}return in.eof()?h:0;}
std::filesystem::path StateFile(uint64_t hash,uint32_t day){std::ostringstream name;name<<std::hex<<hash<<'-'<<std::dec<<day<<".cfg";return story_folder/name.str();}
bool Persist(std::string& error){
 if(!ready || !writable || !anchor){error="Rivalry storage is unavailable. The existing file was preserved.";return false;}
 std::error_code ec;std::filesystem::create_directories(story_folder,ec);if(ec){error="Could not create rivalry storage.";return false;}
 const auto file=StateFile(anchor,state.day);auto tmp=file;tmp+=".tmp";
 if(std::filesystem::exists(file))std::filesystem::copy_file(file,file.string()+".bak",std::filesystem::copy_options::overwrite_existing,ec);
 if(ec){error="Could not back up rivalry settings.";return false;}
 std::ofstream out(tmp);WriteStory(out,anchor,state);out.close();if(!out){error="Could not write rivalry settings.";return false;}
 std::filesystem::rename(tmp,file,ec);if(ec){error="Could not commit rivalry settings.";return false;}dirty=false;return true;
}
std::string Key(uint32_t id){auto folder=SuperstarModFolder(id);return folder.empty()?"s:"+std::to_string(id):"m:"+folder;}
const StoryPerson* Find(const std::vector<StoryPerson>& roster,const std::string& key){for(const auto& p:roster)if(p.key==key)return &p;return nullptr;}
std::vector<uint32_t> PreparedEvents(uint8_t* b){
 auto result=UniversePpvReadyDays();const auto day=Day(b),root=Read(b,0x82E407B4);
 const auto monthly=day/28*28+27;
 if(root && monthly>day && TitleCardPrepared({b+root+0x364B4+18814,6*88}))result.push_back(monthly);
 return result;
}
void ValidateRuntime(StoryRivalry& f,const std::vector<StoryPerson>& roster,const std::vector<StoryRace>& races){
 if(!StoryLive(f) || f.phase==StoryPhase::Review)return;
 const auto a=Find(roster,f.people[0]),b=Find(roster,f.people[1]);
 if(!a||!b||a->brand!=f.brand||b->brand!=f.brand||a->woman!=b->woman){f.phase=StoryPhase::Suspended;f.note="A participant is unavailable, changed brand, or is incompatible.";return;}
 if(f.title>=0){auto race=std::find_if(races.begin(),races.end(),[&](const auto& r){return r.title==uint32_t(f.title)&&(r.brands&(1u<<f.brand));});
  if(race==races.end()||race->role==2||a->woman!=(race->role==3)||(race->holders[0]<512&&race->holders[0]!=a->id&&race->holders[0]!=b->id)){
   f.phase=StoryPhase::Suspended;f.note="Championship assignment or champion changed. Review this rivalry.";
  }
 }
}
std::vector<StoryRace> Races(PPCContext& context,uint8_t* b,const std::vector<StoryPerson>& roster){
 std::vector<StoryRace> races;if(!tools)return races;
 auto init=context;init.r3.u64=tools;sub_825AC1E8(init,b);
 const auto draft=UniverseRosterDraft({});
 const std::array<UniverseTitleSlots,3> titles{UniverseTitlesFor(1),UniverseTitlesFor(2),draft.shows[2].titles};
 for(unsigned brand=0;brand<3;++brand)for(unsigned role=0;role<4;++role){
  if(draft.shows[brand].kind!=RosterShowKind::Major)continue;
  const auto title=titles[brand][role];
  if(title>=14)continue; // Optional divisions have no native title table entry.
  auto found=std::find_if(races.begin(),races.end(),[&](const auto& race){return race.title==title;});
  if(found!=races.end()){found->brands|=1u<<brand;continue;}
  const auto visiting_contender=UniverseEarnedDivisionChallenger(context,b,title);
  StoryRace race;race.title=title;race.role=role;race.brands=UniverseTitleOwningBrands(title);race.holders=UniverseTitleHolderIds(context,b,title);
  auto c=context;c.r3.u64=tools;c.r4.u64=title;c.r5.u64=tools+32;c.r6.u64=10;c.r7.u64=2;sub_825B05E8(c,b);
  const auto count=std::min(c.r3.u32,10u);
  for(uint32_t i=0;i<count;++i){const auto id=Read(b,tools+32+i*36),other=Read(b,tools+36+i*36);
   auto p=std::find_if(roster.begin(),roster.end(),[&](auto& p){return p.id==id;});
   if(p==roster.end() || p->woman!=(role==3) || id==race.holders[0] || id==race.holders[1])continue;
   auto eligible=context;eligible.r3.u64=id;eligible.r4.u64=title;eligible.r5.u64=1;sub_828BD9D0(eligible,b);if(!eligible.r3.u32)continue;
   if(role==2){auto q=std::find_if(roster.begin(),roster.end(),[&](auto& q){return q.id==other;});if(q==roster.end()||other==id||other==race.holders[0]||other==race.holders[1])continue;}
   if(id!=visiting_contender && !UniverseDivisionTitleAllows(context,b,draft,p->brand,id,title))continue;
   race.contenders.push_back({id,role==2?other:512});
  }
  if(role!=2)for(const auto& candidate:UniverseTitleCandidates(context,b,title)){
   auto p=std::find_if(roster.begin(),roster.end(),[&](auto& p){return p.id==candidate.id;});
   if(p!=roster.end() && p->woman==(role==3) && (candidate.id==visiting_contender || UniverseDivisionTitleAllows(context,b,draft,p->brand,candidate.id,title)) && candidate.id!=race.holders[0] && candidate.id!=race.holders[1] && std::none_of(race.contenders.begin(),race.contenders.end(),[&](auto pair){return pair[0]==candidate.id;}))race.contenders.push_back({candidate.id,512});
  }
  if(race.holders[0]>=512){const auto since=UniverseTitleVacantSince(title);const auto day=Day(b);race.vacancy_days=since<100000 && since<=day?day-since:28;}
  if(role==2)UniverseEnsureTagTeams(context,b,title,roster,race.contenders.empty());
  if(role==2)for(auto pair:UniverseRosterTagPairs(context,b,title,roster))if(std::find(race.contenders.begin(),race.contenders.end(),pair)==race.contenders.end())race.contenders.push_back(pair);
  races.push_back(std::move(race));
 }
 auto close=context;close.r3.u64=tools;sub_825AC248(close,b);return races;
}
uint32_t SharedTagRoll(uint32_t value){
 value^=value>>16;
 value*=0x7FEB352Du;
 value^=value>>15;
 value*=0x846CA68Bu;
 return value^(value>>16);
}
template<typename WeeklyShow>
uint32_t SharedTagWeeklyDate(uint32_t title,uint32_t month,uint32_t ppv,uint32_t hosts,WeeklyShow show_on){
 const auto draw=SharedTagRoll(month*14+title);
 if(!(draw&1u) || ppv<=month*28 || ppv>month*28+27)return 100000;
 std::array<std::vector<uint32_t>,3> dates;
 for(uint32_t date=month*28;date<ppv;++date){
  const auto show=show_on(date)&hosts;
  for(uint32_t brand=0;brand<3;++brand)if(show==(1u<<brand))dates[brand].push_back(date);
 }
 std::vector<uint32_t> brands;
 for(uint32_t brand=0;brand<3;++brand)if(!dates[brand].empty())brands.push_back(brand);
 if(brands.empty())return 100000;
 const auto brand=brands[SharedTagRoll(draw^0x9E3779B9u)%brands.size()];
 return dates[brand][SharedTagRoll(draw^0x85EBCA6Bu)%dates[brand].size()];
}
uint32_t SharedTagUpcomingPpv(const std::vector<UniversePpvSetting>& settings,uint32_t month,uint32_t owners){
 for(uint32_t date=month*28;date<month*28+28;++date){
  if(const auto event=PpvAt(settings,date)){
   if(event->template_month!=kMinorShowTemplate && (event->hosts&owners))return date;
  }else if(date%28==27)return date;
 }
 return 100000;
}
void PlanSharedTagVisit(PPCContext& context,uint8_t* b,uint32_t hosts,uint32_t day,uint32_t count,bool ppv,const std::vector<StoryPerson>& people){
 if(!count || !templates_heap)return;
 const auto month=day/28;
 std::optional<std::vector<UniversePpvSetting>> settings;
 for(uint32_t title=0;title<14;++title){
  if(!UniverseTitleTag(title))continue;const auto mask=UniverseTitleOwningBrands(title);
  if(!(mask&hosts) || (!ppv && (!(mask&(mask-1)) || !(SharedTagRoll(month*14+title)&1u))))continue;
  uint32_t home=0;while(home<3 && !(mask&hosts&(1u<<home)))++home;if(home>=3)continue;
  UniverseEnsureTagTeams(context,b,title,people,false);
  auto pairs=UniverseRosterTagPairs(context,b,title,people);
  std::stable_sort(pairs.begin(),pairs.end(),[&](const auto& a,const auto& z){return (UniverseTitleRosterHome(context,b,a[0])==home)>(UniverseTitleRosterHome(context,b,z[0])==home);});
  const auto order=UniverseEffectiveRankOrder(context,b,title);
  if(!order.empty())std::stable_sort(pairs.begin(),pairs.end(),[&](const auto& a,const auto& z){
   return UniverseRankPosition(order,UniverseRankKey(a[0],a[1]))<UniverseRankPosition(order,UniverseRankKey(z[0],z[1]));
  });
  const auto holders=UniverseTitleHolderIds(context,b,title);
  if(UniverseTitlePairAllows(context,b,holders[0],holders[1],title) && holders[0]<512 && holders[1]<512)pairs.insert(pairs.begin(),holders);
  if(!ppv){
   if(std::any_of(plan.matches.begin(),plan.matches.end(),[&](const auto& match){return match.title==int(title);}))continue;
   if(holders[0]>=512 || holders[1]>=512 || pairs.empty() || pairs.front()!=holders)continue;
   const auto champion_home=UniverseTitleRosterHome(context,b,holders[0]);
   if(champion_home>=3)continue;
   uint32_t visiting=0;
   for(const auto& pair:pairs){
    const auto contender_home=UniverseTitleRosterHome(context,b,pair[0]);
    if(contender_home<3 && contender_home!=champion_home)visiting|=1u<<contender_home;
   }
   if(!visiting)continue;
   if(!settings)settings=UniversePpvSettings();
   const auto ppv_day=SharedTagUpcomingPpv(*settings,month,mask);
   const auto eligible_hosts=mask&(visiting|(1u<<champion_home));
   const auto scheduled=SharedTagWeeklyDate(title,month,ppv_day,eligible_hosts,UniverseWeeklyShowOn);
   if(day<scheduled || day>=ppv_day || !(hosts&eligible_hosts) ||
      UniverseWeeklyTitleBooked(b,title,month*28,day))continue;
  }
  const auto busy=[&](const auto& pair){
   for(const auto& m:plan.matches)if((m.title>=0 && m.title!=int(title)) || (!ppv && m.billing>=200))
    for(auto id:pair)if(std::find(m.people.begin(),m.people.end(),id)!=m.people.end())return true;
   return false;
  };
  bool booked=false;
  for(size_t a=0;a<pairs.size() && !booked;++a)for(size_t z=a+1;z<pairs.size();++z){
   const auto first=pairs[a],second=pairs[z];
   if(holders[0]<512 && first!=holders)continue;
   const auto ha=UniverseTitleRosterHome(context,b,first[0]),hz=UniverseTitleRosterHome(context,b,second[0]);
   if(!ppv && (ha==hz || (ha!=home && hz!=home)))continue;
   // A shared championship may be defended on any owning brand's PPV,
   // even before that host has developed its own eligible tag division.
   // Tag defenses are optional and never duplicate a participant in another title bout.
   if(busy(first)||busy(second))continue;
   std::set<uint32_t> ids{first[0],first[1],second[0],second[1]};if(ids.size()!=4)continue;
   auto slot=std::find_if(plan.matches.begin(),plan.matches.end(),[&](const auto& m){return m.title==int(title);});
   if(slot==plan.matches.end())slot=std::find_if(plan.matches.begin(),plan.matches.end(),[](const auto& m){return m.title<0 && !m.rivalry && m.billing<200;});
   if(slot==plan.matches.end() && plan.matches.size()>=count && ppv){
    const auto world=[&](int32_t belt){if(belt<0)return false;for(unsigned brand=0;brand<3;++brand){const auto slots=brand==2?UniverseRosterDraft({}).shows[2].titles:UniverseTitlesFor(brand+1);if(slots[0]==uint32_t(belt))return true;}return false;};
    for(auto it=plan.matches.begin();it!=plan.matches.end();++it)if(!it->rivalry && it->billing<200 && !world(it->title) && it->billing<60 && (slot==plan.matches.end()||it->billing<slot->billing))slot=it;
   }
   if(slot==plan.matches.end() && plan.matches.size()>=count)continue;
   const auto index=slot==plan.matches.end()?plan.matches.size():size_t(slot-plan.matches.begin());
   if(ppv){auto eligible=people;std::erase_if(eligible,[&](const auto& p){const auto h=UniverseTitleRosterHome(context,b,p.id);return h>=3 || !(hosts&(1u<<h));});
    if(!StoryTagCardHasRoom(plan,index,count,eligible,{first[0],first[1],second[0],second[1]},adaptive_ppv_card))continue;
   }
   if(index==plan.matches.size())plan.matches.resize(index+1);
   for(auto& m:plan.matches)
    if(m.title==int(title) || (m.title<0 && m.billing<200 &&
       std::any_of(m.people.begin(),m.people.end(),[&](auto id){return ids.contains(id);}))){
      m.people.clear();m.title=-1;m.rivalry=0;
    }
   plan.matches[index]={{first[0],first[1],second[0],second[1]},int32_t(title),home,0,60};
   if(!ppv)plan.matches[index].protected_title=title;
   if(ppv)std::erase_if(plan.matches,[](const auto& m){return m.people.empty();});
   UNIVERSE_LOG_INFO("Universe shared tag: day {} title {} host {} teams from {} / {} (tag-only visit)",day,title,home,ha,hz);
   booked=true;break;
  }
 }
}
void PlanSharedSinglesPpv(PPCContext& context,uint8_t* b,uint32_t hosts,uint32_t day,uint32_t count,const std::vector<StoryPerson>& people){
 const auto brands=UniverseRosterDraft({});
 for(unsigned title=0;title<14;++title){const auto owners=UniverseTitleOwningBrands(title);if(UniverseTitleTag(title)||!(owners&(owners-1))||!(owners&hosts))continue;
  unsigned home=0;while(home<3&&!(owners&hosts&(1u<<home)))++home;if(home>=3)continue;
  const auto slots=home<2?UniverseTitlesFor(home+1):brands.shows[2].titles;
  const auto role=std::find(slots.begin(),slots.end(),title);if(role==slots.end())continue;const auto billing=role==slots.begin()?100u:UniverseTitleWomen(title)?50u:70u;
  const auto holders=UniverseTitleHolderIds(context,b,title);if(holders[0]>=512){const auto since=UniverseTitleVacantSince(title);if(since<=day&&day-since<28)continue;}
  if(std::any_of(plan.matches.begin(),plan.matches.end(),[&](const auto& m){return m.title==int(title)&&m.people.size()==2&&UniverseTitleRosterAllows(context,b,m.people[0],title)&&UniverseTitleRosterAllows(context,b,m.people[1],title);}))continue;
  auto pool=UniverseRosterContenders(context,b,title,home,brands,people);
  for(const auto& candidate:UniverseTitleCandidates(context,b,title))if(std::find(pool.begin(),pool.end(),candidate.id)==pool.end())pool.push_back(candidate.id);
  const auto visiting_contender=UniverseEarnedDivisionChallenger(context,b,title);
  std::erase_if(pool,[&](auto id){return id==holders[0] || !UniverseTitleRosterAllows(context,b,id,title) ||
    (id!=visiting_contender && !UniverseDivisionTitleAllows(context,b,brands,UniverseTitleRosterHome(context,b,id),id,title));});
  std::stable_sort(pool.begin(),pool.end(),[&](auto a,auto z){return (UniverseTitleRosterHome(context,b,a)==home)>(UniverseTitleRosterHome(context,b,z)==home);});
  if(holders[0]<512)pool.insert(pool.begin(),holders[0]);
  if(pool.size()<2)continue;
  const auto home_of=[&](auto id){return UniverseTitleRosterHome(context,b,id);};
  if(holders[0]<512)std::erase_if(pool,[&](auto id){return home_of(id)!=home_of(holders[0]);});
  else {auto first=std::find_if(pool.begin(),pool.end(),[&](auto id){return std::any_of(pool.begin(),pool.end(),[&](auto other){return id!=other&&home_of(id)==home_of(other);});});
    if(first==pool.end())continue;const auto chosen_home=home_of(*first);std::erase_if(pool,[&](auto id){return home_of(id)!=chosen_home;});}
  if(pool.size()<2)continue;
  const auto busy=[&](auto id){for(const auto& m:plan.matches)if(m.title>=0&&m.title!=int(title)&&std::find(m.people.begin(),m.people.end(),id)!=m.people.end())return true;return false;};
  std::erase_if(pool,busy);if(pool.size()<2||(holders[0]<512&&pool[0]!=holders[0]))continue;
  auto slot=std::find_if(plan.matches.begin(),plan.matches.end(),[&](const auto& m){return m.title==int(title);});
  if(slot==plan.matches.end())slot=std::find_if(plan.matches.begin(),plan.matches.end(),[](const auto& m){return m.title<0&&!m.rivalry;});
  if(slot==plan.matches.end()&&plan.matches.size()>=count)for(auto it=plan.matches.begin();it!=plan.matches.end();++it)if(!it->rivalry&&it->billing<billing&&(slot==plan.matches.end()||it->billing<slot->billing))slot=it;
  if(slot==plan.matches.end()&&plan.matches.size()>=count)continue;
  const auto index=slot==plan.matches.end()?plan.matches.size():size_t(slot-plan.matches.begin());if(index==plan.matches.size())plan.matches.resize(index+1);
  for(auto& m:plan.matches)if(m.title==int(title)||std::find(m.people.begin(),m.people.end(),pool[0])!=m.people.end()||std::find(m.people.begin(),m.people.end(),pool[1])!=m.people.end()){m.people.clear();m.title=-1;m.rivalry=0;}
  plan.matches[index]={{pool[0],pool[1]},int32_t(title),home,0,billing,billing};std::erase_if(plan.matches,[](const auto& m){return m.people.empty();});
  UNIVERSE_LOG_INFO("Universe shared title: day {} title {} hosts {} booked one shared championship defense",day,title,hosts);
 }
}
}
uint32_t UniverseStoryCandidateTitle(){return candidate_title;}
bool UniverseNoCPlan(PPCContext& context,uint8_t* b,uint32_t hosts,uint32_t count,StoryPlan& result,std::string& error,uint32_t* maximum,bool feasible_only){
 const auto brands=UniverseRosterDraft({});const auto people=UniverseRosterPeople(context,b);
 std::array<uint8_t,512> eligible{},homes{};std::set<uint32_t> titles;
 for(const auto& p:people){const auto home=RosterHome(brands,p);if(p.id<512&&home<3&&(hosts&(1u<<home))){eligible[p.id]=p.woman?2:1;homes[p.id]=uint8_t(home);}}
 for(uint32_t home=0;home<3;++home)if(hosts&(1u<<home))for(auto title:brands.shows[home].titles)if(title<14)titles.insert(title);
 uint32_t men=0,women=0;for(auto gender:eligible){men+=gender==1;women+=gender==2;}
 const auto roster_max=std::min(kUniversePpvMax,UniverseSinglesCapacity(men,women));
 if(const auto capacity=UniverseCapacityError(count,men,women);!capacity.empty()){error=capacity;if(maximum)*maximum=roster_max;return false;}
 const auto roster_caption="Night of Champions\nRoster capacity: "+std::to_string(roster_max)+" matches.\n";
 std::vector<UniverseRequiredBout> bouts;const auto rivalries=UniverseStoryState().rivalries;const auto day=Day(b);
 for(auto title:titles){
  UniverseRequiredBout bout;bout.title=title;
  const auto base=UniverseTitleTag(title)?60u:UniverseTitleWomen(title)?50u:UniverseTitleClass(title)==0?100u:70u;
  bout.priority=StoryTitleImportance(title,UniverseTitleClass(title)==0,base,day,hosts,rivalries);
  const auto owners=UniverseTitleOwningBrands(title);for(uint32_t home=0;home<3;++home)if((owners&hosts)&(1u<<home)){bout.brand=home;break;}
  const auto visiting_contender=UniverseEarnedDivisionChallenger(context,b,title);
  const auto allowed=[&](uint32_t id){if(id>=512||!UniverseTitleRosterAllows(context,b,id,title)||!UniverseTitleGenderAllows(context,b,id,title))return false;
   if(eligible[id])return id==visiting_contender || UniverseDivisionTitleAllows(context,b,brands,homes[id],id,title);
   return UniverseTitleTag(title)&&TitleRosterSharedVisit(owners,hosts,UniverseTitleRosterHome(context,b,id),true);
  };
  const auto holders=UniverseTitleHolderIds(context,b,title);const bool vacant=holders[0]>=512;
  if(!vacant){bout.holders.push_back(holders[0]);if(UniverseTitleTag(title)&&holders[1]<512)bout.holders.push_back(holders[1]);}
  if(UniverseTitleTag(title)){
   auto teams=UniverseRosterRankedTagPairs(context,b,title);
   std::erase_if(teams,[&](const auto& pair){return !allowed(pair[0])||!allowed(pair[1]);});
   if(!vacant){if(allowed(holders[0])&&allowed(holders[1]))for(const auto& team:teams)bout.choices.push_back({holders[0],holders[1],team[0],team[1]});}
   else for(size_t a=0;a<teams.size();++a)for(size_t z=a+1;z<teams.size();++z)bout.choices.push_back({teams[a][0],teams[a][1],teams[z][0],teams[z][1]});
  }else{
   // MY WWE's award selector is alphabetical; it is not a contender ranking.
   // Use each owning brand's actual title ranking for NoC, champion's home
   // first when a belt is shared. A vacant belt takes its top available pair.
   std::vector<uint32_t> pool;std::vector<uint32_t> rank_brands;
   const auto holder_home=vacant?3u:UniverseTitleRosterHome(context,b,holders[0]);
   if(holder_home<3 && (owners&hosts&(1u<<holder_home)))rank_brands.push_back(holder_home);
   for(unsigned h=0;h<3;++h)if((owners&hosts&(1u<<h))&&h!=holder_home)rank_brands.push_back(h);
   for(auto h:rank_brands)for(auto id:UniverseRosterContenders(context,b,title,h,brands,people))if(allowed(id)&&id!=holders[0]&&std::find(pool.begin(),pool.end(),id)==pool.end())pool.push_back(id);
   const auto order=UniverseEffectiveRankOrder(context,b,title);
   if(!order.empty())std::stable_sort(pool.begin(),pool.end(),[&](auto a,auto z){
    return UniverseRankPosition(order,UniverseRankKey(a))<UniverseRankPosition(order,UniverseRankKey(z));
   });
   if(!vacant){if(allowed(holders[0]))for(auto id:pool)if(UniverseTitleRosterHome(context,b,id)==UniverseTitleRosterHome(context,b,holders[0]))bout.choices.push_back({holders[0],id});}
   else for(size_t a=0;a<pool.size();++a)for(size_t z=a+1;z<pool.size();++z)if(UniverseTitleRosterHome(context,b,pool[a])==UniverseTitleRosterHome(context,b,pool[z]))bout.choices.push_back({pool[a],pool[z]});
  }
  bool custom_division=false;
  if(!UniverseTitleTag(title) && !UniverseTitleWomen(title))
   for(uint32_t h=0;h<3;++h)if((owners&hosts&(1u<<h)) && brands.divisions[h].enabled)custom_division=true;
  if(bout.choices.empty() && (feasible_only || UniverseTitleClass(title)!=0 || custom_division)){
   REXLOG_WARN("Universe NoC: title {} holders {} / {} homes {} / {} owners {} hosts {} has no eligible defense; holders valid {} / {}; other titles retained",title,holders[0],holders[1],UniverseTitleRosterHome(context,b,holders[0]),UniverseTitleRosterHome(context,b,holders[1]),owners,hosts,allowed(holders[0]),UniverseTitleTag(title)?allowed(holders[1]):true);continue;
  }
  if(bout.choices.empty()){
   error=roster_caption+"Unable to prepare the championship match for "+UniverseTitleName(context,b,title)+".\n";
   if(!vacant && (!allowed(holders[0]) || (UniverseTitleTag(title)&&!allowed(holders[1])))){
    for(unsigned k=0;k<(UniverseTitleTag(title)?2u:1u);++k)if(holders[k]<512 && !allowed(holders[k]))error+="\n"+UniverseTitlePersonName(context,b,holders[k])+": champion outside the title's participating brands.";
    error+="\nRe-select this belt in Edit Show, confirm moving its champions and save. Then edit this PPV again.";
   }
   else error+=UniverseTitleTag(title)?"No complete eligible challenger team is available. Add another ranked team from an owning brand.":"Not enough eligible contenders are available in this championship division.";
   if(maximum)*maximum=0;return false;
  }
  bouts.push_back(std::move(bout));
 }
 // Worlds reserve their places first. Other defenses are optional and
 // sorted by active rivalry progression/duration, then title importance.
 std::stable_sort(bouts.begin(),bouts.end(),[](const auto& a,const auto& b){return a.priority>b.priority;});
 std::vector<UniverseRequiredBout> selected,optional;
 for(const auto& bout:bouts)(UniverseTitleClass(bout.title)==0?selected:optional).push_back(bout);
 const auto assign=[&](const auto& required,uint32_t n,std::vector<std::vector<uint32_t>>& picked){
  return UniverseAssignRequiredBouts(required,eligible,n,picked,false,&homes)||UniverseAssignRequiredBouts(required,eligible,n,picked,true,&homes);
 };
 std::vector<std::vector<uint32_t>> chosen;uint32_t supported=0;
 for(uint32_t n=roster_max;n>=std::max(1u,uint32_t(selected.size()));--n)if(assign(selected,n,chosen)){supported=n;break;}
 if(maximum)*maximum=supported;
 if(count<selected.size() || count>supported){error="Night of Champions\nMaximum supported matches: "+std::to_string(supported)+"\nWorld championship matches have priority. Add eligible members or adjust the match count.";return false;}
 // The maximum-card world assignment is also valid for this smaller request.
 for(const auto& bout:optional){
  if(selected.size()>=count)break;
  auto trial=selected;trial.push_back(bout);std::vector<std::vector<uint32_t>> trial_chosen;
  if(assign(trial,count,trial_chosen)){selected=std::move(trial);chosen=std::move(trial_chosen);}
  else UNIVERSE_LOG_INFO("Universe NoC: optional title {} deferred; ranked individuals and roster capacity preserved",bout.title);
 }
 bouts=std::move(selected);
 for(size_t i=0;i<bouts.size();++i){std::string lineup;for(auto id:chosen[i]){if(!lineup.empty())lineup+=" / ";lineup+=std::to_string(id);}
  UNIVERSE_LOG_INFO("Universe NoC ranked allocation: title {} uses {} (individual contenders reserved before tag teams)",bouts[i].title,lineup);
 }
 result={};std::array<bool,512> used{};
 for(size_t i=0;i<bouts.size();++i){for(auto id:chosen[i])used[id]=true;const auto title=bouts[i].title;const auto billing=brands.shows[bouts[i].brand].titles[0]==title?200u:UniverseTitleWomen(title)?80u:UniverseTitleTag(title)?100u:130u;result.matches.push_back({chosen[i],int32_t(title),bouts[i].brand,0,billing,billing});}
 for(uint32_t home=0;home<3;++home)for(uint32_t gender=1;gender<=2 && result.matches.size()<count;++gender){uint32_t first=512;
  for(uint32_t id=0;id<512 && result.matches.size()<count;++id)if(eligible[id]==gender&&homes[id]==home&&!used[id]){if(first==512)first=id;else{uint32_t home=0;for(const auto& p:people)if(p.id==first){home=RosterHome(brands,p);break;}result.matches.push_back({{first,id},-1,home,0,0});used[first]=used[id]=true;first=512;}}
 }
 std::stable_sort(result.matches.begin(),result.matches.end(),[](const auto& a,const auto& z){return a.priority<z.priority;});
 return result.matches.size()==count;
}

std::vector<std::filesystem::path> UniverseStoryEditFiles(){
 std::lock_guard lock(story_mutex);if(!ready || !anchor)return {};
 const auto relative=std::filesystem::path("rivalries")/StateFile(anchor,state.day).filename();
 return {relative,relative.string()+".bak",relative.string()+".tmp"};
}
std::function<void()> UniverseCaptureStoryEdit(uint8_t* b){
 std::lock_guard lock(story_mutex);
 return [keep_state=state,keep_events=events,keep_status=status,keep_ready=ready,keep_writable=writable,keep_dirty=dirty,keep_awaiting_reset_save=awaiting_reset_save,keep_seen_save=seen_save,keep_anchor=anchor]{std::lock_guard lock(story_mutex);state=keep_state;events=keep_events;status=keep_status;ready=keep_ready;writable=keep_writable;dirty=keep_dirty;awaiting_reset_save=keep_awaiting_reset_save;seen_save=keep_seen_save;anchor=keep_anchor;};
}
void InstallUniverseStories(rex::memory::Memory* memory,const std::filesystem::path& saves){std::lock_guard lock(story_mutex);story_memory=memory;story_folder=saves/".universe/rivalries";story_save=saves/"SaveData.dat";tools=memory->SystemHeapAlloc(512);templates_heap=memory->SystemHeapAlloc((kUniversePpvMax+1)*140+64);result_descriptor=memory->SystemHeapAlloc(16);ready=false;}
void UniverseStoriesReset(){std::lock_guard lock(story_mutex);state={};events.clear();ready=false;writable=true;dirty=false;awaiting_reset_save=true;anchor=Hash();status.clear();plan={};plan_day=100000;plan_show=plan_count=0;planned_weekly_card=false;weekly_tag.clear();candidate_title=255;}
void UniverseStoriesLoaded(uint8_t* b){
 std::lock_guard lock(story_mutex);UniverseStoriesReset();awaiting_reset_save=false;anchor=Hash();state.day=Day(b);ready=anchor && state.day<100000;
 if(!ready)return;const auto file=StateFile(anchor,state.day);if(!std::filesystem::exists(file))return;
 std::error_code ec;if(std::filesystem::file_size(file,ec)>1024*1024 || ec){writable=false;status="Rivalry snapshot could not be read safely.";return;}
 std::ifstream in(file);if(!ReadStory(in,anchor,state.day,state)){writable=false;status="Invalid rivalry snapshot preserved. Rivalry booking disabled.";}
}
StoryState UniverseStoryState(){std::lock_guard lock(story_mutex);return state;}
std::vector<StoryEvent> UniverseStoryEvents(){std::lock_guard lock(story_mutex);return events;}
std::string UniverseStoryStatus(){std::lock_guard lock(story_mutex);return status;}
uint32_t UniverseStoryPersonId(const std::string& key){
 if(key.starts_with("m:")){auto id=SuperstarModIdOf(key.substr(2));return id?id:512;}
 if(!key.starts_with("s:"))return 512;try{size_t n;auto id=std::stoul(key.substr(2),&n);return n==key.size()-2&&id<322?uint32_t(id):512;}catch(...){return 512;}
}
std::vector<StoryPerson> UniverseStoryRoster(PPCContext& context,uint8_t* b,uint32_t brand,bool include_other_brands){
 std::vector<uint32_t> ids;for(uint32_t id=0;id<322;++id)ids.push_back(id);for(auto id:SuperstarModIds(false))if(id<512)ids.push_back(id);
 std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());std::vector<StoryPerson> roster;
 for(auto id:ids){auto c=context;c.r3.u64=id;sub_828C1288(c,b);if(!c.r3.u32)continue;
  c=context;c.r3.u64=id;sub_828B7E70(c,b);if(!c.r3.u32)continue;
  c=context;c.r3.u64=id;c.r4.u64=1;sub_825B75A8(c,b);if(!c.r3.u32 && !include_other_brands)continue;
  c=context;c.r3.u64=id;c.r4.u64=1;sub_828B8038(c,b);const auto home=c.r3.u32;
  if(!include_other_brands && UniverseThirdBrandVisible() && UniverseRosterEffectiveHome(id,home)>=2)continue;
  if((!include_other_brands && home>1) || (brand<2&&home!=brand))continue;
  c=context;c.r3.u64=id;sub_828B6950(c,b);roster.push_back({id,UniverseRosterHomeFromNative(home),c.r3.u32==1,Key(id),UniverseTitlePersonName(context,b,id)});
 }
 std::sort(roster.begin(),roster.end(),[](const auto& a,const auto& b){return a.name<b.name;});return roster;
}
bool UniverseStorySave(PPCContext& context,uint8_t* b,StoryRivalry f,std::string& error){
 auto roster=UniverseStoryRoster(context,b);auto races=Races(context,b,roster);const auto prepared=PreparedEvents(b);std::lock_guard lock(story_mutex);error.clear();
 if(!ready||!writable){error="Rivalries are not ready for this save.";return false;}
 if(!StoryValidate(f,error))return false;
 if(f.start>state.day){error="Rivalry starts cannot be in the future.";return false;}
 auto checked=f;checked.phase=StoryPhase::Start;ValidateRuntime(checked,roster,races);
 if(checked.phase==StoryPhase::Suspended && f.phase!=StoryPhase::Complete && f.phase!=StoryPhase::Suspended){error=checked.note;return false;}
 if(f.target && f.phase!=StoryPhase::Review && f.phase!=StoryPhase::Complete){auto event=std::find_if(events.begin(),events.end(),[&](auto e){return e.day==f.target && e.bookable&&StoryHosts(e.hosts,f.brand);});
  if(event==events.end() || (f.target<=state.day && f.phase!=StoryPhase::Review&&f.phase!=StoryPhase::Complete)){error="Choose a future PPV hosting this show, or AUTO NEXT PPV.";return false;}
 }
 if(f.phase!=StoryPhase::Complete&&f.phase!=StoryPhase::Review&&std::find(prepared.begin(),prepared.end(),f.target)!=prepared.end()){
  error="That PPV card already exists. Choose an ungenerated future PPV; existing cards are protected.";return false;
 }
 for(const auto& existing:state.rivalries)if(existing.id!=f.id&&StoryLive(existing)&&StoryLive(f))for(const auto& key:f.people)
  if(existing.people[0]==key||existing.people[1]==key){error="A Superstar already belongs to another active rivalry.";return false;}
 const auto previous=state;f.note.clear();if(!f.id){if(state.rivalries.size()>=128){error="The rivalry archive is full.";return false;}f.id=state.next_id++;state.rivalries.push_back(f);}
 else {auto at=std::find_if(state.rivalries.begin(),state.rivalries.end(),[&](auto& old){return old.id==f.id;});if(at==state.rivalries.end()){error="Rivalry no longer exists.";return false;}*at=f;}
 if(!Persist(error)){state=previous;return false;}return true;
}
bool UniverseStoryDelete(uint32_t id,std::string& error){std::lock_guard lock(story_mutex);const auto previous=state;std::erase_if(state.rivalries,[&](auto& f){return f.id==id;});if(!Persist(error)){state=previous;return false;}return true;}
bool UniverseStoryAutomatic(bool enabled,std::string& error){std::lock_guard lock(story_mutex);const auto old=state.auto_titles;state.auto_titles=enabled;if(!Persist(error)){state.auto_titles=old;return false;}return true;}
void UniverseStoryValidate(PPCContext& context,uint8_t* b){
 {std::lock_guard lock(story_mutex);if(!ready||!writable||state.rivalries.empty())return;}

 return; // Rivalry feature temporarily hidden/disabled by user request.
 auto roster=UniverseStoryRoster(context,b);auto races=Races(context,b,roster);std::lock_guard lock(story_mutex);if(!ready||!writable)return;
 for(auto& f:state.rivalries){const auto before=f.phase;ValidateRuntime(f,roster,races);dirty|=f.phase!=before;}
 if(dirty){std::string error;if(!Persist(error))status=error;}
}
void UniverseStoriesTick(uint8_t* b,const UniverseCalendarSnapshot& calendar,uint32_t card,uint32_t count){
 return; // Rivalries temporarily disabled.

 std::lock_guard lock(story_mutex);
 if(awaiting_reset_save && calendar.ready){const auto hash=Hash();
  if(hash && hash!=anchor){anchor=hash;state={};state.day=calendar.current_day;ready=true;dirty=true;awaiting_reset_save=false;}
 }
 if(!ready || !writable || !calendar.ready || calendar.current_day<state.day)return;
 std::vector<StoryEvent> updated;
 for(uint32_t month=calendar.current_day/28;month<=calendar.current_day/28+12;++month){const auto day=month*28+27;updated.push_back({day,3,PpvOrdinaryTemplate(month%12)&&!PpvProtectedDate(day)});}
 // With a third MAJOR brand, PPV bit 4 means that brand, not the legacy
 // shared RAW/SD minor show: an ECW-exclusive PPV never hosts RAW/SD
 // defenses or rivalry finals (they were booked there instead of on RAW/SD PPVs).
 const bool third=UniverseThirdBrandVisible();
 for(const auto& config:calendar.ppvs){if(config.template_month==kMinorShowTemplate)continue;const uint32_t hosts=third?(config.hosts&3):config.hosts;const StoryEvent ev{config.day,hosts,hosts!=0};
  auto e=std::find_if(updated.begin(),updated.end(),[&](auto e){return e.day==config.day;});if(e!=updated.end())*e=ev;else updated.push_back(ev);}
 events=std::move(updated);std::sort(events.begin(),events.end(),[](auto a,auto b){return a.day<b.day;});
 if(state.day!=calendar.current_day){state.day=calendar.current_day;dirty=true;}
 for(auto& f:state.rivalries){const auto old_phase=f.phase;const auto old_target=f.target;StoryAdvance(f,state.day,events);dirty|=old_phase!=f.phase||old_target!=f.target;
  if(!StoryLive(f)||f.phase==StoryPhase::Review || !card)continue;
  const auto a=UniverseStoryPersonId(f.people[0]),other=UniverseStoryPersonId(f.people[1]);
  for(uint32_t slot=0;slot<std::min(count,8u);++slot)dirty|=ObserveStoryResult(f,state.day,slot,b+card+slot*88,a,other);
 }
 std::error_code ec;const auto written=std::filesystem::last_write_time(story_save,ec);
 if(!ec && written!=seen_save){seen_save=written;const auto hash=Hash();if(hash && hash!=anchor){anchor=hash;dirty=true;}}
 if(dirty){std::string error;if(!Persist(error))status=error;}
}
static uint32_t StoryOverall(uint8_t* b,uint32_t id){
 const auto index=RosterIndex(b,id);if(index>=512)return 0;
 const auto record=RosterEntry(0x82E407C0,260,index);uint32_t sum=0;
 for(unsigned i=0;i<7;++i)sum+=b[record+i];
 return sum/7;
}
static void PlanProtectedWeekly(PPCContext& context,uint8_t* b,StoryPlan& card,const std::vector<StoryPerson>& roster,
                                const std::vector<StoryRace>& races,uint32_t day,uint32_t brand,uint32_t count){
 if(!count)return;
 card.matches.resize(count);
 const auto on_brand=[&](uint32_t id){return std::any_of(roster.begin(),roster.end(),[&](const auto& p){return p.id==id && p.brand==brand;});};
 const auto booked=[&](uint32_t id){return std::any_of(card.matches.begin(),card.matches.end(),[&](const auto& m){return std::find(m.people.begin(),m.people.end(),id)!=m.people.end();});};
 for(const auto& race:races){
  if(!(race.brands&(1u<<brand)))continue;
  const auto earned=UniverseEarnedWeeklyDefense(context,b,race.title,day,brand);
  if(earned[0]>=512)continue;
  std::vector<uint32_t> lineup{race.holders[0],earned[0]};
  if(race.role==2)lineup={race.holders[0],race.holders[1],earned[0],earned[1]};
  if(std::any_of(lineup.begin(),lineup.end(),booked))continue;
  auto slot=std::find_if(card.matches.rbegin(),card.matches.rend(),[](const auto& m){return m.people.empty();});
  if(slot==card.matches.rend())break;
  *slot={std::move(lineup),int32_t(race.title),brand,0,1000,250,false,race.title};
  UNIVERSE_LOG_INFO("Universe earned title shot: weekly defense day {} brand {} title {} slot {} contender {} / {}",
                    day,brand,race.title,card.matches.rend()-slot-1,earned[0],earned[1]);
 }
 if(count<2)return;
 const auto live=UniverseRosterDraft({});
 for(const auto& race:races){
  const auto contender=UniverseProtectedChallenger(context,b,race.title,day,false);
  if(contender[0]>=512 || !on_brand(contender[0]) || booked(contender[0]) ||
     (race.role==2 && (!on_brand(contender[1]) || booked(contender[1]))))continue;
  const auto empty=[](const auto& m){return m.people.empty();};
  const auto last=card.matches.end()-1;
  const auto start=card.matches.begin()+(day/7+race.title)%(count-1);
  auto slot=std::find_if(start,last,empty);
  if(slot==last){
   slot=std::find_if(card.matches.begin(),start,empty);
   if(slot==start)continue;
  }
  std::vector<uint32_t> lineup;
  const auto history=UniverseWeeklyOpponents(b,brand,day,contender);
  const auto division=race.role==2?std::vector<uint32_t>{}:UniverseRosterDivision(context,b,race.title,live,roster);
  const int current=race.role==2?int((StoryOverall(b,contender[0])+StoryOverall(b,contender[1]))/2):int(StoryOverall(b,contender[0]));
  const int preferred=current-((day/7+race.title)%2?8:0);
  std::tuple<bool,uint32_t,int,uint32_t> best{true,UINT32_MAX,INT_MAX,UINT32_MAX};
  const auto score=[&](uint32_t a,uint32_t z=512){
   const auto seen=std::max(history[a],z<512?history[z]:0u);
   const auto last_week=seen && (seen-1)/7+1>=day/7;
   const auto overall=z<512?(StoryOverall(b,a)+StoryOverall(b,z))/2:StoryOverall(b,a);
   return std::tuple{last_week,seen,std::abs(int(overall)-preferred),(a*37+day*11+z)%521};
  };
  if(race.role==2){
   for(const auto& pair:UniverseRosterEligibleTagPairs(context,b,race.title)){
    if(pair[0]==contender[0] || pair[1]==contender[0] || pair[0]==contender[1] || pair[1]==contender[1] ||
       pair[0]==race.holders[0] || pair[1]==race.holders[0] || pair[0]==race.holders[1] || pair[1]==race.holders[1] ||
       !on_brand(pair[0]) || !on_brand(pair[1]) || booked(pair[0]) || booked(pair[1]))continue;
    if(const auto key=score(pair[0],pair[1]);key<best){best=key;lineup={contender[0],contender[1],pair[0],pair[1]};}
   }
  }else for(const auto& other:roster){
   if(other.brand!=brand || other.woman!=(race.role==3) || other.id>=512 ||
      other.id==contender[0] || other.id==race.holders[0] || booked(other.id) ||
      std::find(division.begin(),division.end(),other.id)==division.end())continue;
   if(const auto key=score(other.id);key<best){best=key;lineup={contender[0],other.id};}
  }
  if(!lineup.empty()){
   UNIVERSE_LOG_INFO("Universe contender route: day {} title {} challenger {} / {} opponent {}",day,race.title,
                     contender[0],contender[1],lineup[race.role==2?2:1]);
   *slot={std::move(lineup),-1,brand,0,0,200,false,race.title};
  }
 }
}
static void FillProtectedPpvGaps(StoryPlan& card,const std::vector<StoryPerson>& roster,uint32_t hosts,uint32_t count){
 auto remaining=roster;
 std::erase_if(remaining,[&](const auto& p){
  if(p.id>=512 || !StoryHosts(hosts,p.brand))return true;
  for(const auto& m:card.matches)if(std::find(m.people.begin(),m.people.end(),p.id)!=m.people.end())return true;
  return false;
 });
 while(card.matches.size()<count && remaining.size()>=2){
  const auto first=remaining.front();
  auto other=std::find_if(remaining.begin()+1,remaining.end(),[&](const auto& p){return p.woman==first.woman && p.brand==first.brand;});
  if(other!=remaining.end()){card.matches.push_back({{first.id,other->id},-1,first.brand,0,0});remaining.erase(other);}
  remaining.erase(remaining.begin());
 }
}
static bool ReserveProtectedPpvDefenses(PPCContext& context,uint8_t* b,StoryPlan& card,const std::vector<StoryRace>& races,
                                       uint32_t hosts,uint32_t day,uint32_t count){
 bool changed=false;
 for(const auto& race:races){
  if(!(hosts&race.brands) || race.holders[0]>=512)continue;
  const auto contender=UniverseProtectedChallenger(context,b,race.title,day,true);
  if(contender[0]>=512)continue;
  const auto home=UniverseTitleRosterHome(context,b,contender[0]);
  if(!StoryHosts(hosts,home))continue;
  std::vector<uint32_t> people{race.holders[0],contender[0]};
  if(race.role==2){
   if(race.holders[1]>=512)continue;
   people={race.holders[0],race.holders[1],contender[0],contender[1]};
  }
  if(std::any_of(people.begin(),people.end(),[&](auto id){return !UniverseTitleRosterAllows(context,b,id,race.title);}))continue;
  const auto contains=[](const auto& m,uint32_t id){return std::find(m.people.begin(),m.people.end(),id)!=m.people.end();};
  const auto conflict=[&](const auto& m){
   return m.title==int32_t(race.title) || std::any_of(people.begin(),people.end(),[&](auto id){return contains(m,id);});
  };
  auto existing=std::find_if(card.matches.begin(),card.matches.end(),[&](const auto& m){
   return m.title==int32_t(race.title) && std::all_of(people.begin(),people.end(),[&](auto id){return contains(m,id);});
  });
  if(existing!=card.matches.end()){existing->priority=1000;existing->protected_title=race.title;continue;}
  if(std::any_of(card.matches.begin(),card.matches.end(),[&](const auto& m){return m.priority>=1000 && conflict(m);}))continue;
  auto replacement=card.matches;
  std::erase_if(replacement,conflict);
  if(replacement.size()>=count){
   const auto weakest=std::min_element(replacement.begin(),replacement.end(),[](const auto& a,const auto& z){return a.priority<z.priority;});
   if(weakest==replacement.end() || weakest->priority>=1000)continue;
   replacement.erase(weakest);
  }
  replacement.push_back({std::move(people),int32_t(race.title),home,0,1000,0,false,race.title});
  card.matches=std::move(replacement);changed=true;
 }
 return changed;
}
void UniverseStoryPrepare(PPCContext& context,uint8_t* b,uint32_t day,uint32_t show,uint32_t hosts,uint32_t count,const NxtBookingPolicy* rotation,bool adaptive_ppv){
 std::lock_guard lock(story_mutex);
 planned_weekly_card=false;
 weekly_booking=show!=5 || bool(UniverseMinorAt(day));
 weekly_tag_partners={};
 if(show==5 && PpvNativeRoadDate(day)){plan={};weekly_tag.clear();plan_show=0;plan_day=100000;return;}
 auto roster=UniverseRosterPeople(context,b);const auto saved_plan=UniverseRosterDraft({});
 for(auto& person:roster)person.brand=RosterHome(saved_plan,person);
 auto races=Races(context,b,roster);
 for(const auto& race:races){
  if(race.role!=2)continue;
  weekly_tag_partners.Add(race.holders[0],race.holders[1]);
  for(const auto& pair:race.contenders)weekly_tag_partners.Add(pair[0],pair[1]);
 }
 const auto prepared=PreparedEvents(b);const auto ppv_settings=UniversePpvSettings();
 std::vector<StoryRivalry> disabled_rivalries;
 plan={};weekly_tag.clear();plan_day=day;plan_show=show;plan_count=count;adaptive_ppv_card=show==5&&adaptive_ppv;
 if(show==5 && UniverseMinorAt(day)){
  const auto brands=UniverseRosterDraft({});auto members=UniverseRosterPeople(context,b);
  std::erase_if(members,[&](const auto& person){const auto home=RosterHome(brands,person);return home>=3 || !(hosts&(1u<<home));});
  std::array<uint32_t,512> appearances{};
  for(auto& person:members){appearances[person.id]=UniverseRecentAppearances(b,person.id);person.brand=RosterHome(brands,person);}
  plan=BuildMinorExposurePlan(std::move(members),appearances,day,count);
  UNIVERSE_LOG_INFO("Universe minor: day {} hosts {} planned {} non-title matches by recent appearances",day,hosts,plan.matches.size());
  return;
 }

 const auto weekly_index=CalendarShowIndex(show);
 if(weekly_index>=0 && saved_plan.shows[weekly_index].kind==RosterShowKind::Minor){
   auto members=UniverseRosterPeople(context,b);
   const auto sources=saved_plan.shows[weekly_index].sources;
   std::erase_if(members,[&](const auto& person){const auto home=RosterHome(saved_plan,person);return home>=3 || !(sources&(1u<<home));});
   std::array<uint32_t,512> appearances{};
   for(auto& person:members)if(person.id<512){appearances[person.id]=UniverseRecentAppearances(b,person.id);person.brand=RosterHome(saved_plan,person);}
   plan=BuildMinorExposurePlan(std::move(members),appearances,day,count);
   return;
 }
 if(show==4 && UniverseThirdBrandVisible() && templates_heap){
  plan.matches.resize(count);
  PlanProtectedWeekly(context,b,plan,roster,races,day,2,count);
  PlanSharedTagVisit(context,b,4,day,count,false,roster);
  CompleteMajorWeeklyPlan(plan,roster,2,day,count,weekly_tag_partners);
  planned_weekly_card=true;
  return;
 }
 // RAW/SD weekly variety: most weeks a tag match and a women's match among
 // the opening slots (never the main event), chosen from the show's roster
 // with a weekly rotation. Rivalry slots and native rules still apply.
 if((show==1 || show==2) && templates_heap)
  PlanProtectedWeekly(context,b,plan,roster,races,day,show-1,count);
 if((show==1 || show==2) && count>=3 && templates_heap){
  const auto reserved=[&](uint32_t id){
   return std::any_of(plan.matches.begin(),plan.matches.end(),[&](const auto& match){
    return std::find(match.people.begin(),match.people.end(),id)!=match.people.end();
   });
  };
  std::vector<uint32_t> men,women;
  for(const auto& p:roster)if(p.brand==show-1 && p.id<512 && !reserved(p.id))(p.woman?women:men).push_back(p.id);
  const uint32_t week=day/7;
  const auto rotate=[&](std::vector<uint32_t>& v,uint32_t k){if(!v.empty())std::rotate(v.begin(),v.begin()+(k%v.size()),v.end());};
  rotate(men,week*5+show);rotate(women,week*3+show);
  // Deterministic but uneven week pattern (not every show is identical).
  const uint32_t roll=(week*7+show*3)%10;
  auto tag=men.size()>=6 && roll<7?weekly_tag_partners.PickMatch(men):std::vector<uint32_t>{};
  const bool ladies=women.size()>=2 && roll!=3 && roll!=8;
  plan.matches.resize(count);
  const auto add_variety=[&](StoryMatch match){
   const auto last=plan.matches.end()-1;
   const auto slot=std::find_if(plan.matches.begin(),last,[](const auto& m){return m.people.empty();});
   if(slot!=last)*slot=std::move(match);
  };
  if(!tag.empty())add_variety({tag,-1,show-1,0,0});
  if(ladies){const bool four=women.size()>=4 && roll%2==0 && count>=5;
   add_variety(four?StoryMatch{{women[0],women[1],women[2],women[3]},-1,show-1,0,0}:StoryMatch{{women[0],women[1]},-1,show-1,0,0});}
  UNIVERSE_LOG_INFO("Universe booking: show {} day {} variety: tag {} women {}",show,day,!tag.empty(),ladies);
 }
 if(!templates_heap || day>=100000 || day!=Day(b))return;
 if(day!=state.day){state.day=day;dirty=true;}
 for(auto& f:disabled_rivalries){auto before=f.phase;ValidateRuntime(f,roster,races);StoryAdvance(f,day,events);dirty|=before!=f.phase;}
 if(false && (show==1||show==2)&&state.auto_titles&&disabled_rivalries.size()<128){
  const auto brand=show-1,title=UniverseTitlesFor(show)[0];bool active=false;
  for(auto& f:disabled_rivalries)active|=StoryLive(f)&&f.brand==brand&&f.title==int32_t(title);
  auto race=std::find_if(races.begin(),races.end(),[&](auto& r){return r.title==title;});
  auto target=StoryNextEvent(events,day,brand);while(target<100000&&std::find(prepared.begin(),prepared.end(),target)!=prepared.end())target=StoryNextEvent(events,target,brand);
  if(!active&&race!=races.end()&&race->holders[0]<512&&target<100000){
   const auto champion=std::find_if(roster.begin(),roster.end(),[&](auto& p){return p.id==race->holders[0]&&p.brand==brand;});
   if(champion!=roster.end())for(auto pair:race->contenders){auto challenger=std::find_if(roster.begin(),roster.end(),[&](auto& p){return p.id==pair[0]&&p.brand==brand;});if(challenger==roster.end()||challenger->woman!=champion->woman)continue;
    bool busy=false;for(const auto& f:disabled_rivalries){if(StoryLive(f))for(const auto& key:f.people)busy|=key==champion->key||key==challenger->key;
     if((f.phase==StoryPhase::Complete||f.phase==StoryPhase::Review) && f.last_direct<100000 && day<f.last_direct+28)busy|=(f.people[0]==champion->key&&f.people[1]==challenger->key)||(f.people[1]==champion->key&&f.people[0]==challenger->key);
    }
    if(busy)continue;StoryRivalry f;f.id=state.next_id++;f.brand=brand;f.people={champion->key,challenger->key};f.title=title;f.start=day;f.target=target;f.automatic=true;state.rivalries.push_back(f);dirty=true;break;
   }
  }
 }
 if(show==5){const auto setting=PpvAt(ppv_settings,day);
  if((setting?setting->template_month:(day/28)%12)==6){
   std::string error;StoryPlan complete;
   uint32_t supported=0;
   if(UniverseNoCPlan(context,b,hosts,count,complete,error,&supported,true) ||
      (supported>=3 && supported<count && UniverseNoCPlan(context,b,hosts,supported,complete,error,nullptr,true))){
    const auto total=uint32_t(complete.matches.size());
    if(ReserveProtectedPpvDefenses(context,b,complete,races,hosts,day,total)){
     FillProtectedPpvGaps(complete,roster,hosts,total);
     StoryOrderPpv(complete,races,6);
    }
    plan=std::move(complete);return;
   }
   status=error;REXLOG_ERROR("Universe NoC: {}",error); // roster changed since configuration; retain feasible defenses and fillers
  }
  auto ppv_roster=roster;auto ppv_races=races;auto ppv_feuds=disabled_rivalries;auto ppv_hosts=hosts;
  const auto title_home=[&](uint32_t id,uint32_t brands){const auto home=UniverseTitleRosterHome(context,b,id);return home<3 && (brands&(1u<<home));};
  std::erase_if(ppv_races,[&](const auto& race){for(auto holder:race.holders)if(holder<512 && !title_home(holder,race.brands))return true;return false;});
  for(auto& race:ppv_races)std::erase_if(race.contenders,[&](const auto& pair){return !title_home(pair[0],race.brands) || (race.role==2 && !title_home(pair[1],race.brands));});
  std::vector<StoryEvent> booking_events{{day,ppv_hosts,true}};
  for(const auto& event:ppv_settings)if(event.template_month!=kMinorShowTemplate && event.day!=day && event.day/28==day/28)booking_events.push_back({event.day,event.hosts&7,true});
  plan=BuildStoryPpv(day,ppv_hosts,(setting?setting->template_month:(day/28)%12)==10 && count>1?count-1:count,ppv_roster,ppv_races,ppv_feuds,booking_events,setting?setting->template_month:(day/28)%12,adaptive_ppv_card);
  const auto theme=setting?setting->template_month:(day/28)%12;
  auto theme_people=UniverseRosterPeople(context,b);const auto theme_brands=UniverseRosterDraft({});
  for(auto& p:theme_people)p.brand=RosterHome(theme_brands,p);
  const auto rumble_winner=theme==1?UniverseRoadWinner(b,day):512u;
  const auto rumble_home=rumble_winner<512?UniverseTitleRosterHome(context,b,rumble_winner):3u;
  const auto rumble_world=rumble_home<3?theme_brands.shows[rumble_home].titles[0]:255u;
  if(theme==1){
   auto chamber_races=ppv_races;
   std::set<uint32_t> protected_people;
   for(const auto& race:ppv_races){
    const auto pair=UniverseProtectedChallenger(context,b,race.title,day,false);
    if(pair[0]<512)protected_people.insert(pair[0]);
    if(pair[1]<512)protected_people.insert(pair[1]);
   }
   std::erase_if(chamber_races,[&](const auto& race){
    return UniverseProtectedChallenger(context,b,race.title,day,true)[0]<512 ||
           protected_people.contains(race.holders[0]);
   });
   std::erase_if(theme_people,[&](const auto& p){return protected_people.contains(p.id);});
   ApplyPpvTheme(plan,theme,count,hosts,theme_people,chamber_races,rumble_winner,rumble_world);
  }else if(theme!=10)ApplyPpvTheme(plan,theme,count,hosts,theme_people,ppv_races,rumble_winner,rumble_world);
  PlanSharedSinglesPpv(context,b,hosts,day,count,roster);
  PlanSharedTagVisit(context,b,hosts,day,count,true,roster);
  // Themed team/Chamber matches can replace multiple filler matches.
  // Refill the remaining slots from unused eligible members, never repeats.
  if(theme==10)ApplyPpvTheme(plan,theme,count,hosts,theme_people,ppv_races);
  ReserveProtectedPpvDefenses(context,b,plan,ppv_races,hosts,day,count);
  auto remaining=UniverseRosterPeople(context,b);const auto live=UniverseRosterDraft({});
  std::erase_if(remaining,[&](const auto& p){const auto home=RosterHome(live,p);if(home>=3 || !(hosts&(1u<<home)))return true;for(const auto& m:plan.matches)if(std::find(m.people.begin(),m.people.end(),p.id)!=m.people.end())return true;return false;});
  while(plan.matches.size()<count && remaining.size()>=2){auto first=remaining.begin();auto other=std::find_if(first+1,remaining.end(),[&](const auto& p){return p.woman==first->woman && RosterHome(live,p)==RosterHome(live,*first);});if(other==remaining.end()){remaining.erase(first);continue;}
   plan.matches.push_back({{first->id,other->id},-1,RosterHome(live,*first),0,0});remaining.erase(other);remaining.erase(remaining.begin());
  }
  StoryOrderPpv(plan,ppv_races,theme);
  UNIVERSE_LOG_INFO("Universe PPV plan: day {} theme {} matches {} races {}",day,theme,plan.matches.size(),ppv_races.size());
 }
 else if(show==1||show==2){
  for(const auto& f:disabled_rivalries)if(StoryLive(f)&&f.phase!=StoryPhase::Review&&f.brand==show-1&&f.target>day+7 && (f.last_direct==100000||day>=f.last_direct+14)){
   const auto a=Find(roster,f.people[0]),other=Find(roster,f.people[1]);if(a&&other){plan.matches.resize(count);
    // The rivalry takes slot 0; a variety match sharing its people is dropped.
    for(auto& v:plan.matches)if(std::find(v.people.begin(),v.people.end(),a->id)!=v.people.end()||std::find(v.people.begin(),v.people.end(),other->id)!=v.people.end())v.people.clear();
    if(!plan.matches[0].people.empty()){auto free=std::find_if(plan.matches.begin()+1,plan.matches.end()-1,[](const auto& x){return x.people.empty();});if(free!=plan.matches.end()-1)*free=plan.matches[0];}
    plan.matches[0]={{a->id,other->id},-1,f.brand,f.id,0};}break;
  }
 }
 if(show==1 || show==2){
  PlanSharedTagVisit(context,b,1u<<(show-1),day,count,false,roster);
  std::array<uint32_t,2> eligible{};
  for(const auto& person:roster)
   if(person.id<512 && person.brand==show-1)++eligible[person.woman];
  const auto pairs=eligible[0]/2+eligible[1]/2;
  // Let the native booker choose title bouts and stipulations on deeper rosters.
  // On short rosters reserve the whole card before native templates claim people.
  if(templates_heap && pairs<=count+1){
   CompleteMajorWeeklyPlan(plan,roster,show-1,day,count,weekly_tag_partners);
   planned_weekly_card=true;
  }
 }
 if(!plan.notices.empty()){status=plan.notices.front();REXLOG_WARN("Universe booking: {}",status);}
 else status.clear();
 if(dirty && ready && writable){std::string error;if(!Persist(error))status=error;}
 if(!planned_weekly_card && (show==1||show==2||show==4) && count>=3){
  const auto reserved=[&](uint32_t id){
   return std::any_of(plan.matches.begin(),plan.matches.end(),[&](const auto& match){
    return std::find(match.people.begin(),match.people.end(),id)!=match.people.end();
   });
  };
  for(const bool women:{false,true}){
   std::vector<uint32_t> pool;
   for(const auto& person:roster)
    if((show==4||person.brand==show-1) && person.woman==women && !reserved(person.id))pool.push_back(person.id);
   if(pool.size()<4)continue;
   std::rotate(pool.begin(),pool.begin()+((day/7)*3)%pool.size(),pool.end());
   if(rotation)std::stable_sort(pool.begin(),pool.end(),[rotation](uint32_t a,uint32_t b){
    const auto appearances=[rotation](uint32_t id){return id<NxtBookingPolicy::kIds?rotation->appearances[id]:0u;};
    return appearances(a)<appearances(b);
   });
   weekly_tag=weekly_tag_partners.PickMatch(pool);
   if(!weekly_tag.empty())break;
  }
 }
}
StoryPlan UniverseRoadExtraPlan(PPCContext& context,uint8_t* b,uint32_t day,uint32_t count,uint32_t hosts,const std::vector<uint32_t>& reserved,const std::vector<uint32_t>& defended){
 auto roster=UniverseRosterPeople(context,b);const auto live=UniverseRosterDraft({});
 for(auto& p:roster)p.brand=RosterHome(live,p);
 auto races=Races(context,b,roster);
 std::erase_if(roster,[&](const auto& p){return p.brand>=3 || !(hosts&(1u<<p.brand)) || std::find(reserved.begin(),reserved.end(),p.id)!=reserved.end();});
 std::erase_if(races,[&](const auto& r){return std::find(defended.begin(),defended.end(),r.title)!=defended.end();});
 auto result=BuildStoryPpv(day,hosts,count,roster,races,{},{{day,hosts,true}},12,true);
 std::erase_if(races,[&](const auto& race){
  const auto contender=UniverseProtectedChallenger(context,b,race.title,day,true);
  const auto already_used=[&](auto id){return std::find(reserved.begin(),reserved.end(),id)!=reserved.end();};
  return already_used(race.holders[0]) || already_used(race.holders[1]) ||
         already_used(contender[0]) || already_used(contender[1]);
 });
 if(count && ReserveProtectedPpvDefenses(context,b,result,races,hosts,day,count)){
  FillProtectedPpvGaps(result,roster,hosts,count);
  StoryOrderPpv(result,races,12);
 }
 return result;
}
// Keep the native Rumble winner's WrestleMania challenge and main event.
// Prefer an ordinary undercard slot, then a lower-tier singles defense.
void UniverseWrestlemaniaWorld(PPCContext& context,uint8_t* b,uint32_t object){
 const auto day=Day(b);
 if(day>=100000 || day%336!=83 || !UniverseThirdBrandVisible() || Read(b,object)!=0x82032C58)return;
 const auto live=UniverseRosterDraft({});const auto title=live.shows[2].titles[0];
 if(title>=14 || UniverseTitleTag(title) || UniverseTitleWomen(title))return;
 for(unsigned slot=0;slot<6;++slot){const auto record=UniverseBookerRecord(object,slot);
  if(Read(b,record+8)==1 && (Read(b,record+12)&1u) && Read(b,record+4)==title)return;
 }
 const auto roster=UniverseRosterPeople(context,b);const auto holders=UniverseTitleHolderIds(context,b,title);
 for(unsigned pass=0;pass<2;++pass)for(unsigned slot=0;slot<5;++slot){const auto record=UniverseBookerRecord(object,slot);
  const bool titular=(Read(b,record+12)&1u)!=0;
  // Prefer an ordinary match; otherwise replace a lower-tier singles defense.
  // Every configured world defense and the native final slot stay protected.
  if(Read(b,record+8)!=1 || titular!=(pass==1) || Read(b,record+16)!=2 || Read(b,record)!=0)continue;
  if(titular && UniverseTitleClass(Read(b,record+4))==0)continue;
  std::set<uint32_t> used;
  for(unsigned other=0;other<6;++other)if(other!=slot){const auto r=UniverseBookerRecord(object,other);
   if(Read(b,r+8)!=1)continue;for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k)used.insert(Read(b,r+28+k*28));
  }
  std::vector<uint32_t> pool;
  for(const auto& p:roster)if(p.id<512 && !p.woman && RosterHome(live,p)==2 && !used.contains(p.id) &&
    UniverseTitleRosterAllows(context,b,p.id,title) && UniverseDivisionTitleAllows(context,b,live,2,p.id,title))pool.push_back(p.id);
  if(holders[0]<512){const auto holder=std::find(pool.begin(),pool.end(),holders[0]);if(holder==pool.end())continue;std::rotate(pool.begin(),holder,holder+1);}
  const auto division=UniverseTitleCandidates(context,b,title);
  const auto rank=[&](uint32_t id){for(size_t i=0;i<division.size();++i)if(division[i].id==id)return i;return division.size();};
  if(pool.size()<2)continue;
  std::stable_sort(pool.begin()+(holders[0]<512?1:0),pool.end(),[&](auto a,auto z){return rank(a)<rank(z);});
  Write(b,record+4,title);Write(b,record+12,Read(b,record+12)|1u);
  for(unsigned k=0;k<2;++k){Write(b,record+28+k*28,pool[k]);b[record+28+k*28+21]=0;}
  UNIVERSE_LOG_INFO("Universe WrestleMania: third-brand world title {} assigned undercard slot {}; native main event/challenge retained",title,slot);
  return;
 }
 REXLOG_WARN("Universe WrestleMania: third-brand world title {} has no safe singles undercard slot or unused contenders; native Road card preserved",title);
}
bool UniverseWrestlemaniaWorldDescriptor(uint8_t* b,uint32_t object,uint32_t entry,uint32_t index){
 const auto day=Day(b);
 if(day>=100000 || day%336!=83 || index>=6 || !templates_heap || !UniverseThirdBrandVisible() || Read(b,object)!=0x82032C58)return false;
 const auto title=UniverseRosterDraft({}).shows[2].titles[0],record=UniverseBookerRecord(object,index),source=Read(b,entry);
 if(title>=14 || !source || Read(b,record+8)!=1 || !(Read(b,record+12)&1u) || Read(b,record+4)!=title || Read(b,record+16)!=2)return false;
 const auto own=templates_heap+index*140;std::memmove(b+own,b+source,140);
 Write(b,own+8,24);Write(b,own+20,1);Write(b,own+16,1);
 for(unsigned k=0;k<6;++k){const auto person=own+28+k*4;b[person]=k<2?5:255;
  if(k<2){const auto id=Read(b,record+28+k*28);b[person+1]=0;b[person+2]=id>>8;b[person+3]=id;}}
 Write(b,entry,own);Write(b,entry+8,index);Write(b,entry+12,title);Write(b,entry+16,Read(b,record));return true;
}
int32_t UniverseStoryPlannedTitle(uint32_t index){return UniverseStoryPlanned(index)?plan.matches[index].title:-1;}
uint32_t UniverseStoryPlannedCount(){return uint32_t(plan.matches.size());}
uint32_t UniverseStoryAdoptPpvCount(){if(plan_show==5)plan_count=uint32_t(plan.matches.size());return plan_count;}
bool UniverseStoryPlanned(uint32_t index){return index<plan.matches.size()&&!plan.matches[index].people.empty();}
static bool ApplyProtectedNativeShape(PPCContext& context,uint8_t* b,uint32_t object,uint32_t index,
                                      StoryMatch& match,uint32_t shape,bool woman){
 const bool team=UniverseTitleTag(match.protected_title);
 const bool tag_shape=shape==4 || shape==7;
 const bool free_for_all=shape==8 || shape==9;
 const auto minimum=team?4u:2u;
 if(match.people.size()!=minimum || (!tag_shape && !free_for_all) || (tag_shape && match.title>=0) ||
    (team && shape!=7))return false;
 const auto count=shape==7?6u:shape==8?3u:4u;
 const auto roster=UniverseRosterPeople(context,b);
 const auto live=UniverseRosterDraft({});
 const auto division=UniverseRosterDivision(context,b,match.protected_title,live,roster);
 const auto champion=UniverseTitleHolderIds(context,b,match.protected_title);
 const auto weekly=match.title<0;
 const auto history=weekly?UniverseWeeklyOpponents(b,match.brand,plan_day,{match.people[0],team?match.people[1]:512}):std::array<uint32_t,512>{};
 const auto reserved=[&](uint32_t id){
  for(size_t slot=0;slot<plan.matches.size();++slot)if(slot!=index){
   const auto& people=plan.matches[slot].people;
   if(std::find(people.begin(),people.end(),id)!=people.end())return true;
  }
  for(uint32_t slot=0;slot<index;++slot){
   const auto previous=UniverseBookerRecord(object,slot);
   if(Read(b,previous+8)!=1)continue;
   for(uint32_t i=0;i<std::min(Read(b,previous+16),6u);++i)
    if(Read(b,previous+28+i*28)==id && !Read(b,previous+40+i*28))return true;
  }
  return false;
 };
 std::vector<uint32_t> available;
 for(const auto& p:roster)
  if(p.id<512 && p.woman==woman && RosterHome(live,p)==match.brand &&
     ((p.id!=champion[0] && p.id!=champion[1]) || !weekly) &&
     std::find(match.people.begin(),match.people.end(),p.id)==match.people.end() &&
     std::find(division.begin(),division.end(),p.id)!=division.end() &&
     UniverseTitleRosterAllows(context,b,p.id,match.protected_title) && !reserved(p.id))available.push_back(p.id);
 if(available.size()<count-minimum)return false;
 const auto order=[&](uint32_t id){
  return std::tuple{history[id],std::abs(int(StoryOverall(b,id))-int(StoryOverall(b,match.people[0]))),
                    (id*37+plan_day*11)%521};
 };
 std::sort(available.begin(),available.end(),[&](auto a,auto z){return order(a)<order(z);});
 if(team)match.people={match.people[0],match.people[1],available[1],match.people[2],match.people[3],available[0]};
 else if(shape==7)match.people={match.people[0],available[2],available[3],match.people[1],available[0],available[1]};
 else if(tag_shape)match.people={match.people[0],available[1],match.people[1],available[0]};
 else for(uint32_t i=0;i<count-2;++i)match.people.push_back(available[i]);
 match.free_for_all=free_for_all;
 return true;
}
static bool PreserveNativeContenderTemplate(StoryPlan& booking,uint32_t index){
 if(index>=booking.matches.size() || booking.matches[index].people.empty())return true;
 auto& planned=booking.matches[index];
 if(planned.protected_title<14){
  auto later=std::find_if(booking.matches.begin()+index+1,booking.matches.end(),[](const auto& match){
   return match.title<0 && match.protected_title>=14 && !match.rivalry;
  });
  if(later!=booking.matches.end())*later=std::move(planned);
  else if(planned.title>=0)return false;
 }
 planned={};
 return true;
}
bool UniverseStoryDescriptor(PPCContext& context,uint8_t* b,uint32_t object,uint32_t entry,uint32_t index){
 if(PpvNativeRoadDate(Day(b)) || building_descriptor||index>=kUniversePpvMax||!Read(b,entry))return false;
 if(plan_show==5 && plan_day!=Day(b))return false;
 const auto original=Read(b,entry);
 if(Read(b,original+24)==kNativeContenderChallenge && PreserveNativeContenderTemplate(plan,index))return false;
 if(!UniverseStoryPlanned(index)){
  if(weekly_tag.empty() || index+1>=plan_count)return false;
  constexpr uint32_t normal=0,tag_shape=4,tag_rule=3;
  const auto category=Read(b,original+8);
  const auto shape=Read(b,original+20);
  if(shape==tag_shape && Read(b,entry+16)==tag_rule){weekly_tag.clear();return false;}
  if(category>8 || shape!=2 || Read(b,original+16)!=normal)return false;
  const auto own=templates_heap+index*140;
  std::memcpy(b+own,b+original,140);
  Write(b,own+8,4);
  Write(b,own+20,tag_shape);
  for(unsigned i=0;i<6;++i){
   const auto person=own+28+i*4;
   if(i<weekly_tag.size()){
    b[person]=5;b[person+1]=0;b[person+2]=weekly_tag[i]>>8;b[person+3]=weekly_tag[i];
   }else b[person]=255;
  }
  Write(b,entry,own);Write(b,entry+12,255);Write(b,entry+16,tag_rule);
  weekly_tag.clear();
  UNIVERSE_LOG_INFO("Universe booking: show {} slot {} became a tag match",plan_show,index);
  return true;
 }
 auto& match=plan.matches[index];uint32_t desired=uint32_t(match.people.size());
 const bool protected_match=match.protected_title<14;
 if(!protected_match && !planned_weekly_card && plan_show!=5 && plan_show!=4 && !(match.title>=0 && UniverseTitleTag(match.title) && (UniverseTitleOwningBrands(match.title)&(UniverseTitleOwningBrands(match.title)-1)))){auto c=context;c.r3.u64=Read(b,original+8);sub_825CE258(c,b);if(c.r3.u32==1)return false;}
 auto gender=context;gender.r3.u64=match.people[0];sub_828B6950(gender,b);const bool woman=gender.r3.u32==1;
 // Follow the original selected template's multi-person variety, rather than
 // replacing its triple threat/fatal four-way with the planner's singles/tag.
 const auto native_shape=Read(b,original+20);
 if(protected_match && ApplyProtectedNativeShape(context,b,object,index,match,native_shape,woman)){
  desired=uint32_t(match.people.size());
  UNIVERSE_LOG_INFO("Universe contender route: day {} title {} slot {} retains native shape {}",plan_day,match.protected_title,index,native_shape);
 }
 if(!protected_match && !match.free_for_all && (native_shape==8 || native_shape==9) && !match.rivalry && match.billing<200 &&
    (desired==2 || (desired==4 && match.title<0)) && (match.title<0 || !UniverseTitleTag(match.title))){
  const uint32_t target=native_shape==8?3u:4u;auto chosen=match.people;if(chosen.size()>target)chosen.resize(target);
  const auto live=UniverseRosterDraft({});const auto settings=UniversePpvSettings();const auto setting=PpvAt(settings,plan_day);
  const auto hosts=plan_show==5?(setting?setting->hosts:UniverseMajorBrandMask()):1u<<match.brand;
  const auto people=UniverseRosterPeople(context,b);
  const auto division=match.title>=0?UniverseRosterDivision(context,b,match.title,live,people):std::vector<uint32_t>{};
  for(const auto& p:people){if(chosen.size()>=target)break;const auto home=RosterHome(live,p);
   if(p.id>=512 || p.woman!=woman || home>=3 || home!=match.brand || !(hosts&(1u<<home)) || std::find(chosen.begin(),chosen.end(),p.id)!=chosen.end())continue;
   if(match.title>=0 && (std::find(division.begin(),division.end(),p.id)==division.end() || !UniverseTitleRosterAllows(context,b,p.id,match.title)))continue;
   bool used=false;for(size_t slot=0;slot<plan.matches.size();++slot)if(slot!=index)for(auto id:plan.matches[slot].people)used|=id==p.id;
   if(!used)chosen.push_back(p.id);
  }
  if(chosen.size()==target){match.people=std::move(chosen);match.free_for_all=true;desired=target;UNIVERSE_LOG_INFO("Universe native variety: day {} show {} slot {} retained native {}-person singles format",plan_day,plan_show,index,target);}
 }

 const bool prefer_standard=!protected_match && planned_weekly_card && match.title<0 && desired==2;
 const auto fits=[&](uint32_t source,bool standard=false){
  if(!source)return false;
  auto c=context;c.r3.u64=Read(b,source+20);sub_825BCD08(c,b);const auto category=Read(b,source+8);
  if(c.r3.u32!=desired || (match.free_for_all && Read(b,source+20)!=(desired==3?8u:9u)))return false;
  if(protected_match && !match.free_for_all && desired==4 && Read(b,source+20)!=4)return false;
  if(protected_match && match.title<0 && desired==6 && Read(b,source+20)!=7)return false;
  // The template stores variant 1 and shape 1 for a normal singles bout.
  // The rule used by the booker is resolved separately (rule 0).
  if(standard && (Read(b,source+20)!=1 || Read(b,source+16)!=1 || category>8))return false;
  bool women_template=category==10||category==13;
  for(uint32_t person=0;person<desired && person<6;++person){const auto p=source+28+person*4;
   if(b[p]==5){const auto id=uint32_t(b[p+2])<<8|b[p+3];if(id>=512)return false;auto gender=context;gender.r3.u64=id;sub_828B6950(gender,b);if((gender.r3.u32==1)!=woman)return false;}
  }
  // Generic weekly templates have no gender restriction once all selectors
  // are replaced with the planned IDs. Title templates have a fixed division.
  if(category>=9 && category<=15 && woman!=women_template)return false;
  return true;
 };
 uint32_t chosen=fits(original,prefer_standard)?original:0;
 // The nine random/native selections can repeat the same few variants. Scan
 // every real descriptor in the loaded weekly catalog before falling back.
 const auto find_template=[&](uint32_t table_id,bool standard){
  auto catalog=context;catalog.r3.u64=table_id;sub_825B6098(catalog,b);
  const auto table=catalog.r3.u32;
  if(table){const auto groups=Read(b,table+4);uint32_t cursor=table+8;
   if(groups<=64)for(uint32_t group=0;group<groups && !chosen;++group){
    const uint32_t weeks=uint32_t(b[cursor+2])<<8|b[cursor+3];cursor+=8;
    if(weeks>64)break;
    for(uint32_t week=0;week<weeks && !chosen;++week){const auto n=Read(b,cursor);cursor+=4;if(n>4096){group=groups;break;}
     for(uint32_t variant=0;variant<n;++variant){const auto source=cursor+variant*140;
      if(!fits(source,standard))continue;
      auto rule=context;rule.r3.u64=Read(b,source+16);rule.r4.u64=Read(b,source+20);sub_825BCE08(rule,b);
      if(rule.r3.u32>=119)continue;
      Write(b,entry+16,rule.r3.u32);return source;
     }
     cursor+=n*140;
    }
   }
  }
  return 0u;
 };
 if(!chosen && prefer_standard){
  chosen=find_template(12,true);
  if(!chosen && plan_show==4)chosen=find_template(13,true);
  if(!chosen && fits(original))chosen=original;
 }
 if(!chosen)chosen=find_template(12,false);

 const auto scratch=templates_heap+kUniversePpvMax*140;
 building_descriptor=true;
 for(uint32_t attempt=0;!chosen&&attempt<9;++attempt){auto c=context;c.r3.u64=object;c.r4.u64=scratch;
  if(plan_show==5 && attempt<6){c.r5.u64=attempt;__imp__sub_825C7A48(c,b);}else{c.r5.u64=attempt%3;c.r6.u64=match.brand==2?1:match.brand+1;__imp__sub_825C7848(c,b);}
  const auto source=Read(b,scratch);if(source&&fits(source)){chosen=source;Write(b,entry+16,Read(b,scratch+16));}
 }
 building_descriptor=false;
 if(!chosen && desired==6)chosen=original;
 if(!chosen && desired==4 && !match.free_for_all && (Read(b,original+20)==1 || Read(b,original+20)==2) && Read(b,original+8)<=8)chosen=original; // converted to tag below
 if(!chosen){status="A planned match has no compatible native template. Native fallback retained.";REXLOG_WARN("Universe booking: show {} slot {} ({} people) has no compatible template",plan_show,index,desired);return false;}
 if(plan_show==4)UNIVERSE_LOG_INFO("Universe third show: slot {} uses planned Superstars",index);
 const auto own=templates_heap+index*140;std::memcpy(b+own,b+chosen,140);
 uint32_t category=4;
 if(protected_match && match.title<0 && chosen==original){
  auto native=context;native.r3.u64=Read(b,original+8);sub_825CE258(native,b);
  if(native.r3.u32!=1)category=Read(b,original+8);
 }
 if(match.title>=0){const auto slots=match.brand==2?UniverseRosterDraft({}).shows[2].titles:UniverseTitlesFor(match.brand+1);auto role=std::find(slots.begin(),slots.end(),uint32_t(match.title));if(role==slots.end())return false;
  const auto r=unsigned(role-slots.begin());category=r==0?(match.brand?14:11):r==1?(match.brand?12:9):r==2?15:(match.brand?13:10);
 }
 Write(b,own+8,category);
 if(desired==6 && plan_show==5){const auto settings=UniversePpvSettings();const auto setting=PpvAt(settings,plan_day);const auto theme=setting?setting->template_month:(plan_day/28)%12;Write(b,own+20,theme==1?13:7);Write(b,own+16,theme==1?15:0);Write(b,entry+16,theme==1?0x27:theme==10?0x0B:0x08);}
 if(desired==4 && !match.free_for_all && (match.title<0 || UniverseTitleTag(match.title)) &&
    (!protected_match || Read(b,chosen+20)!=4)){Write(b,own+20,4);Write(b,own+16,0);Write(b,entry+16,3);}
 for(unsigned i=0;i<6;++i){const auto p=own+28+i*4;if(i<desired){b[p]=5;b[p+1]=0;b[p+2]=match.people[i]>>8;b[p+3]=match.people[i];}else b[p]=255;}
 Write(b,entry,own);Write(b,entry+12,match.title<0?255:uint32_t(match.title));Write(b,entry+8,index);
 if(match.title>=0){const bool tag=UniverseTitleTag(match.title);const auto offset=tag?2u:1u;
  for(uint32_t s=0;s<(tag?2u:1u);++s)if(offset+s<match.people.size())if(const auto row=UniverseTitleContender(match.title,s)){b[row]=match.people[offset+s]>>8;b[row+1]=match.people[offset+s];}
 }
 return true;
}
static bool WeeklyTeamsAllowed(const uint8_t* b,uint32_t record,uint32_t count){
 std::array<uint32_t,6> people{},sides{};
 size_t size=0;
 for(uint32_t i=0;i<count;++i){
  const auto member=record+28+i*28;
  if(Read(b,member+12))continue;
  people[size]=Read(b,member);
  sides[size++]=Read(b,member+4);
 }
 return weekly_tag_partners.AllowsSides(std::span(people).first(size),std::span(sides).first(size));
}

// Keep the generated match type, teams and stipulation. Only reassign the
// competitor positions of regular, same-brand men's non-title bouts.
static void ApplyBookingDivisions(PPCContext& context,uint8_t* b,uint32_t object,
                                  const UniverseRosterPlan& live,const std::vector<StoryPerson>& roster,
                                  const std::set<uint32_t>& used){
 struct Bout {
  uint32_t slot;
  std::vector<uint32_t> addresses;
  std::vector<uint32_t> people;
 };
 std::array<std::vector<Bout>,3> bouts;
 std::array<uint32_t,512> homes,roles;
 homes.fill(3);roles.fill(2);
 for(uint32_t home=0;home<3;++home){
  if(!live.divisions[home].enabled || live.shows[home].kind!=RosterShowKind::Major)continue;
  const auto champs=UniverseDivisionChampions(context,b,live,home);
  for(const auto& p:roster)if(p.id<512 && !p.woman && RosterHome(live,p)==home){
   const auto role=UniverseDivisionFor(live.divisions[home],p,champs);
   if(role==RosterDivision::Unassigned)continue;
   homes[p.id]=home;roles[p.id]=uint32_t(role);
  }
 }
 for(uint32_t slot=0;slot<std::min(plan_count,kUniversePpvMax);++slot){
  const auto record=UniverseBookerRecord(object,slot);
  const auto count=Read(b,record+16);
  if(Read(b,record+8)!=1 || (Read(b,record+12)&1u) ||
     b[record+24]==kNativeContenderChallenge || count<2 || count>6)continue;
  if(slot<plan.matches.size() && (plan.matches[slot].tournament || plan.matches[slot].billing>=200 || plan.matches[slot].protected_title<14))continue;
  Bout bout{slot,{},{}};
  for(uint32_t i=0;i<count;++i){
   const auto at=record+28+i*28;
   if(Read(b,at+12))continue;
   bout.addresses.push_back(at);bout.people.push_back(Read(b,at));
  }
  if(bout.people.size()<2 || bout.people.front()>=512)continue;
  if(weekly_booking){
   // These wrestlers are reserved for their whole side by the tag policy.
   std::set<uint32_t> sides;
   for(auto address:bout.addresses)sides.insert(Read(b,address+4));
   if(sides.size()<bout.addresses.size())continue;
  }
  const auto home=homes[bout.people.front()];
  if(home>=3 || std::any_of(bout.people.begin(),bout.people.end(),[&](uint32_t id){return id>=512 || homes[id]!=home;}))continue;
  bouts[home].push_back(std::move(bout));
 }
 for(uint32_t home=0;home<3;++home){
  auto& matches=bouts[home];if(matches.empty())continue;
  std::array<std::vector<uint32_t>,2> pools;
  // Prefer booked wrestlers. Unused candidates only fill holes when the
  // original lineup cannot be rearranged to fit a division.
  for(const auto& match:matches)for(auto id:match.people)pools[roles[id]].push_back(id);
  for(const auto& p:roster)if(p.id<512 && homes[p.id]==home && !used.contains(p.id) &&
      std::find(pools[roles[p.id]].begin(),pools[roles[p.id]].end(),p.id)==pools[roles[p.id]].end()){
   auto call=context;call.r3.u64=p.id;call.r4.u64=1;sub_825B75A8(call,b);
   if(call.r3.u32==1)pools[roles[p.id]].push_back(p.id);
  }
  std::stable_sort(matches.begin(),matches.end(),[](const auto& a,const auto& z){return a.people.size()>z.people.size();});
  for(auto& match:matches){
   const auto size=match.people.size();
   const auto roll=((plan_day+1u)*2654435761u)^((match.slot+1u)*2246822519u)^((home+1u)*3266489917u);
   const bool crossover=(roll^(roll>>16))%100<kDivisionCrossoverPercent;
   const auto preferred=roles[match.people.front()];
   std::array<size_t,2> take{};
   if(crossover && !pools[0].empty() && !pools[1].empty() && pools[0].size()+pools[1].size()>=size){
    take[preferred]=std::min(size-1,pools[preferred].size());
    take[1-preferred]=size-take[preferred];
    if(take[1-preferred]>pools[1-preferred].size()){
     take[1-preferred]=pools[1-preferred].size();take[preferred]=size-take[1-preferred];
    }
   }else if(pools[preferred].size()>=size)take[preferred]=size;
   else if(pools[1-preferred].size()>=size)take[1-preferred]=size;
   else if(live.divisions[home].combine_when_short && pools[0].size()+pools[1].size()>=size){
    take[preferred]=pools[preferred].size();take[1-preferred]=size-take[preferred];
    REXLOG_WARN("Universe divisions: day {} show {} slot {} combined brand {} divisions because neither could fill the bout",plan_day,plan_show,match.slot,home);
   }else{
    Write(b,UniverseBookerRecord(object,match.slot)+8,0);
    REXLOG_WARN("Universe divisions: day {} show {} slot {} withheld, brand {} has no compatible division lineup",plan_day,plan_show,match.slot,home);
    continue;
   }
   std::vector<uint32_t> selected;
   const auto pick=[&](uint32_t id){
    const auto role=roles[id];
    if(!take[role])return;
    auto& pool=pools[role];const auto at=std::find(pool.begin(),pool.end(),id);
    if(at==pool.end())return;
    selected.push_back(id);pool.erase(at);--take[role];
   };
   for(auto id:match.people)pick(id);
   for(uint32_t role=0;role<2;++role)while(take[role])pick(pools[role].front());
   // Keep each original wrestler in the same position when possible.
   size_t next=0;
   for(size_t i=0;i<size;++i){
    if(std::find(selected.begin(),selected.end(),match.people[i])!=selected.end())continue;
    while(std::find(match.people.begin(),match.people.end(),selected[next])!=match.people.end())++next;
    Write(b,match.addresses[i],selected[next++]);b[match.addresses[i]+21]=0;
   }
  }
 }
}

// Last safety pass over the actual native booker output, before serialization.
// Install tournament bouts before the final native eligibility pass. The
// serializer consumes these ordinary singles records just like the rest.
static void PlanTournamentCard(uint8_t* b,uint32_t object,const std::vector<StoryPerson>& roster,
                               uint32_t hosts){
 const auto bouts=UniverseTournamentBouts(plan_day,plan_show);
 if(bouts.empty() || !hosts)return;
 plan.matches.resize(plan_count);
 std::set<uint32_t> protected_people;
 std::vector<bool> protected_slots(plan_count);
 for(uint32_t i=0;i<plan_count;++i){
  const auto& match=plan.matches[i];
  const auto native=UniverseBookerRecord(object,i);
  if(!native){protected_slots[i]=true;continue;}
  protected_slots[i]=match.title>=0 || match.protected_title<14 || match.rivalry ||
                     (Read(b,native+8)==1 && (Read(b,native+12)&1u));
  if(!protected_slots[i])continue;
  protected_people.insert(match.people.begin(),match.people.end());
  for(uint32_t k=0;k<std::min(Read(b,native+16),6u);++k)
   protected_people.insert(Read(b,native+28+k*28));
 }
 const auto last=plan_count-1;
 const bool awaiting_final=plan_show==5 && UniverseTournamentAwaitingFinal(plan_day);
 const auto open_main_event=[&](){
  if(!protected_slots[last])return true;
  for(uint32_t i=0;i<last;++i)if(!protected_slots[i]){
   const auto from=UniverseBookerRecord(object,last),to=UniverseBookerRecord(object,i);
   if(!from || !to)return false;
   std::swap_ranges(b+from,b+from+868,b+to);
   std::swap(plan.matches[i],plan.matches[last]);
   protected_slots[i]=true;
   protected_slots[last]=false;
   return true;
  }
  return false;
 };
 for(const auto& bout:bouts){
  const auto eligible=[&](uint32_t id){
   const auto person=std::ranges::find(roster,id,&StoryPerson::id);
   return !protected_people.contains(id) && person!=roster.end() &&
    ((person->brand<3 && (hosts&(1u<<person->brand))) || IsTournamentGuest(id,plan_day,plan_show));
  };
  if(!std::ranges::all_of(bout.people,eligible)){
   REXLOG_WARN("Universe tournament: protected-card conflict or ineligible entrant for {} on day {}",bout.label,plan_day);
   continue;
  }
  std::optional<uint32_t> slot;
  if(bout.placement==TournamentPlacement::MainEvent){
   if(open_main_event())slot=last;
  }else for(uint32_t i=0;i+1<plan_count;++i)if(!protected_slots[i]){slot=i;break;}
  if(!slot){
   REXLOG_WARN("Universe tournament: no safe slot for {} on day {}, show {}",bout.label,plan_day,plan_show);
   continue;
  }
  auto& match=plan.matches[*slot];
  match={};match.people.assign(bout.people.begin(),bout.people.end());
  match.brand=plan_show==1?0:plan_show==2?1:plan_show==4?2:std::countr_zero(hosts);
  match.tournament=true;protected_slots[*slot]=true;
  protected_people.insert(bout.people.begin(),bout.people.end());
  REXLOG_INFO("Universe tournament: booked day {}, show {}, slot {}, {} vs {}",plan_day,plan_show,*slot,bout.people[0],bout.people[1]);
 }
 if(awaiting_final){
  if(open_main_event())REXLOG_INFO("Universe tournament: PPV main-event slot ready for the finalists on day {}",plan_day);
  else REXLOG_WARN("Universe tournament: no flexible PPV main-event slot for day {}",plan_day);
 }
}

// A descriptor fallback must never introduce foreign or repeated wrestlers.
void UniverseStoryValidateBooking(PPCContext& context,uint8_t* b,uint32_t object){
 if(PpvNativeRoadDate(Day(b)) || plan_day!=Day(b) || !plan_show || !plan_count)return;
 auto roster=UniverseRosterPeople(context,b);const auto live=UniverseRosterDraft({});
 for(auto& person:roster)person.brand=RosterHome(live,person);
 uint32_t hosts=0;bool championship_night=false,chamber_event=false;
 if(plan_show==5){const auto settings=UniversePpvSettings();const auto event=PpvAt(settings,plan_day);hosts=event?event->hosts:UniverseMajorBrandMask();const auto theme=event?event->template_month:(plan_day/28)%12;championship_night=theme==6;chamber_event=theme==1;}
 else {const auto slot=CalendarShowIndex(plan_show);if(slot<0)return;hosts=live.shows[slot].kind==RosterShowKind::Minor?live.shows[slot].sources:1u<<slot;}
 PlanTournamentCard(b,object,roster,hosts);
 const auto rumble_winner=chamber_event?UniverseRoadWinner(b,plan_day):512u;
 const auto rumble_home=rumble_winner<512?UniverseTitleRosterHome(context,b,rumble_winner):3u;
 const auto rumble_world=rumble_home<3?live.shows[rumble_home].titles[0]:255u;
 std::set<uint32_t> used;
 for(uint32_t slot=0;slot<std::min(plan_count,kUniversePpvMax);++slot){
  const auto record=UniverseBookerRecord(object,slot);
  const bool planned=slot<plan.matches.size() && !plan.matches[slot].people.empty();
  const bool tournament=planned && plan.matches[slot].tournament;
  const bool native_challenge=!planned && b[record+24]==kNativeContenderChallenge;
  auto count=Read(b,record+16);
  if(!planned && (Read(b,record+8)!=1 || count<2 || count>6))continue;
  if(planned_weekly_card && !planned && !native_challenge){Write(b,record+8,0);continue;}
  auto title=planned?(plan.matches[slot].title>=0?uint32_t(plan.matches[slot].title):255u):(Read(b,record+12)&1u)?Read(b,record+4):255u;
  const auto owners=title<14?UniverseTitleOwningBrands(title):0;
  if(plan_show!=5 && title<14 && UniverseTitleTag(title) && (owners&(owners-1)) &&
     (!planned || plan.matches[slot].protected_title!=title)){
   title=255;
   if(!planned){Write(b,record+4,255);Write(b,record+12,Read(b,record+12)&~1u);}
  }
  if(planned){Write(b,record+4,title);Write(b,record+12,(Read(b,record+12)&~1u)|(title<14?1u:0u));}
  uint32_t sample=planned?plan.matches[slot].people.front():Read(b,record+28);
  auto gender=context;gender.r3.u64=0;if(sample<512){gender.r3.u64=sample;sub_828B6950(gender,b);}
  bool woman=title<14?UniverseTitleWomen(title):gender.r3.u32==1;
  const auto holders=championship_night&&title<14?UniverseTitleHolderIds(context,b,title):std::array<uint32_t,2>{512,512};
  std::vector<uint32_t> selected;bool repairing=false;
  const auto visiting_contender=title<14?UniverseEarnedDivisionChallenger(context,b,title):512u;
  const auto earned_weekly=title<14 && plan_show!=5 && planned && plan.matches[slot].billing==250?
      UniverseEarnedWeeklyDefense(context,b,title,plan_day,plan.matches[slot].brand):UniverseRankEntry{512,512};
  const auto eligible=[&](uint32_t id){
   for(size_t later=slot+1;later<plan.matches.size();++later){
    const auto& promised=plan.matches[later];
    if((promised.protected_title<14 || promised.tournament) &&
       std::find(promised.people.begin(),promised.people.end(),id)!=promised.people.end())return false;
   }
   if(id==rumble_winner && title<14 && title==rumble_world &&
      (count==6 || (planned && plan.matches[slot].people.size()==6)))return false;
   const bool defending=championship_night&&planned&&title<14&&(id==holders[0]||id==holders[1])&&std::find(plan.matches[slot].people.begin(),plan.matches[slot].people.end(),id)!=plan.matches[slot].people.end();
   const auto found=std::find_if(roster.begin(),roster.end(),[&](const auto& p){return p.id==id;});
   if(found==roster.end() || id>=512 || found->woman!=woman || (used.contains(id)&&!defending) || std::find(selected.begin(),selected.end(),id)!=selected.end())return false;
   if(tournament)return std::ranges::find(plan.matches[slot].people,id)!=plan.matches[slot].people.end();
   if(planned_weekly_card && planned && !repairing && std::find(plan.matches[slot].people.begin(),plan.matches[slot].people.end(),id)==plan.matches[slot].people.end())return false;
   const auto home=RosterHome(live,*found);
   const bool shared_tag=title<14 && UniverseTitleTag(title) && (UniverseTitleOwningBrands(title)&(UniverseTitleOwningBrands(title)-1));
   const bool showcase=planned && plan.matches[slot].billing>=200 && plan.matches[slot].title<0;
   const auto match_home=planned?plan.matches[slot].brand:UniverseTitleRosterHome(context,b,sample);
   if(plan_show==5 && !shared_tag && !showcase && home!=match_home)return false;
   // A shared belt permits a visitor only for that specific belt.
   if(title<14){
    if(!(UniverseTitleOwningBrands(title)&hosts))return false;
    const bool earned_weekly_visitor=plan_show!=5 && planned && plan.matches[slot].billing==250 &&
        home<3 && (owners&(1u<<home));
    if((home>=3 || !(hosts&(1u<<home))) && !UniverseTitleTag(title) && !earned_weekly_visitor)return false;
    return UniverseTitleRosterAllows(context,b,id,title) && UniverseTitleGenderAllows(context,b,id,title) &&
           (id==visiting_contender || id==earned_weekly[0] || id==earned_weekly[1] ||
            UniverseDivisionTitleAllows(context,b,live,home,id,title));
   }
   return home<3 && (hosts&(1u<<home));
  };
  // A native template fallback may contain four people although the plan
  // reserved only two. Restore the feasible planned bout before trying to
  // replace individual entrants; never spend another bout's reserved people.
  const auto rebuild=[&](const std::vector<uint32_t>& ids,uint32_t belt){
   auto init=context;init.r3.u64=record;sub_825C6B78(init,b);
   Write(b,record,ids.size()==4?3u:0u);Write(b,record+4,belt);
   Write(b,record+8,1);Write(b,record+12,belt<14?1u:0u);Write(b,record+16,uint32_t(ids.size()));
   for(unsigned k=0;k<ids.size();++k){Write(b,record+28+k*28,ids[k]);Write(b,record+32+k*28,ids.size()==4?k/2:k);Write(b,record+40+k*28,0);}
  };
  if(planned && !plan.matches[slot].free_for_all && (plan.matches[slot].people.size()==2 || plan.matches[slot].people.size()==4)){
   const auto& ids=plan.matches[slot].people;bool safe=true;
   for(auto id:ids){if(!eligible(id)){safe=false;break;}selected.push_back(id);}
   selected.clear();
   bool mismatch=Read(b,record+8)!=1 || count!=ids.size();
   if(!mismatch && plan.matches[slot].protected_title<14){
    // The native booker can reorder entrants within a match or team. Keep
    // its record and event fields when the planned wrestlers are all there.
    std::array<uint32_t,4> sides{};
    for(unsigned k=0;k<ids.size();++k){
     const auto id=Read(b,record+28+k*28);
     const auto at=std::find(ids.begin(),ids.end(),id);
     if(at==ids.end() || Read(b,record+40+k*28) ||
        std::find(selected.begin(),selected.end(),id)!=selected.end()){mismatch=true;break;}
     sides[at-ids.begin()]=Read(b,record+32+k*28);selected.push_back(id);
    }
    if(!mismatch && ids.size()==4)mismatch=sides[0]!=sides[1] || sides[2]!=sides[3] || sides[0]==sides[2];
    selected.clear();
   }else if(!mismatch)for(unsigned k=0;k<ids.size();++k)mismatch|=Read(b,record+28+k*28)!=ids[k] || Read(b,record+40+k*28)!=0;
   if(safe && (mismatch || tournament)){rebuild(ids,title);count=uint32_t(ids.size());REXLOG_WARN("Universe booking: day {} show {} slot {} restored exact planned {}-person bout after native fallback",plan_day,plan_show,slot,count);}
  }
  bool valid=count>=2 && count<=6;
  const auto prior_used=used;
  for(uint32_t member=0;valid && member<count;++member){const auto address=record+28+member*28;
   if(Read(b,address+12))continue; // native manager, not a competing wrestler
   const auto id=Read(b,address);uint32_t replacement=id;
   if(!eligible(id)){
    replacement=512;
    if(planned)for(auto desired:plan.matches[slot].people)if(eligible(desired) && std::find(selected.begin(),selected.end(),desired)==selected.end()){replacement=desired;break;}
    if(replacement>=512)for(const auto& person:roster){if(!eligible(person.id))continue;
     bool reserved=false;for(size_t later=slot+1;later<plan.matches.size();++later)for(auto future:plan.matches[later].people)reserved|=future==person.id;
     if(!reserved){replacement=person.id;break;}
    }
    if(replacement>=512){valid=false;break;}
    Write(b,address,replacement);b[address+21]=0;
    REXLOG_WARN("Universe booking: day {} show {} slot {} replaced ineligible/repeated participant {} with {}",plan_day,plan_show,slot,id,replacement);
   }
   used.insert(replacement);selected.push_back(replacement);
  }
  const bool invalid_weekly_team=weekly_booking && count>=2 && count<=6 &&
                                 !WeeklyTeamsAllowed(b,record,count);
  if(invalid_weekly_team){
   valid=false;
   REXLOG_WARN("Universe booking: day {} show {} slot {} rejected incompatible tag teammates",plan_day,plan_show,slot);
  }
  if(!valid && !tournament && title>=14 && (!native_challenge || invalid_weekly_team)){
   used=prior_used;selected.clear();repairing=true;
   // Last resort is an ordinary same-gender singles bout. Keep every future
   // planned entrant reserved and never turn a missing title defense into one.
   const bool original_gender=woman;
   for(unsigned attempt=0;attempt<2 && selected.size()<2;++attempt){
    woman=attempt?!original_gender:original_gender;selected.clear();
    for(const auto& person:roster){
     bool reserved=false;for(size_t later=slot+1;later<plan.matches.size();++later)for(auto future:plan.matches[later].people)reserved|=future==person.id;
     if(!reserved && eligible(person.id)){selected.push_back(person.id);if(selected.size()==2)break;}
    }
   }
   if(selected.size()==2){rebuild(selected,255);for(auto id:selected)used.insert(id);valid=true;
    if(planned){plan.matches[slot].people=selected;plan.matches[slot].free_for_all=false;}
    REXLOG_WARN("Universe booking: day {} show {} slot {} recovered as compatible singles",plan_day,plan_show,slot);
   }
  }
  if(!valid){used=prior_used;Write(b,record+8,0);REXLOG_ERROR("Universe booking: day {} show {} slot {} has no safe unused replacement; match withheld",plan_day,plan_show,slot);}
 }
 ApplyBookingDivisions(context,b,object,live,roster,used);
 const uint32_t limit=std::min(plan_count,kUniversePpvMax);
 std::array<unsigned,512> appearances{};
 bool has_tag=false;
 for(uint32_t slot=0;slot<limit;++slot){
  const auto record=UniverseBookerRecord(object,slot);
  if(!record || Read(b,record+8)!=1)continue;
  uint32_t sides[2]{};
  const auto count=std::min(Read(b,record+16),6u);
  for(uint32_t i=0;i<count;++i){
   const auto member=record+28+i*28;
   const auto id=Read(b,member),side=Read(b,member+4);
   if(id<512)++appearances[id];
   if(!Read(b,member+12) && side<2)++sides[side];
  }
  has_tag|=sides[0]>=2 && sides[1]>=2;
 }
 // The native RAW/SD booker can simply leave a descriptor empty, especially
 // when early templates reserve four people. Fill only ordinary weekly gaps
 // from the remaining eligible roster, after title/contender validation.
 const int weekly_brand=CalendarShowIndex(plan_show);
 if(weekly_brand>=0 && live.shows[weekly_brand].kind==RosterShowKind::Major){
  std::array<std::vector<uint32_t>,2> free;
  for(const auto& person:roster){
   if(person.id>=512 || person.brand!=uint32_t(weekly_brand) || appearances[person.id])continue;
   ++appearances[person.id]; // Deduplicate the roster pool.
   free[person.woman].push_back(person.id);
  }
  for(uint32_t slot=0;slot<limit;++slot){
   const auto record=UniverseBookerRecord(object,slot);
   if(!record || Read(b,record+8)==1 || b[record+24]==kNativeContenderChallenge)continue;
   if(slot<plan.matches.size()){
    const auto& match=plan.matches[slot];
    if(match.tournament || match.rivalry || match.title>=0 || match.protected_title<14 || match.billing>=200)continue;
   }
   auto& pool=free[free[0].size()>=free[1].size()?0:1];
   if(pool.size()<2)break;
   const auto a=pool.back();pool.pop_back();
   const auto z=pool.back();pool.pop_back();
   auto init=context;init.r3.u64=record;sub_825C6B78(init,b);
   Write(b,record,0);Write(b,record+4,255);Write(b,record+8,1);Write(b,record+12,0);Write(b,record+16,2);
   Write(b,record+28,a);Write(b,record+32,0);Write(b,record+40,0);
   Write(b,record+56,z);Write(b,record+60,1);Write(b,record+68,0);
   if(slot<plan.matches.size())plan.matches[slot]={{a,z},-1,uint32_t(weekly_brand),0,0};
   UNIVERSE_LOG_INFO("Universe booking: day {} show {} filled empty slot {} with {} vs {}",plan_day,plan_show,slot,a,z);
  }
  for(const auto& pool:free)for(auto id:pool)--appearances[id];
 }
 if(has_tag)return;
 for(uint32_t slot=0;slot+1<limit;++slot){
  const auto record=UniverseBookerRecord(object,slot);
  if(!record || Read(b,record+8)!=1 || Read(b,record+16)!=2 ||
     (Read(b,record+12)&1u) || b[record+24]==kNativeContenderChallenge)continue;
  if(slot<plan.matches.size()){
   const auto& match=plan.matches[slot];
   if(match.tournament || match.rivalry || match.title>=0 || match.protected_title<14 || match.billing>=200)continue;
  }
  if(Read(b,record+40) || Read(b,record+68))continue;
  const auto first=Read(b,record+28),second=Read(b,record+56);
  std::array<std::vector<uint32_t>,2> free;
  for(const auto& person:roster){
   if(person.id>=512 || person.brand>=3 || !(hosts&(1u<<person.brand)))continue;
   if(appearances[person.id]>(person.id==first || person.id==second?1u:0u))continue;
   if(std::ranges::find(free[person.woman],person.id)==free[person.woman].end())free[person.woman].push_back(person.id);
  }
  for(const auto& pool:free){
   const auto tag=weekly_tag_partners.PickMatch(pool);
   if(tag.size()!=4)continue;
   auto init=context;init.r3.u64=record;sub_825C6B78(init,b);
   Write(b,record,3);Write(b,record+4,255);Write(b,record+8,1);Write(b,record+12,0);Write(b,record+16,4);
   for(uint32_t k=0;k<4;++k){
    Write(b,record+28+k*28,tag[k]);Write(b,record+32+k*28,k/2);Write(b,record+40+k*28,0);
   }
   if(slot<plan.matches.size()){plan.matches[slot].people=tag;plan.matches[slot].free_for_all=false;}
   REXLOG_INFO("Universe booking: added tag match on day {}, show {}, slot {}",plan_day,plan_show,slot);
   return;
  }
 }
 REXLOG_INFO("Universe booking: no safe tag match on day {}, show {}",plan_day,plan_show);
}
void UniverseStoryReorder(uint32_t day,uint32_t show,std::span<const uint8_t> order){
 if(plan_day!=day || plan_show!=show || plan_count!=order.size() || plan.matches.size()>order.size())return;
 auto previous=plan.matches;
 previous.resize(order.size());
 plan.matches.resize(order.size());
 for(unsigned slot=0;slot<order.size();++slot)
  plan.matches[slot]=std::move(previous[order[slot]]);
}
void UniverseStoryBookingEnd(){if(plan_show==5)return;plan={};weekly_tag.clear();planned_weekly_card=false;plan_day=100000;plan_show=0;}
static void ObserveNativeStoryResult(PPCContext& context,uint8_t* b,uint32_t show,uint32_t week,uint32_t slot){
 return; // Rivalry result tracking temporarily disabled.
 const auto day=Day(b);if(day>=100000||slot>=kUniversePpvMax||!result_descriptor)return;
 {std::lock_guard lock(story_mutex);if(!ready||!writable||state.rivalries.empty()||day<state.day)return;}
 auto c=context;c.r3.u64=result_descriptor;c.r4.u64=show;c.r5.u64=week;sub_825ABAD0(c,b);
 c=context;c.r3.u64=result_descriptor;c.r4.u64=slot;sub_825ABE98(c,b);const auto record=c.r3.u32;if(!record)return;
 std::lock_guard lock(story_mutex);state.day=day;
 for(auto& f:state.rivalries){StoryAdvance(f,day,events);dirty|=ObserveStoryResult(f,day,slot,b+record,UniverseStoryPersonId(f.people[0]),UniverseStoryPersonId(f.people[1]));}
 if(dirty){std::string error;if(!Persist(error))status=error;}
}
}
// Native template selector 5 contains an explicit Superstar ID. Mark each ID in
// the booker's own pool after its original fixed-ID pass, before random picks.
REX_EXTERN(__imp__sub_825CCF68);
REX_HOOK_RAW(sub_825CCF68){
 const auto entry=ctx.r3.u32;
 const auto prior=svr2011::candidate_title;
 const auto source_before=entry?svr2011::Read(base,entry):0;
 if(source_before>=svr2011::templates_heap && source_before<svr2011::templates_heap+svr2011::kUniversePpvMax*140){
  const auto title=svr2011::UniverseStoryPlannedTitle((source_before-svr2011::templates_heap)/140);
  if(title>=0)svr2011::candidate_title=uint32_t(title);
 }
 __imp__sub_825CCF68(ctx,base);
 svr2011::candidate_title=prior;
 if(!entry)return;const auto source=svr2011::Read(base,entry),pool=svr2011::Read(base,entry+28);
 if(!pool || source<svr2011::templates_heap || source>=svr2011::templates_heap+svr2011::kUniversePpvMax*140)return;
 for(unsigned i=0;i<6;++i){const auto p=source+28+i*4;if(base[p]!=5)continue;const auto id=uint32_t(base[p+2])<<8|base[p+3];if(id>=512)continue;
  auto c=ctx;c.r3.u64=pool;c.r4.u64=id;sub_825CAA18(c,base);
 }
}
REX_EXTERN(__imp__sub_825AE520);
REX_HOOK_RAW(sub_825AE520){
 const auto show=ctx.r4.u32,week=ctx.r5.u32,slot=ctx.r6.u32;
 svr2011::UniverseSimulateMatchStakes(ctx,base,__imp__sub_825AE520);
 if(ctx.r3.u32==1)svr2011::ObserveNativeStoryResult(ctx,base,show,week,slot);
}
