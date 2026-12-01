#include "universe_tournaments.h"
#include "universe_save_fingerprint.h"
#include "universe_edit_transaction.h"
#include "universe_card_limits.h"
#include "universe_logging.h"
#include "universe_champion_policy.h"
#include "universe_card_engine.h"
#include "universe_rosters.h"
#include "universe_calendar_model.h"
#include "big_roster.h"
#include "superstar_mods.h"
#include "universe_stories.h"
#include "universe_titles.h"
#include "universe_native_editor.h"
#include "universe_shows.h"
#include "svr2011_pch.h"
#include <rex/hook.h>
#include <rex/logging.h>
#include <fstream>
#include <mutex>
#include <bit>

REX_EXTERN(__imp__sub_828B8038);
REX_EXTERN(sub_825AC1E8);
REX_EXTERN(sub_825AC248);
REX_EXTERN(sub_825B05E8);

namespace svr2011 {
namespace {
std::recursive_mutex mutex;
std::filesystem::path storage, save;
UniverseRosterPlan draft;
RosterMembership applied;
bool loaded=false, readable=true;
uint64_t applied_save_hash=0;
thread_local bool read_original=false;
uint32_t tools=0;
uint32_t champion_repair_clock=0;
constexpr auto magic="SVRROSTERS4";
constexpr auto legacy_divisions="SVRROSTERS3";

bool ValidShape(const UniverseRosterPlan& plan){
  for(const auto& show:plan.shows){
    if(uint32_t(show.kind)>2 || show.day>=6 || show.sources>=8)return false;
    for(uint32_t role=0;role<4;++role)
      if(show.titles[role]!=kRosterNoTitle && !UniverseTitleFits(show.titles[role],role))return false;
  }
  for(const auto& division:plan.divisions){
    if(division.main_event.size()+division.midcard.size()>512 ||
       (!division.enabled && (!division.main_event.empty() || !division.midcard.empty() || division.legacy_midcard)))return false;
    for(const auto* members:{&division.main_event,&division.midcard})
      for(const auto& [key,value]:*members)
        if(value!=0 || key.size()>260 || key.size()<3 || (!key.starts_with("s:") && !key.starts_with("m:")) ||
           key.find_first_of("\r\n")!=std::string::npos)return false;
    for(const auto& [key,value]:division.midcard)if(division.main_event.contains(key))return false;
  }
  if(plan.moves.size()>512)return false;
  for(const auto& [key,brand]:plan.moves)
    if(brand>kRosterNone || key.size()>260 || (!key.starts_with("s:") && !key.starts_with("m:")) ||
       key.size()<3 || key.find_first_of("\r\n")!=std::string::npos)return false;
  return true;
}
bool ReadMoves(std::istream& in,RosterMembership& result){
  uint32_t size=0;
  if(!(in>>size) || size>512)return false;
  for(uint32_t i=0;i<size;++i){
    std::string key;uint32_t brand=0;
    if(!(in>>std::quoted(key)>>brand) || !result.emplace(key,brand).second)return false;
  }
  return true;
}
void WriteMoves(std::ostream& out,const RosterMembership& moves){
  out<<moves.size()<<'\n';
  for(const auto& [key,brand]:moves)out<<std::quoted(key)<<' '<<brand<<'\n';
}
uint64_t SaveFingerprint(){return UniverseCachedSaveHash(save);}
bool WriteRosterFile(const UniverseRosterPlan& plan,const RosterMembership& live,uint64_t fingerprint,std::string& error){
  auto tmp=storage;tmp+=".tmp";
  std::ofstream out(tmp,std::ios::trunc);
  const bool has_divisions=std::any_of(plan.divisions.begin(),plan.divisions.end(),[](const auto& d){return d.enabled || !d.combine_when_short;});
  out<<(has_divisions?magic:"SVRROSTERS2")<<'\n'<<fingerprint<<'\n';
  for(const auto& show:plan.shows){
    out<<uint32_t(show.kind)<<' '<<show.day<<' '<<show.sources;
    for(auto title:show.titles)out<<' '<<title;
    out<<'\n';
  }
  WriteMoves(out,plan.moves);WriteMoves(out,live);
  if(has_divisions)for(const auto& division:plan.divisions){
    out<<division.enabled<<' '<<division.combine_when_short<<' '<<division.legacy_midcard<<'\n';
    WriteMoves(out,division.main_event);
    WriteMoves(out,division.midcard);
  }
  out.close();
  if(!out){error="The roster settings could not be written.";return false;}
  std::error_code ec;
  std::filesystem::rename(tmp,storage,ec);
  if(ec){error="The roster settings could not be replaced.";return false;}
  return true;
}
uint32_t Read32(const uint8_t* b,uint32_t at){
  return uint32_t(b[at])<<24|uint32_t(b[at+1])<<16|uint32_t(b[at+2])<<8|b[at+3];
}
}

void CompleteMajorWeeklyPlan(StoryPlan& plan,const std::vector<StoryPerson>& roster,
                             uint32_t brand,uint32_t day,uint32_t count,const UniverseWeeklyTagPartners& partners){
  if(!count || count>kUniverseWeeklyMax)return;
  auto proposed=std::move(plan.matches);
  proposed.resize(count);
  plan.matches.clear();
  plan.matches.resize(count);
  std::array<std::vector<uint32_t>,2> pools;
  std::array<bool,512> used{};
  for(const auto& person:roster){
    if(person.brand!=brand || person.id>=used.size() || used[person.id])continue;
    pools[person.woman].push_back(person.id);
    used[person.id]=true;
  }
  used.fill(false);
  for(auto& pool:pools){
    std::sort(pool.begin(),pool.end());
    if(!pool.empty())std::rotate(pool.begin(),pool.begin()+((day/7+brand)%pool.size()),pool.end());
  }
  const auto available=[&](size_t division){
    return size_t(std::count_if(pools[division].begin(),pools[division].end(),[&](auto id){return !used[id];}));
  };
  const auto pair_capacity=[&]{return available(0)/2+available(1)/2;};
  const auto protected_match=[](const StoryMatch& match){
    return match.title>=0 || match.rivalry || match.billing>=200;
  };
  size_t booked=0;
  const auto keep=[&](size_t slot,const StoryMatch& match,bool required,size_t target){
    if(match.people.size()<2 || !plan.matches[slot].people.empty())return false;
    auto reserved=used;
    for(auto id:match.people){
      if(id>=reserved.size() || reserved[id])return false;
      if(!protected_match(match) && std::find(pools[0].begin(),pools[0].end(),id)==pools[0].end() &&
          std::find(pools[1].begin(),pools[1].end(),id)==pools[1].end())return false;
      reserved[id]=true;
    }
    std::swap(used,reserved);
    if(!required && booked+1+pair_capacity()<target){
      std::swap(used,reserved);return false;
    }
    plan.matches[slot]=match;
    ++booked;
    return true;
  };
  const size_t last=count-1;
  if(protected_match(proposed[last]))keep(last,proposed[last],true,0);
  for(size_t slot=0;slot<last;++slot)
    if(protected_match(proposed[slot]))keep(slot,proposed[slot],true,0);

  const size_t target=std::min(size_t(count),booked+pair_capacity());
  const auto fill_single=[&](size_t slot,bool prefer_women){
    if(booked>=target || !plan.matches[slot].people.empty())return;
    const size_t division=available(prefer_women)>=2?prefer_women:!prefer_women;
    StoryMatch match;match.brand=brand;
    for(auto id:pools[division])if(!used[id]){
      match.people.push_back(id);
      if(match.people.size()==2)break;
    }
    keep(slot,match,false,target);
  };
  if(!protected_match(proposed[last]))keep(last,proposed[last],false,target);
  fill_single(last,false);
  for(size_t slot=0;slot<last;++slot)
    if(!protected_match(proposed[slot]))keep(slot,proposed[slot],false,target);

  if(brand==2 && count>=3 && (day/7)%3!=2 && plan.matches[0].people.empty()){
    for(size_t division=0;division<2;++division){
      StoryMatch tag;tag.brand=brand;
      std::vector<uint32_t> free;
      for(auto id:pools[division])if(!used[id])free.push_back(id);
      tag.people=partners.PickMatch(free);
      if(tag.people.size()==4 && keep(0,tag,false,target))break;
    }
  }
  for(size_t slot=0;slot<last;++slot)fill_single(slot,(slot+day/7)%2!=0);
}
uint32_t RosterHome(const UniverseRosterPlan& plan,const StoryPerson& person){
  const auto override=plan.moves.find(person.key);
  return override==plan.moves.end()?person.brand:override->second;
}
std::array<RosterCardCapacity,3> UniverseRosterCardCapacities(const UniverseRosterPlan& plan,const std::vector<StoryPerson>& people){
 std::array<RosterCardCapacity,3> result{};
 for(uint32_t brand=0;brand<3;++brand){
  const auto& show=plan.shows[brand];if(show.kind==RosterShowKind::Off)continue;
  const auto mask=show.kind==RosterShowKind::Minor?show.sources:1u<<brand;
  std::array<bool,512> seen{};
  for(const auto& p:people){const auto home=RosterHome(plan,p);
   if(p.id>=512 || seen[p.id] || home>=3 || !(mask&(1u<<home)) || plan.shows[home].kind!=RosterShowKind::Major)continue;
   seen[p.id]=true;if(p.woman)++result[brand].women;else ++result[brand].men;
  }
  result[brand].maximum=std::min(kUniverseWeeklyMax,UniverseSinglesCapacity(result[brand].men,result[brand].women));
 }
 return result;
}
std::string ValidateUniverseRoster(const UniverseRosterPlan& plan,const std::vector<StoryPerson>& people,uint32_t* invalid_brand){
  if(invalid_brand)*invalid_brand=512;
  if(!ValidShape(plan))return "Unsupported show or roster settings.";
  unsigned majors=0, occupied=0;
  std::array<int,14> roles;roles.fill(-1);
  for(uint32_t brand=0;brand<3;++brand){
    const auto& show=plan.shows[brand];
    if(show.kind==RosterShowKind::Off)continue;
    if(invalid_brand)*invalid_brand=brand;
    if(occupied&(1u<<show.day))return "Another show already uses this day.";
    occupied|=1u<<show.day;
    if(show.kind!=RosterShowKind::Major)continue;
    majors|=1u<<brand;
    const auto members=std::count_if(people.begin(),people.end(),[&](const auto& p){return RosterHome(plan,p)==brand;});
    if(members<kRosterMinimum)return "Each major show needs at least 8 eligible Superstars. Open EDIT BRAND, then ADD OR MOVE SUPERSTAR.";
    if(show.titles[0]==kRosterNoTitle)return "Assign a world championship to each major show.";
    const auto women=std::count_if(people.begin(),people.end(),[&](const auto& p){return RosterHome(plan,p)==brand && p.woman;});
    if(const auto capacity=UniverseCapacityError(4,uint32_t(members-women),uint32_t(women),0,kUniverseWeeklyMax);!capacity.empty())return capacity;
    if(members-women<2)return "Each world title needs at least 2 eligible male Superstars.";
    if(show.titles[2]!=kRosterNoTitle && members-women<4)return "A tag division needs at least 4 eligible male Superstars.";
    if(show.titles[3]!=kRosterNoTitle && women<2)return "A women's division needs at least 2 eligible women.";
    for(uint32_t role=0;role<4;++role){
      const auto title=show.titles[role];
      if(title==kRosterNoTitle)continue;
      if(roles[title]>=0 && (role==0 || roles[title]!=int(role)))return "World titles must be unique. Shared titles must use the same division.";
      roles[title]=int(role);
    }
  }
  if(invalid_brand)*invalid_brand=512;
  if(std::popcount(majors)<2)return "Keep at least two major shows.";
  for(const auto& show:plan.shows)
    if(show.kind==RosterShowKind::Minor && (!show.sources || (show.sources&~majors)))return "Choose active major rosters for every minor show.";
  return {};
}
bool UniverseRosterCanApply(const UniverseRosterPlan& plan,const std::array<uint32_t,3>& days){
  return plan.shows[0].kind==RosterShowKind::Major && plan.shows[1].kind==RosterShowKind::Major &&
    plan.shows[2].kind==RosterShowKind::Minor && plan.shows[2].sources==3 &&
    plan.shows[0].day==days[0] && plan.shows[1].day==days[1] && plan.shows[2].day==days[2] &&
    plan.shows[0].titles==UniverseTitlesFor(1) && plan.shows[1].titles==UniverseTitlesFor(2) &&
    std::none_of(plan.moves.begin(),plan.moves.end(),[](const auto& move){return move.second>1;});
}
std::function<void()> UniverseCaptureRosterEdit(uint8_t* b){
 std::lock_guard lock(mutex);
 return [keep_draft=draft,keep_applied=applied,keep_loaded=loaded,keep_readable=readable,keep_applied_save_hash=applied_save_hash,keep_champion_repair_clock=champion_repair_clock]{std::lock_guard lock(mutex);draft=keep_draft;applied=keep_applied;loaded=keep_loaded;readable=keep_readable;applied_save_hash=keep_applied_save_hash;champion_repair_clock=keep_champion_repair_clock;};
}
void InstallUniverseRosters(const std::filesystem::path& saves){
  std::lock_guard lock(mutex);
  storage=saves/".universe"/"rosters.cfg";save=saves/"SaveData.dat";
}
void ResetUniverseRosters(){
  std::lock_guard lock(mutex);
  loaded=false;readable=true;applied.clear();applied_save_hash=0;draft={};champion_repair_clock=0;
}
void LoadUniverseRosters(){
  UniverseInvalidateSaveHash(save);
  std::lock_guard lock(mutex);
  loaded=false;readable=true;applied.clear();applied_save_hash=0;draft={};champion_repair_clock=0;
  std::error_code ec;
  if(!std::filesystem::exists(storage,ec)){readable=!ec;return;}
  UniverseRosterPlan next;RosterMembership live;
  std::ifstream in(storage);std::string version, extra;
  uint64_t fingerprint=0;
  bool valid=bool(in>>version>>fingerprint) && (version==magic || version==legacy_divisions || version=="SVRROSTERS2");
  for(auto& show:next.shows){
    uint32_t kind=0;
    valid=valid && bool(in>>kind>>show.day>>show.sources);
    show.kind=RosterShowKind(kind);
    for(auto& title:show.titles)valid=valid && bool(in>>title);
  }
  valid=valid && ReadMoves(in,next.moves) && ReadMoves(in,live);
  if(version==magic || version==legacy_divisions)for(auto& division:next.divisions){
    valid=valid && bool(in>>division.enabled>>division.combine_when_short);
    if(version==magic)valid=valid && bool(in>>division.legacy_midcard);
    else division.legacy_midcard=division.enabled;
    valid=valid && ReadMoves(in,division.main_event);
    if(version==magic)valid=valid && ReadMoves(in,division.midcard);
  }
  valid=valid && !(in>>extra) && in.eof() && ValidShape(next);
  auto live_plan=next;live_plan.moves=live;
  valid=valid && ValidShape(live_plan) &&
    std::none_of(live.begin(),live.end(),[](const auto& move){return move.second>1;});
  if(!valid){readable=false;return;}
  if(fingerprint && fingerprint==SaveFingerprint()){
    applied=std::move(live);applied_save_hash=fingerprint;
  }
  draft=std::move(next);loaded=true;
}
std::array<RosterShow,3> UniverseRosterShows(){
 {std::lock_guard lock(mutex);if(loaded)return draft.shows;}
 return UniverseRosterDraft({}).shows;
}
UniverseRosterPlan UniverseRosterDraft(const std::array<uint32_t,3>& days){
  auto effective_days=days;
  if(effective_days==std::array<uint32_t,3>{}){
    // Empty callers ask for native defaults, never three Monday shows.
    // Calendar editors pass their actual configured days explicitly.
    effective_days=UniverseCalendarConfig{}.days;
  }
  const auto titles=std::array{UniverseTitlesFor(1),UniverseTitlesFor(2)};
  std::lock_guard lock(mutex);
  if(loaded){
    auto result=draft;
    for(unsigned brand=0;brand<2;++brand)result.shows[brand].titles=titles[brand];
    return result;
  }
  UniverseRosterPlan result;
  for(uint32_t i=0;i<3;++i){
    result.shows[i].kind=i<2?RosterShowKind::Major:RosterShowKind::Minor;
    result.shows[i].day=effective_days[i];
    if(i<2)result.shows[i].titles=titles[i];
  }
  result.moves=applied;
  return result;
}
std::vector<StoryPerson> UniverseRosterPeople(PPCContext& c,uint8_t* b){
  struct Restore {bool before=read_original;~Restore(){read_original=before;}} restore;
  read_original=true;
  return UniverseStoryRoster(c,b,3,true);
}
bool SaveUniverseRoster(const UniverseRosterPlan& plan,const std::vector<StoryPerson>& people,
                        bool apply,std::string& error){
  std::lock_guard lock(mutex);
  error=ValidateUniverseRoster(plan,people);
  if(!error.empty())return false;
  if(!readable || storage.empty()){error="Roster data cannot be read. The existing file was preserved.";return false;}
  if(apply && std::any_of(people.begin(),people.end(),[&](const auto& p){
    return p.brand>1 && RosterHome(plan,p)<2;
  })){error="This assignment needs the custom roster. Save it as a draft.";return false;}
  auto live=apply?plan.moves:applied;
  std::error_code ec;
  std::filesystem::create_directories(storage.parent_path(),ec);
  if(!ec && apply && !std::filesystem::is_regular_file(save,ec)){
    error="Save Universe once before applying transfers. A backup is required.";return false;
  }
  if(!ec && apply){
    const auto backup=storage.parent_path()/"before-roster-transfer.dat";
    if(!std::filesystem::exists(backup))std::filesystem::copy_file(save,backup,ec);
  }
  if(!ec && std::filesystem::exists(storage))
    std::filesystem::copy_file(storage,storage.string()+".bak",std::filesystem::copy_options::overwrite_existing,ec);
  if(ec){error="The roster backup could not be created.";return false;}
  const auto fingerprint=SaveFingerprint();
  if(apply && !fingerprint){error="The current save could not be verified.";return false;}
  auto cleaned=plan;
  for(uint32_t home=0;home<cleaned.divisions.size();++home){
    auto& division=cleaned.divisions[home];
    if(cleaned.shows[home].kind!=RosterShowKind::Major){division={};continue;}
    for(auto* members:{&division.main_event,&division.midcard}){
      for(const auto& person:people)
        if(person.woman || RosterHome(cleaned,person)!=home)members->erase(person.key);
      for(const auto& [key,destination]:cleaned.moves)
        if(destination!=home)members->erase(key);
    }
  }
  if(!WriteRosterFile(cleaned,live,fingerprint,error))return false;
  draft=std::move(cleaned);applied=std::move(live);applied_save_hash=fingerprint;loaded=true;
  return true;
}

namespace {
uint32_t ProposedTitleOwners(const UniverseRosterPlan& plan,uint32_t title){
 uint32_t owners=0;
 for(unsigned h=0;h<3;++h)if(plan.shows[h].kind==RosterShowKind::Major &&
    std::find(plan.shows[h].titles.begin(),plan.shows[h].titles.end(),title)!=plan.shows[h].titles.end())owners|=1u<<h;
 return owners;
}
}
bool UniverseRosterReconcileChampions(PPCContext& context,uint8_t* b,UniverseRosterPlan& plan,std::string& error){
 const auto people=UniverseRosterPeople(context,b);std::map<uint32_t,uint32_t> prior;std::vector<ChampionClaim> claims;
 for(const auto& p:people)prior[p.id]=RosterHome(plan,p);
 for(unsigned t=0;t<14;++t)claims.push_back({t,ProposedTitleOwners(plan,t),UniverseTitleHolderIds(context,b,t),UniverseTitleTag(t)});
 const auto result=ResolveChampionHomes(claims,prior);
 if(!result.valid){
  error="Championship conflict: "+UniverseTitlePersonName(context,b,result.conflict)+".";
  for(const auto& claim:claims)if(claim.owners && (claim.holders[0]==result.conflict || (claim.tag&&claim.holders[1]==result.conflict)))error+="\n"+UniverseTitleName(context,b,claim.title);
  error+="\nThe titles or tag partners require different brands. Vacate or reassign a conflicting title first.";return false;
 }
 for(const auto& p:people)if(auto next=result.homes.find(p.id);next!=result.homes.end() && RosterHome(plan,p)!=next->second)plan.moves[p.key]=next->second;
 return true;
}
bool SaveUniverseRosterChecked(PPCContext& context,uint8_t* b,const UniverseRosterPlan& plan,
 const std::vector<StoryPerson>& people,bool apply,std::string& error,bool championship_transfer){
 const auto previous=UniverseRosterDraft({});
 for(const auto& person:people)if(IsTournamentParticipant(person.id)){
  const auto before=RosterHome(previous,person),after=RosterHome(plan,person);
  if(before!=after && after>=3){
   error="A TOURNAMENT PARTICIPANT CANNOT BE RELEASED.";return false;
  }
 }
 // Check the proposed title ownership, so removing a brand/title still releases
 // its roster normally. Both holders of every assigned tag belt are protected.
 for(uint32_t title=0;title<14;++title)if(ProposedTitleOwners(plan,title) || (!championship_transfer && ProposedTitleOwners(previous,title))){
  for(const auto id:UniverseTitleHolderIds(context,b,title))if(id<512){
   const auto person=std::find_if(people.begin(),people.end(),[&](const auto& p){return p.id==id;});
   if(person!=people.end()){
    const auto before=RosterHome(previous,*person),after=RosterHome(plan,*person);
    if(championship_transfer && before!=after && after<3 && ProposedTitleOwners(plan,title) && !(ProposedTitleOwners(plan,title)&(1u<<after))){
     error="Championship conflict: "+person->name+".\nAnother championship still belongs to a different brand. Vacate or reassign that title first.";return false;
    }
    if(after==kRosterNone || (!championship_transfer && before<3 && before!=after)){
     error="A champion cannot change brands. Vacate or reassign the championship first.";return false;
    }
   }
  }
 }
 return SaveUniverseRoster(plan,people,apply,error);
}
void UniverseRosterRepairChampions(PPCContext& context,uint8_t* b){
 // Called only by the active Universe menu, after save/title data is loaded.
 // Recheck once per second of UI ticks; never write an unchanged roster.
 if(champion_repair_clock++%60)return;
 const auto root=Read32(b,0x82E407B4);if(!root || Read32(b,root+0x364B4+23696)>=100000)return;
 auto plan=UniverseRosterDraft({});const auto people=UniverseRosterPeople(context,b);
 std::map<uint32_t,uint32_t> owners,partners;
 for(uint32_t title=0;title<14;++title){
  const auto mask=UniverseTitleOwningBrands(title)&UniverseMajorBrandMask();if(!mask)continue;
  const auto ids=UniverseTitleHolderIds(context,b,title);
  for(unsigned k=0;k<2;++k)if(ids[k]<512){if(!owners.contains(ids[k]))owners[ids[k]]=7;owners[ids[k]]&=mask;if(ids[1-k]<512)partners[ids[k]]=ids[1-k];}
 }
 uint32_t changed=0;
 for(const auto& [id,mask]:owners){
  if(!mask)continue;
  const auto person=std::find_if(people.begin(),people.end(),[&](const auto& p){return p.id==id;});
  if(person==people.end() || RosterHome(plan,*person)!=kRosterNone)continue;
  uint32_t target=0;while(target<3 && !(mask&(1u<<target)))++target;
  if(const auto other=partners.find(id);other!=partners.end()){
   const auto partner=std::find_if(people.begin(),people.end(),[&](const auto& p){return p.id==other->second;});
   if(partner!=people.end()){const auto h=RosterHome(plan,*partner);if(h<3 && (mask&(1u<<h)))target=h;}
  }
  if(target<3){plan.moves[person->key]=target;changed|=1u<<target;}
 }
 if(!changed)return;
 std::string error;
 {
  std::lock_guard lock(mutex);
  // Existing saves may have undersized rosters: a repair must not be blocked
  // by unrelated editor minimums. Preserve backups and the applied transfers.
  if(!readable || storage.empty())return;
  std::error_code ec;std::filesystem::create_directories(storage.parent_path(),ec);
  if(!ec && std::filesystem::exists(storage))std::filesystem::copy_file(storage,storage.string()+".bak",std::filesystem::copy_options::overwrite_existing,ec);
  const auto fingerprint=SaveFingerprint();
  if(ec || !WriteRosterFile(plan,applied,fingerprint,error)){REXLOG_ERROR("Universe champion roster repair failed: {}",error);return;}
  draft=plan;loaded=true;applied_save_hash=fingerprint;
 }
 UniverseTitleCardsRebook(context,b,changed);
 UniverseStoryValidate(context,b);
 UNIVERSE_LOG_INFO("Universe champion roster: restored Free Agent champions to title-owning brands, mask {}",changed);
}

uint32_t UniverseRosterSavedHome(uint32_t id,uint32_t fallback){
  const auto folder=SuperstarModFolder(id);
  const auto key=folder.empty()?"s:"+std::to_string(id):"m:"+folder;
  std::lock_guard lock(mutex);
  if(!loaded)return fallback;
  const auto entry=draft.moves.find(key);
  if(entry==draft.moves.end())return fallback;
  if(entry->second==2 && draft.shows[2].kind!=RosterShowKind::Major)return fallback;
  return entry->second;
}
uint32_t UniverseRosterEffectiveHome(uint32_t id,uint32_t native){
  return UniverseRosterSavedHome(id,UniverseRosterHomeFromNative(native));
}
uint32_t UniverseWeeklyShowMask(){
 std::lock_guard lock(mutex);
 if(!loaded)return 7;
 uint32_t mask=0;
 for(uint32_t i=0;i<3;++i)if(draft.shows[i].kind!=RosterShowKind::Off)mask|=1u<<i;
 return mask;
}
uint32_t UniverseMajorBrandMask(){
 std::lock_guard lock(mutex);
 if(!loaded)return 3;
 uint32_t mask=0;
 for(uint32_t i=0;i<3;++i)if(draft.shows[i].kind==RosterShowKind::Major)mask|=1u<<i;
 return mask;
}
bool UniverseThirdBrandVisible(){
  std::lock_guard lock(mutex);
  return loaded && draft.shows[2].kind==RosterShowKind::Major;
}
void UniverseRosterSaveUpdated(){
  std::lock_guard lock(mutex);
  if(!loaded || (applied.empty() && draft.shows[2].kind!=RosterShowKind::Major))return;
  const auto fingerprint=SaveFingerprint();
  if(!fingerprint || fingerprint==applied_save_hash)return;
  std::string error;
  if(WriteRosterFile(draft,applied,fingerprint,error))applied_save_hash=fingerprint;
  else REXLOG_ERROR("Universe rosters: {}",error);
}
void InstallUniverseRosterRankings(uint32_t address){tools=address;}
// Shared divisions for third-brand rankings, roster previews and PPV booking.
namespace {
std::vector<std::array<uint32_t,2>> CollectRosterTagPairs(PPCContext& c,uint8_t* b,uint32_t title,const std::vector<StoryPerson>* people,bool contenders_only){
 std::vector<std::array<uint32_t,2>> pairs;const auto root=Read32(b,0x82E407B4);if(!root)return pairs;
 const auto holders=UniverseTitleHolderIds(c,b,title);
 const auto add=[&](uint32_t a,uint32_t z){
  if(a>=512 || z>=512 || a==z || !UniverseTitlePairAllows(c,b,a,z,title))return;
  if(contenders_only && (a==holders[0] || a==holders[1] || z==holders[0] || z==holders[1]))return;
  if(people){
   const auto available=[&](uint32_t id){return std::any_of(people->begin(),people->end(),[&](const auto& p){return p.id==id && !p.woman;});};
   if(!available(a)||!available(z))return;
  }
  std::array<uint32_t,2> pair{std::min(a,z),std::max(a,z)};if(std::find(pairs.begin(),pairs.end(),pair)==pairs.end())pairs.push_back(pair);
 };
 std::array<bool,512> already_registered{};
 for(unsigned t=0;t<70;++t){
  const auto record=root+0xF5C8+t*270;
  const auto n=std::min(5u,uint32_t(b[record])<<8|b[record+1]);
  if(n<2)continue;
  std::array<uint32_t,5> members{};
  for(unsigned i=0;i<n;++i)members[i]=uint32_t(b[record+2+i*2])<<8|b[record+3+i*2];
  for(unsigned a=0;a<n;++a)for(unsigned z=a+1;z<n;++z){
   if(members[a]<512 && members[z]<512 && !already_registered[members[a]] && !already_registered[members[z]])
    add(members[a],members[z]);
  }
  for(unsigned i=0;i<n;++i)if(members[i]<512)already_registered[members[i]]=true;
 }
 return pairs;
}
}
std::vector<std::array<uint32_t,2>> UniverseRosterTagPairs(PPCContext& c,uint8_t* b,uint32_t title,const std::vector<StoryPerson>& people){
 return CollectRosterTagPairs(c,b,title,&people,true);
}
std::vector<std::array<uint32_t,2>> UniverseRosterEligibleTagPairs(PPCContext& c,uint8_t* b,uint32_t title){
 return CollectRosterTagPairs(c,b,title,nullptr,true);
}
uint32_t UniverseRosterTagPartner(PPCContext& c,uint8_t* b,uint32_t title,uint32_t id,uint32_t preferred){
 const auto teams=CollectRosterTagPairs(c,b,title,nullptr,false);
 uint32_t partner=512;
 for(const auto& pair:teams){
  if(pair[0]!=id && pair[1]!=id)continue;
  const auto other=pair[pair[0]==id?1:0];
  if(other==preferred)return other;
  if(partner>=512)partner=other;
 }
 return partner;
}
std::vector<std::array<uint32_t,2>> UniverseRosterRankedTagPairs(PPCContext& c,uint8_t* b,uint32_t title){
 static thread_local bool ranking_query=false;
 auto pairs=UniverseRosterEligibleTagPairs(c,b,title);
 if(ranking_query || !tools || title>=14 || pairs.size()<2)return pairs;
 struct RankingQueryScope{bool& active;RankingQueryScope(bool& v):active(v){active=true;}~RankingQueryScope(){active=false;}} query(ranking_query);
 auto call=c;call.r3.u64=tools;sub_825AC1E8(call,b);
 call=c;call.r3.u64=tools;call.r4.u64=title;call.r5.u64=tools+32;call.r6.u64=10;call.r7.u64=2;sub_825B05E8(call,b);
 const auto count=std::min(call.r3.u32,10u);std::vector<std::array<uint32_t,2>> ranked;
 for(uint32_t i=0;i<count;++i){auto a=Read32(b,tools+32+i*36),z=Read32(b,tools+36+i*36);ranked.push_back({std::min(a,z),std::max(a,z)});}
 call=c;call.r3.u64=tools;sub_825AC248(call,b);
 const auto rank=[&](const auto& pair){const auto it=std::find(ranked.begin(),ranked.end(),pair);return size_t(it-ranked.begin());};
 std::stable_sort(pairs.begin(),pairs.end(),[&](const auto& a,const auto& z){return rank(a)<rank(z);});return pairs;
}
std::array<uint32_t,2> UniverseDivisionChampions(PPCContext& c,uint8_t* b,const UniverseRosterPlan& plan,uint32_t brand){
  const auto titles=brand<2?UniverseTitlesFor(brand+1):plan.shows[brand].titles;
  return {UniverseTitleHolderIds(c,b,titles[0])[0],UniverseTitleHolderIds(c,b,titles[1])[0]};
}

RosterDivision UniverseDivisionFor(const RosterDivisions& division,const StoryPerson& person,const std::array<uint32_t,2>& champions){
  if(person.id==champions[0])return RosterDivision::MainEvent;
  if(person.id==champions[1])return RosterDivision::Midcard;
  if(division.main_event.contains(person.key))return RosterDivision::MainEvent;
  if(division.legacy_midcard || division.midcard.contains(person.key))return RosterDivision::Midcard;
  return RosterDivision::Unassigned;
}

bool UniverseDivisionTitleAllows(PPCContext& c,uint8_t* b,const UniverseRosterPlan& plan,uint32_t brand,uint32_t id,uint32_t title){
  if(brand>=3 || title>=14 || !plan.divisions[brand].enabled ||
     UniverseTitleTag(title) || UniverseTitleWomen(title))return true;
  const auto titles=brand<2?UniverseTitlesFor(brand+1):plan.shows[brand].titles;
  if(title!=titles[0] && title!=titles[1])return true;
  const auto champions=UniverseDivisionChampions(c,b,plan,brand);
  const auto role=title==titles[0]?RosterDivision::MainEvent:RosterDivision::Midcard;
  if(id==champions[uint32_t(role)])return true;
  const auto folder=SuperstarModFolder(id);
  StoryPerson person{};
  person.id=id;person.key=folder.empty()?"s:"+std::to_string(id):"m:"+folder;
  return UniverseDivisionFor(plan.divisions[brand],person,champions)==role;
}

void UniverseRosterEnrollCrownedChampion(PPCContext& c,uint8_t* b,uint32_t id,uint32_t title){
 const auto home=UniverseTitleRosterHome(c,b,id);
 if(home>=3 || UniverseTitleTag(title) || UniverseTitleWomen(title))return;
 auto plan=UniverseRosterDraft({});
 auto& division=plan.divisions[home];
 if(!division.enabled)return;
 const auto titles=home<2?UniverseTitlesFor(home+1):plan.shows[home].titles;
 if(title!=titles[0] && title!=titles[1])return;
 const auto people=UniverseRosterPeople(c,b);
 const auto champion=std::find_if(people.begin(),people.end(),[&](const auto& person){return person.id==id;});
 if(champion==people.end() || champion->woman || RosterHome(plan,*champion)!=home)return;
 const bool world=title==titles[0];
 auto& members=world?division.main_event:division.midcard;
 auto& other=world?division.midcard:division.main_event;
 const auto other_title=titles[world?1:0];
 const bool owns_other=other_title<14 && UniverseTitleHolderIds(c,b,other_title)[0]==id;
 bool changed=members.emplace(champion->key,id).second;
 if(!owns_other)changed|=other.erase(champion->key)>0;
 if(!changed)return;
 std::string error;
 if(!SaveUniverseRoster(plan,people,false,error))REXLOG_ERROR("Universe crowned champion division: {}",error);
}

std::vector<uint32_t> UniverseRosterDivision(PPCContext& c,uint8_t* b,uint32_t title,const UniverseRosterPlan& plan,const std::vector<StoryPerson>& people){
 std::vector<uint32_t> result;if(title>=14)return result;
 const auto visiting_contender=UniverseEarnedDivisionChallenger(c,b,title);
 const auto score=[&](uint32_t id){const auto index=RosterIndex(b,id);if(index>=512)return 0u;const auto r=RosterEntry(0x82E407C0,260,index);uint32_t sum=0;for(unsigned k=0;k<7;++k)sum+=b[r+k];return sum;};
 for(unsigned home=0;home<3;++home){
  if(plan.shows[home].kind!=RosterShowKind::Major)continue;
  const auto titles=home<2?UniverseTitlesFor(home+1):plan.shows[home].titles;
  if(std::find(titles.begin(),titles.end(),title)==titles.end())continue;
  const bool split=titles[0]<14 && titles[1]<14 && titles[0]!=titles[1] && (title==titles[0] || title==titles[1]);
  const auto world=UniverseTitleHolderIds(c,b,titles[0]),mid=UniverseTitleHolderIds(c,b,titles[1]);
  std::vector<uint32_t> pool;
  for(const auto& p:people)if(p.id<512 && RosterHome(plan,p)==home && p.woman==UniverseTitleWomen(title)){
   if(split && (p.id==world[0] || p.id==mid[0]))continue;
   if(std::find(pool.begin(),pool.end(),p.id)==pool.end())pool.push_back(p.id);
  }
  const auto& division=plan.divisions[home];
  const bool singles=(title==titles[0] || title==titles[1]) && !UniverseTitleWomen(title) && !UniverseTitleTag(title);
  if(division.enabled && singles){
   pool.clear();
   const auto role=title==titles[0]?RosterDivision::MainEvent:RosterDivision::Midcard;
   const std::array champions{world[0],mid[0]};
   const auto holder=champions[uint32_t(role)];
   for(const auto& p:people)
    if(p.id<512 && !p.woman && RosterHome(plan,p)==home &&
       (p.id==holder || p.id==visiting_contender || UniverseDivisionFor(division,p,champions)==role) &&
       std::find(pool.begin(),pool.end(),p.id)==pool.end())pool.push_back(p.id);
  }
  std::sort(pool.begin(),pool.end(),[&](auto a,auto z){const auto x=score(a),y=score(z);return x==y?a<z:x>y;});
  if(split && !division.enabled){const size_t cut=pool.size()>=4?std::clamp<size_t>((pool.size()+1)/2,2,pool.size()-2):(pool.size()+1)/2;
   if(title==titles[0])pool.resize(cut);else pool.erase(pool.begin(),pool.begin()+cut);
   const auto champion=title==titles[0]?world[0]:mid[0];
   if(champion<512 && std::any_of(people.begin(),people.end(),[&](const auto& p){return p.id==champion && RosterHome(plan,p)==home;}))pool.insert(pool.begin(),champion);
  }
  for(auto id:pool)if(std::find(result.begin(),result.end(),id)==result.end())result.push_back(id);
 }
 return result;
}

std::vector<uint32_t> UniverseRosterContenders(PPCContext& context,uint8_t* b,uint32_t title,
                                               uint32_t brand,const UniverseRosterPlan& plan,
                                               const std::vector<StoryPerson>& people){
  std::vector<uint32_t> result;
  if(title>=14)return result;
  if(UniverseTitleTag(title)){
   for(const auto& pair:UniverseRosterTagPairs(context,b,title,people))for(auto id:pair)if(std::find(result.begin(),result.end(),id)==result.end())result.push_back(id);
   return result;
  }
  const auto owners=UniverseTitleOwningBrands(title);const bool shared=(owners&(owners-1))!=0;
  if(brand==2){
   auto division=UniverseRosterDivision(context,b,title,plan,people);
   const auto holders=UniverseTitleHolderIds(context,b,title);
   std::erase_if(division,[&](uint32_t id){return id==holders[0] || id==holders[1];});
   const auto order=UniverseEffectiveRankOrder(context,b,title);
   if(!order.empty())std::stable_sort(division.begin(),division.end(),[&](auto a,auto z){
    return UniverseRankPosition(order,UniverseRankKey(a))<UniverseRankPosition(order,UniverseRankKey(z));
   });
   return division;
  }
  if(!tools || title>=14)return result;
  auto c=context;c.r3.u64=tools;sub_825AC1E8(c,b);
  c=context;c.r3.u64=tools;c.r4.u64=title;c.r5.u64=tools+32;c.r6.u64=10;c.r7.u64=2;
  sub_825B05E8(c,b);
  const auto count=std::min(c.r3.u32,10u);
  const auto division=UniverseRosterDivision(context,b,title,plan,people);const auto holders=UniverseTitleHolderIds(context,b,title);
  for(uint32_t i=0;i<count;++i){
    const auto id=Read32(b,tools+32+i*36);
    const auto person=std::find_if(people.begin(),people.end(),[id](const auto& p){return p.id==id;});
    if(person!=people.end() && id!=holders[0] && id!=holders[1] && std::find(division.begin(),division.end(),id)!=division.end() && (shared?UniverseTitleRosterAllows(context,b,id,title):RosterHome(plan,*person)==brand) && std::find(result.begin(),result.end(),id)==result.end())result.push_back(id);
  }
  c=context;c.r3.u64=tools;sub_825AC248(c,b);
  return result;
}
static uint32_t AssignedNativeRoster(uint32_t id,uint32_t current){
  if(read_original)return current;
  std::lock_guard lock(mutex);
  const auto folder=SuperstarModFolder(id);
  const auto key=folder.empty()?"s:"+std::to_string(id):"m:"+folder;
  // The port stores Free Agent as 3. Native affiliation uses 2 for
  // Free Agent and 3 for Legends.
  if(loaded){
    const auto saved=draft.moves.find(key);
    if(saved!=draft.moves.end() && saved->second==kRosterNone)return 2;
  }
  if(loaded){
    const auto chosen=draft.moves.find(key);
    if(chosen!=draft.moves.end() && chosen->second<2)return chosen->second;
  }
  if(applied.empty() || current>1)return current;
  const auto it=applied.find(key);
  return it==applied.end()?current:it->second;
}
}

REX_HOOK_RAW(sub_828B8038){
  const auto id=ctx.r3.u32, field=ctx.r4.u32,caller=uint32_t(ctx.lr);const auto saved=ctx;
  __imp__sub_828B8038(ctx,base);
  if(field==1){
    ctx.r3.u64=svr2011::AssignedNativeRoster(id,ctx.r3.u32);
    svr2011::UniverseSelectionBrandQuery(saved,base,id,ctx.r3.u32,caller);
  }
}
