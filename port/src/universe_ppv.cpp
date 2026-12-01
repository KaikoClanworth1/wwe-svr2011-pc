#include "universe_tournaments.h"
#include "universe_save_fingerprint.h"
#include "universe_edit_transaction.h"
#include "universe_card_storage.h"
#include "universe_card_limits.h"
#include "universe_card_engine.h"
#include "universe_logging.h"
#include "universe_native_editor.h"
#include "universe_appearance.h"
#include "universe_ppv.h"
#include "universe_shows.h"
#include "universe_result_model.h"
#include "universe_title_roster_policy.h"
#include "universe_titles.h"
#include "universe_stories.h"
#include "universe_rosters.h"
#include "universe_ppv_policy.h"
#include "universe_title_booking_model.h"
#include "universe_calendar_model.h"
#include "svr2011_pch.h"
#include <rex/system/xmemory.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <array>
#include <map>
#include <set>
#include <mutex>
#include <fstream>
#include <cstring>
#include <algorithm>
REX_EXTERN(sub_825C6DC8);
REX_EXTERN(sub_825B75A8);
REX_EXTERN(sub_825C6B78);
REX_EXTERN(sub_825B6AB8);
REX_EXTERN(sub_825B6AC8);
REX_EXTERN(sub_825C7420);
REX_EXTERN(sub_825C80B0);
REX_EXTERN(sub_82498080);
REX_EXTERN(sub_825B66C0);
REX_EXTERN(sub_828B8038);
REX_EXTERN(sub_825CE258);
REX_EXTERN(sub_825BCE08);
REX_EXTERN(sub_825BCD08);
REX_EXTERN(__imp__sub_825C7A48);
REX_EXTERN(__imp__sub_825C7848);

namespace svr2011 {
namespace {
constexpr uint32_t kBytes=kUniversePpvMax*88;
struct Card {uint32_t address=0,count=6;bool generated=false,mirrored=false;std::array<uint8_t,6*88> previous{};};
std::recursive_mutex mutex;
rex::memory::Memory* memory=nullptr;
std::filesystem::path config_file,cards_file,save_file;
std::filesystem::file_time_type seen;
std::vector<UniversePpvSetting> settings,minor_series;
std::map<uint32_t,TournamentPpvEdit> tournament_events;

bool TournamentPpvSeries(uint32_t day){
 return std::ranges::any_of(tournament_events,[&](const auto& event){
  return event.first%336==day%336;
 });
}

bool StripTournamentPpvs(std::vector<UniversePpvSetting>& proposal){
 for(auto it=tournament_events.rbegin();it!=tournament_events.rend();++it)
  if(!RestoreTournamentPpv(proposal,it->second))return false;
 return true;
}

std::filesystem::path minor_file;
std::map<uint32_t,Card> cards;
std::vector<uint32_t> unused_cards;
bool settings_ok=true,loaded=false;
uint32_t mirror_day=100000,auto_noc_attempt=100000,wm_recovery_attempt=100000,wm_recovery_object=0,wm_recovery_requested=100000;
uint32_t descriptor_scratch=0,descriptor_templates=0;
struct Request {bool pending=false;uint32_t day=0;UniversePpvSetting setting;};
Request request;
UniversePpvReply reply;
UniverseRosterPlan request_roster;uint32_t request_titles=0;bool request_checked=false;
thread_local bool booking=false,booking_preserve=false;
thread_local bool road_seed=false,road_building=false;
thread_local uint32_t road_count=0,road_object=0;
thread_local StoryPlan road_extra;
thread_local const uint8_t* road_seed_records=nullptr;
uint32_t road_recover_day=100000,road_recover_object=0;
thread_local UniversePpvSetting active;
uint32_t Read(uint8_t* b,uint32_t p){return uint32_t(b[p])<<24|uint32_t(b[p+1])<<16|uint32_t(b[p+2])<<8|b[p+3];}
void Write(uint8_t* b,uint32_t p,uint32_t n){b[p]=n>>24;b[p+1]=n>>16;b[p+2]=n>>8;b[p+3]=n;}
uint32_t P(uint8_t* b){const auto root=Read(b,0x82E407B4);return root?root+0x364B4:0;}
uint32_t Day(uint8_t* b){const auto p=P(b);return p?Read(b,p+23696):100000;}
bool Enabled(){return memory && settings_ok && rex::cvar::Query<bool>("universe_five_matches");}
bool RoadBookerObject(uint8_t* b,uint32_t object){
 // 82B8DA60 is also the game's constant-six function: r3 may be a scalar,
 // including UINT32_MAX. Never dereference it before checking mapped memory.
 if(!memory || object<0x10000 || object>0xFFFF0000)return false;
 auto heap=memory->LookupHeap(object);rex::memory::HeapAllocationInfo info{};
 if(!heap || !heap->QueryRegionInfo(object,&info) || !(info.state&rex::memory::kMemoryAllocationCommit) || !(info.protect&rex::memory::kMemoryProtectRead) || uint64_t(object)+4>uint64_t(info.base_address)+info.region_size)return false;
 return Read(b,object)==0x82032C58;
}
bool PpvBooker(uint8_t* b,uint32_t object) {
  if(!memory || PpvNativeRoadDate(Day(b)))return false;
  auto heap=memory->LookupHeap(object);rex::memory::HeapAllocationInfo info{};
  if(!heap || !heap->QueryRegionInfo(object,&info) || !(info.state&rex::memory::kMemoryAllocationCommit) || !(info.protect&rex::memory::kMemoryProtectRead))return false;
  const auto vtable=Read(b,object);
  return vtable==0x82032C58 || (vtable==0x82032C6C && PpvAt(settings,Day(b)));
}
Card* GetCard(uint8_t* b,uint32_t day,uint32_t count) {
  auto it=cards.find(day);
  if(it==cards.end()) {
    if(cards.size()>=2048)return nullptr;
    Card c;c.count=count;
    if(unused_cards.empty())c.address=memory->SystemHeapAlloc(kBytes);
    else{c.address=unused_cards.back();unused_cards.pop_back();}
    if(!c.address)return nullptr;
    std::memset(b+c.address,0,kBytes);
    it=cards.emplace(day,c).first;
  }
  return &it->second;
}
bool FutureCardEditable(uint8_t* b,uint32_t day) {
  const auto it=cards.find(day);
  return it==cards.end() || !it->second.generated ||
    !TitleCardHasResults({b+it->second.address,it->second.count*88});
}
void InvalidateFutureCard(uint8_t* b,const UniversePpvSetting& setting) {
  if(setting.day<=Day(b) || !FutureCardEditable(b,setting.day))return;
  if(auto it=cards.find(setting.day);it!=cards.end()) {
    auto& card=it->second;card.count=setting.matches;card.generated=false;card.mirrored=false;
    card.previous.fill(0);std::memset(b+card.address,0,kBytes);
  }
}
// Preserve the final defense of each belt. Earlier copies use an actual native
// weekly non-title descriptor, letting the normal pool/predicates choose people.
// No match records, participant IDs or shared templates are manufactured.
bool DescriptorHasTitle(PPCContext& context,uint8_t* b,uint32_t entry){
  const auto source=Read(b,entry);if(!source)return false;
  auto c=context;c.r3.u64=Read(b,source+8);sub_825CE258(c,b);
  return c.r3.u32==1;
}
uint32_t ExclusivePpvCategory(uint32_t category,uint32_t hosts){
  if(hosts==1){if(category>=12 && category<=14)return category-3;if(category==22)return 20;if(category==27)return 26;}
  if(hosts==2){if(category>=9 && category<=11)return category+3;if(category==20)return 22;if(category==26)return 27;}
  return category;
}
void NormalizeDescriptor(uint8_t* b,uint32_t entry,uint32_t index,const UniversePpvSetting& config){
  const auto source=Read(b,entry);if(!source || !descriptor_templates || index>=kUniversePpvMax)return;
  const auto category=Read(b,source+8),normalized=ExclusivePpvCategory(category,config.hosts);
  if(category==normalized)return;
  const auto own=descriptor_templates+index*140;
  std::memcpy(b+own,b+source,140);Write(b,own+8,normalized);Write(b,entry,own);
}
bool DiversifyDescriptor(PPCContext& context,uint8_t* b,uint32_t object,uint32_t entry,uint32_t index,const UniversePpvSetting& config){
  const auto belt=Read(b,entry+12);
  if(!descriptor_scratch || !Read(b,entry) || !DescriptorHasTitle(context,b,entry))return false;
  const auto saved_booking=booking;const auto saved_active=active;
  booking=true;active=config;
  bool duplicate=false;
  for(uint32_t next=index+1;next<config.matches;++next){
    auto c=context;c.r3.u64=object;c.r4.u64=descriptor_scratch;c.r5.u64=CalendarTemplateIndex(next,6,config.matches);
    __imp__sub_825C7A48(c,b);
    const auto source=Read(b,descriptor_scratch);
    const auto category=source?Read(b,source+8):0;
    if(category==15 || category==25)Write(b,descriptor_scratch+12,
      TitlePpvTag(config.hosts,next,{UniverseTitlesFor(1),UniverseTitlesFor(2)},Read(b,descriptor_scratch+12)));
    if(Read(b,descriptor_scratch) && Read(b,descriptor_scratch+12)==belt && DescriptorHasTitle(context,b,descriptor_scratch)){duplicate=true;break;}
  }
  bool replaced=false;
  if(duplicate){
    const auto native_pool=Read(b,entry+28);
    for(uint32_t attempt=0;attempt<6 && !replaced;++attempt){
      const auto brand=config.hosts==1?1u:config.hosts==2?2u:1u+((index+attempt/3)%2);
      auto c=context;c.r3.u64=object;c.r4.u64=descriptor_scratch+32;c.r5.u64=(index+attempt)%3;c.r6.u64=brand;
      __imp__sub_825C7848(c,b);
      if(Read(b,descriptor_scratch+32) && !DescriptorHasTitle(context,b,descriptor_scratch+32) && Read(b,descriptor_scratch+48)<119){
        std::memcpy(b+entry,b+descriptor_scratch+32,32);
        Write(b,entry+4,5);Write(b,entry+8,index);Write(b,entry+28,native_pool);
        replaced=true;
      }
    }
  }
  booking=saved_booking;active=saved_active;
  return replaced;
}

uint64_t SaveHash(){return UniverseCachedSaveHash(save_file);}
void U32(std::ostream& out,uint32_t n){char b[4]={char(n>>24),char(n>>16),char(n>>8),char(n)};out.write(b,4);}
uint32_t U32(std::istream& in){unsigned char b[4]{};in.read(reinterpret_cast<char*>(b),4);return uint32_t(b[0])<<24|uint32_t(b[1])<<16|uint32_t(b[2])<<8|b[3];}
void Mirror(uint8_t* b) {
  const auto day=Day(b);if(PpvRumbleDate(day))return;auto it=cards.find(day);
  if(day!=mirror_day) {mirror_day=day;if(it!=cards.end())it->second.mirrored=false;}
  if(it==cards.end() || !it->second.generated)return;
  auto& c=it->second;const auto p=P(b);
  for(uint32_t i=0;i<std::min(c.count,6u);++i) {
    auto native=b+p+18814+i*88;
    auto side=b+c.address+(i==5 && c.count>6?c.count-1:i)*88;
    auto prior=c.previous.data()+i*88;
    // A new date owns a distinct side card. Never import a prior PPV's result
    // merely because the same opponents meet again. Manual writes pin this card.
    if(!c.mirrored)std::memcpy(native,side,88);
    else UniverseMergeResultRecord(native,side,prior,true);
    std::memcpy(prior,native,88);
  }
  c.mirrored=true;
}
// Retired dates must not remain in the side-card archive. Release only
// orphan records; other dates (including partially played cards) are untouched.
void PruneOrphanCards(uint8_t* b){
 for(auto it=cards.begin();it!=cards.end();){
  if(PpvAt(settings,it->first)){++it;continue;}
  if(it->second.address){std::memset(b+it->second.address,0,kBytes);unused_cards.push_back(it->second.address);}
  UNIVERSE_LOG_INFO("Universe PPV: discarded orphan side card for day {}",it->first);
  it=cards.erase(it);
 }
}
bool SaveCards(uint8_t* b) {
  const auto hash=SaveHash();if(!hash)return false;
  std::error_code ec;std::filesystem::create_directories(cards_file.parent_path(),ec);
  auto tmp=cards_file;tmp+=".tmp";
  std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
  out.write("SVRPPV5\0",8);U32(out,uint32_t(hash>>32));U32(out,uint32_t(hash));
  uint32_t count=0;for(auto& [day,c]:cards)if(c.generated && PpvAt(settings,day))++count;
  U32(out,count);
  std::array<uint32_t,8> revisions{};std::array<bool,8> revision_ready{};
  for(auto& [day,c]:cards)if(c.generated && PpvAt(settings,day)) {
    const auto config=PpvAt(settings,day);
    const auto brands=config?(config->hosts&7):3u;
    if(!revision_ready[brands]){revisions[brands]=UniverseTitleFingerprint(brands);revision_ready[brands]=true;}
    U32(out,day);U32(out,c.count);U32(out,revisions[brands]);U32(out,config?config->matches:c.count);out.write(reinterpret_cast<char*>(b+c.address),kBytes);
  }
  out.close();if(!out)return false;
  std::filesystem::rename(tmp,cards_file,ec);
  if(!ec)UNIVERSE_LOG_INFO("Universe PPV: {} independent cards saved",count);
  return !ec;
}
}
std::function<void()> UniverseCapturePpvEdit(uint8_t* b){
 std::lock_guard lock(mutex);std::vector<std::function<void()>> backing;
 for(const auto& [day,c]:cards)backing.push_back(UniverseEditBytes(b,c.address,kBytes));
 return [backing,keep_settings=settings,keep_tournaments=tournament_events,keep_minor_series=minor_series,keep_auto_noc_attempt=auto_noc_attempt,keep_wm_recovery_attempt=wm_recovery_attempt,keep_wm_recovery_requested=wm_recovery_requested,keep_road_recover_day=road_recover_day,keep_settings_ok=settings_ok,keep_loaded=loaded,keep_cards=cards,keep_unused_cards=unused_cards,keep_mirror_day=mirror_day,keep_seen=seen,keep_request=request,keep_reply=reply,keep_request_roster=request_roster,keep_request_titles=request_titles,keep_request_checked=request_checked]{std::lock_guard lock(mutex);for(const auto& restore:backing)restore();settings=keep_settings;tournament_events=keep_tournaments;minor_series=keep_minor_series;auto_noc_attempt=keep_auto_noc_attempt;wm_recovery_attempt=keep_wm_recovery_attempt;wm_recovery_requested=keep_wm_recovery_requested;road_recover_day=keep_road_recover_day;settings_ok=keep_settings_ok;loaded=keep_loaded;cards=keep_cards;unused_cards=keep_unused_cards;mirror_day=keep_mirror_day;seen=keep_seen;request=keep_request;reply=keep_reply;request_roster=keep_request_roster;request_titles=keep_request_titles;request_checked=keep_request_checked;};
}
void InstallUniversePpv(rex::memory::Memory* m,const std::filesystem::path& saves) {
  std::lock_guard lock(mutex);
  settings.clear();tournament_events.clear();minor_series.clear();settings_ok=true;road_recover_day=100000;road_recover_object=0;wm_recovery_attempt=100000;wm_recovery_object=0;
  memory=m;
  if(!descriptor_scratch)descriptor_scratch=m->SystemHeapAlloc(64);
  if(!descriptor_templates)descriptor_templates=m->SystemHeapAlloc(kUniversePpvMax*140);
  config_file=saves/".universe"/"ppv.cfg";cards_file=saves/".universe"/"ppv_cards.bin";save_file=saves/"SaveData.dat";
  if(std::filesystem::exists(config_file)) {
    std::ifstream in(config_file);settings_ok=ReadPpvSettings(in,settings);
    if(!settings_ok)REXLOG_ERROR("Universe PPV: invalid ppv.cfg; file preserved, PPV extension disabled");
  }
  minor_file=saves/".universe"/"minor_shows.cfg";
  if(std::filesystem::exists(minor_file)){std::ifstream in(minor_file);if(!ReadPpvSettings(in,minor_series)){settings_ok=false;REXLOG_ERROR("Universe: invalid minor show file preserved");}}
  std::error_code ec;seen=std::filesystem::last_write_time(save_file,ec);
}
const UniversePpvSetting* UniverseMinorAt(uint32_t day){
 static thread_local UniversePpvSetting found;std::lock_guard lock(mutex);
 if(day%28==27)return nullptr;
 if(const auto existing=PpvAt(settings,day);existing && existing->template_month!=kMinorShowTemplate)return nullptr;
 for(const auto& series:minor_series)if(day>=series.day && day%7==series.day%7){found=series;found.day=day;return &found;}
 return nullptr;
}
bool UniverseMinorRetire(uint32_t weekday,std::string& error){
 std::lock_guard lock(mutex);
 auto proposal=minor_series;
 std::erase_if(proposal,[&](const auto& series){return series.day%7==weekday;});
 auto tmp=minor_file;tmp+=".tmp";
 std::ofstream out(tmp);WritePpvSettings(out,proposal);out.close();
 if(!out){error="Could not save minor show conversion.";return false;}
 std::error_code ec;std::filesystem::rename(tmp,minor_file,ec);
 if(ec){error=ec.message();return false;}
 const auto previous_settings=settings;
 const auto previous_series=minor_series;
 const auto current=Day(memory->virtual_membase());
 std::erase_if(settings,[&](const auto& event){return event.template_month==kMinorShowTemplate && event.day>current && event.day%7==weekday && FutureCardEditable(memory->virtual_membase(),event.day);});
 auto settings_tmp=config_file;settings_tmp+=".tmp";
 auto base=settings;
 if(!StripTournamentPpvs(base)){error="TOURNAMENT PPV SETTINGS COULD NOT BE PRESERVED.";return false;}
 std::ofstream settings_out(settings_tmp);WritePpvSettings(settings_out,base);settings_out.close();
 if(settings_out)std::filesystem::rename(settings_tmp,config_file,ec);
 if(!settings_out || ec){
   settings=previous_settings;
   std::ofstream restore(minor_file);WritePpvSettings(restore,previous_series);
   error="Could not commit the updated calendar.";return false;
 }
 minor_series=std::move(proposal);
 if(memory){auto* b=memory->virtual_membase();PruneOrphanCards(b);
  if(!SaveCards(b))REXLOG_ERROR("Universe PPV: could not persist retired minor-show cards");}
 return true;
}
bool UniverseMinorSubmit(uint32_t current,const UniversePpvSetting& series,std::string& error){
 std::lock_guard lock(mutex);error.clear();
 if(!Enabled() || series.day<=current || series.template_month!=kMinorShowTemplate || !PpvSettingValid(series)){error="Choose a future free weekday and 3-7 matches.";return false;}
 auto proposal=minor_series;auto saved_series=series;for(const auto& s:proposal)if(s.day%7==series.day%7)saved_series.day=std::min(s.day,series.day);std::erase_if(proposal,[&](auto s){return s.day%7==series.day%7;});proposal.push_back(saved_series);
 std::error_code ec;std::filesystem::create_directories(minor_file.parent_path(),ec);
 if(!ec && std::filesystem::exists(minor_file))std::filesystem::copy_file(minor_file,minor_file.string()+".bak",std::filesystem::copy_options::overwrite_existing,ec);
 if(ec){error="Could not back up minor shows.";return false;}
 auto tmp=minor_file;tmp+=".tmp";std::ofstream out(tmp);WritePpvSettings(out,proposal);out.close();
 if(!out){error="Could not save minor shows.";return false;}std::filesystem::rename(tmp,minor_file,ec);
 if(ec){error="Could not commit minor shows.";return false;}
 minor_series=std::move(proposal);
 for(auto& dated:settings)if(dated.template_month==kMinorShowTemplate && dated.day>=series.day && dated.day%7==series.day%7 && FutureCardEditable(memory->virtual_membase(),dated.day)){
  dated.matches=series.matches;dated.hosts=series.hosts;InvalidateFutureCard(memory->virtual_membase(),dated);
 }
 return true;
}
void UniversePpvReset(){std::lock_guard lock(mutex);for(auto& [d,c]:cards){c.generated=false;c.mirrored=false;if(memory && c.address)std::memset(memory->virtual_membase()+c.address,0,kBytes);}mirror_day=100000;auto_noc_attempt=100000;wm_recovery_attempt=100000;wm_recovery_requested=100000;loaded=true;request={};request_checked=false;reply={};}
bool UniversePpvRemoveBrand(uint32_t removed,uint32_t replacement,uint32_t remaining,uint32_t current,std::string& error){
 std::lock_guard lock(mutex);
 const auto remap=[&](uint32_t hosts){
   const auto old=hosts;
   hosts&=~((1u<<removed)|(replacement<3?(1u<<replacement):0u));
   if(replacement<3 && (old&(1u<<replacement)))hosts|=1u<<removed;
   hosts&=remaining;
   return hosts?hosts:remaining;
 };
 auto proposal=settings;
 for(const auto& event:settings){
   auto changed=event;changed.hosts=remap(event.hosts);
   if(PpvProtectedDate(event.day) && (event.hosts&(1u<<removed)) && (event.hosts&(event.hosts-1)))changed.hosts=remaining;
   if(changed.hosts==event.hosts)continue;
   if(TournamentPpvSeries(event.day)){
    error="CANCEL THE TOURNAMENT BEFORE CHANGING ITS PPV HOST BRANDS.";return false;
   }
   if(changed.day<=current){
     if(changed.template_month==kMinorShowTemplate)continue;
     changed.day+=((current-changed.day)/336+1)*336;
     if(changed.day>=changed.stop_day)continue;
     if(const auto newer=PpvAt(settings,changed.day);newer && newer->hosts!=event.hosts)continue;
   }
   auto found=std::find_if(proposal.begin(),proposal.end(),[&](const auto& p){return p.day==changed.day;});
   if(found==proposal.end())proposal.push_back(changed);else *found=changed;
 }
 auto minor=minor_series;
 for(auto& event:minor)event.hosts=remap(event.hosts);
 auto base=proposal;
 if(!StripTournamentPpvs(base)){error="TOURNAMENT PPV SETTINGS COULD NOT BE PRESERVED.";return false;}
 std::error_code ec;
 for(const auto& pair:{std::pair{config_file,&base},std::pair{minor_file,&minor}}){
   auto tmp=pair.first;tmp+=".tmp";
   std::ofstream out(tmp);WritePpvSettings(out,*pair.second);out.close();
   if(!out){error="Could not save participating brands.";return false;}
   std::filesystem::rename(tmp,pair.first,ec);
   if(ec){error="Could not commit participating brands.";return false;}
 }
 const auto prior=settings;
 settings=std::move(proposal);minor_series=std::move(minor);
 if(memory){auto* b=memory->virtual_membase();
  for(const auto& [date,card]:cards)if(date>current){
   const auto before=PpvAt(prior,date);const auto old=before?*before:UniversePpvSetting{};const bool existed=before!=nullptr;
   const auto after=PpvAt(settings,date);
   if(existed && after && (old.hosts!=after->hosts || old.matches!=after->matches || old.template_month!=after->template_month))InvalidateFutureCard(b,*after);
  }
  PruneOrphanCards(b);
 }
 return true;
}
void UniversePpvResetCalendar(){
  std::lock_guard lock(mutex);
  UniversePpvReset();
  for(const auto& [day,card]:cards)if(card.address)unused_cards.push_back(card.address);
  cards.clear();
  wm_recovery_object=0;
}
void UniversePpvLoaded(uint8_t* b) {
  std::lock_guard lock(mutex);UniversePpvReset();
  auto base=settings;
  if(StripTournamentPpvs(base)){
    settings=std::move(base);
    tournament_events=UniverseTournamentPpvEdits();
    for(const auto& [day,edit]:tournament_events)ApplyTournamentPpv(settings,edit);
  }else REXLOG_ERROR("Universe tournament: could not detach prior PPV overlays");
  for(const auto& series:minor_series)for(uint32_t d=series.day;d<=std::min(99999u,Day(b)+364);d+=7)if(d%28!=27 && !PpvAt(settings,d)){auto dated=series;dated.day=d;settings.push_back(dated);}
  std::ifstream in(cards_file,std::ios::binary);std::vector<UniverseStoredPpvCard> parsed;bool current_format=false;
  if(UniverseReadPpvCards(in,SaveHash(),parsed,current_format)){
    for(auto& saved:parsed){

      const auto config=PpvAt(settings,saved.day);
      if(!config){REXLOG_WARN("Universe PPV: skipped saved card for removed event on day {}",saved.day);continue;}
      const auto brands=config?(config->hosts&7):3u;
      if(config && PpvSurvivorPendingNeedsRebook(saved.day,Day(b),config->template_month,{saved.data.data(),saved.n*88})){UNIVERSE_LOG_INFO("Universe Survivor Series: rebuilding pending card without elimination main event on day {}",saved.day);continue;}
      if(saved.day<=Day(b) || TitleCardHasResults(saved.data) || (current_format && config->matches==saved.requested && saved.revision==UniverseTitleFingerprint(brands)))
        if(auto c=GetCard(b,saved.day,saved.n)){
          c->count=saved.n;std::memcpy(b+c->address,saved.data.data(),saved.data.size());c->generated=true;}
    }
  }
  std::error_code ec;seen=std::filesystem::last_write_time(save_file,ec);
}
std::vector<UniversePpvSetting> UniversePpvSettingsWithoutTournament(uint32_t day){
 std::lock_guard lock(mutex);
 auto result=settings;
 if(auto it=tournament_events.find(day);it!=tournament_events.end())RestoreTournamentPpv(result,it->second);
 return result;
}
std::vector<UniversePpvSetting> UniversePpvSettings(){
 std::lock_guard lock(mutex);
 auto result=settings;
 const auto current=memory?Day(memory->virtual_membase()):0u;
 const auto first=current/336*336;
 for(uint32_t day=first;day<std::min(100000u,first+1008);++day)
  if(const auto event=PpvAt(settings,day)){
    if(std::none_of(result.begin(),result.end(),[day](const auto& p){return p.day==day;}))result.push_back(*event);
  }
 for(auto& event:result)if(PpvRumbleDate(event.day)){event.matches=6;}
 return result;
}
std::vector<uint32_t> UniversePpvReadyDays(){std::lock_guard lock(mutex);std::vector<uint32_t> result;for(const auto& [day,c]:cards)if(c.generated)result.push_back(day);return result;}
uint32_t UniversePpvNextBrandEvent(uint32_t after,uint32_t brand,uint32_t through){
 if(brand>=3 || after>=100000)return 100000;
 std::lock_guard lock(mutex);
 for(uint32_t day=after+1;day<=through && day<100000;++day){
  if(const auto event=PpvAt(settings,day)){
   if(event->template_month!=kMinorShowTemplate && (event->hosts&(1u<<brand)))return day;
  }else if(day%28==27)return day;
 }
 return 100000;
}
namespace {
bool TitleHostsAffected(uint32_t hosts,uint32_t brands){return (hosts&brands) || ((hosts&4) && brands);}
}
bool UniversePpvTitleCardsCheck(uint8_t* b,uint32_t brands,uint32_t& prepared,std::string& error){
 std::lock_guard lock(mutex);const auto day=Day(b);
 for(const auto& [date,c]:cards)if(date>day && c.generated){
  const auto config=PpvAt(settings,date);if(!config || !TitleHostsAffected(config->hosts,brands))continue;
  if(TitleCardHasResults({b+c.address,c.count*88}))continue;
  ++prepared;
 }
 return true;
}
void UniversePpvTitleCardsRebook(uint8_t* b,uint32_t brands){
 std::lock_guard lock(mutex);const auto day=Day(b);
 // A saved setting can originate years ago. Invalidate actual dated cards,
 // including recurring instances, rather than only its original start date.
 for(const auto& [date,card]:cards)if(date>day){
  if(const auto setting=PpvAt(settings,date);setting && TitleHostsAffected(setting->hosts,brands)){const auto dated=*setting;InvalidateFutureCard(b,dated);}
 }
 if(!SaveCards(b))REXLOG_ERROR("Universe titles: could not save PPV invalidation; title revision will protect reload");
}
void UniversePpvRankingCardsRebook(uint8_t* b,uint32_t brands,uint32_t title,uint32_t defense_day){
 std::lock_guard lock(mutex);
 const auto current=Day(b);
 bool changed=false;
 for(const auto& [date,card]:cards){
  if(date<=current || !card.generated || !FutureCardEditable(b,date))continue;
  const auto setting=PpvAt(settings,date);
  if(!setting || !(setting->hosts&brands) ||
     (date!=defense_day && !PpvWrestlemaniaDate(date) &&
      !TitleCardHasDefense({b+card.address,card.count*88},title)))continue;
  const auto dated=*setting;
  InvalidateFutureCard(b,dated);
  changed=true;
 }
 if(changed && !SaveCards(b))REXLOG_ERROR("Universe rankings: could not persist pending PPV invalidation");
}
bool UniversePpvNativeRoadEvent(uint8_t* b){return PpvNativeRoadDate(Day(b));}
uint32_t UniverseRoadWinner(uint8_t* b,uint32_t date){
 const auto current=Day(b);
 const auto p=P(b);
 if(!p || current>=100000 || date>=100000 || date/336!=current/336 ||
    current%336<27 || date%336<27 || date%336>83)return 512;
 return uint32_t(b[p+20750])<<8|b[p+20751];
}
UniversePpvReply UniversePpvGetReply(){std::lock_guard lock(mutex);return reply;}
std::string UniversePpvRosterError(PPCContext& context,uint8_t* b,const UniversePpvSetting& setting){
 if(PpvRumbleDate(setting.day)){
  const auto hosts=setting.hosts&UniverseMajorBrandMask();
  if(!hosts || !(hosts&(hosts-1)))return "Select at least two participating brands for Royal Rumble.";
  const auto live=UniverseRosterDraft({});
  std::set<uint32_t> seen;uint32_t represented=0;
  for(const auto& person:UniverseRosterPeople(context,b)){
   const auto home=RosterHome(live,person);
   if(person.id<512 && !person.woman && StoryHosts(hosts,home) && seen.insert(person.id).second)represented|=1u<<home;
  }
  if(seen.size()<30 || represented!=hosts)return "Royal Rumble needs 30 eligible men across the selected brands, with at least one from each.";
  std::set<uint32_t> worlds;
  for(unsigned brand=0;brand<3;++brand){
   const auto title=live.shows[brand].titles[0];
   if((hosts&(1u<<brand)) && title<14 && !UniverseTitleWomen(title))worlds.insert(title);
  }
  if(seen.size()<30+2*worlds.size())return "Royal Rumble needs 30 entrants after reserving the participants in world title matches.";
  return {};
 }
 if(PpvWrestlemaniaDate(setting.day)){
  if(setting.matches<6 || setting.matches>kUniversePpvMax)return "WrestleMania supports 6-12 matches. Native special matches are reserved.";
  const auto live=UniverseRosterDraft({});uint32_t men=0,women=0;std::set<uint32_t> seen;
  for(const auto& p:UniverseRosterPeople(context,b)){const auto h=RosterHome(live,p);if(h<3 && ((setting.hosts&UniverseMajorBrandMask())&(1u<<h)) && seen.insert(p.id).second)(p.woman?women:men)++;}
  // Six MITB entrants consume four more people than an ordinary singles bout.
  const auto maximum=std::min(kUniversePpvMax,UniverseSinglesCapacity(men>=6?men-4:0,women));
  if(men<6 || setting.matches>maximum)return "WRESTLEMANIA ROSTER CAPACITY\nMaximum supported matches: "+std::to_string(maximum)+"\nReserve six eligible men for Money in the Bank and two participants per remaining match. Tag defenses may shorten the actual card.";
  return {};
 }
 auto effective=setting;effective.hosts&=UniverseMajorBrandMask();
 if(!effective.hosts)return "Select at least one participating brand.";
 const auto roster=UniverseRosterDraft({});std::set<uint32_t> seen;uint32_t men=0,women=0;
 std::array<uint32_t,3> brand_men{},brand_women{};
 for(const auto& person:UniverseRosterPeople(context,b)){
  const auto home=RosterHome(roster,person);
  if(home<3 && (effective.hosts&(1u<<home)) && seen.insert(person.id).second){(person.woman?women:men)++;if(person.woman)++brand_women[home];else ++brand_men[home];}
 }
 if(effective.template_month==6){StoryPlan plan;std::string error;UniverseNoCPlan(context,b,effective.hosts,effective.matches,plan,error);return error;}
 uint32_t specials=effective.template_month==10?1:0;
 if(effective.template_month==1){for(uint32_t home=0;home<3;++home)if(effective.hosts&(1u<<home)){
  if(brand_men[home]<6)return "Maximum supported matches: 0\nElimination Chamber needs six eligible men in each participating world-title division.";
  ++specials;
 }}
 uint32_t within_brands=0;for(unsigned h=0;h<3;++h)within_brands+=UniverseSinglesCapacity(brand_men[h],brand_women[h]);
 const auto limit=effective.template_month==kMinorShowTemplate?kUniverseWeeklyMax:kUniversePpvMax;
 const auto maximum=std::min({within_brands,UniverseEventCapacity(men,women,specials),limit});
 if(effective.matches>maximum)return "ROSTER CAPACITY\nMaximum supported matches: "+std::to_string(maximum)+"\nRequested matches: "+std::to_string(effective.matches)+"\nEligible Superstars: "+std::to_string(men+women)+"\nEach brand needs compatible opponents. Add eligible members or reduce matches.";
 return {};
}
static bool SavePpvSettings(const std::vector<UniversePpvSetting>& candidate,std::string& error){
    auto base=candidate;
    if(!StripTournamentPpvs(base)){error="TOURNAMENT PPV SETTINGS COULD NOT BE PRESERVED.";return false;}
    std::error_code ec;std::filesystem::create_directories(config_file.parent_path(),ec);
    if(!ec && std::filesystem::exists(config_file))
      std::filesystem::copy_file(config_file,config_file.string()+".bak",std::filesystem::copy_options::overwrite_existing,ec);
    if(ec){error="Could not back up PPV settings. Nothing applied.";return false;}
    auto tmp=config_file;tmp+=".tmp";std::ofstream out(tmp);WritePpvSettings(out,base);out.close();
    if(!out){error="Could not write PPV settings. Nothing applied.";return false;}
    std::filesystem::rename(tmp,config_file,ec);
    if(ec){error="Could not commit PPV settings. Nothing applied.";return false;}
    return true;
}
bool UniversePpvApplyTournament(uint8_t* b,uint32_t today,uint32_t date,uint32_t hosts,bool annual,
                               bool replace,uint32_t match_limit,TournamentPpvEdit& edit,std::string& error){
 std::lock_guard lock(mutex);
 if(!Enabled() || !loaded || request.pending || today!=Day(b) || date<=today ||
    std::ranges::any_of(tournament_events,[&](const auto& item){return TournamentPpvOverlap(item.second,date,annual);}) ||
    !FutureCardEditable(b,date) || !hosts || (hosts&UniverseMajorBrandMask())!=hosts){
  error="THIS PPV CANNOT BE EDITED.";return false;
 }
 auto plan=PlanTournamentPpv(settings,date,hosts,annual,replace,match_limit);
 if(!plan){error="THIS DATE NO LONGER MATCHES THE SELECTED PPV.";return false;}
 edit=*plan;
 auto next=settings;
 ApplyTournamentPpv(next,edit);
 if(next.size()>2048){error="THE PPV CALENDAR IS FULL.";return false;}
 settings=std::move(next);
 tournament_events.emplace(date,edit);
 for(const auto& [when,card]:cards)if(when>=date && when%336==date%336)
  if(const auto after=PpvAt(settings,when))InvalidateFutureCard(b,*after);
 return SaveCards(b) || (error="COULD NOT WRITE PPV CARDS.",false);
}

bool UniversePpvRestoreTournament(uint8_t* b,uint32_t today,const TournamentPpvEdit& edit,std::string& error){
 std::lock_guard lock(mutex);
 const auto date=edit.applied.day;
 auto next=settings;
 const auto universe=P(b);
 const bool current=date==today && mirror_day==date && universe;
 if(!Enabled() || !loaded || request.pending || today!=Day(b) || date<today ||
    (current && TitleCardHasResults({b+universe+18814,6*88})) ||
    !FutureCardEditable(b,date) || !RestoreTournamentPpv(next,edit)){
  error="THIS EVENT HAS CHANGED OR ALREADY STARTED.";return false;
 }
 settings=std::move(next);
 tournament_events.erase(date);
 if(current){
  std::memset(b+universe+18814,0,6*88);
  mirror_day=100000;
 }
 if(date==today)if(auto it=cards.find(date);it!=cards.end()){
  auto& card=it->second;
  card.generated=card.mirrored=false;
  card.previous.fill(0);
  std::memset(b+card.address,0,kBytes);
 }
 PruneOrphanCards(b);
 for(const auto& [when,card]:cards)if(when>=date && when%336==date%336)
  if(const auto after=PpvAt(settings,when))InvalidateFutureCard(b,*after);
 return SaveCards(b) || (error="COULD NOT WRITE PPV CARDS.",false);
}

// Preserve a played or already opened PPV and stop its future recurrence.
bool UniversePpvKeepHistoricalTournament(uint8_t* b,uint32_t today,const TournamentPpvEdit& edit,
                                         TournamentPpvEdit& historical,std::string& error){
 std::lock_guard lock(mutex);
 const auto date=edit.applied.day;
 auto next=settings;
 if(!Enabled() || !loaded || request.pending || today!=Day(b) || date>today ||
    !RestoreTournamentPpv(next,edit)){
  error="THE ORIGINAL PPV CONFIGURATION COULD NOT BE RECOVERED.";return false;
 }
 const auto original=PpvAt(next,date);
 const auto plan=PlanTournamentPpv(next,date,edit.applied.hosts,false,original || date%28==27,edit.applied.matches);
 if(!plan){error="COULD NOT END THE ANNUAL PPV SERIES.";return false;}
 historical=*plan;historical.applied.matches=edit.applied.matches;
 ApplyTournamentPpv(next,historical);
 settings=std::move(next);
 tournament_events[date]=historical;
 PruneOrphanCards(b);
 for(const auto& [when,card]:cards)if(when>date && when%336==date%336)
  if(const auto after=PpvAt(settings,when))InvalidateFutureCard(b,*after);
 return SaveCards(b) || (error="COULD NOT WRITE PPV CARDS.",false);
}

bool UniversePpvRetire(uint8_t* b,uint32_t day,std::string& error){
  std::lock_guard lock(mutex);
  const auto current=Day(b);
  if(!Enabled() || !loaded || request.pending || current>=100000){
    error="PPV settings are unavailable. Try again.";return false;
  }
  if(TournamentPpvSeries(day)){error="CANCEL THE TOURNAMENT BEFORE REMOVING THIS PPV.";return false;}
  auto candidate=settings;
  if(day<=current || !PpvRetireSeries(candidate,day)){
    error="Select a future custom PPV to remove.";return false;
  }
  for(const auto& [date,card]:cards)
    if(date>=day && date%336==day%336 && !PpvAt(candidate,date) && !FutureCardEditable(b,date)){
      error="This PPV series already contains results. Its settings and cards were preserved.";return false;
    }
  if(!SavePpvSettings(candidate,error))return false;
  settings=std::move(candidate);
  PruneOrphanCards(b);
  if(!SaveCards(b))REXLOG_ERROR("Universe PPV: could not persist retired cards; obsolete dates are skipped on load");
  UNIVERSE_LOG_INFO("Universe PPV: custom series removed starting day {}",day);
  return true;
}
bool UniversePpvSubmit(uint32_t current,const UniversePpvSetting& setting,std::string& error,PPCContext* supplied) {
  std::lock_guard lock(mutex);
  if(!Enabled() || !loaded || request.pending || !PpvSettingValid(setting) || setting.day<=current ||
     (!PpvAt(settings,setting.day) && settings.size()>=2048)) {error="Choose a future editable Saturday or Sunday, ordinary template, 3-12 matches and participating shows.";return false;}
  if(TournamentPpvSeries(setting.day)){error="CANCEL THE TOURNAMENT BEFORE EDITING THIS PPV SERIES.";return false;}
  auto proposal=setting;
  const auto active_brands=UniverseMajorBrandMask();
  proposal.hosts&=active_brands;
  if(!proposal.hosts && !PpvRumbleDate(proposal.day))proposal.hosts=active_brands;
  if(PpvProtectedDate(proposal.day)){
    proposal.template_month=(proposal.day/28)%12;
  }
  if(PpvRumbleDate(proposal.day))proposal.matches=6;
  if(PpvWrestlemaniaDate(proposal.day))proposal.matches=std::clamp(proposal.matches,6u,kUniversePpvMax);
  if(!supplied){error="Use the in-game Edit Calendar menu to validate the roster before saving.";return false;}
  error=UniversePpvRosterError(*supplied,memory->virtual_membase(),proposal);
  if(!error.empty())return false;
  request_roster=UniverseRosterDraft({});request_titles=UniverseTitleFingerprint(proposal.hosts);request_checked=true;
  request={true,current,proposal};reply={true,false,"Saving PPV settings..."};return true;
}
void UniversePpvTick(uint8_t* b,const std::vector<UniverseCalendarConfig>& history) {
  std::lock_guard lock(mutex);
  if(!loaded || !Enabled())return;
  for(const auto& series:minor_series)for(uint32_t d=series.day;d<=std::min(99999u,Day(b)+364);d+=7)if(d%28!=27 && !PpvAt(settings,d)){
   const auto weekly=CalendarConfigAt(history,d);if(std::find(weekly.days.begin(),weekly.days.end(),d%7)!=weekly.days.end())continue;
   auto dated=series;dated.day=d;settings.push_back(dated);
  }
  // Use the same backed-up atomic settings transaction as the editor, so the
  // expanded native NOC date remains identifiable on reload after it is past.
  const auto noc=PpvNextChampionshipEvent(Day(b));
  const auto default_hosts=UniverseMajorBrandMask();std::set<uint32_t> noc_titles;const auto default_roster=UniverseRosterDraft({});
  for(uint32_t home=0;home<3;++home)if(default_hosts&(1u<<home))for(auto title:default_roster.shows[home].titles)if(title<14)noc_titles.insert(title);
  const auto noc_count=std::min(kUniversePpvMax,std::max(8u,uint32_t(noc_titles.size())));
  if(Day(b)<100000 && !request.pending && auto_noc_attempt!=noc && settings.size()<2048 && !PpvAt(settings,noc) && PpvSettingValid({noc,6,noc_count,default_hosts})){
   auto_noc_attempt=noc;request_checked=false;request={true,Day(b),{noc,6,noc_count,default_hosts}};reply={true,false,"Preparing Night of Champions..."};
  }
  if(!request.pending && !UniverseNativeEditorActive() && UniverseThirdBrandVisible())for(uint32_t month=Day(b)/28;month<=Day(b)/28+12;++month){
   const auto date=month*28+27;if(date<=Day(b) || date>=100000 || !PpvProtectedDate(date) || PpvNativeRoadDate(date) || PpvAt(settings,date) || settings.size()>=2048)continue;
   request_checked=false;request={true,Day(b),{date,month%12,6,UniverseMajorBrandMask()}};reply={true,false,"Preparing participating shows..."};break;
  }
  if(request.pending) {
    const auto q=request;const bool checked=request_checked;request_checked=false;request.pending=false;reply.pending=false;
    if(Day(b)!=q.day){reply.message="Universe changed. Reopen the editor.";return;}
    if(checked && (UniverseRosterDraft({})!=request_roster || UniverseTitleFingerprint(q.setting.hosts)!=request_titles)){reply.message="Roster or championships changed. Reopen the editor.";return;}
    if(q.setting.day%7==5){
      const auto config=CalendarConfigAt(history,q.setting.day);
      if(std::find(config.days.begin(),config.days.end(),5u)!=config.days.end()){
        reply.message="A weekly show already occupies Saturday.";return;
      }
    }
    if(!FutureCardEditable(b,q.setting.day)){
      reply.message="This PPV already contains results. Its settings and card were preserved.";return;
    }
    auto candidate=settings;
    candidate.erase(std::remove_if(candidate.begin(),candidate.end(),[&](auto& p){return p.day==q.setting.day;}),candidate.end());
    candidate.push_back(q.setting);
    std::sort(candidate.begin(),candidate.end(),[](auto& a,auto& c){return a.day<c.day;});
    if(!SavePpvSettings(candidate,reply.message))return;
    settings=std::move(candidate);
    // Future cards may have been prepared already. Rebook that date with its new
    // settings; current/past PPVs remain rejected by Submit and are never reset.
    for(const auto& [date,card]:cards)if(date>=q.setting.day && date%336==q.setting.day%336)
      if(const auto event=PpvAt(settings,date))InvalidateFutureCard(b,*event);
    if(!SaveCards(b))REXLOG_ERROR("Universe PPV: could not persist card invalidation after editing day {}",q.setting.day);
    reply.ok=true;reply.message="PPV saved for Universe day "+std::to_string(q.setting.day)+".";
    UNIVERSE_LOG_INFO("Universe PPV: day {}, template {}, {} matches, hosts {} saved",q.setting.day,q.setting.template_month,q.setting.matches,q.setting.hosts);
  }
  Mirror(b);
  std::error_code ec;const auto t=std::filesystem::last_write_time(save_file,ec);
  if(!ec && t!=seen && SaveCards(b))seen=t;
}
void UniversePpvBeforeSave(uint8_t* b){std::lock_guard lock(mutex);Mirror(b);}
uint32_t UniversePpvResolveShow(uint32_t day,uint32_t original) {
  std::lock_guard lock(mutex);
  return Enabled() && PpvAt(settings,day)?5:original;
}
void UniversePpvRepairTitleCard(PPCContext&,uint8_t* b,uint32_t address,uint32_t count){
 if(!Enabled() || !address || count!=6 || TitleCardHasResults({b+address,count*88}))return;
 std::lock_guard lock(mutex);const auto date=Day(b);
 if(address!=P(b)+18814 || TitleCardHasResults({b+P(b)+20398,4*88}) || wm_recovery_attempt==date || !PpvNativeRoadNeedsRepair(date,{b+address,6*88}))return;
 wm_recovery_requested=date; // Read path only requests work; no booker or writes here.
}
void UniversePpvRecoverPending(PPCContext& context,uint8_t* b,uint32_t root){
 UniverseRoadRecoverCurrent(context,b,root);
 std::unique_lock lock(mutex);
 if(!Enabled() || wm_recovery_requested==100000)return;
 const auto date=Day(b);if(date!=wm_recovery_requested){wm_recovery_requested=100000;return;}
 if(!root || Read(b,root+56)>2)return; // Matches (collapsed/expanded) and Schedule.
 const auto address=P(b)+18814;
 if(TitleCardHasResults({b+P(b)+20398,4*88}) || !PpvNativeRoadNeedsRepair(date,{b+address,6*88})){wm_recovery_requested=100000;return;}
 static thread_local bool recovering=false;
 if(recovering || wm_recovery_attempt==date)return;
 wm_recovery_requested=100000;
 wm_recovery_attempt=date;
 if(!wm_recovery_object)wm_recovery_object=memory->SystemHeapAlloc(8192);
 if(!wm_recovery_object)return;
 recovering=true;
 lock.unlock(); // Native booker takes the shows lock before the PPV lock.
 auto call=context;call.r3.u64=wm_recovery_object;sub_825C7420(call,b);
 Write(b,wm_recovery_object+7108,0); // Generate fresh; do not reuse an empty current card.
 call=context;call.r3.u64=wm_recovery_object;sub_825C80B0(call,b);
 const auto temporary=wm_recovery_object+7168;
 uint32_t valid=0;
 for(uint32_t i=0;i<6;++i){
  if(Read(b,wm_recovery_object+20+i*868+8)!=1)continue;
  call=context;call.r3.u64=wm_recovery_object;call.r4.u64=temporary+i*88;call.r5.u64=i;sub_825C6DC8(call,b);
  valid+=b[temporary+i*88+3]!=0;
 }
 lock.lock();
 bool still_pending=Day(b)==date && PpvNativeRoadNeedsRepair(date,{b+address,6*88});
 const bool recovered=valid==6 && still_pending && (date%336!=27 || (b[temporary+5*88]==0x18 && b[temporary+5*88+3]==1));
 if(recovered){std::memcpy(b+address,b+temporary,6*88);UNIVERSE_LOG_INFO("Universe native Road to WrestleMania: current card recovered by native booker");}
 else if(valid!=6)REXLOG_ERROR("Universe native Road to WrestleMania: recovery produced {} / 6 matches; existing card preserved",valid);
 recovering=false;
 lock.unlock();
 if(recovered)if(const auto matches=Read(b,root+260)){auto refresh=context;refresh.r3.u64=matches;sub_82498080(refresh,b);}
}

void UniversePpvDescriptor(uint8_t* b,uint32_t descriptor,uint32_t id,uint32_t week) {
  std::lock_guard lock(mutex);if(!Enabled() || id!=5)return;
  const auto current=Day(b);
  const auto current_ppv=PpvAt(settings,current);
  // Native PPVs have one card per month and some callers pass the last week.
  // An active custom event must always use its own dated card.
  if(!current_ppv && week>=4)return;
  const auto day=current_ppv?current:current/28*28+week*7+6;
  if(PpvRumbleDate(day))return;
  if(PpvWrestlemaniaDate(day) && (road_seed || !cards.contains(day) || !cards.at(day).generated))return;
  if(const auto config=PpvAt(settings,day)) {
    if(auto card=GetCard(b,day,config->matches)) {
      Write(b,descriptor+4,booking&&active.day==day?active.matches:card->generated?card->count:config->matches);
      Write(b,descriptor+8,card->address);
      // The native surprise buffer belongs to the live PPV week. Keep it for
      // the native Sunday when there is room in the expanded merged list.
      if (day != current || day % 28 != 27 || config->template_month == kMinorShowTemplate ||
          Read(b,descriptor+4) >= kUniversePpvMax) {
        Write(b,descriptor+12,0);
      }
    }
  }
}
bool UniversePpvCurrentCard(uint8_t* b,uint32_t& address,uint32_t& count){
 std::lock_guard lock(mutex);const auto day=Day(b);
 if(PpvWrestlemaniaDate(day)){
  if(auto it=cards.find(day);it!=cards.end() && it->second.generated){address=it->second.address;count=it->second.count;
   if(PpvRepairRoadExtraManagers({b+address,count*88},count))UNIVERSE_LOG_INFO("Universe WrestleMania: repaired pending extra-match competitor roles at day {}",day);
   return true;}
  const auto p=P(b);if(!p)return false;address=p+18814;count=6;return true;
 }
 if(PpvRumbleDate(day)){const auto p=P(b);if(!p)return false;address=p+18814;count=6;return true;}
 auto config=PpvAt(settings,day);
 if(config){auto it=cards.find(day);if(it==cards.end()||!it->second.generated)return false;address=it->second.address;count=it->second.count;return true;}
 const auto p=P(b);if(!p)return false;address=p+18814;count=6;return true;
}
bool UniversePpvJournalCard(uint8_t* b,uint32_t day,uint32_t saved_count,uint32_t& address,uint32_t& count){
 std::lock_guard lock(mutex);
 if(day!=Day(b) || PpvNativeRoadDate(day) || (!PpvAt(settings,day) && day%28!=27))return false;
 if(!saved_count || saved_count>kUniversePpvMax)return false;
 if(UniversePpvCurrentCard(b,address,count) && count==saved_count)return true;
 if(!PpvAt(settings,day))return false;
 if(auto* card=GetCard(b,day,saved_count)){
  if(card->count!=saved_count)card->mirrored=false;
  card->count=saved_count;
  card->generated=true;
  address=card->address;
  count=card->count;
  return true;
 }
 return false;
}
bool UniversePpvBookerCard(uint8_t* b,uint32_t object,uint32_t& address,uint32_t& count,bool& dated){
 std::lock_guard lock(mutex);if(!Enabled()||(!PpvBooker(b,object)&&!(PpvWrestlemaniaDate(Day(b))&&Read(b,object)==0x82032C58)))return false;
 dated=PpvAt(settings,Day(b))!=nullptr;return UniversePpvCurrentCard(b,address,count);
}
void UniversePpvBookingBegin(PPCContext& context,uint8_t* b,uint32_t object,bool preserve) {
  booking=false;booking_preserve=false;
  std::lock_guard lock(mutex);
  if(Enabled() && PpvBooker(b,object)) {
    const auto day=Day(b);const auto config=PpvAt(settings,day);
    if(!config && day%28!=27)return;
    active=config?*config:UniversePpvSetting{day,(day/28)%12,6,UniverseMajorBrandMask()};booking=true;
    UniverseTitleBookingShow(active.hosts==1?1:active.hosts==2?2:0);
    if(preserve){booking_preserve=true;if(config)if(auto it=cards.find(day);it!=cards.end()&&it->second.generated)active.matches=it->second.count;return;}
    const auto requested=active.matches;
    const auto roster=UniverseRosterDraft({});std::array<uint32_t,3> men{},women{};std::set<uint32_t> seen;
    for(const auto& person:UniverseRosterPeople(context,b)){const auto home=RosterHome(roster,person);if(person.id<512 && home<3 && (active.hosts&(1u<<home)) && seen.insert(person.id).second)(person.woman?women[home]:men[home])++;}
    // Start with the compatible singles ceiling, then let the actual plan
    // account for tag defenses, Chamber/Survivor bouts and shared champions.
    uint32_t capacity=0;for(unsigned home=0;home<3;++home)capacity+=UniverseSinglesCapacity(men[home],women[home]);capacity=std::min(kUniversePpvMax,capacity);
    if(capacity>=3)active.matches=std::min(active.matches,capacity);
    if(Read(b,object)==0x82032C58){
      UniverseStoryPrepare(context,b,day,5,active.hosts,active.matches,nullptr,requested>=capacity);
      const auto planned=UniverseStoryAdoptPpvCount();
      if(planned>=1 && planned<active.matches)active.matches=planned;
    }
    if(active.matches<requested)REXLOG_WARN("Universe capacity: PPV day {} shortened from target {} to {} actual matches (titles, teams and roster); recurring target retained",day,requested,active.matches);
    if(config)if(auto c=GetCard(b,active.day,active.matches))c->count=active.matches;

  }
}
void UniversePpvBookingEnd(PPCContext& context,uint8_t* b,uint32_t object) {
  std::lock_guard lock(mutex);
  if(booking&&booking_preserve){booking=false;booking_preserve=false;UniverseTitleBookingShow(0);return;}
  if(booking) {
    uint32_t valid=0;std::vector<uint32_t> registered;std::set<uint32_t> defended;
    const bool third=UniverseThirdBrandVisible();
    for(uint32_t brand=0;brand<2;++brand)if(third?(active.hosts&(1u<<brand))!=0:PpvHostsAllow(active.hosts,brand)){
      const auto titles=UniverseTitlesFor(brand+1);registered.insert(registered.end(),titles.begin(),titles.end());
    }
    // The third MAJOR brand's titles are defended/decided on events it hosts.
    if((active.hosts&4) && UniverseThirdBrandVisible())
      for(auto title:UniverseRosterDraft({}).shows[2].titles)if(title<14)registered.push_back(title);
    for(uint32_t i=0;i<active.matches;++i) {
      const auto record=UniverseBookerRecord(object,i);const auto people=Read(b,record+16);
      if(Read(b,object)==0x82032C58 && UniverseStoryPlanned(i)){
        const auto title=UniverseStoryPlannedTitle(i);
        Write(b,record+4,title>=0?uint32_t(title):255u);
        Write(b,record+12,(Read(b,record+12)&~1u)|(title>=0?1u:0u));
      }
      if(PpvHiaCExcess(active.template_month,i,active.matches,Read(b,record))){
        auto normal=context;normal.r3.u64=0;normal.r4.u64=PpvHiaCNormalShape(Read(b,record));sub_825BCE08(normal,b);
        if(normal.r3.u32<119 && !PpvRuleMatchesFamily(5,normal.r3.u32))Write(b,record,normal.r3.u32);
      }
      bool allowed=people>0 && people<=6;
      for(uint32_t j=0;allowed && j<people && j<6;++j)
        allowed = UniversePpvCandidateAllowed(context,b,Read(b,record+28+j*28),(Read(b,record+12)&1)?Read(b,record+4):255);
      if(!allowed) {
        Write(b,record+8,0);
        REXLOG_ERROR("Universe PPV: day {} match {} rejected (host eligibility or unsupported participants)",active.day,i+1);
      }
      const auto belt=Read(b,record+4);
      if(Read(b,record+8)==1 && (Read(b,record+12)&1u) && UniverseTitleWomen(belt)){
        uint32_t wrestlers=0;
        bool eligible=people>=2 && people<=6;
        for(uint32_t j=0;eligible && j<people;++j){
          const auto member=record+28+j*28;
          if(Read(b,member+12))continue;
          ++wrestlers;
          eligible=UniverseTitleGenderAllows(context,b,Read(b,member),belt);
        }
        if(!eligible || wrestlers<2){
          Write(b,record+12,Read(b,record+12)&~1u);
          Write(b,record+4,255);
          b[record+24]=4;
          REXLOG_WARN("Universe PPV: day {} match {} omitted women's title {} due to lineup",active.day,i+1,belt);
        }
      }
      if(Read(b,record+12)&1u){
       uint32_t brands=0;
       for(uint32_t brand=0;brand<3;++brand){const auto titles=brand<2?UniverseTitlesFor(brand+1):UniverseRosterDraft({}).shows[2].titles;for(auto title:titles)if(title==belt)brands|=1u<<brand;}
       for(uint32_t j=0;j<people && j<6;++j){const auto id=Read(b,record+28+j*28);if(id>=512){Write(b,record+12,Read(b,record+12)&~1u);Write(b,record+4,255);break;}const auto home=UniverseTitleRosterHome(context,b,id);
        if(home>=3 || !(brands&(1u<<home))){Write(b,record+12,Read(b,record+12)&~1u);Write(b,record+4,255);REXLOG_WARN("Universe PPV: title {} omitted: participant {} outside owning brand",belt,id);break;}
       }
      }
      if(active.template_month==kMinorShowTemplate){Write(b,record+12,Read(b,record+12)&~1u);Write(b,record+4,255);}
    if(Read(b,record+8)==1 && !PpvValidateBookedTitle(b+record,registered,defended))
        REXLOG_WARN("Universe PPV: removed an invalid/duplicate defense on day {} slot {}",active.day,i+1);
      valid+=Read(b,record+8)==1;
    }
    if(PpvAt(settings,active.day))if(auto card=GetCard(b,active.day,active.matches)) {
      if(valid==active.matches)for(uint32_t i=0;i<active.matches;++i) {
        auto c=context;c.r3.u64=object;c.r4.u64=card->address+i*88;c.r5.u64=i;
        sub_825C6DC8(c,b);
      }
      card->count=active.matches;card->generated=active.matches>0 && valid==active.matches;
    }
    UNIVERSE_LOG_INFO("Universe PPV: day {} booker produced {} / {} valid matches",active.day,valid,active.matches);
  }
  booking=false;UniverseTitleBookingShow(0);
}
bool UniversePpvWantsRotation(){return booking && ((active.template_month==kMinorShowTemplate) || (active.hosts==4 && !UniverseThirdBrandVisible()));}
uint32_t UniversePpvBookingHosts(){return booking?active.hosts:0;}
bool UniversePpvSurvivorElimination(uint8_t* b,uint32_t rule){
 // Survivor now uses native rule0x0B, whose record already enables elimination.
 // Do not turn normal six-man tags into elimination through MATCH CREATOR.
 (void)b;(void)rule;return false;
}

bool UniversePpvCandidateAllowed(PPCContext& context,uint8_t* b,uint32_t id,uint32_t title) {
  if(!booking)return true;
  // An unfilled participant slot (no Superstar) must not reach the native
  // roster lookup: it indexes with the raw value and crashed on HIAC cards.
  if(id>=512)return false;
  // A fixed tag descriptor grants a narrowly scoped invitation. General
  // random pools and singles descriptors retain the normal host restriction.
  if(title==255)title=UniverseStoryCandidateTitle();
  const auto home=UniverseTitleRosterHome(context,b,id);
  if(title<14 && TitleRosterSharedVisit(UniverseTitleOwningBrands(title),active.hosts,home,true))return true;
  // A third-brand member is eligible for an event hosted by that brand even
  // when the native affiliation is free agent/legend.
  if(UniverseThirdBrandVisible())
    return home<3 && (active.hosts&(1u<<home))!=0;
  return PpvHostsAllow(active.hosts,home);
}
}

REX_EXTERN(__imp__sub_82B8DA60);
REX_HOOK_RAW(sub_82B8DA60) {
  const auto object=ctx.r3.u32;
  __imp__sub_82B8DA60(ctx,base);
  if(object<0x10000 || object>0xFFFF0000)return; // Shared constant-six calls are not object queries.
  std::lock_guard lock(svr2011::mutex);
  if(const auto count=svr2011::UniverseRoadCount(base,object)){ctx.r3.u64=count;return;}
  if(svr2011::Enabled() && svr2011::PpvBooker(base,object))
    if(auto p=svr2011::PpvAt(svr2011::settings,svr2011::Day(base))){
      const auto card=svr2011::cards.find(p->day);
      ctx.r3.u64=svr2011::booking?svr2011::active.matches:
        card!=svr2011::cards.end() && card->second.generated?card->second.count:p->matches;
    }
}
REX_EXTERN(__imp__sub_825AC498);
REX_HOOK_RAW(sub_825AC498) {
  const auto caller=uint32_t(ctx.lr);
  __imp__sub_825AC498(ctx,base);
  // Matches loads its artwork and caches the template month. Its update and
  // draw checks must use the same month or the custom graphics are discarded.
  const bool matches_artwork = caller==0x82496928 || caller==0x82496950 ||
    caller==0x82496A5C || caller==0x824980E0 || caller==0x82499158;
  const bool context=matches_artwork || svr2011::booking || caller==0x825C8024 || caller==0x825C7AA0 || caller==0x825A6890 ||
    caller==0x824434E4 || caller==0x8249709C || caller==0x8249E040 ||
    caller==0x825AAB94 || caller==0x825A5400 || caller==0x825A5454 || caller==0x825A4F00 || caller==0x825A4F30;
  if(!context)return;
  std::lock_guard lock(svr2011::mutex);
  if(svr2011::Enabled())if(auto p=svr2011::PpvAt(svr2011::settings,svr2011::Day(base)))ctx.r3.u64=svr2011::PpvNativeTemplate(p->template_month);
}
REX_EXTERN(__imp__sub_825ADE88);
REX_HOOK_RAW(sub_825ADE88) {
  const auto show=ctx.r4.u32;
  __imp__sub_825ADE88(ctx,base);
  std::lock_guard lock(svr2011::mutex);
  if(svr2011::Enabled() && show==5)
    if(auto p=svr2011::PpvAt(svr2011::settings,svr2011::Day(base)))ctx.r3.u64=base[svr2011::P(base)+svr2011::PpvNativeTemplate(p->template_month)];
}
REX_EXTERN(__imp__sub_825C7A48);
REX_HOOK_RAW(sub_825C7A48) {
 if(svr2011::UniversePpvNativeRoadEvent(base)){
  const auto object=ctx.r3.u32,entry=ctx.r4.u32,index=ctx.r5.u32;
  const auto count=svr2011::UniverseRoadCount(base,object);
  if(count && index>=5 && index+1<count){
   // Added matches use a weekly descriptor, never the native WM streak or
   // MITB descriptor. Their people, division and normal rules are set below.
   ctx.r5.u64=0;ctx.r6.u64=1;__imp__sub_825C7848(ctx,base);
  }else{
   if(count)ctx.r5.u64=index+1==count?5:index;
   __imp__sub_825C7A48(ctx,base);
  }
  svr2011::UniverseRoadDescriptor(base,object,entry,index);
  return;
 }
  const auto object=ctx.r3.u32,entry=ctx.r4.u32,index=ctx.r5.u32;
  std::lock_guard lock(svr2011::mutex);
  const svr2011::UniversePpvSetting* config=svr2011::Enabled() && svr2011::PpvBooker(base,object)?svr2011::PpvAt(svr2011::settings,svr2011::Day(base)):nullptr;
  svr2011::UniversePpvSetting current_config;
  if(!config && svr2011::booking && svr2011::PpvBooker(base,object)){current_config=svr2011::active;config=&current_config;}
  if(config){current_config=*config;if(svr2011::booking && svr2011::active.day==config->day)current_config.matches=svr2011::active.matches;else if(auto it=svr2011::cards.find(config->day);it!=svr2011::cards.end() && it->second.generated)current_config.matches=it->second.count;config=&current_config;}
  const bool custom=config && index<config->matches;
  // Serialization asks for the template again after the booker thread returns.
  // Remap those calls too, not only the generation phase's thread-local context.
  const auto previous_booking=svr2011::booking;const auto previous_active=svr2011::active;
  if(custom){svr2011::booking=true;svr2011::active=*config;ctx.r5.u64=svr2011::CalendarTemplateIndex(index,6,config->matches);}
  __imp__sub_825C7A48(ctx,base);
  if(custom){
    svr2011::Write(base,entry+8,index);
    // The shared tag category bypasses the normal show->class accessor.
    // Serialization can ask outside the booker thread, so resolve it here too.
    const auto descriptor=svr2011::Read(base,entry);
    const auto category=descriptor?svr2011::Read(base,descriptor+8):0;
    if(category==15 || category==25)svr2011::Write(base,entry+12,
      svr2011::TitlePpvTag(config->hosts,index,
        {svr2011::UniverseTitlesFor(1),svr2011::UniverseTitlesFor(2)},svr2011::Read(base,entry+12)));

    svr2011::NormalizeDescriptor(base,entry,index,*config);
  }
  const bool story_template=svr2011::UniverseStoryDescriptor(ctx,base,object,entry,index);
  if(!story_template && custom){
    svr2011::DiversifyDescriptor(ctx,base,object,entry,index,*config);
    svr2011::NormalizeDescriptor(base,entry,index,*config);
  }
  if(custom){
    const auto source=svr2011::Read(base,entry);
    const auto family=svr2011::PpvRuleFamily(config->template_month,index,config->matches);
    const bool generic=config->template_month==svr2011::kPpvDefaultTemplate || config->template_month==svr2011::kMinorShowTemplate;
    if(source && svr2011::descriptor_templates && (family || generic)){auto resolve=ctx;resolve.r3.u64=family;resolve.r4.u64=svr2011::Read(base,source+20);sub_825BCE08(resolve,base);
      if((generic && resolve.r3.u32<119) || svr2011::PpvRuleMatchesFamily(family,resolve.r3.u32)){const auto own=story_template?source:svr2011::descriptor_templates+index*140;
        if(source!=own)std::memcpy(base+own,base+source,140);
        svr2011::Write(base,own+16,family);svr2011::Write(base,entry,own);svr2011::Write(base,entry+16,resolve.r3.u32);
      }
    }
  }
  if(custom && config->template_month!=svr2011::kMinorShowTemplate){
    const auto source=svr2011::Read(base,entry),rule=svr2011::Read(base,entry+16);
    const auto family=svr2011::PpvRuleFamily(config->template_month,index,config->matches);
    if(source && !family && (rule==0x51 || svr2011::PpvHiaCExcess(config->template_month,index,config->matches,rule))){auto normal=ctx;normal.r3.u64=0;normal.r4.u64=svr2011::Read(base,source+20);sub_825BCE08(normal,base);if(normal.r3.u32<119){const auto own=story_template?source:svr2011::descriptor_templates+index*140;if(source!=own)std::memcpy(base+own,base+source,140);svr2011::Write(base,own+16,0);svr2011::Write(base,entry,own);svr2011::Write(base,entry+16,normal.r3.u32);}}
  }
  svr2011::booking=previous_booking;svr2011::active=previous_active;
}
REX_EXTERN(__imp__sub_825B7560);
REX_HOOK_RAW(sub_825B7560) {
 // Native Road selection stays native. Its title lookup must still resolve
 // the actual configured belts, including the third world's show accessor.
 if(svr2011::UniversePpvNativeRoadEvent(base) && svr2011::Day(base)%336==27){__imp__sub_825B7560(ctx,base);return;}
  if(svr2011::booking && (ctx.r3.u32==1 || ctx.r3.u32==2)) {
    if(svr2011::active.hosts==1)ctx.r3.u64=1;
    if(svr2011::active.hosts==2)ctx.r3.u64=2;
  }
  const auto show=ctx.r3.u32,category=ctx.r4.u32;
  __imp__sub_825B7560(ctx,base);
  ctx.r3.u64=svr2011::UniverseTitleResolve(show,category,ctx.r3.u32);
}

REX_EXTERN(__imp__sub_8249A8A8);
REX_HOOK_RAW(sub_8249A8A8){
  if(ctx.lr==0x82496934){
    const auto day=svr2011::Day(base);
    const auto appearance=svr2011::GetUniverseAppearance(5,day);
    if(appearance.logo>=3 && appearance.logo<15 && appearance.logo_mod.empty())ctx.r4.u64=appearance.logo-3;
  }
  __imp__sub_8249A8A8(ctx,base);
}



REX_EXTERN(__imp__sub_825C6DC8);
REX_HOOK_RAW(sub_825C6DC8){
 if(svr2011::PpvRumbleDate(svr2011::Day(base))){__imp__sub_825C6DC8(ctx,base);return;}
 const auto object=ctx.r3.u32,record=ctx.r4.u32,index=ctx.r5.u32;
 auto context=ctx;
 if(svr2011::UniverseSerializeProtectedCard(base,object,record,index)){
  svr2011::UniverseTitleSanitizePendingMatch(context,base,record);
  ctx.r3.u64=1;
  return;
 }
 if(svr2011::UniverseRoadStoredRecord(base,object,record,index)){ctx.r3.u64=1;return;}
 if(svr2011::UniverseWideCardsEnabled(base))svr2011::UniverseWideSerialize(ctx,base);else __imp__sub_825C6DC8(ctx,base);
 if(!ctx.r3.u32 || !record || index>=svr2011::kUniversePpvMax)return;
 if(svr2011::PpvBooker(base,object)){
  const auto expanded=svr2011::UniverseBookerRecord(object,index);
  if(svr2011::Read(base,expanded+8)==1){
   const auto title=svr2011::Read(base,expanded+4);
   base[record+1]=uint8_t(title);
   base[record+4]=(base[record+4]&~1u)|(svr2011::Read(base,expanded+12)&1u);
  }
 }
 svr2011::UniverseTitleSanitizePendingMatch(context,base,record);
 if(const auto event=svr2011::PpvAt(svr2011::settings,svr2011::Day(base));event && event->template_month==10)
  svr2011::PpvEnsureSurvivorTagTeams({base+record,88});
}


REX_EXTERN(__imp__sub_825C7E30);
REX_HOOK_RAW(sub_825C7E30){
 if(svr2011::UniversePpvNativeRoadEvent(base)){__imp__sub_825C7E30(ctx,base);return;}
 const auto object=ctx.r3.u32,entry=ctx.r4.u32,index=ctx.r5.u32;
 std::lock_guard lock(svr2011::mutex);
 const auto config=svr2011::Enabled()?svr2011::PpvAt(svr2011::settings,svr2011::Day(base)):nullptr;
 if(config && index<config->matches)ctx.r5.u64=svr2011::CalendarTemplateIndex(index,6,config->matches);
 __imp__sub_825C7E30(ctx,base);
 if(config && entry)svr2011::Write(base,entry+8,index);
}

REX_EXTERN(__imp__sub_825BCCB0);
REX_HOOK_RAW(sub_825BCCB0){
 const auto caller=uint32_t(ctx.lr),pool=ctx.r3.u32,index=ctx.r4.u32;
 __imp__sub_825BCCB0(ctx,base);
 if(ctx.r3.u32 || caller!=0x825C7AF4 || !pool)return;
 std::lock_guard lock(svr2011::mutex);
 if(!svr2011::Enabled())return;
 const auto count=svr2011::Read(base,pool);
 if(count && count<=4096){
  ctx.r3.u64=pool+4; // The first actual native template, never a fabricated descriptor.
  static uint32_t notices=0;if(notices++<16)REXLOG_WARN("Universe PPV: missing native template index {}; retained first native entry",index);
 }
}

// A native six-match seed owns MITB, the Undertaker story and the Rumble
// challenge. Extras preserve native anchors; a shared streak/title/Rumble
// bout may move the native streak payload to the final row.
namespace svr2011 {
namespace {
uint32_t RoadHosts(uint8_t* b){const auto config=PpvAt(settings,Day(b));return (config?config->hosts:UniverseMajorBrandMask())&UniverseMajorBrandMask();}
uint32_t RoadRequested(uint8_t* b){const auto config=PpvAt(settings,Day(b));return config?std::clamp(config->matches,6u,kUniversePpvMax):6u;}
}
void UniverseRoadSeed(bool active_seed){road_seed=active_seed;}
uint32_t UniverseRoadCount(uint8_t* b,uint32_t object){
 std::lock_guard lock(mutex);
 if(!Enabled() || !PpvWrestlemaniaDate(Day(b)) || !RoadBookerObject(b,object))return 0;
 if(road_seed)return 6;
 if(road_building && object==road_object)return road_count;
 const auto card=cards.find(Day(b));return card!=cards.end()&&card->second.generated?card->second.count:6;
}
bool UniverseRoadDescriptor(uint8_t* b,uint32_t object,uint32_t entry,uint32_t index){
 std::lock_guard lock(mutex);
 if(!Enabled() || road_seed || !PpvWrestlemaniaDate(Day(b)) || !RoadBookerObject(b,object))return false;
 const auto count=UniverseRoadCount(b,object),source=Read(b,entry);if(!source || index>=count)return false;
 const auto own=descriptor_templates+index*140;
 if(index>0 && index<count){
  std::vector<uint32_t> ids;int32_t title=-1;
  if(road_building && object==road_object){
   const auto r=UniverseBookerRecord(object,index);title=(Read(b,r+12)&1u)?int32_t(Read(b,r+4)):-1;
   for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k)ids.push_back(Read(b,r+28+k*28));
  }else if(const auto card=cards.find(Day(b));card!=cards.end()&&card->second.generated){
   const auto record=b+card->second.address+index*88;title=(record[4]&1u)?int32_t(record[1]):-1;
   for(unsigned k=0;k<std::min(uint32_t(record[2]),6u);++k)ids.push_back(uint32_t(record[16+k*12])<<8|record[17+k*12]);
  }
  if(ids.size()!=2 && ids.size()!=3 && ids.size()!=4)return false;
  std::memmove(b+own,b+source,140);
  const bool tag=ids.size()==4;
  const auto live=UniverseRosterDraft({});
  const bool raw_world=title>=0&&live.shows[0].titles[0]==uint32_t(title),sd_world=title>=0&&live.shows[1].titles[0]==uint32_t(title);
  const bool sd_division=title>=0&&std::find(live.shows[1].titles.begin(),live.shows[1].titles.end(),uint32_t(title))!=live.shows[1].titles.end();
  Write(b,own+8,title<0?4u:UniverseTitleWomen(title)?(sd_division?13u:10u):UniverseTitleTag(title)?15u:UniverseTitleClass(title)==0?(raw_world?11u:sd_world?14u:24u):(sd_division?12u:9u));
  uint32_t rule=tag?3u:0u;
  if(road_building && object==road_object)rule=Read(b,UniverseBookerRecord(object,index));
  else if(const auto card=cards.find(Day(b));card!=cards.end()&&card->second.generated)rule=b[card->second.address+index*88];
  Write(b,own+16,ids.size()==3?1u:rule==(tag?3u:0u)?(tag?0u:1u):PpvRoadRuleFamily(rule));
  Write(b,own+20,ids.size()==3?2u:tag?4u:1u);
  for(unsigned k=0;k<6;++k){const auto p=own+28+k*4;b[p]=k<ids.size()?5:255;
   if(k<ids.size()){b[p+1]=0;b[p+2]=ids[k]>>8;b[p+3]=ids[k];}}
  Write(b,entry,own);Write(b,entry+8,index);Write(b,entry+12,title<0?255:uint32_t(title));Write(b,entry+16,rule);return true;
 }
 // The native final descriptor moves to the logical last row. A third-brand
 // winner changes only the world belt and the two finalists, not the RR rule.
 if(index+1==count){
  uint32_t title=255;std::array<uint32_t,2> ids{512,512};
  if(road_building && object==road_object){const auto r=UniverseBookerRecord(object,index);title=Read(b,r+4);ids={Read(b,r+28),Read(b,r+56)};}
  else if(const auto card=cards.find(Day(b));card!=cards.end()&&card->second.generated){const auto r=b+card->second.address+index*88;title=r[1];ids={uint32_t(r[16])<<8|r[17],uint32_t(r[28])<<8|r[29]};}
  if(UniverseThirdBrandVisible() && title==UniverseRosterDraft({}).shows[2].titles[0] && ids[0]<512 && ids[1]<512){
   std::memmove(b+own,b+source,140);Write(b,own+8,24);
   for(unsigned k=0;k<2;++k){auto p=own+28+k*4;b[p]=5;b[p+1]=0;b[p+2]=ids[k]>>8;b[p+3]=ids[k];}
   Write(b,entry,own);Write(b,entry+12,title);
  }
 }
 Write(b,entry+8,index);return true;
}
static void ReserveRoadRankDefenses(PPCContext& context,uint8_t* b,uint32_t object,uint32_t day,uint32_t hosts,bool rumble){
 std::array<bool,6> locked{};
 locked[5]=true; // Native Rumble or WrestleMania's Rumble challenge.
 locked[0]=!rumble; // Native Money in the Bank.
 const auto record=[&](uint32_t slot){return UniverseBookerRecord(object,slot);};
 const auto participants=[&](uint32_t slot){return std::min(Read(b,record(slot)+16),6u);};
 const auto member=[&](uint32_t slot,uint32_t i){return record(slot)+28+i*28;};
 const auto belt_at=[&](uint32_t slot){return (Read(b,record(slot)+12)&1u)?Read(b,record(slot)+4):255u;};
 for(uint32_t slot=1;!rumble && slot<5;++slot)
  for(uint32_t i=0;i<participants(slot);++i){
   auto name=UniverseTitlePersonName(context,b,Read(b,member(slot,i)));
   for(auto& ch:name)ch=char(std::toupper(static_cast<unsigned char>(ch)));
   if(name.find("UNDERTAKER")!=std::string::npos)locked[slot]=true;
  }
 const auto limit=rumble?5u:6u;
 for(uint32_t title=0;title<14;++title){
  if(!(UniverseTitleOwningBrands(title)&hosts))continue;
  const auto challenger=UniverseProtectedChallenger(context,b,title,day,true);
  if(challenger[0]>=512)continue;
  const auto holders=UniverseTitleHolderIds(context,b,title);
  const bool tag=UniverseTitleTag(title);
  if(holders[0]>=512 || (tag && holders[1]>=512))continue;
  const std::vector<uint32_t> desired=tag?std::vector<uint32_t>{holders[0],holders[1],challenger[0],challenger[1]}:
                                        std::vector<uint32_t>{holders[0],challenger[0]};
  if(std::any_of(desired.begin(),desired.end(),[&](auto id){
     const auto brand=UniverseTitleRosterHome(context,b,id);
     return !UniverseTitleRosterAllows(context,b,id,title) || !StoryHosts(hosts,brand);
  }))continue;
  const auto desired_id=[&](uint32_t id){return std::find(desired.begin(),desired.end(),id)!=desired.end();};
  uint32_t existing=6;
  for(uint32_t slot=0;slot<limit;++slot)if(belt_at(slot)==title){existing=slot;break;}
  if(existing<6 && locked[existing])continue;
  const auto roster=UniverseRosterPeople(context,b);
  for(uint32_t slot=0;slot<5;++slot){
   if(locked[slot] || Read(b,record(slot)+8)!=1 ||
      (existing<6?slot!=existing:belt_at(slot)<14))continue;
   std::set<uint32_t> occupied(desired.begin(),desired.end());
   for(uint32_t i=0;i<limit;++i)if(i!=slot)
    for(uint32_t j=0;j<participants(i);++j)occupied.insert(Read(b,member(i,j)));
   std::vector<std::pair<uint32_t,uint32_t>> replacements;
   bool possible=true;
   for(uint32_t i=0;i<limit && possible;++i)if(i!=slot)
    for(uint32_t j=0;j<participants(i);++j){
     const auto at=member(i,j),id=Read(b,at);
     if(!desired_id(id))continue;
     if(locked[i] || belt_at(i)<14){possible=false;break;}
     const auto home=UniverseTitleRosterHome(context,b,id);
     const auto current=std::find_if(roster.begin(),roster.end(),[&](const auto& p){return p.id==id;});
     const auto free=std::find_if(roster.begin(),roster.end(),[&](const auto& p){
      return current!=roster.end() && p.id<512 && p.woman==current->woman && !occupied.contains(p.id) &&
             UniverseTitleRosterHome(context,b,p.id)==home;
     });
     if(free==roster.end()){possible=false;break;}
     replacements.emplace_back(at,free->id);occupied.insert(free->id);
    }
   if(!possible)continue;
   const auto r=record(slot);
   const auto original_count=participants(slot);
   std::set<uint32_t> sides;
   bool has_manager=false;
   for(uint32_t i=0;i<original_count;++i){
    sides.insert(Read(b,member(slot,i)+4));
    has_manager|=Read(b,member(slot,i)+12)!=0;
   }
   auto lineup=desired;
   const bool solo_shape=!tag && original_count>=2 && original_count<=4 && sides.size()==original_count;
   if(solo_shape && !has_manager && original_count>2){
    const auto home=UniverseTitleRosterHome(context,b,challenger[0]);
    const auto division=UniverseRosterDivision(context,b,title,UniverseRosterDraft({}),roster);
    for(const auto& p:roster){
     if(lineup.size()>=original_count)break;
     if(p.id<512 && !occupied.contains(p.id) && UniverseTitleRosterHome(context,b,p.id)==home &&
        UniverseTitleRosterAllows(context,b,p.id,title) &&
        std::find(division.begin(),division.end(),p.id)!=division.end())lineup.push_back(p.id);
    }
   }
   const bool native_tag=tag && original_count==4 && sides.size()==2 &&
    Read(b,member(slot,0)+4)==Read(b,member(slot,1)+4) &&
    Read(b,member(slot,2)+4)==Read(b,member(slot,3)+4);
   const bool preserve=!has_manager && lineup.size()==original_count && (solo_shape || native_tag);
   if(!preserve)lineup=desired;
   for(const auto& [at,id]:replacements){Write(b,at,id);b[at+21]=0;}
   if(!preserve){auto init=context;init.r3.u64=r;sub_825C6B78(init,b);Write(b,r,tag?3:0);}
   Write(b,r+4,title);Write(b,r+8,1);Write(b,r+12,Read(b,r+12)|1u);Write(b,r+16,uint32_t(lineup.size()));
   for(uint32_t i=0;i<lineup.size();++i){
    const auto at=member(slot,i);
    Write(b,at,lineup[i]);Write(b,at+4,tag?i/2:i);Write(b,at+12,0);b[at+21]=0;
   }
   locked[slot]=true;
   UNIVERSE_LOG_INFO("Universe rankings: protected title {} reserved on native PPV day {} slot {}",title,day,slot+1);
   break;
  }
 }
}
void UniverseRoadFinish(PPCContext& context,uint8_t* b,uint32_t object){
 std::lock_guard lock(mutex);
 const auto day=Day(b);if(!Enabled() || !PpvNativeRoadDate(day) || !RoadBookerObject(b,object))return;
 if(PpvRumbleDate(day)){
  const auto rumble=UniverseBookerRecord(object,5);
  if(Read(b,rumble)!=0x18 || Read(b,rumble+8)!=1 || Read(b,rumble+16)!=30)return;
  const auto hosts=RoadHosts(b);
  const auto live=UniverseRosterDraft({});
  ReserveRoadRankDefenses(context,b,object,day,hosts,true);
  std::set<uint32_t> promised;
  for(unsigned slot=0;slot<5;++slot){
   const auto defense=UniverseBookerRecord(object,slot);
   if(Read(b,defense+8)!=1 || !(Read(b,defense+12)&1u))continue;
   const auto title=Read(b,defense+4);
   if(title>=14 || UniverseTitleClass(title)!=0)continue;
   for(unsigned i=0;i<std::min(Read(b,defense+16),6u);++i)
    promised.insert(Read(b,defense+28+i*28));
  }
  for(uint32_t title=0;title<14;++title){
   const auto pair=UniverseProtectedChallenger(context,b,title,day,true);
   if(pair[0]<512)promised.insert(pair[0]);
   if(pair[1]<512)promised.insert(pair[1]);
  }
  std::array<std::vector<uint32_t>,3> pool;
  std::array<uint32_t,512> homes;homes.fill(3);
  auto roster=UniverseRosterPeople(context,b);
  std::erase_if(roster,[&](const auto& person){
   if(person.id>=homes.size() || person.woman || promised.contains(person.id))return true;
   auto available=context;
   available.r3.u64=person.id;available.r4.u64=1;
   sub_825B75A8(available,b);
   return available.r3.u32!=1;
  });
  for(const auto& person:roster){
   if(homes[person.id]<3)continue;
   const auto home=RosterHome(live,person);
   if(!StoryHosts(hosts,home))continue;
   homes[person.id]=home;
   pool[home].push_back(person.id);
  }
  uint32_t eligible=0,represented=0;
  for(unsigned home=0;home<3;++home){
   eligible+=uint32_t(pool[home].size());
   if(!pool[home].empty())represented|=1u<<home;
  }
  if(eligible<30){
   // Preserve the selected brands first. Fill only the shortage from other
   // brands and free agents, excluding everyone reserved for a title defense.
   const auto add_reserves=[&](bool free_agents){
    for(const auto& person:roster){
     if(eligible>=30)break;
     if(homes[person.id]<3)continue;
     const auto home=RosterHome(live,person);
     if(free_agents?home!=3:home>=3)continue;
     const auto bucket=home<3?home:0;
     homes[person.id]=bucket;
     pool[bucket].push_back(person.id);
     ++eligible;
    }
   };
   add_reserves(false);
   add_reserves(true);
  }
  if(eligible<30){
   // The native Rumble requires 30. Withhold this bout instead of restoring
   // the unsafe original lineup or writing an incomplete entrant table.
   Write(b,rumble+8,0);
   REXLOG_WARN("Universe Royal Rumble: withheld bout; only {} safe entrants for hosts {}",eligible,hosts);
   return;
  }
  if(hosts!=represented)REXLOG_WARN("Universe Royal Rumble: one or more selected brands had no eligible entrants");
  std::array<unsigned,3> quota{};
  for(unsigned seated=0;seated<30;){
   for(unsigned home=0;home<3 && seated<30;++home){
    if(quota[home]>=pool[home].size())continue;
    ++quota[home];++seated;
   }
  }
  auto remaining=quota;
  std::array<uint32_t,30> entrants;entrants.fill(512);
  std::set<uint32_t> used;
  for(unsigned slot=0;slot<30;++slot){
   const auto id=Read(b,rumble+28+slot*28);
   if(id>=homes.size() || homes[id]>=3 || !remaining[homes[id]] || !used.insert(id).second)continue;
   entrants[slot]=id;
   --remaining[homes[id]];
  }
  auto open=entrants.begin();
  for(unsigned home=0;home<3;++home){
   auto& members=pool[home];
   if(!members.empty())std::rotate(members.begin(),members.begin()+(day/336)%members.size(),members.end());
   for(auto id:members){
    if(!remaining[home])break;
    if(!used.insert(id).second)continue;
    open=std::find(open,entrants.end(),512u);
    if(open==entrants.end())return;
    *open++=id;
    --remaining[home];
   }
  }
  if(used.size()!=30)return;
  for(unsigned slot=0;slot<30;++slot){
   const auto member=rumble+28+slot*28;
   if(Read(b,member)!=entrants[slot]){Write(b,member,entrants[slot]);b[member+21]=0;}
  }
  UNIVERSE_LOG_INFO("Universe Royal Rumble: native 30-man bout, hosts {}, entrants per brand {}/{}/{}",hosts,quota[0],quota[1],quota[2]);
  return;
 }
 if(auto existing=cards.find(day);existing!=cards.end()&&existing->second.generated)return;
 for(unsigned k=0;k<6;++k)if(Read(b,UniverseBookerRecord(object,k)+8)!=1)return;
 std::array<uint8_t,6*868> native_seed{};std::memcpy(native_seed.data(),b+UniverseBookerRecord(object,0),native_seed.size());
 const auto live=UniverseRosterDraft({});const auto p=P(b);
 const auto winner=uint32_t(b[p+20750])<<8|b[p+20751];
 const auto main=UniverseBookerRecord(object,5);
 std::array<unsigned,6> seed_origin{0,1,2,3,4,5};
 const auto is_taker=[&](uint32_t id){if(id>=512)return false;auto name=UniverseTitlePersonName(context,b,id);for(auto& ch:name)ch=char(std::toupper(static_cast<unsigned char>(ch)));return name.find("UNDERTAKER")!=std::string::npos;};
 const auto contains=[&](uint32_t record,uint32_t id){for(unsigned k=0;k<std::min(Read(b,record+16),6u);++k)if(Read(b,record+28+k*28)==id)return true;return false;};
 const auto merge_streak_final=[&](uint32_t first,uint32_t second){
  if(!is_taker(first) && !is_taker(second))return;
  const auto taker=is_taker(first)?first:second;
  for(unsigned slot=1;slot<5;++slot){const auto record=UniverseBookerRecord(object,slot);
   if(Read(b,record+16)!=2 || !contains(record,taker))continue;
   std::array<uint8_t,868> streak{};std::memcpy(streak.data(),b+record,868);
   const auto challenge_flag=Read(b,main+20),challenge_title=Read(b,main+4),challenge_title_flag=Read(b,main+12);
   std::memcpy(b+record,b+main,868);std::memcpy(b+main,streak.data(),868);
   std::swap(seed_origin[slot],seed_origin[5]);
   // Keep the native streak payload, and retain the native challenge flag.
   Write(b,main+20,Read(b,main+20)|challenge_flag);Write(b,record+20,0);
   if(challenge_title_flag&1u){Write(b,main+4,challenge_title);Write(b,main+12,Read(b,main+12)|1u);}
   Write(b,main+28,first);Write(b,main+56,second);
   // An old duplicate title defense cannot remain on the vacated undercard.
   if(contains(record,taker)){Write(b,record+4,255);Write(b,record+12,0);}
   UNIVERSE_LOG_INFO("Universe WrestleMania: native Undertaker streak merged into final Rumble challenge");
   return;
  }
 };
 const auto winner_home=winner<512?UniverseTitleRosterHome(context,b,winner):3u;
 if(winner_home<3 && live.shows[winner_home].kind==RosterShowKind::Major && live.shows[winner_home].titles[0]<14){
  const auto title=live.shows[winner_home].titles[0];
  const auto holders=UniverseTitleHolderIds(context,b,title);
  auto champion=holders[0];const auto roster=UniverseRosterPeople(context,b);
  if(champion>=512 || champion==winner)for(const auto& candidate:UniverseTitleCandidates(context,b,title))if(candidate.id!=winner && UniverseTitleRosterHome(context,b,candidate.id)==winner_home){champion=candidate.id;break;}
  const auto original_origin=seed_origin;
  std::array<uint8_t,6*868> before_challenge{};std::memcpy(before_challenge.data(),b+UniverseBookerRecord(object,0),before_challenge.size());
  merge_streak_final(winner,champion);
  auto challenger=UniverseWrestleManiaRankChallenger(context,b,title,day,winner);
  if(challenger==champion)challenger=512;
  // A third finalist cannot replace the separate Undertaker streak match.
  if(is_taker(challenger) && !is_taker(winner) && !is_taker(champion))challenger=512;
  std::set<uint32_t> booked{winner,champion,challenger};
  for(unsigned slot=0;slot<5;++slot){auto r=UniverseBookerRecord(object,slot);for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k)booked.insert(Read(b,r+28+k*28));}
  // Reserve both finalists before adding matches. If the native card placed
  // either in MITB/undercard, replace only that entrant with a compatible free
  // wrestler. Undertaker's native streak participation is never removed.
  for(unsigned slot=0;slot<5;++slot){auto r=UniverseBookerRecord(object,slot);
   for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k){const auto at=r+28+k*28,id=Read(b,at);if(id!=winner && id!=champion && id!=challenger)continue;
    if(is_taker(id) && seed_origin[5]==5)continue;
    const auto other=Read(b,r+28+(k?0u:1u)*28);const auto home=UniverseTitleRosterHome(context,b,Read(b,r+16)==2?other:id);const auto replacement=std::find_if(roster.begin(),roster.end(),[&](const auto& p){return p.id<512 && !p.woman && RosterHome(live,p)==home && !booked.contains(p.id);});
    if(replacement!=roster.end()){Write(b,at,replacement->id);b[at+21]=0;booked.insert(replacement->id);}
   }
  }
  bool busy=false,challenger_busy=false;
  for(unsigned slot=0;slot<5;++slot){const auto r=UniverseBookerRecord(object,slot);for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k){
   const auto id=Read(b,r+28+k*28);
   busy|=id==winner || id==champion;
   challenger_busy|=id==challenger;
  }}
  if(champion<512 && champion!=winner && !busy && UniverseTitleRosterAllows(context,b,champion,title)){
   Write(b,main+4,title);Write(b,main+12,Read(b,main+12)|1u);Write(b,main+28,winner);Write(b,main+56,champion);b[main+49]=b[main+77]=0;
   if(challenger<512 && !challenger_busy){
    Write(b,main,0x0D);Write(b,main+16,3);
    for(unsigned i=0;i<3;++i){
     const auto member=main+28+i*28;
     Write(b,member+4,i);Write(b,member+12,0);b[member+21]=0;
    }
    Write(b,main+84,challenger);
    UNIVERSE_LOG_INFO("Universe WrestleMania: added manual challenger {} to the Rumble title match",challenger);
   }
   for(unsigned slot=1;slot<5;++slot){
    const auto earlier=UniverseBookerRecord(object,slot);
    if((Read(b,earlier+12)&1u) && Read(b,earlier+4)==title){
     Write(b,earlier+4,255);Write(b,earlier+12,Read(b,earlier+12)&~1u);
    }
   }
   UNIVERSE_LOG_INFO("Universe Road: Rumble winner {} from brand {} challenges {} for world title {} in WrestleMania main event",winner,winner_home,champion,title);
  }else{std::memcpy(b+UniverseBookerRecord(object,0),before_challenge.data(),before_challenge.size());seed_origin=original_origin;REXLOG_WARN("Universe Road: same-brand challenge needs a distinct available opponent; native protected main event retained");}
 }
 // The same merge applies to native RAW/SmackDown Rumble finalists.
 if(seed_origin[5]==5 && Read(b,main+16)==2)merge_streak_final(Read(b,main+28),Read(b,main+56));
 const auto hosts=RoadHosts(b);const auto available=UniverseRosterPeople(context,b);
 // Finish de-duplicating finalists after a native-brand merge. Preserve MITB
 // and use only genuinely unused wrestlers of the outgoing person's brand.
 if(seed_origin[5]!=5){
  std::set<uint32_t> booked;
  for(unsigned slot=0;slot<6;++slot){const auto r=UniverseBookerRecord(object,slot);for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k)booked.insert(Read(b,r+28+k*28));}
  for(unsigned slot=1;slot<5;++slot){const auto r=UniverseBookerRecord(object,slot);
   for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k){const auto at=r+28+k*28,id=Read(b,at);if(!contains(main,id))continue;
    const auto other=Read(b,r+28+(k?0u:1u)*28);const auto home=UniverseTitleRosterHome(context,b,Read(b,r+16)==2?other:id);
    const auto next=std::find_if(available.begin(),available.end(),[&](const auto& person){return person.id<512 && !person.woman && RosterHome(live,person)==home && !booked.contains(person.id);});
    if(next==available.end()){std::memcpy(b+UniverseBookerRecord(object,0),native_seed.data(),native_seed.size());REXLOG_WARN("Universe WrestleMania: no safe undercard replacement for merged streak; native seed retained");return;}
    Write(b,at,next->id);Write(b,at+12,0);b[at+21]=0;booked.insert(next->id);
   }
  }
 }
 // Keep just one native streak appearance even when the original seed also
 // booked its champion in an ordinary undercard title defense.
 unsigned streak_slot=6;uint32_t streak_person=512;
 for(unsigned pass=0;pass<2 && streak_slot==6;++pass)for(unsigned slot=1;slot<6;++slot){
  const auto index=slot==1?5:slot-1,r=UniverseBookerRecord(object,index);if(Read(b,r+16)!=2 || (!pass && index!=5 && (Read(b,r+12)&1u)))continue;
  for(unsigned k=0;k<2;++k)if(is_taker(Read(b,r+28+k*28))){streak_slot=index;streak_person=Read(b,r+28+k*28);break;}
  if(streak_slot<6)break;
 }
 std::set<uint32_t> streak_reserved;if(streak_person<512)streak_reserved.insert(streak_person);
 // A tag champion uses a genuine native tag bout, never a tag belt on a
 // singles rule. A world/Rumble singles challenge has priority if present.
 if(streak_slot<6){const auto streak=UniverseBookerRecord(object,streak_slot);
  if(!(Read(b,streak+12)&1u)){
   bool singles_belt=false;
   for(uint32_t title=0;title<14;++title)if(!UniverseTitleTag(title) && !UniverseTitleWomen(title) && (UniverseTitleOwningBrands(title)&hosts)){
    const auto holder=UniverseTitleHolderIds(context,b,title);singles_belt|=holder[0]==streak_person && UniverseTitleRosterAllows(context,b,streak_person,title);
   }
   if(!singles_belt)for(uint32_t tag_title=0;tag_title<14;++tag_title){
    if(!UniverseTitleTag(tag_title))continue;StoryRace race;race.title=tag_title;race.holders=UniverseTitleHolderIds(context,b,tag_title);
    if(!UniverseTitleTag(race.title) || !(UniverseTitleOwningBrands(race.title)&hosts) || (race.holders[0]!=streak_person && race.holders[1]!=streak_person))continue;
    if(race.holders[0]>=512 || race.holders[1]>=512 || race.holders[0]==race.holders[1] || !UniverseTitleRosterAllows(context,b,race.holders[0],race.title) || !UniverseTitleRosterAllows(context,b,race.holders[1],race.title))continue;
    race.contenders=UniverseRosterRankedTagPairs(context,b,tag_title);
    unsigned old_defense=6;
    for(unsigned other=1;other<6;++other){const auto r=UniverseBookerRecord(object,other);if(other!=streak_slot && Read(b,r+4)==race.title && (Read(b,r+12)&1u) && Read(b,r+16)==4){old_defense=other;break;}}
    std::set<uint32_t> elsewhere;
    for(unsigned other=0;other<6;++other){if(other==streak_slot || other==old_defense)continue;const auto r=UniverseBookerRecord(object,other);for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k)elsewhere.insert(Read(b,r+28+k*28));}
    std::vector<uint32_t> chosen;
    for(const auto& team:race.contenders){std::set<uint32_t> unique{race.holders[0],race.holders[1],team[0],team[1]};
     if(unique.size()!=4 || team[0]>=512 || team[1]>=512 || elsewhere.contains(team[0]) || elsewhere.contains(team[1]) || !UniverseTitleRosterAllows(context,b,team[0],race.title) || !UniverseTitleRosterAllows(context,b,team[1],race.title))continue;
     chosen={race.holders[0],race.holders[1],team[0],team[1]};break;
    }
    if(chosen.empty())continue;
    std::vector<uint32_t> filler;
    if(old_defense<6){
     auto blocked=elsewhere;blocked.insert(chosen.begin(),chosen.end());
     for(const auto& person:available){const auto home=RosterHome(live,person);if(person.id>=512 || person.woman || home>=3 || !(hosts&(1u<<home)) || blocked.contains(person.id))continue;
      if(!filler.empty() && UniverseTitleRosterHome(context,b,filler.front())!=home)continue;filler.push_back(person.id);if(filler.size()==2)break;
     }
     if(filler.size()!=2)continue;
    }
    const auto streak_flag=Read(b,streak+20);const auto story_a=b[streak+24],story_b=b[streak+25];
    auto init=context;init.r3.u64=streak;sub_825C6B78(init,b);
    Write(b,streak,3);Write(b,streak+4,race.title);Write(b,streak+8,1);Write(b,streak+12,1);Write(b,streak+16,4);Write(b,streak+20,streak_flag);b[streak+24]=story_a;b[streak+25]=story_b;
    for(unsigned k=0;k<4;++k){Write(b,streak+28+k*28,chosen[k]);Write(b,streak+32+k*28,k/2);Write(b,streak+40+k*28,0);}
    streak_reserved={chosen.begin(),chosen.end()};
    if(old_defense<6){const auto r=UniverseBookerRecord(object,old_defense);init=context;init.r3.u64=r;sub_825C6B78(init,b);Write(b,r,0);Write(b,r+4,255);Write(b,r+8,1);Write(b,r+16,2);for(unsigned k=0;k<2;++k){Write(b,r+28+k*28,filler[k]);Write(b,r+32+k*28,k);Write(b,r+40+k*28,0);}}
    UNIVERSE_LOG_INFO("Universe WrestleMania: Undertaker native streak payload combined with tag title {}",race.title);break;
   }
  }
 }
 if(streak_slot<6){
  std::set<uint32_t> booked;
  for(unsigned slot=0;slot<6;++slot){const auto r=UniverseBookerRecord(object,slot);for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k)booked.insert(Read(b,r+28+k*28));}
  for(unsigned slot=0;slot<6;++slot){if(slot==streak_slot)continue;const auto r=UniverseBookerRecord(object,slot);
   bool duplicate=false;for(auto id:streak_reserved)duplicate|=contains(r,id);if(!duplicate)continue;
   for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k){const auto at=r+28+k*28;if(!streak_reserved.contains(Read(b,at)))continue;
    const auto home=UniverseTitleRosterHome(context,b,streak_person);
    const auto next=std::find_if(available.begin(),available.end(),[&](const auto& person){return person.id<512 && !person.woman && RosterHome(live,person)==home && !booked.contains(person.id);});
    if(next==available.end()){std::memcpy(b+UniverseBookerRecord(object,0),native_seed.data(),native_seed.size());REXLOG_WARN("Universe WrestleMania: no unused replacement for duplicate Undertaker; native seed retained");return;}
    Write(b,at,next->id);Write(b,at+12,0);b[at+21]=0;booked.insert(next->id);
   }
   Write(b,r+4,255);Write(b,r+12,Read(b,r+12)&~1u);
  }
 }
 // A champion Undertaker defends his highest-priority eligible singles belt
 // in the native streak bout, without pre-awarding a vacant championship.
 for(unsigned slot=1;slot<6;++slot){if(slot!=streak_slot)continue;const auto r=UniverseBookerRecord(object,slot);if(Read(b,r+16)!=2)continue;
  const auto first=Read(b,r+28),second=Read(b,r+56);const auto taker=is_taker(first)?first:is_taker(second)?second:512u;if(taker>=512)continue;
  if(Read(b,r+12)&1u)continue; // Rumble world challenge already supplies its belt.
  uint32_t belt=255;int priority=5;
  for(uint32_t title=0;title<14;++title){if(UniverseTitleTag(title) || UniverseTitleWomen(title) || !(UniverseTitleOwningBrands(title)&hosts))continue;
   const auto holders=UniverseTitleHolderIds(context,b,title);if(holders[0]!=taker || !UniverseTitleRosterAllows(context,b,taker,title))continue;
   const auto rank=UniverseTitleClass(title);if(rank<priority){belt=title;priority=rank;}
  }
  if(belt>=14)continue;
  auto challenger=first==taker?second:first;
  if(!UniverseTitleRosterAllows(context,b,challenger,belt)){
   std::set<uint32_t> occupied;
   for(unsigned other=0;other<6;++other){const auto record=UniverseBookerRecord(object,other);for(unsigned k=0;k<std::min(Read(b,record+16),6u);++k)occupied.insert(Read(b,record+28+k*28));}
   challenger=512;for(const auto& candidate:UniverseTitleCandidates(context,b,belt))if(candidate.id<512 && !occupied.contains(candidate.id) && UniverseTitleRosterAllows(context,b,candidate.id,belt)){challenger=candidate.id;break;}
  }
  if(challenger>=512)continue;
  for(unsigned other=1;other<6;++other){if(other==slot)continue;const auto duplicate=UniverseBookerRecord(object,other);if(Read(b,duplicate+4)==belt){Write(b,duplicate+4,255);Write(b,duplicate+12,Read(b,duplicate+12)&~1u);}}
  Write(b,r+28,taker);Write(b,r+56,challenger);Write(b,r+4,belt);Write(b,r+12,Read(b,r+12)|1u);
  UNIVERSE_LOG_INFO("Universe WrestleMania: Undertaker streak also defends singles title {}",belt);
 }

 std::set<uint32_t> occupied;
 for(unsigned slot=0;slot<6;++slot){const auto record=UniverseBookerRecord(object,slot);for(unsigned k=0;k<std::min(Read(b,record+16),6u);++k)occupied.insert(Read(b,record+28+k*28));}
 for(unsigned slot=0;slot<5;++slot){const auto record=UniverseBookerRecord(object,slot);bool streak=false;
  for(unsigned k=0;k<std::min(Read(b,record+16),6u);++k){auto name=UniverseTitlePersonName(context,b,Read(b,record+28+k*28));for(auto& ch:name)ch=char(std::toupper(static_cast<unsigned char>(ch)));streak|=name.find("UNDERTAKER")!=std::string::npos;}
  if(streak)continue; // native streak is a protected attraction, including Legends
  const auto title=Read(b,record+4);
  if((Read(b,record+12)&1u) && !(UniverseTitleOwningBrands(title)&hosts)){Write(b,record+4,255);Write(b,record+12,Read(b,record+12)&~1u);}
  for(unsigned k=0;k<std::min(Read(b,record+16),6u);++k){const auto to=record+28+k*28,id=Read(b,to),home=UniverseTitleRosterHome(context,b,id);if(home<3 && (hosts&(1u<<home)))continue;
   const auto person=std::find_if(available.begin(),available.end(),[&](const auto& p){return p.id==id;});const bool woman=person!=available.end()&&person->woman;
   const auto next=std::find_if(available.begin(),available.end(),[&](const auto& p){const auto h=RosterHome(live,p);return p.id<512&&p.woman==woman&&h<3&&(hosts&(1u<<h))&&!occupied.contains(p.id);});
   if(next==available.end()){std::memcpy(b+UniverseBookerRecord(object,0),native_seed.data(),native_seed.size());REXLOG_WARN("Universe WrestleMania: selected brands {} cannot fill the native anchors without repeats; native seed retained",hosts);return;}
   Write(b,to,next->id);b[to+21]=0;occupied.insert(next->id);
  }
 }
 ReserveRoadRankDefenses(context,b,object,day,hosts,false);
 if(!PpvAt(settings,day)){
  auto next=settings;next.push_back({day,2,6,UniverseMajorBrandMask()});std::string error;
  if(!SavePpvSettings(next,error)){REXLOG_ERROR("Universe Road: {}",error);return;}settings=std::move(next);
 }
 if(!UniverseEnsureBookerRecords(object))return;
 std::vector<uint32_t> used,defended;
 for(unsigned slot=0;slot<6;++slot){const auto r=UniverseBookerRecord(object,slot);
  for(unsigned k=0;k<std::min(Read(b,r+16),6u);++k)used.push_back(Read(b,r+28+k*28));
  if(Read(b,r+12)&1u)defended.push_back(Read(b,r+4));
 }
 road_extra=UniverseRoadExtraPlan(context,b,day,RoadRequested(b)-6,RoadHosts(b),used,defended);
 road_count=6+uint32_t(road_extra.matches.size());road_object=object;road_building=true;
 // Snapshot native records before slot 5 is reused by the added undercard.
 std::array<uint8_t,868> native_main{};std::memcpy(native_main.data(),b+main,868);
 std::memcpy(b+UniverseBookerRecord(object,road_count-1),native_main.data(),868);
 for(unsigned i=0;i<road_extra.matches.size();++i){const auto& m=road_extra.matches[i];const auto r=UniverseBookerRecord(object,5+i);
  auto init=context;init.r3.u64=r;sub_825C6B78(init,b);
  Write(b,r,m.people.size()==4?3:0);Write(b,r+4,m.title<0?255:uint32_t(m.title));Write(b,r+8,1);Write(b,r+12,m.title>=0?1:0);Write(b,r+16,uint32_t(m.people.size()));
  for(unsigned k=0;k<m.people.size();++k){Write(b,r+28+k*28,m.people[k]);Write(b,r+32+k*28,m.people.size()==4?k/2:k);Write(b,r+40+k*28,0);}
  // One or two extra bouts receive a supported native stipulation. Native
  // MITB/streak/final challenge records are outside this selection.
  if(i==0 || (road_extra.matches.size()>=4 && i==3)){
   constexpr uint32_t families[]={4,5,7,11,12};
   for(unsigned attempt=0;attempt<5;++attempt){const auto family=families[(day/336+i+attempt)%5];
    auto special=context;special.r3.u64=family;special.r4.u64=m.people.size()==4?4:1;sub_825BCE08(special,b);
    if(PpvRoadRuleFamily(special.r3.u32)==family){Write(b,r,special.r3.u32);break;}
   }
  }
 }
 auto card=GetCard(b,day,road_count);bool valid=card!=nullptr;
 if(card){card->generated=false;card->count=road_count;
  for(unsigned slot=0;slot<road_count;++slot){
   const auto out=card->address+slot*88;
   if(road_seed_records && (slot<5 || slot+1==road_count)){
    const auto original=road_seed_records+seed_origin[slot<5?slot:5]*88;
    const auto record=UniverseBookerRecord(object,slot);
    if(original[2]!=Read(b,record+16)){auto serialize=context;serialize.r3.u64=object;serialize.r4.u64=out;serialize.r5.u64=slot;UniverseWideSerialize(serialize,b);valid&=serialize.r3.u32!=0;continue;}
    std::memcpy(b+out,original,88);
    b[out+0]=uint8_t(Read(b,record));b[out+1]=uint8_t(Read(b,record+4));b[out+4]=(b[out+4]&~3u)|(Read(b,record+12)&1u)|((Read(b,record+20)&1u)<<1);
    for(unsigned k=0;k<std::min(Read(b,record+16),6u);++k){const auto id=Read(b,record+28+k*28),prior=uint32_t(b[out+16+k*12])<<8|b[out+17+k*12];
     b[out+16+k*12]=id>>8;b[out+17+k*12]=id;if(id!=prior)b[out+22+k*12]=0;
    }
   }else{auto serialize=context;serialize.r3.u64=object;serialize.r4.u64=out;serialize.r5.u64=slot;UniverseWideSerialize(serialize,b);if(!serialize.r3.u32)REXLOG_ERROR("Universe WrestleMania: serialization rejected slot {}, rule {}, ready {}",slot+1,Read(b,UniverseBookerRecord(object,slot)),Read(b,object+6964));valid&=serialize.r3.u32!=0;}
  }
  card->generated=valid;card->mirrored=false;
 }
 road_building=false;road_object=road_count=0;road_extra={};
 if(valid){Mirror(b);UNIVERSE_LOG_INFO("Universe WrestleMania: {} matches, native MITB/streak payload and final Rumble challenge preserved; requested {} retained",card->count,RoadRequested(b));}
 else{std::memcpy(b+UniverseBookerRecord(object,0),native_seed.data(),native_seed.size());REXLOG_ERROR("Universe WrestleMania: expanded serialization failed; native six-match seed restored, card not published");}
}
}

namespace svr2011 {
void UniverseRoadRumbleResult(uint8_t* b){
 std::lock_guard lock(mutex);if(!Enabled() || !PpvRumbleDate(Day(b)))return;
 const auto chamber=Day(b)+28;
 if(const auto config=PpvAt(settings,chamber))InvalidateFutureCard(b,*config);
 const auto wm=Day(b)+56;auto card=cards.find(wm);
 if(card!=cards.end() && card->second.generated && !TitleCardHasResults({b+card->second.address,card->second.count*88})){
  card->second.generated=false;card->second.mirrored=false;
  UNIVERSE_LOG_INFO("Universe Road: pending WrestleMania {} will use the newly saved Royal Rumble winner",wm);
 }
}
bool UniverseRoadStoredRecord(uint8_t* b,uint32_t object,uint32_t output,uint32_t index){
 std::lock_guard lock(mutex);
 if(!Enabled() || road_seed || road_building || !output || !PpvWrestlemaniaDate(Day(b)) || !RoadBookerObject(b,object))return false;
 const auto card=cards.find(Day(b));if(card==cards.end() || !card->second.generated || index>=card->second.count)return false;
 std::memmove(b+output,b+card->second.address+index*88,88);return true;
}
}

namespace svr2011 {
void UniverseRoadRecoverCurrent(PPCContext& context,uint8_t* b,uint32_t root){
 std::lock_guard lock(mutex);const auto day=Day(b);
 if(!Enabled() || !PpvWrestlemaniaDate(day) || !root || Read(b,root+56)>2 || road_recover_day==day)return;
 const auto p=P(b);if(!p)return;
 const auto existing=cards.find(day);
 if(existing!=cards.end()&&existing->second.generated){
  if(TitleCardHasResults({b+existing->second.address,existing->second.count*88}))return;
  if(existing->second.count>=RoadRequested(b)){
   const auto winner=UniverseRoadWinner(b,day);
   const auto home=winner<512?UniverseTitleRosterHome(context,b,winner):3u;
   if(home>=3)return;
   const auto title=UniverseRosterDraft({}).shows[home].titles[0];
   const auto final=b+existing->second.address+(existing->second.count-1)*88;
   const auto has_winner=[&](const uint8_t* row){
    for(unsigned k=0;k<std::min(unsigned(row[2]),6u);++k)
     if((uint32_t(row[16+k*12])<<8|row[17+k*12])==winner)return true;
    return false;
   };
   bool correct=title<14 && (final[4]&1u) && final[1]==title && has_winner(final);
   for(unsigned i=0;i+1<existing->second.count;++i)correct&=!has_winner(b+existing->second.address+i*88);
   if(correct)return;
  }
 }
 for(unsigned k=0;k<6;++k){const auto r=b+p+18814+k*88;if(r[3]!=1 || r[2]<2 || r[2]>6)return;}
 std::array<uint8_t,6*88> native{};std::memcpy(native.data(),b+p+18814,native.size());
 road_recover_day=day;
 if(!road_recover_object)road_recover_object=memory->SystemHeapAlloc(8192);
 if(!road_recover_object)return;
 const auto object=road_recover_object;
 auto construct=context;construct.r3.u64=object;sub_825C7420(construct,b);
 if(!UniverseEnsureBookerRecords(object))return;
 // Native 825C80B0 has this same record decoder in its played-card branch.
 // Decode pending records directly: never mark them played or reroll MITB.
 for(unsigned slot=0;slot<6;++slot){const auto source=p+18814+slot*88,record=UniverseBookerRecord(object,slot);
  auto init=context;init.r3.u64=record;sub_825C6B78(init,b);
  Write(b,record,b[source]);Write(b,record+4,b[source+1]);Write(b,record+8,1);Write(b,record+16,b[source+2]);b[record+24]=b[source+5];b[record+25]=b[source+7];
  auto flags=context;flags.r3.u64=source;sub_825B6AB8(flags,b);Write(b,record+12,flags.r3.u32);
  flags=context;flags.r3.u64=source;sub_825B6AC8(flags,b);Write(b,record+20,flags.r3.u32);
  for(unsigned k=0;k<b[source+2];++k){const auto person=source+16+k*12,to=record+28+k*28;
   Write(b,to,uint32_t(b[person])<<8|b[person+1]);Write(b,to+4,uint32_t(int32_t(int8_t(b[person+3]))));Write(b,to+12,b[person+2]);b[to+21]=b[person+6];
  }
 }
 // Native serializer queries sub_825C6DC0 via vtable+8. The constructor
 // leaves this readiness flag zero; decoding records alone is insufficient.
 Write(b,object+6964,1);
 if(existing!=cards.end())existing->second.generated=false;
 road_seed_records=native.data();UniverseRoadFinish(context,b,object);road_seed_records=nullptr;
 if(auto c=cards.find(day);c!=cards.end()&&c->second.generated){
  UNIVERSE_LOG_INFO("Universe WrestleMania: native completed seed adopted at day {}, {} / {} matches, hosts {}",day,c->second.count,RoadRequested(b),RoadHosts(b));
  if(const auto matches=Read(b,root+260)){auto refresh=context;refresh.r3.u64=matches;sub_82498080(refresh,b);}
 }
}
}
