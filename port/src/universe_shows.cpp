#include "universe_match_order_model.h"
#include "universe_native_editor.h"
#include "universe_edit_transaction.h"
#include "universe_reset_recovery.h"
#include "universe_card_storage.h"
#include "universe_card_limits.h"
#include "universe_match_stakes.h"
#include "menu_hooks.h"
#include "universe_card_engine.h"
#include "universe_logging.h"
#include "universe_locale.h"
#include "universe_appearance.h"
// Experimental weekly-card extension for the September 2010 SVR2011 executable.
// Original save: RAW/SD 4 weeks x 4 x 88 bytes; Superstars 4 x 3 x 88.
// Never increase those in-place strides. Five-slot cards live in guest heap memory.
#include "universe_shows.h"
#include "universe_tournaments.h"
#include "universe_result_model.h"
#include "universe_card_rebooking.h"
#include "universe_titles.h"
#include "universe_stories.h"
#include "universe_rosters.h"
#include "universe_title_booking_model.h"
#include "nxt_booking_policy.h"
#include "universe_calendar_page.h"
#include "universe_calendar_storage.h"
#include "universe_ppv.h"
#include "universe_schedule_native.h"
#include "universe_menu.h"
#include "universe_mods.h"
#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <chrono>
#include <random>
#include <mutex>
#include <algorithm>
#include <sstream>
#include <set>
#include <span>
#include <utility>
#include <optional>
#include <tuple>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include "svr2011_pch.h"
REX_EXTERN(sub_825B66C0);
REX_EXTERN(sub_825B8618);
REX_EXTERN(sub_828B3E88);

// The distributed Universe mod must work with an untouched base-port config.
// Explicit false still disables the extension (including native-layout safety).
REXCVAR_DEFINE_BOOL(universe_five_matches, true, "Universe", "Enable expanded Universe calendar and weekly match cards");
REXCVAR_DEFINE_BOOL(universe_nxt, false, "Universe", "Experimental: use the installed NXT DLC arena for the Superstars show");
REXCVAR_DEFINE_BOOL(universe_nxt_rotation, true, "Universe", "NXT: prefer wrestlers least booked on the four stored RAW and SmackDown cards");

REX_EXTERN(sub_825A6798);
REX_EXTERN(sub_825C7300);
REX_EXTERN(sub_825C80B0);
REX_EXTERN(sub_825C6DC8);
REX_EXTERN(sub_828BD5B8);
REX_EXTERN(sub_828BD6C8);
REX_EXTERN(sub_825A6CD0);
REX_EXTERN(sub_828B7028);
REX_EXTERN(sub_828BB418);
REX_EXTERN(sub_825B7EB0);
namespace svr2011 {
namespace {
constexpr uint32_t kRecord = 88, kCard = kUniverseWeeklyMax * kRecord, kSlots = 12;
// Show id 1 (RAW) is the SECOND block; id 2 (SmackDown) is the first.
constexpr uint32_t kOffset[] = {16350, 14942, 17758};
constexpr uint32_t kOriginal[] = {4, 4, 3};
constexpr uint32_t kVtables[] = {0x82032C1C, 0x82032C30, 0x82032C44};
std::recursive_mutex g_mutex;
uint32_t g_cards = 0;
uint32_t g_ticker_labels=0;
rex::memory::Memory* g_memory = nullptr;
std::array<uint8_t, kSlots * kCard> g_snapshot{};
std::array<uint8_t, kSlots> g_expanded{};
std::array<bool, kSlots> g_initialized{};
std::filesystem::path g_file, g_save;
std::filesystem::file_time_type g_seen{};
uint64_t reset_before_save=0;
bool g_loaded = false;
struct ManualResultLease {bool active=false;uint32_t day=0,show=0,week=0,slot=0,record=0;std::array<uint8_t,16> descriptor{};};
thread_local ManualResultLease manual_result;
thread_local ManualResultLease completed_manual_result;
thread_local uint32_t manual_settled_belts=0;
thread_local uint32_t manual_result_dispatcher=0;
thread_local std::optional<uint32_t> replayed_manual_slot;
enum class StakesKind {Keep,NonTitle,Championship,Contender,WinnerTakesAll};
struct StakesChoice {
 StakesKind kind=StakesKind::Keep;
 uint32_t title=255,second=255;
 bool operator==(const StakesChoice&) const=default;
};
struct ActiveStakes {
 ManualResultLease card;
 StakesChoice choice;
 std::array<uint32_t,6> participants{};
 std::array<uint32_t,6> belts{};
 uint32_t setup=0;
 bool vacant=false;
 std::array<UniverseRankEntry,2> teams{{{512,512},{512,512}}};
};
thread_local std::pair<uint32_t,uint32_t> settled_stakes{0,255};
struct StakesResult {
 ActiveStakes stakes;
 std::array<uint8_t,3> original{};
};
void ResetMatchStakes();
void LoadBookedStakes(uint8_t*,uint32_t);
bool SaveBookedStakes(uint32_t);
StakesResult PrepareStakesResult(PPCContext&,uint8_t*,const ManualResultLease&);
bool FinishStakesResult(PPCContext&,uint8_t*,const ManualResultLease&,const StakesResult&);
bool AwardBookedContender(PPCContext& ctx,uint8_t* b,uint32_t title,UniverseRankEntry winner){
 if(UniverseTitleTag(title) &&
    !UniverseRegisterChampionshipTeam(ctx,b,winner[0],winner[1]))return false;
 return UniverseAwardPlayedContender(ctx,b,title,winner);
}

void AwardStakesResult(PPCContext&,uint8_t*,const StakesResult&);
std::map<uint32_t,UniverseProtectedCard> protected_bookers;
std::map<std::pair<uint32_t,uint32_t>,UniverseProtectedCard> completed_cards;
std::array<uint32_t,kSlots> weekly_card_days=[] {std::array<uint32_t,kSlots> days;days.fill(100000);return days;}();
uint32_t native_ppv_day=100000;
struct WeeklyBookingResult {uint32_t day=100000,valid=0,target=0;};
std::array<WeeklyBookingResult,3> weekly_booking_results;
bool g_title_replay=false;
bool g_roster_replay=false;
bool g_nxt_available = false;
thread_local bool g_nxt_booking = false;
thread_local int g_major_booking=-1;
thread_local uint32_t generation_target=0;
thread_local NxtBookingPolicy g_nxt_policy;
UniverseCalendarSnapshot g_calendar_snapshot;
std::vector<UniverseCalendarConfig> g_calendar_history{UniverseCalendarConfig{}};
std::filesystem::path g_calendar_file;
uint32_t g_calendar_revision=1;
bool g_calendar_config_ok=true;
struct CalendarCommand {bool active=false;uint32_t revision=0,day=0,show=0,weekday=0,matches=0;int replacing_minor_day=-1;};
CalendarCommand g_calendar_command;
UniverseCalendarReply g_calendar_reply;
bool Nxt() { return g_nxt_available && rex::cvar::Query<bool>("universe_nxt"); }
uint32_t Read(const uint8_t* b, uint32_t a) { return uint32_t(b[a])<<24 | uint32_t(b[a+1])<<16 | uint32_t(b[a+2])<<8 | b[a+3]; }
void Write(uint8_t* b, uint32_t a, uint32_t v) { b[a]=uint8_t(v>>24); b[a+1]=uint8_t(v>>16); b[a+2]=uint8_t(v>>8); b[a+3]=uint8_t(v); }
uint32_t Universe(uint8_t* b) { auto p = Read(b, 0x82E407B4); return p ? p + 0x364B4 : 0; }
int Show(uint32_t id) { return id==1 ? 0 : id==2 ? 1 : id==4 ? 2 : -1; }
int Booker(uint8_t* b, uint32_t object) {
  if (object < 0x10000 || object > 0xFFFF0000) return -1;
  auto heap=g_memory ? g_memory->LookupHeap(object) : nullptr;
  rex::memory::HeapAllocationInfo info{};
  if(!heap || !heap->QueryRegionInfo(object,&info) || !(info.state & rex::memory::kMemoryAllocationCommit) || !(info.protect & rex::memory::kMemoryProtectRead)) return -1;
  auto v = Read(b, object);
  for (int i=0;i<3;++i) if(v==kVtables[i]) return i;
  return -1;
}
bool Enabled() { return g_cards && rex::cvar::Query<bool>("universe_five_matches"); }
uint32_t TargetCount(uint8_t* b,int show) {
  std::lock_guard lock(g_mutex);
  const auto p=Universe(b);
  if(!Enabled() || !p || show<0 || show>=3)return show>=0 && show<3?kOriginal[show]:0;
  return generation_target?generation_target:CalendarConfigAt(g_calendar_history,Read(b,p+23696)).matches[show];
}
void LoadCalendarConfig() {
  g_calendar_history={UniverseCalendarConfig{}};g_calendar_revision=1;
  if(!std::filesystem::exists(g_calendar_file))return;
  std::ifstream in(g_calendar_file);
  uint32_t revision=0;
  std::vector<UniverseCalendarConfig> loaded;
  if(ReadCalendarSettings(in,loaded,revision)) {g_calendar_history=std::move(loaded);g_calendar_revision=revision;return;}
  g_calendar_config_ok=false;
  REXLOG_ERROR("Universe calendar: invalid calendar.cfg; editor disabled, file preserved");
}
void ProcessCalendarCommand() {
  if(!g_calendar_command.active)return;
  const auto command=g_calendar_command;g_calendar_command.active=false;
  g_calendar_reply.pending=false;g_calendar_reply.ok=false;
  auto& snapshot=g_calendar_snapshot;
  UniverseCalendarConfig proposal;std::string error;
  if(command.revision!=g_calendar_revision || command.day!=snapshot.current_day)error="Universe changed. Reopen the editor.";
  else CalendarPrepareChange(snapshot,command.show,command.weekday,command.matches,proposal,error,command.replacing_minor_day);
  if(!error.empty()) {g_calendar_reply.message=error;return;}
  auto history=g_calendar_history;
  history.erase(std::remove_if(history.begin(),history.end(),[&](auto& c){return c.from_day>=proposal.from_day;}),history.end());
  history.push_back(proposal);
  std::error_code ec;
  std::filesystem::create_directories(g_calendar_file.parent_path(),ec);
  if(std::filesystem::exists(g_calendar_file))
    std::filesystem::copy_file(g_calendar_file,g_calendar_file.string()+".bak",std::filesystem::copy_options::overwrite_existing,ec);
  if(ec){g_calendar_reply.message="Could not back up calendar settings. Nothing applied.";return;}
  auto tmp=g_calendar_file;tmp+=".tmp";
  std::ofstream out(tmp,std::ios::trunc);
  WriteCalendarSettings(out,history,g_calendar_revision+1);
  out.close();
  if(!out){g_calendar_reply.message="Could not write calendar settings. Nothing applied.";return;}
  std::filesystem::rename(tmp,g_calendar_file,ec);
  if(ec){g_calendar_reply.message="Could not commit calendar settings. Nothing applied.";return;}
  g_calendar_history=std::move(history);++g_calendar_revision;
  snapshot.history=g_calendar_history;snapshot.revision=g_calendar_revision;
  g_calendar_reply.ok=true;g_calendar_reply.effective_day=proposal.from_day;
  g_calendar_reply.message="Saved. Applies from next Universe week (day "+std::to_string(proposal.from_day)+").";
  UNIVERSE_LOG_INFO("Universe calendar: show {} -> weekday {}, {} matches; effective day {}, revision {}",command.show,command.weekday,command.matches,proposal.from_day,g_calendar_revision);
}
// Keep original positions unchanged in the native save. The main event moves only in the side card.
uint32_t StoredCount(uint32_t slot){return g_expanded[slot]?g_expanded[slot]:kOriginal[slot/4];}
uint32_t SideIndex(uint32_t i,uint32_t n,uint32_t count){return i+1==n?count-1:i;}
void Sync(uint8_t* b, uint32_t p, uint32_t s, uint32_t w) {
  const auto slot=s*4+w, n=kOriginal[s];
  auto original=b+p+kOffset[s]+w*n*kRecord;
  auto side=b+g_cards+slot*kCard;
  auto old=g_snapshot.data()+slot*kCard;
  const auto stored=StoredCount(slot);
  for(uint32_t i=0;i<n;++i) {
    auto dst=side+SideIndex(i,n,stored)*kRecord;
    auto src=original+i*kRecord;
    auto last=old+i*kRecord;
    if(UniverseMergeResultRecord(src,dst,last,g_initialized[slot]))g_expanded[slot]=0;
    std::memcpy(last,src,kRecord);
  }
  g_initialized[slot]=true;
}
void SyncAll(uint8_t* b) {
  const auto p=Universe(b); if(!p || !g_cards) return;
  for(uint32_t s=0;s<3;++s) for(uint32_t w=0;w<4;++w) Sync(b,p,s,w);
}
UniverseProtectedCard ReadResultCard(uint8_t* b,uint32_t show,uint32_t week,uint32_t day){
 UniverseProtectedCard saved;const auto p=Universe(b);if(!p||day>=100000)return saved;saved.day=day;saved.show=show;
 const int index=Show(show);
 if(index>=0&&week<4){const auto slot=index*4+week;saved.weekly_slot=int(slot);saved.expanded=g_expanded[slot];saved.count=StoredCount(slot);saved.native_count=kOriginal[index];saved.native_address=p+kOffset[index]+week*kOriginal[index]*88;saved.address=g_expanded[slot]?g_cards+slot*kCard:saved.native_address;
  constexpr uint32_t extra[]={19694,19342,20046};saved.extra_address=p+extra[index];
 }else if(show==5){if(!UniversePpvCurrentCard(b,saved.address,saved.count))return {};saved.native_address=p+18814;saved.native_count=6;if(saved.address==saved.native_address)saved.extra_address=p+20398;
 }else return {};
 if(!saved.count||saved.count>kUniversePpvMax)return {};std::memcpy(saved.data.data(),b+saved.address,saved.count*88);if(saved.extra_address)std::memcpy(saved.extras.data(),b+saved.extra_address,saved.extras.size());return saved;
}
UniverseProtectedCard CapturePlayedCard(uint8_t* b,uint32_t object,int show){
 const auto p=Universe(b);if(!Enabled()||!p)return {};const auto day=Read(b,p+23696);if(day>=100000)return {};const auto week=(day/7)%4;
 const auto show_id=show>=0?(show==0?1u:show==1?2u:4u):5u;
 if(const auto it=completed_cards.find({show_id,day});it!=completed_cards.end()&&it->second.valid())return it->second;
 if(show>=0){const auto slot=show*4+week;
  if(weekly_card_days[slot]==100000)weekly_card_days[slot]=UniverseStoredWeeklyDay(g_calendar_history,show,week,day);
  if(weekly_card_days[slot]!=day){weekly_card_days[slot]=day;return {};}
  auto saved=ReadResultCard(b,show_id,week,day);if(saved.valid())return saved; // inspect retained side data before a native clear can erase it
  Sync(b,p,show,week);saved=ReadResultCard(b,show_id,week,day);return saved.valid()?saved:UniverseProtectedCard{};
 }
 uint32_t address=0,count=0;bool dated=false;if(!UniversePpvBookerCard(b,object,address,count,dated))return {};
 if(!dated){if(native_ppv_day==100000)native_ppv_day=day%28==27?day:100000;if(native_ppv_day!=day){native_ppv_day=day;return {};}}
 auto saved=ReadResultCard(b,5,week,day);return saved.valid()?saved:UniverseProtectedCard{};
}
void RestorePlayedCard(uint8_t* b,const UniverseProtectedCard& saved){
 if(!saved.valid())return;std::memcpy(b+saved.address,saved.data.data(),saved.count*88);if(saved.extra_address)std::memcpy(b+saved.extra_address,saved.extras.data(),saved.extras.size());
 if(saved.weekly_slot>=0){const auto slot=uint32_t(saved.weekly_slot);g_expanded[slot]=saved.expanded;g_initialized[slot]=true;
  for(uint32_t i=0;i<saved.native_count;++i){const auto source=SideIndex(i,saved.native_count,saved.count)*88;std::memcpy(b+saved.native_address+i*88,saved.data.data()+source,88);std::memcpy(g_snapshot.data()+slot*kCard+i*88,b+saved.native_address+i*88,88);}
 }
}
}
bool UniverseSerializeProtectedCard(uint8_t* b,uint32_t object,uint32_t record,uint32_t index){
 std::lock_guard lock(g_mutex);const auto p=Universe(b);if(!p)return false;const auto it=protected_bookers.find(object);
 return it!=protected_bookers.end()&&it->second.Serialize(Read(b,p+23696),b,record,index);
}
std::function<void()> CaptureShowsEdit(uint8_t* b){
 std::lock_guard lock(g_mutex);
 auto bytes0=UniverseEditBytes(b,Universe(b),23704);
 auto bytes1=UniverseEditBytes(b,g_cards,kSlots*kCard);
 return [keep_g_snapshot=g_snapshot,keep_g_expanded=g_expanded,keep_g_initialized=g_initialized,keep_g_loaded=g_loaded,keep_g_seen=g_seen,keep_protected_bookers=protected_bookers,keep_completed_cards=completed_cards,keep_weekly_card_days=weekly_card_days,keep_native_ppv_day=native_ppv_day,keep_weekly_booking_results=weekly_booking_results,keep_g_title_replay=g_title_replay,keep_g_roster_replay=g_roster_replay,keep_g_calendar_snapshot=g_calendar_snapshot,keep_g_calendar_history=g_calendar_history,keep_g_calendar_revision=g_calendar_revision,keep_g_calendar_config_ok=g_calendar_config_ok,keep_g_calendar_command=g_calendar_command,keep_g_calendar_reply=g_calendar_reply,bytes0,bytes1]{std::lock_guard lock(g_mutex);g_snapshot=keep_g_snapshot;g_expanded=keep_g_expanded;g_initialized=keep_g_initialized;g_loaded=keep_g_loaded;g_seen=keep_g_seen;protected_bookers=keep_protected_bookers;completed_cards=keep_completed_cards;weekly_card_days=keep_weekly_card_days;native_ppv_day=keep_native_ppv_day;weekly_booking_results=keep_weekly_booking_results;g_title_replay=keep_g_title_replay;g_roster_replay=keep_g_roster_replay;g_calendar_snapshot=keep_g_calendar_snapshot;g_calendar_history=keep_g_calendar_history;g_calendar_revision=keep_g_calendar_revision;g_calendar_config_ok=keep_g_calendar_config_ok;g_calendar_command=keep_g_calendar_command;g_calendar_reply=keep_g_calendar_reply;bytes0();bytes1();};
}
namespace {
struct EditTransaction {UniverseEditFiles files;std::vector<std::function<void()>> restore;};
std::unique_ptr<EditTransaction> active_edit;
}
bool UniverseBeginEdit(uint8_t* b,std::string& error){
 std::lock_guard lock(g_mutex);
 if(active_edit)return true;if(!g_loaded || !Universe(b)){error="Universe settings are not ready.";return false;}
 auto transaction=std::make_unique<EditTransaction>();
 if(!transaction->files.Capture(g_save.parent_path()/".universe",error,UniverseStoryEditFiles()))return false;
 transaction->restore={CaptureShowsEdit(b),UniverseCaptureRosterEdit(b),UniverseCaptureTitleEdit(b),UniverseCapturePpvEdit(b),UniverseCaptureAppearanceEdit(b),UniverseCaptureStoryEdit(b)};
 active_edit=std::move(transaction);return true;
}
bool UniverseFinishEdit(bool commit,std::string& error){
 std::lock_guard lock(g_mutex);
 if(!active_edit)return true;auto transaction=std::move(active_edit);
 if(commit)return true;
 const bool ok=transaction->files.Restore(error);
 for(auto it=transaction->restore.rbegin();it!=transaction->restore.rend();++it)(*it)();
 UNIVERSE_LOG_INFO("Universe edit rollback: restored runtime, files {}, backup {}",ok,transaction->files.Backup().string());return ok;
}
void InstallUniverseShows(rex::memory::Memory* memory,const std::filesystem::path& saves) {
  g_memory=memory;
  InstallUniverseCardEngine(memory);
  InstallUniverseCardMenu(memory);
  InstallUniverseScheduleNative(memory);
  InstallUniverseMenu(memory);
  g_cards=memory->SystemHeapAlloc(kSlots*kCard+16);
  g_ticker_labels=memory->SystemHeapAlloc(15*256);
  if(g_cards) std::memcpy(memory->virtual_membase()+g_cards+kSlots*kCard,"NXT",4);
  g_nxt_available=std::filesystem::exists(saves.parent_path()/"UserData/0000000000000000/5451085D/00000002/7EB63AE4F4F56ED80256DA17FE080E2C3D28AA4D54/pac/bg/bg50.pac");
  g_save=saves/"SaveData.dat"; g_file=saves/".universe"/"shows.bin";
  g_calendar_file=saves/".universe"/"calendar.cfg";
  const auto recovered=RecoverUniverseReset(saves);
  if(recovered==UniverseResetRecovery::Restored)
    UNIVERSE_LOG_INFO("Universe reset: restored settings for the unchanged native save");
  else if(recovered==UniverseResetRecovery::Failed)
    REXLOG_ERROR("Universe reset: interrupted reset could not be recovered; backup preserved");
  LoadCalendarConfig();
  LoadUniverseAppearance(saves);
  InstallUniverseTitles(memory,saves);
  InstallUniversePpv(memory,saves);
  InstallUniverseStories(memory,saves);
  InstallUniverseTournaments(saves);
  InstallUniverseRosters(saves);
  InstallUniverseRosterRankings(memory->SystemHeapAlloc(512));
  std::error_code ec; g_seen=std::filesystem::last_write_time(g_save,ec);
}
void UniverseShowsReset() {
  UniverseTournamentsReset();
  UniverseCardEngineReset();
  UniverseTitlesReset();
  std::lock_guard lock(g_mutex);
  g_expanded.fill(0); g_initialized.fill(false); g_snapshot.fill(0); g_loaded=true;protected_bookers.clear();completed_cards.clear();weekly_card_days.fill(100000);native_ppv_day=100000;weekly_booking_results={};
  g_calendar_snapshot={};
  g_calendar_command={};
  g_calendar_reply={};
  manual_result={};
  completed_manual_result={};manual_settled_belts=0;
  ResetMatchStakes();
  UniversePpvReset();
  UniverseStoriesReset();
  ResetUniverseRosters();
}
void UniverseShowsLoaded(uint8_t* b) {
  std::lock_guard lock(g_mutex);
  UniverseShowsReset();
  UniverseTitlesLoaded(b);
  LoadUniverseRosters();
  LoadCalendarConfig();
  if(const auto data=Universe(b))UniverseTournamentsLoaded(Read(b,data+23696));
  if(!g_cards) return;
  std::memset(b+g_cards,0,kSlots*kCard);
  std::ifstream in(g_file,std::ios::binary);
  std::array<uint8_t,kSlots> flags{};
  std::array<uint8_t,kSlots*kCard> saved{},prior{};
  const bool parsed=UniverseReadWeeklyCards(in,flags,prior,saved);
  if(parsed){const auto p=Universe(b);
   if(p)for(uint32_t s=0;s<3;++s)for(uint32_t w=0;w<4;++w){const auto slot=s*4+w;
    if(flags[slot]>kOriginal[s] && flags[slot]<=kUniverseWeeklyMax &&
       !std::memcmp(b+p+kOffset[s]+w*kOriginal[s]*kRecord,prior.data()+slot*kCard,kOriginal[s]*kRecord)){
     std::memcpy(b+g_cards+slot*kCard,saved.data()+slot*kCard,kCard);g_expanded[slot]=flags[slot];
    }
   }
  }
  SyncAll(b);
  const auto day=Read(b,Universe(b)+23696);
  for(unsigned show=0;show<3;++show)for(unsigned week=0;week<4;++week)weekly_card_days[show*4+week]=UniverseStoredWeeklyDay(g_calendar_history,show,week,day);
  native_ppv_day=day%28==27?day:day/28?day/28*28-1:100000;
  UniversePpvLoaded(b);
  LoadBookedStakes(b,day);
  const auto current=Read(b,Universe(b)+23696),week=(current/7)%4;
  const auto cfg=CalendarConfigAt(g_calendar_history,current);constexpr uint32_t ids[]={1,2,4};
  for(unsigned index=0;index<3;++index)if(current%7==cfg.days[index]){const auto saved=ReadResultCard(b,ids[index],week,current);if(saved.valid())completed_cards[{ids[index],current}]=saved;}
  if(current%28==27||PpvAt(UniversePpvSettings(),current)){const auto saved=ReadResultCard(b,5,week,current);if(saved.valid())completed_cards[{5,current}]=saved;}
  UniverseStoriesLoaded(b);
  {UniverseCalendarSnapshot initial;initial.ready=true;initial.current_day=Read(b,Universe(b)+23696);initial.history=g_calendar_history;initial.ppvs=UniversePpvSettings();UniverseStoriesTick(b,initial,0,0);}
  g_title_replay=true;g_roster_replay=UniverseThirdBrandVisible();
  std::error_code ec; g_seen=std::filesystem::last_write_time(g_save,ec);
}
namespace {
struct TitleCardRange {uint32_t address,count,slot,day;};
std::vector<TitleCardRange> FutureTitleCards(uint8_t* b,uint32_t brands){
 std::vector<TitleCardRange> result;const auto p=Universe(b);if(!p || !Enabled() || !g_loaded)return result;
 const auto day=Read(b,p+23696),month=day/28*28;
 for(uint32_t s=0;s<3;++s)if(brands&(1u<<s))for(uint32_t week=0;week<4;++week){
  const auto start=month+week*7;
  const auto date=start+CalendarConfigAt(g_calendar_history,start+6).days[s];
  if(date<=day)continue;
  const auto slot=s*4+week;
  result.push_back({p+kOffset[s]+week*kOriginal[s]*kRecord,kOriginal[s],slot,date});
  if(g_expanded[slot])result.push_back({g_cards+slot*kCard,StoredCount(slot),slot,date});
 }
 const auto ppv_day=month+27;
 if((brands&3) && ppv_day>day && !PpvAt(UniversePpvSettings(),ppv_day))result.push_back({p+18814,6,12,ppv_day});
 return result;
}
}
bool UniverseTitleCardsCheck(uint8_t* b,uint32_t brands,uint32_t& prepared,std::string& error){
 std::lock_guard lock(g_mutex);const auto p=Universe(b);
 if(!p || !g_loaded || !Enabled()){error="Universe championship editing is not ready.";return false;}
 const auto day=Read(b,p+23696);
 // Existing current cards remain unchanged; only future unplayed cards rebook.
 std::set<uint32_t> counted;
 for(auto range:FutureTitleCards(b,brands)){
  const std::span<const uint8_t> data(b+range.address,range.count*kRecord);
  if(TitleCardHasResults(data))continue;
  if(TitleCardPrepared(data)){
   if(range.slot==12 && PpvProtectedDate(day/28*28+27)){
    continue;
   }
   counted.insert(range.slot);
  }
 }
 prepared+=uint32_t(counted.size());return UniversePpvTitleCardsCheck(b,brands,prepared,error);
}
static void RebookFutureTitleCards(PPCContext& ctx,uint8_t* b,uint32_t brands,uint32_t title,uint32_t defense_day,uint32_t weekly_deadline=0){
 const auto ranges=FutureTitleCards(b,brands);
 std::array<bool,13> played{},affected{};
 for(const auto& range:ranges){
  const std::span<const uint8_t> records(b+range.address,range.count*kRecord);
  played[range.slot]|=TitleCardHasResults(records);
  affected[range.slot]|=title>=14 || TitleCardHasDefense(records,title) ||
                         (range.slot<12 && range.day<=weekly_deadline) ||
                         (range.slot==12 && defense_day==Read(b,Universe(b)+23696)/28*28+27);
 }
 for(const auto& range:ranges){
  if(played[range.slot] || !affected[range.slot])continue;
  if(range.slot==12 && PpvProtectedDate(Read(b,Universe(b)+23696)/28*28+27))continue;
  if(!TitleCardPrepared({b+range.address,range.count*kRecord}))continue;
  for(uint32_t i=0;i<range.count;++i){auto c=ctx;c.r3.u64=range.address+i*kRecord;c.r4.u64=119;sub_825B66C0(c,b);}
  // Keep the extension allocated: the native generator will fill its five
  // slots on the actual event date. Never touch current/past weekly slots.
  if(range.slot<12)g_initialized[range.slot]=false;
 }
}
void UniverseTitleCardsRebook(PPCContext& ctx,uint8_t* b,uint32_t brands){
 std::lock_guard lock(g_mutex);
 RebookFutureTitleCards(ctx,b,brands,14,100000);
 SyncAll(b);if(brands&7)UniversePpvTitleCardsRebook(b,brands);
 g_title_replay=false;
 UNIVERSE_LOG_INFO("Universe titles: future cards reset with native initializer; brand mask {}",brands);
}
void UniverseRankingCardsRebook(PPCContext& ctx,uint8_t* b,uint32_t title){
 std::lock_guard lock(g_mutex);
 const auto p=Universe(b);const auto brands=UniverseTitleOwningBrands(title);
 if(!p || !Enabled() || !g_loaded || !brands)return;
 const auto day=Read(b,p+23696);
 if(day%28==27 || PpvAt(UniversePpvSettings(),day)){
  auto current=ReadResultCard(b,5,(day/7)%4,day);
  current.preserve_prepared=true;
  if(current.valid())completed_cards[{5,day}]=current;
 }
 const auto defense_day=UniverseRankNextTitlePpv(ctx,b,title,day);
 const auto earned=UniverseEarnedContender(ctx,b,title)[0]<512;
 RebookFutureTitleCards(ctx,b,brands,title,defense_day,earned?day+kUniverseTopContenderDays:0);
 UniversePpvRankingCardsRebook(b,brands,title,defense_day);
}
uint32_t UniverseWeeklyShowOn(uint32_t day){
 std::lock_guard lock(g_mutex);
 const auto config=CalendarConfigAt(g_calendar_history,day);
 for(uint32_t home=0;home<3;++home)
  if(config.days[home]==day%7)return 1u<<home;
 return 0;
}
bool UniverseWeeklyTitleBooked(uint8_t* b,uint32_t title,uint32_t from,uint32_t before){
 std::lock_guard lock(g_mutex);
 const auto data=Universe(b);
 if(!data)return false;
 for(uint32_t brand=0;brand<3;++brand)for(uint32_t week=0;week<4;++week){
  const auto slot=brand*4+week,day=weekly_card_days[slot];
  if(day<from || day>=before)continue;
  const auto address=g_expanded[slot]?g_cards+slot*kCard:data+kOffset[brand]+week*kOriginal[brand]*kRecord;
  for(uint32_t match=0;match<StoredCount(slot);++match){
   const auto* record=b+address+match*kRecord;
   if((record[3]==1 || record[3]==2) && (record[4]&1) && record[1]==title)return true;
  }
 }
 return false;
}
uint32_t UniverseRecentAppearances(uint8_t* b,uint32_t id){
 NxtBookingPolicy policy;const auto p=Universe(b);if(!p || id>=NxtBookingPolicy::kIds)return 0;
 for(uint32_t s=0;s<3;++s)for(uint32_t w=0;w<4;++w){const auto slot=s*4+w;policy.ObserveCard(g_expanded[slot]?b+g_cards+slot*kCard:b+p+kOffset[s]+w*kOriginal[s]*88,StoredCount(slot));}
 return policy.appearances[id];
}
std::array<uint32_t,512> UniverseWeeklyOpponents(uint8_t* b,uint32_t brand,uint32_t day,
                                               std::array<uint32_t,2> contender){
 std::array<uint32_t,512> last{};
 std::lock_guard lock(g_mutex);
 const auto p=Universe(b);
 if(!p || brand>=3 || day>=100000 || contender[0]>=512)return last;
 for(uint32_t week=0;week<4;++week){
  const auto slot=brand*4+week,date=weekly_card_days[slot];
  if(date>=day || day-date>kUniverseTopContenderDays)continue;
  const auto address=g_expanded[slot]?g_cards+slot*kCard:p+kOffset[brand]+week*kOriginal[brand]*kRecord;
  for(uint32_t match=0;match<StoredCount(slot);++match){
   const auto r=b+address+match*kRecord;
   if(!r[3] || r[2]<2 || r[2]>6)continue;
   const auto id=[](const uint8_t* person){return uint32_t(person[0])*256+person[1];};
   const uint8_t* first=nullptr;const uint8_t* partner=nullptr;
   for(uint32_t i=0;i<r[2];++i){
    const auto person=r+16+i*12;if(person[2])continue;
    if(id(person)==contender[0])first=person;
    if(id(person)==contender[1])partner=person;
   }
   if(!first || (contender[1]<512 && (!partner || partner[3]!=first[3])))continue;
   for(uint32_t i=0;i<r[2];++i){
    const auto person=r+16+i*12;const auto other=id(person);
    if(!person[2] && other<512 && other!=contender[0] && person[3]!=first[3])
     last[other]=std::max(last[other],date+1);
   }
  }
 }
 return last;
}
// Build the opening RAW on the current day. Serialize through the same
// compact record writer used by the game's advance flow.
static uint32_t BookOpeningRaw(PPCContext& context,uint8_t* b,uint32_t p,uint32_t booker){
 constexpr uint32_t raw=0;
 const auto week=(Read(b,p+23696)/7)%4;
 auto call=context;
 call.r3.u64=booker;
 sub_825C7300(call,b);
 call=context;
 call.r3.u64=booker;
 sub_825C80B0(call,b);
 const auto count=TargetCount(b,raw);
 const auto native=p+kOffset[raw]+week*kOriginal[raw]*kRecord;
 const auto side=g_cards+week*kCard;
 const bool expanded=count>kOriginal[raw];
 const auto destination=expanded?side:native;
 uint32_t valid=0;
 for(uint32_t i=0;i<count;++i){
   if(Read(b,UniverseBookerRecord(booker,i)+8)!=1)continue;
   const auto record=destination+i*kRecord;
   call=context;
   call.r3.u64=record;
   call.r4.u64=119;
   sub_825B66C0(call,b);
   call=context;
   call.r3.u64=booker;
   call.r4.u64=record;
   call.r5.u64=i;
   sub_825C6DC8(call,b);
   if(b[record+3])++valid;
 }
 if(expanded){
   for(uint32_t i=0;i<kOriginal[raw];++i)
     std::memcpy(b+native+i*kRecord,b+side+SideIndex(i,kOriginal[raw],count)*kRecord,kRecord);
   std::memcpy(g_snapshot.data()+week*kCard,b+native,kOriginal[raw]*kRecord);
   g_initialized[week]=true;
 }
 UNIVERSE_LOG_INFO("Universe reset: opening RAW day {} has {} / {} matches",Read(b,p+23696),valid,count);
 return valid;
}
bool UniverseRemoveWeeklyShow(PPCContext& context,uint8_t* b,uint32_t show,std::string& error){
 std::lock_guard lock(g_mutex);
 const auto index=CalendarShowIndex(show);
 const auto p=Universe(b);
 if(index<0 || !p || !g_loaded){error="Select an existing weekly show.";return false;}
 auto plan=UniverseRosterDraft(CalendarConfigAt(g_calendar_history,Read(b,p+23696)).days);
 const auto old=plan;
 const bool major=plan.shows[index].kind==RosterShowKind::Major;
 if(plan.shows[index].kind==RosterShowKind::Off){error="This show has already been removed.";return false;}
 uint32_t majors=0;for(const auto& brand:plan.shows)majors+=brand.kind==RosterShowKind::Major;
 if(major && majors<=2){error="Keep at least two major shows. Create a third major brand before removing this one.";return false;}
 const auto people=UniverseRosterPeople(context,b);
 for(const auto& person:people)if(RosterHome(old,person)==uint32_t(index))plan.moves[person.key]=kRosterNone;
 const uint32_t replacement=major && index<2?2u:3u;
 auto history=g_calendar_history;
 auto config=CalendarConfigAt(history,(Read(b,p+23696)/7+1)*7);
 ShowAppearance migrated;
 if(replacement<3){
   migrated=GetUniverseAppearance(4,0);
   if(migrated.name.empty())migrated.name=UniverseEventDisplayName(4,0,migrated);
   if(migrated.logo<0 && migrated.logo_mod.empty())migrated.logo=2;
   if(migrated.arena<0 && migrated.arena_mod.empty())migrated.arena=50;
   plan.shows[index]=old.shows[2];
   plan.shows[2]={};
   for(const auto& person:people)if(RosterHome(old,person)==2)plan.moves[person.key]=index;
   std::swap(config.days[index],config.days[2]);
   std::swap(config.matches[index],config.matches[2]);
 }else plan.shows[index]={};
 for(uint32_t slot=0;slot<3;++slot)if(plan.shows[slot].kind!=RosterShowKind::Off)plan.shows[slot].day=config.days[slot];
 uint32_t remaining=0;for(uint32_t i=0;i<3;++i)if(plan.shows[i].kind==RosterShowKind::Major)remaining|=1u<<i;
 for(auto& brand:plan.shows)if(brand.kind==RosterShowKind::Minor){
   brand.sources&=remaining;if(!brand.sources)brand.sources=remaining;
 }
 if(!UniverseRosterReconcileChampions(context,b,plan,error))return false;
 error=ValidateUniverseRoster(plan,people);if(!error.empty())return false;
 config.from_day=(Read(b,p+23696)/7+1)*7;
 history.erase(std::remove_if(history.begin(),history.end(),[&](const auto& c){return c.from_day>=config.from_day;}),history.end());
 history.push_back(config);
 const auto folder=g_save.parent_path()/".universe";
 const auto backup=g_save.parent_path().parent_path()/"Backups"/"RemoveShow"/std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
 std::error_code ec;std::filesystem::create_directories(backup,ec);
 const std::array<const char*,8> names={"rosters.cfg","titles.cfg","title_contenders.bin","appearance.cfg","calendar.cfg","ppv.cfg","minor_shows.cfg","titles.cfg.bak"};
 std::set<std::string> existed;
 for(auto name:names)if(!ec && std::filesystem::exists(folder/name)){std::filesystem::copy_file(folder/name,backup/name,ec);existed.insert(name);}
 if(ec){error="Could not back up this show's settings.";return false;}
 const auto rollback=[&](){
   for(auto name:names){std::error_code restore;if(existed.contains(name))std::filesystem::copy_file(backup/name,folder/name,std::filesystem::copy_options::overwrite_existing,restore);else std::filesystem::remove(folder/name,restore);}
   InstallUniverseTitles(g_memory,g_save.parent_path());LoadUniverseRosters();LoadUniverseAppearance(g_save.parent_path());InstallUniversePpv(g_memory,g_save.parent_path());
 };
 if(!UniversePpvRemoveBrand(index,replacement,remaining,Read(b,p+23696),error) ||
    !SaveUniverseRosterChecked(context,b,plan,people,false,error,true)){rollback();return false;}
 if(replacement<3 && !SaveUniverseTitles(show,plan.shows[index].titles,error)){rollback();return false;}
 if(!SaveUniverseAppearance(show,0,replacement<3?migrated:ShowAppearance{}) ||
    (replacement<3 && !SaveUniverseAppearance(4,0,{}))){error="Could not update show artwork.";rollback();return false;}
 auto tmp=g_calendar_file;tmp+=".tmp";
 std::ofstream out(tmp);WriteCalendarSettings(out,history,g_calendar_revision+1);out.close();
 if(!out){error="Could not save the calendar.";rollback();return false;}
 std::filesystem::rename(tmp,g_calendar_file,ec);
 if(ec){error="Could not commit the calendar.";rollback();return false;}
 g_calendar_history=std::move(history);++g_calendar_revision;
 RefreshUniverseMenuAfterReset(context,b);
 UniverseTitlesReset();
 UniverseTitleCardsRebook(context,b,7);
 UNIVERSE_LOG_INFO("Universe removed show {} with replacement slot {}, remaining major mask {}",show,replacement,remaining);
 return true;
}
bool UniverseResetMode(PPCContext& context,uint8_t* b,std::string& message){
 std::lock_guard lock(g_mutex);const auto p=Universe(b);
 if(!g_memory || !p || !g_loaded){message="Universe is not ready. Nothing reset.";return false;}
 if(!UniverseDefaultTeamsReady()){message="Default teams are still loading. Nothing reset.";return false;}
 const auto saves=g_save.parent_path(),folder=saves/".universe";
 std::error_code ec;
 const auto marker=UniverseResetMarker(saves);
 if(std::filesystem::exists(marker,ec) || ec){message="A previous Universe reset is pending. Save or restart before resetting again.";return false;}
 const auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
 const auto backup=saves.parent_path()/"Backups"/"UniverseReset"/std::to_string(stamp);
 std::filesystem::create_directories(backup,ec);
 if(!ec)std::filesystem::copy_file(g_save,backup/"SaveData.dat",ec);
 if(!ec && std::filesystem::exists(folder))std::filesystem::copy(folder,backup/"universe",std::filesystem::copy_options::recursive,ec);
 if(ec){message="Backup failed. Universe was not reset: "+ec.message();return false;}
 const auto original_hash=UniverseCachedSaveHash(backup/"SaveData.dat");
 if(!original_hash || !StartUniverseResetRecovery(saves,std::to_string(stamp),ec)){
  message="Could not prepare reset recovery. Nothing reset.";return false;
 }
 const std::vector<std::string> names={"appearance.cfg","calendar.cfg","minor_shows.cfg","ppv.cfg","ppv_cards.bin","rosters.cfg","shows.bin","match_stakes.cfg",
#if !defined(SVR2011_WITHOUT_TOURNAMENTS)
 "tournaments.cfg",
#endif
 "title_contenders.bin","title_holders.cfg","titles.cfg","title_vacancy.cfg","title_rankings.cfg","team_tenure.cfg","tag_brand_tenure.cfg","alliance_tenure.cfg","team_supplements.cfg","mods.bin","rivalries"};
 std::vector<std::pair<std::filesystem::path,std::filesystem::path>> archived;
 std::filesystem::create_directories(backup/"archived",ec);
 for(const auto& name:names)for(const auto& suffix:{"",".bak",".tmp"}){
  const auto source=folder/(name+suffix),dest=backup/"archived"/(name+suffix);
  if(ec)break;if(!std::filesystem::exists(source,ec))continue;
  std::filesystem::rename(source,dest,ec);if(!ec)archived.push_back({source,dest});
 }
 const auto rollback=[&]{
  bool restored=true;
  for(auto it=archived.rbegin();it!=archived.rend();++it){
   std::error_code error;std::filesystem::rename(it->second,it->first,error);
   restored&=!error;
  }
  if(restored){std::error_code error;std::filesystem::remove(marker,error);}
 };
 if(ec){rollback();message="Could not archive Universe settings. Reset cancelled; backup preserved.";return false;}
 constexpr uint32_t booker_size=7112;
 const auto booker=g_memory->SystemHeapAlloc(booker_size);
 if(!booker){
  rollback();message="Could not reserve the opening RAW card. Reset cancelled; backup preserved.";return false;
 }
 std::memset(b+booker,0,booker_size);
 // Native reset touches the Universe block only. Never call the global
 // save initialization routine (which also resets Superstar/profile data).
 auto reset=context;sub_825A6798(reset,b);
 ResetMatchStakes();
 UniverseTournamentsReset(true);
 b[p+20750]=2;b[p+20751]=0; // No Royal Rumble winner survives a new Universe.
 UniverseResetDefaultTeams(b);
 UniverseRestoreDefaultRelationships(context,b);
 for(uint32_t title=0;title<14;++title){auto restore=context;restore.r3.u64=title;sub_828BD6C8(restore,b);}
 g_calendar_history={UniverseCalendarConfig{}};g_calendar_revision=1;g_calendar_config_ok=true;g_title_replay=g_roster_replay=false;
 LoadUniverseAppearance(saves);InstallUniverseTitles(g_memory,saves);LoadUniverseRosters();
 InstallUniversePpv(g_memory,saves);
 UniversePpvResetCalendar();
 UniverseStoriesReset();
 RefreshUniverseMenuAfterReset(context,b);
 // Persist explicit defaults so native reset/unification state cannot restore
 // the combined championship as either brand's tag division.
 std::string title_error;
 if(!SaveUniverseTitleDefaults(title_error))
  REXLOG_ERROR("Universe reset title defaults: {}",title_error);
 for(uint32_t slot=0;slot<2;++slot){auto clear=context;clear.r3.u64=12;clear.r4.u64=512;clear.r5.u64=slot;sub_828BD5B8(clear,b);}
 // Choose a complete existing team from each belt's assigned brand.
 std::mt19937 champion_rng(std::random_device{}());
 for(uint32_t title:{2u,3u}){
   for(uint32_t slot=0;slot<2;++slot){
     auto clear=context;clear.r3.u64=title;clear.r4.u64=512;clear.r5.u64=slot;sub_828BD5B8(clear,b);
   }
   auto teams=UniverseRosterTagPairs(context,b,title,UniverseRosterPeople(context,b));
   if(teams.empty()){REXLOG_WARN("Universe reset: no eligible team for title {}",title);continue;}
   std::uniform_int_distribution<size_t> pick(0,teams.size()-1);
   const auto team=teams[pick(champion_rng)];
   for(uint32_t slot=0;slot<2;++slot){auto assign=context;assign.r3.u64=title;assign.r4.u64=team[slot];assign.r5.u64=slot;sub_828BD5B8(assign,b);}
   UNIVERSE_LOG_INFO("Universe reset: tag title {} assigned to {} and {}",title,team[0],team[1]);
 }
 g_expanded.fill(0);g_initialized.fill(false);g_snapshot.fill(0);if(g_cards)std::memset(b+g_cards,0,kSlots*kCard);g_calendar_snapshot={};weekly_booking_results={};
 const auto opening_matches=BookOpeningRaw(context,b,p,booker);
 for(uint32_t slot=0;slot<2;++slot){auto clear=context;clear.r3.u64=12;clear.r4.u64=512;clear.r5.u64=slot;sub_828BD5B8(clear,b);}
 UNIVERSE_LOG_INFO("Universe reset: independent unified tag title cleared (both holders)");
 g_memory->SystemHeapFree(booker);
 reset_before_save=original_hash;
 message="Universe reset to Year 1. Use Save Data Manager before quitting to keep this reset. A backup was created in Backups/UniverseReset.";
 if(!opening_matches)message+=" The opening RAW card could not be generated.";
 else if(opening_matches<TargetCount(b,0))message+=" Some opening RAW matches could not be generated.";
 UNIVERSE_LOG_INFO("Universe reset: native day {} year field {}, backup {}",Read(b,p+23696),Read(b,p+23700),backup.string());return true;
}
void UniverseShowsTick(uint8_t* b) {
  UniverseTitlesTick(b);
  std::lock_guard lock(g_mutex);
  // Publish value-only data on the game thread. UI never follows guest pointers.
  if(g_loaded && g_memory) {
    const auto root=Read(b,0x82E407B4);
    const uint64_t last=uint64_t(root)+0x364B4+23700;
    auto heap=g_memory->LookupHeap(root);
    rex::memory::HeapAllocationInfo info{};
    if(root && last<=0xffffffffull && heap && heap->QueryRegionInfo(root,&info) &&
       (info.state & rex::memory::kMemoryAllocationCommit) && (info.protect & rex::memory::kMemoryProtectRead) &&
       last<=uint64_t(info.base_address)+info.region_size) {
      const auto p=root+0x364B4;
      UniverseCalendarSnapshot snapshot;
      snapshot.current_day=Read(b,p+23696);
      if(Enabled())snapshot.history=g_calendar_history;
      snapshot.revision=g_calendar_revision;
      snapshot.editing=Enabled() && g_calendar_config_ok;
      snapshot.ppvs=UniversePpvSettings();
      for(uint32_t i=0;i<7;++i) snapshot.weekdays[i]=Read(b,0x82032288+i*4);
      for(uint32_t i=0;i<12;++i) snapshot.ppv_slots[i]=b[p+i];
      for(uint32_t s=0;s<3;++s)for(uint32_t w=0;w<4;++w)
        snapshot.card_counts[s*4+w]=Enabled()?StoredCount(s*4+w):kOriginal[s];
      snapshot.weekly_mask=UniverseWeeklyShowMask();
      snapshot.ready=snapshot.current_day<100000;
      g_calendar_snapshot=snapshot;
    } else g_calendar_snapshot={};
  }
  ProcessCalendarCommand();
  if(g_calendar_snapshot.ready)UniversePpvTick(b,g_calendar_history);
  g_calendar_snapshot.ppvs=UniversePpvSettings();
  g_calendar_snapshot.ppv_ready_days=UniversePpvReadyDays();
  if(!Enabled() || !g_loaded) return;
  SyncAll(b);
  {
   const auto p=Universe(b),day=g_calendar_snapshot.current_day;
   auto id=CalendarResolveShow(g_calendar_history,day,day%28==27?5u:0u);
   if(PpvAt(g_calendar_snapshot.ppvs,day))id=5;
   uint32_t card=0,count=0;const int s=Show(id);
   if(s>=0){const auto slot=s*4+(day/7)%4;count=StoredCount(slot);card=g_expanded[slot]?g_cards+slot*kCard:p+kOffset[s]+((day/7)%4)*kOriginal[s]*kRecord;}
   else if(id==5)UniversePpvCurrentCard(b,card,count);
   UniverseStoriesTick(b,g_calendar_snapshot,card,count);
  }
  std::error_code ec; auto t=std::filesystem::last_write_time(g_save,ec);
  if(ec || t==g_seen) return;
  UniverseRosterSaveUpdated();
  if(const auto data=Universe(b))UniverseTournamentsAfterSave(Read(b,data+23696));
  // Save only after the original save was written, like universe_mods.cpp.
  std::filesystem::create_directories(g_file.parent_path(),ec);
  auto tmp=g_file; tmp+=".tmp";
  std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
  out.write("SVRSHOW2",8);
  out.write(reinterpret_cast<const char*>(g_expanded.data()),g_expanded.size());
  out.write(reinterpret_cast<const char*>(g_snapshot.data()),g_snapshot.size());
  out.write(reinterpret_cast<const char*>(b+g_cards),kSlots*kCard);
  out.close(); if(!out) return;
  std::filesystem::rename(tmp,g_file,ec);
  if(ec) { REXLOG_WARN("Universe shows: side-save rename failed: {}",ec.message()); return; }
  g_seen=t;
  if(const auto saved_universe=Universe(b))SaveBookedStakes(Read(b,saved_universe+23696));
  if(reset_before_save){
   const auto saved=UniverseCachedSaveHash(g_save);
   if(saved && saved!=reset_before_save){
    std::filesystem::remove(UniverseResetMarker(g_save.parent_path()),ec);
    if(!ec)reset_before_save=0;
   }
  }
  UNIVERSE_LOG_INFO("Universe shows: expanded cards saved");
}
std::string UniverseWeeklyBookingNotice(uint32_t day,uint32_t show){
  std::lock_guard lock(g_mutex);
  const int index=Show(show);
  if(index<0)return {};
  const auto& result=weekly_booking_results[index];
  if(result.day!=day || result.valid>=result.target)return {};
  const std::string valid=std::to_string(result.valid),target=std::to_string(result.target);
  return UniverseSpanish()?valid+" DE "+target+" COMBATES GENERADOS":valid+" OF "+target+" MATCHES BOOKED";
}
UniverseCalendarSnapshot UniverseCalendarReadSnapshot() {
  std::lock_guard lock(g_mutex);
  return g_calendar_snapshot;
}
bool UniverseCalendarSubmit(uint32_t revision,uint32_t day,uint32_t show,uint32_t weekday,uint32_t matches,int replacing_minor_day) {
  std::lock_guard lock(g_mutex);
  if(g_calendar_command.active)return false;
  g_calendar_reply={};g_calendar_reply.serial=revision+1;
  UniverseCalendarConfig proposal;std::string error;
  if(revision!=g_calendar_revision || day!=g_calendar_snapshot.current_day)error="Universe changed. Reopen the editor.";
  else CalendarPrepareChange(g_calendar_snapshot,show,weekday,matches,proposal,error,replacing_minor_day);
  if(!error.empty()){g_calendar_reply.message=error;return false;}
  g_calendar_command={true,revision,day,show,weekday,matches,replacing_minor_day};
  g_calendar_reply.pending=true;
  return true;
}
UniverseCalendarReply UniverseCalendarGetReply() {
  std::lock_guard lock(g_mutex);return g_calendar_reply;
}
void UniverseShowsBeforeSave(uint8_t* b) {
  std::lock_guard lock(g_mutex);
  if(Enabled() && g_loaded){
   SyncAll(b);
   UniverseTitlesStageRankingSave();
  }
  UniversePpvBeforeSave(b);
}
} // namespace svr2011

namespace svr2011 {
uint32_t UniverseShowString(uint32_t id,uint32_t caller) {
  // This call builds the native ticker's show announcement, including on the
  // VS page. Do not replace generic labels, or the event's gameplay identity.
  if(caller==0x82443510 && id>=27100 && id<=27114 && g_ticker_labels){
    const auto snapshot=UniverseCalendarReadSnapshot();
    if(snapshot.ready && snapshot.editing){
      const uint32_t show=id==27100?1:id==27101?2:id==27102?4:5;
      const auto appearance=GetUniverseAppearance(show,snapshot.current_day);
      auto text=appearance.name;
      if(!appearance.logo_mod.empty()){
        for(const auto& choice:UniverseArenaChoices())if(choice.mod==appearance.logo_mod){
          if(text.empty())text=choice.name;
          break;
        }
      }else if(appearance.logo>=0 && appearance.logo<15){
        // Month order differs from the ticker glyphs' order.
        constexpr uint32_t glyphs[]={0xE145,0xE146,0xE147,0xE151,0xE152,0xE153,
          0xE148,0xE149,0xE14A,0xE14B,0xE14C,0xE14D,0xE14E,0xE14F,0xE150};
        const auto code=glyphs[appearance.logo];
        text={char(0xE0|(code>>12)),char(0x80|((code>>6)&63)),char(0x80|(code&63))};
      }else if(text.empty() && appearance.logo==15)text="ECW";
      else if(text.empty() && appearance.logo==16)text="SUPERSTARS";
      if(!text.empty()){
        text="\xEE\x85\x87 TONIGHT";
        std::lock_guard lock(g_mutex);
        const auto address=g_ticker_labels+(id-27100)*256;
        std::memcpy(g_memory->virtual_membase()+address,text.c_str(),text.size()+1);
        return address;
      }
    }
  }
  // 0x6A81 is the schedule's show name, not the generic wrestler-category labels.
  return Nxt() && g_cards && id==0x6A81 ? g_cards+kSlots*kCard : 0;
}
static std::atomic<uint64_t> universe_arena_comparison{0};
uint32_t UniverseShowArenaForComparison(uint32_t arena,uint32_t caller) {
  const auto comparison=universe_arena_comparison.load();
  if(caller==0x825AAB38 && comparison && (comparison>>32)==uint64_t(arena)+1)return uint32_t(comparison);
  // Universe's "still the show's arena" test hard-codes Superstars=17.
  return Nxt() && caller==0x825AAB38 && arena==50 ? 17 : arena;
}
void UniverseShowDecoded(uint8_t* data,uint32_t size) {
  // Read the ticker font from the player's locally decoded PACH.
  constexpr uint32_t atlas_size=262272;
  constexpr uint64_t stock_ticker_hash=0x94c41b644e8b4929ull;
  if(size<48 || std::memcmp(data,"PACH",4))return;
  const auto le=[&](uint32_t p) {
    return uint32_t(data[p]) | uint32_t(data[p+1])<<8 |
           uint32_t(data[p+2])<<16 | uint32_t(data[p+3])<<24;
  };
  const uint32_t children=le(4);
  if(children>32 || 8ull+children*12ull>size)return;
  for(uint32_t i=0;i<children;++i){
    const uint64_t offset=8ull+children*12ull+le(8+i*12+4);
    if(le(8+i*12+8)!=atlas_size || offset+atlas_size>size ||
       std::memcmp(data+offset,"DDS ",4))continue;
    uint64_t hash=14695981039346656037ull;
    for(uint32_t j=0;j<atlas_size;++j)hash=(hash^data[offset+j])*1099511628211ull;
    if(hash==stock_ticker_hash){UniverseRememberTickerAtlas({data+offset,atlas_size});return;}
  }
}

}
REX_EXTERN(sub_825B7788);
REX_EXTERN(__imp__sub_82734BC8);
REX_HOOK_RAW(sub_82734BC8) {
  // The Universe show initializer only. Exhibition's arena selection stays independent.
  if(ctx.lr==0x825A6948){
    using namespace svr2011;
    const auto state=UniverseCalendarReadSnapshot();
    const auto native_arena=ctx.r4.u32;
    universe_arena_comparison=0;
    if(Nxt() && ctx.r4.u32==17)ctx.r4.u64=50;
    if(state.ready && state.editing){
      const auto data=Universe(base);
      const auto day=data?Read(base,data+23696):state.current_day;
      auto current=ctx;current.r3.u64=day;sub_825B7788(current,base);
      const auto show=current.r3.u32;
      ctx.r4.u64=ApplyUniverseArena(GetUniverseAppearance(show,day),ctx.r4.u32);
      if(ctx.r4.u32!=native_arena)universe_arena_comparison=((uint64_t(ctx.r4.u32)+1)<<32)|native_arena;
    }
  }
  __imp__sub_82734BC8(ctx,base);
}

REX_EXTERN(__imp__sub_82CFD0D8);
REX_HOOK_RAW(sub_82CFD0D8) {
  const int show=svr2011::Booker(base,ctx.r3.u32);
  __imp__sub_82CFD0D8(ctx,base);
  if(svr2011::Enabled() && (show==0 || show==1)) ctx.r3.u64=svr2011::TargetCount(base,show);
}
REX_EXTERN(__imp__sub_82CFD398);
REX_HOOK_RAW(sub_82CFD398) {
  const int show=svr2011::Booker(base,ctx.r3.u32);
  __imp__sub_82CFD398(ctx,base);
  if(svr2011::Enabled() && show==2) ctx.r3.u64=svr2011::TargetCount(base,show);
}
REX_EXTERN(__imp__sub_825ABAD0);
REX_HOOK_RAW(sub_825ABAD0) {
  const auto descriptor=ctx.r3.u32, id=ctx.r4.u32, week=ctx.r5.u32;
  if(svr2011::manual_result.active && id==svr2011::manual_result.show && week==svr2011::manual_result.week){std::memcpy(base+descriptor,svr2011::manual_result.descriptor.data(),16);ctx.r3.u64=descriptor;return;}
  if(svr2011::g_roster_replay){
    uint32_t count=0;std::string error;
    if(svr2011::UniverseTitleCardsCheck(base,4,count,error)){
      svr2011::UniverseTitleCardsRebook(ctx,base,4);svr2011::g_roster_replay=false;
    }
  }
  if(svr2011::g_title_replay){
    const auto brands=svr2011::UniverseTitleRefreshMask();
    if(!brands)svr2011::g_title_replay=false;
    else {uint32_t count=0;std::string error;
      if(svr2011::UniverseTitleCardsCheck(base,brands,count,error))svr2011::UniverseTitleCardsRebook(ctx,base,brands);
    }
  }
  // The native constructor leaves +4 untouched for a day with no show.
  // Its caller uses a stack descriptor, so that became an arbitrary positive
  // match count with a null card pointer after resetting/removing custom shows.
  svr2011::Write(base,descriptor+4,0);
  __imp__sub_825ABAD0(ctx,base);
  svr2011::UniversePpvDescriptor(base,descriptor,id,week);
  if(id==5)svr2011::UniversePpvRepairTitleCard(ctx,base,svr2011::Read(base,descriptor+8),svr2011::Read(base,descriptor+4));
  std::lock_guard lock(svr2011::g_mutex);
  const int s=svr2011::Show(id); const auto p=svr2011::Universe(base);
  if(!svr2011::Enabled() || !p || s<0 || week>=4) return;
  if(svr2011::Read(base,descriptor+4)!=svr2011::kOriginal[s] ||
     svr2011::Read(base,descriptor+8)!=p+svr2011::kOffset[s]+week*svr2011::kOriginal[s]*88) {
    REXLOG_ERROR("Universe shows: unexpected original card layout; extension disabled");
    rex::cvar::SetFlagByName("universe_five_matches","false");
    return;
  }
  const auto slot=s*4+week;
  if(!svr2011::g_expanded[slot]) return;
  svr2011::Sync(base,p,s,week);
  if(!svr2011::g_expanded[slot]) return;
  svr2011::Write(base,descriptor+4,svr2011::StoredCount(slot));
  svr2011::Write(base,descriptor+8,svr2011::g_cards+slot*svr2011::kCard);
}
REX_EXTERN(__imp__sub_825C80B0);
REX_HOOK_RAW(sub_825C80B0) {
  std::lock_guard lock(svr2011::g_mutex);
  const auto object=ctx.r3.u32; const int s=svr2011::Booker(base,object);
  const auto previous_target=svr2011::generation_target;
  const auto p=svr2011::Universe(base);
  const auto saved=svr2011::CapturePlayedCard(base,object,s);
  if(saved.valid() && s>=0)svr2011::generation_target=saved.count;
  const auto day=p?svr2011::Read(base,p+23696):100000;
  std::erase_if(svr2011::protected_bookers,[&](const auto& entry){return entry.second.day!=day;});
  std::erase_if(svr2011::completed_cards,[&](const auto& entry){return entry.second.day>day||entry.second.day+84<day;});
  svr2011::protected_bookers.erase(object);
  if(saved.valid())svr2011::protected_bookers[object]=saved;
  svr2011::UniversePpvBookingBegin(ctx,base,object,saved.valid());
  const bool previous_booking=svr2011::g_nxt_booking;
  const auto previous_major=svr2011::g_major_booking;
  const bool third_major=svr2011::UniverseThirdBrandVisible();
  svr2011::g_major_booking=third_major?s:-1;
  const bool rotation=(!third_major && s==2 || svr2011::UniversePpvWantsRotation()) && p && rex::cvar::Query<bool>("universe_nxt_rotation");
  svr2011::g_nxt_booking=rotation;
  if(rotation) {
    svr2011::SyncAll(base);
    svr2011::g_nxt_policy={};
    for(uint32_t show=0;show<2;++show) for(uint32_t week=0;week<4;++week) {
      const auto slot=show*4+week;
      if(svr2011::Enabled() && svr2011::g_expanded[slot])
        svr2011::g_nxt_policy.ObserveCard(base+svr2011::g_cards+slot*svr2011::kCard,svr2011::StoredCount(slot));
      else svr2011::g_nxt_policy.ObserveCard(base+p+svr2011::kOffset[show]+week*4*88,4);
    }
    UNIVERSE_LOG_INFO("Universe NXT: selecting by appearances on four stored RAW/SD cards; native eligibility retained");
  }
  if(svr2011::Enabled() && s>=0 && p && !saved.valid()) {
    const auto roster=svr2011::UniverseRosterDraft({});uint32_t men=0,women=0;std::set<uint32_t> seen;
    for(const auto& person:svr2011::UniverseRosterPeople(ctx,base)){const auto home=svr2011::RosterHome(roster,person);
     if(home<3 && (roster.shows[s].kind==svr2011::RosterShowKind::Minor?(roster.shows[s].sources&(1u<<home))!=0:home==uint32_t(s)) && seen.insert(person.id).second)(person.woman?women:men)++;
    }
    const auto configured=svr2011::TargetCount(base,s),capacity=svr2011::UniverseSinglesCapacity(men,women);
    if(capacity<configured && capacity>=svr2011::kOriginal[s]){
     svr2011::generation_target=capacity;
     REXLOG_WARN("Universe capacity: weekly show {} reduced from {} to {} after roster changes",s,configured,capacity);
    }
    const auto day=svr2011::Read(base,p+23696), week=(day/7)%4;
    svr2011::Sync(base,p,s,week);
    const auto target=svr2011::TargetCount(base,s);const auto slot=s*4+week,prior=svr2011::StoredCount(slot);
    if(target!=prior)std::memmove(base+svr2011::g_cards+slot*svr2011::kCard+(target-1)*88,base+svr2011::g_cards+slot*svr2011::kCard+(prior-1)*88,88);
    svr2011::g_expanded[slot]=target>svr2011::kOriginal[s]?uint8_t(target):0;
  }
  if(s>=0)svr2011::UniverseTitleBookingShow(s==0?1:s==1?2:0);
  if(s>=0 && p && !saved.valid()){
    const auto show=s==0?1u:s==1?2u:4u;
    if(svr2011::Enabled() && day<100000 && svr2011::CalendarResolveShow(svr2011::g_calendar_history,day,0)==show)
      svr2011::UniverseRankStartRivalries(ctx,base,day,uint32_t(s));
    svr2011::UniverseStoryPrepare(ctx,base,day,show,3,svr2011::TargetCount(base,s),rotation?&svr2011::g_nxt_policy:nullptr);
  }
  svr2011::UniverseRoadSeed(true);
  if(svr2011::UniverseWideCardsEnabled(base))svr2011::UniverseWideBooker(ctx,base);else __imp__sub_825C80B0(ctx,base);
  svr2011::UniverseRoadSeed(false);
  svr2011::UniverseTitleBookingShow(0);
  if(!saved.valid() && svr2011::Enabled())svr2011::UniverseRoadFinish(ctx,base,object);
  if(!saved.valid())svr2011::UniverseStoryValidateBooking(ctx,base,object);
  svr2011::UniversePpvBookingEnd(ctx,base,object);
  svr2011::UniverseStoryBookingEnd();
  if(saved.valid()){
    svr2011::RestorePlayedCard(base,saved);
    UNIVERSE_LOG_INFO("Universe card preserved: day {} show {} matches {} after repeated booker at {:08X}",saved.day,saved.show,saved.count,object);
  }
  svr2011::g_nxt_booking=previous_booking;svr2011::g_major_booking=previous_major;
  if(svr2011::Enabled() && s>=0) {
    uint32_t valid=0;
    const auto target=svr2011::TargetCount(base,s);
    for(uint32_t i=0;i<target;++i) valid += svr2011::Read(base,svr2011::UniverseBookerRecord(object,i)+8)==1;
    if(!saved.valid() && day<100000 && (svr2011::UniverseMajorBrandMask()&(1u<<s)))
      svr2011::weekly_booking_results[s]={day,valid,target};
    UNIVERSE_LOG_INFO("Universe shows: weekly booker {} produced {} / {} valid matches",s,valid,target);
  }
  svr2011::generation_target=previous_target;
}

REX_EXTERN(__imp__sub_825C9E48);
REX_HOOK_RAW(sub_825C9E48) {
  // Third MAJOR brand: its weekly show and PPVs it takes part in pick only
  // from their real rosters (third members + the RAW/SD shows hosting).
  const auto ppv_hosts=svr2011::UniversePpvBookingHosts();
  if(svr2011::UniverseThirdBrandVisible() && (svr2011::g_major_booking==2 || (ppv_hosts&4))){
    const uint32_t hosts=ppv_hosts?ppv_hosts:4u;
    const auto pool=ctx.r3.u32;
    std::array<uint32_t,svr2011::NxtBookingPolicy::kIds> original{};
    for(uint32_t id=0;id<original.size();++id){
      original[id]=svr2011::Read(base,pool+id*4);
      const auto home=svr2011::UniverseRosterSavedHome(id,512);
      const bool allowed=home==2?(hosts&4)!=0:home<2?(hosts&(1u<<home))!=0:(hosts&3)!=0;
      if(!allowed)svr2011::Write(base,pool+id*4,0);
    }
    __imp__sub_825C9E48(ctx,base);
    for(uint32_t id=0;id<original.size();++id)svr2011::Write(base,pool+id*4,original[id]);
    return;
  }
  if(svr2011::g_major_booking>=0 && svr2011::g_major_booking<2){
    const auto pool=ctx.r3.u32;
    std::array<uint32_t,svr2011::NxtBookingPolicy::kIds> original{};
    for(uint32_t id=0;id<original.size();++id){
      original[id]=svr2011::Read(base,pool+id*4);
      const auto brand=svr2011::UniverseRosterSavedHome(id,512);
      if(brand<4 && brand!=uint32_t(svr2011::g_major_booking))svr2011::Write(base,pool+id*4,0);
    }
    __imp__sub_825C9E48(ctx,base);
    for(uint32_t id=0;id<original.size();++id)svr2011::Write(base,pool+id*4,original[id]);
    return;
  }
  if(!svr2011::g_nxt_booking) { __imp__sub_825C9E48(ctx,base); return; }
  if(svr2011::UniverseThirdBrandVisible()){
    // Third MAJOR show: random picks come only from its saved members (the
    // shared RAW/SD NXT pool brought other brands' Superstars onto its cards).
    const auto pool=ctx.r3.u32;
    std::array<uint32_t,svr2011::NxtBookingPolicy::kIds> original{};uint32_t members=0;
    for(uint32_t id=0;id<original.size();++id){
      original[id]=svr2011::Read(base,pool+id*4);
      if(svr2011::UniverseRosterSavedHome(id,512)!=2)svr2011::Write(base,pool+id*4,0);else members+=original[id]!=0;
    }
    __imp__sub_825C9E48(ctx,base);
    for(uint32_t id=0;id<original.size();++id)svr2011::Write(base,pool+id*4,original[id]);
    UNIVERSE_LOG_INFO("Universe third show: random pick {} from {} eligible members",ctx.r3.u32,members);
    return;
  }
  // Keep the native predicate (brand, gender, teams, availability, rivalry rules).
  // Only mask its existing pool temporarily, then restore every entry before returning.
  const auto input=ctx;
  const uint32_t pool=ctx.r3.u32;
  constexpr auto count=svr2011::NxtBookingPolicy::kIds;
  std::array<uint32_t,count> original{};
  for(uint32_t id=0;id<count;++id) original[id]=svr2011::Read(base,pool+id*4);
  uint32_t picked=512;
  for(uint32_t repeats=0;repeats<2 && picked==512;++repeats) {
    // Eight shows in the observation window; each wrestler counted once per show.
    for(uint32_t ceiling=0;ceiling<=8 && picked==512;++ceiling) {
      bool any=false;
      for(uint32_t id=0;id<count;++id) {
        const auto value=svr2011::g_nxt_policy.Allows(id,ceiling,repeats!=0) ? original[id] : 0;
        svr2011::Write(base,pool+id*4,value); any |= value!=0;
      }
      if(any) { ctx=input; __imp__sub_825C9E48(ctx,base); picked=ctx.r3.u32; }
    }
  }
  for(uint32_t id=0;id<count;++id) svr2011::Write(base,pool+id*4,original[id]);
  if(picked<count) {
    auto& policy=svr2011::g_nxt_policy;
    UNIVERSE_LOG_INFO("Universe NXT: picked id {} (RAW/SD appearances {}, repeated {})",picked,policy.appearances[picked],policy.selected[picked]);
    policy.selected[picked]=true;
  }
  ctx.r3.u64=picked;
}
REX_EXTERN(__imp__sub_825C7848);
REX_HOOK_RAW(sub_825C7848) {
  const auto object=ctx.r3.u32,entry=ctx.r4.u32, index=ctx.r5.u32;
  const int s=svr2011::Booker(base,ctx.r3.u32);
  if(!svr2011::Enabled() || s<0 || index>=svr2011::kUniverseWeeklyMax) { __imp__sub_825C7848(ctx,base); return; }
  const auto original=svr2011::kOriginal[s];
  // Preserve the original main event as the last match; extra slots use opening templates.
  ctx.r5.u64=svr2011::CalendarTemplateIndex(index,original,svr2011::TargetCount(base,s));
  __imp__sub_825C7848(ctx,base);
  if(svr2011::Read(base,entry)) svr2011::Write(base,entry+8,index);
  svr2011::UniverseStoryDescriptor(ctx,base,object,entry,index);
}

REX_EXTERN(__imp__sub_825B7788);
REX_HOOK_RAW(sub_825B7788) {
  const auto day=ctx.r3.u32;
  __imp__sub_825B7788(ctx,base);
  const auto native_show=ctx.r3.u32;
  // Keep the original PPV Sunday branch; only resolve the three weekly series.
  if(day>=100000 || !svr2011::Enabled())return;
  std::lock_guard lock(svr2011::g_mutex);
  ctx.r3.u64=svr2011::CalendarResolveShow(svr2011::g_calendar_history,day,ctx.r3.u32);
  const auto weekly=svr2011::CalendarShowIndex(ctx.r3.u32);
  if(weekly>=0 && !(svr2011::UniverseWeeklyShowMask()&(1u<<weekly)))ctx.r3.u64=0;
  ctx.r3.u64=svr2011::UniversePpvResolveShow(day,ctx.r3.u32);
  static std::set<uint32_t> reported;
  if(native_show!=ctx.r3.u32 && reported.size()<128 && reported.insert(day).second)
    UNIVERSE_LOG_INFO("Universe calendar: native date resolver day {}: {} -> {}",day,native_show,ctx.r3.u32);
}

REX_EXTERN(__imp__sub_825ABCB0);
REX_HOOK_RAW(sub_825ABCB0) {
  auto context=ctx;
  const auto entries=ctx.r4.u32;
  if(svr2011::UniverseWideCardsEnabled(base))svr2011::UniverseWideMerge(ctx,base);else __imp__sub_825ABCB0(ctx,base);
  // The original merged list has eight entries, including surprise matches.
  if(!svr2011::Enabled())return;
  ctx.r3.u64=std::min(ctx.r3.u32,svr2011::kUniversePpvMax);
  if(!entries)return;
  for(uint32_t i=0;i<ctx.r3.u32;++i)
    svr2011::UniverseTitleSanitizePendingMatch(context,base,svr2011::Read(base,entries+i*12));
}
REX_EXTERN(__imp__sub_825AC908);
REX_EXTERN(sub_825B7828);
REX_EXTERN(sub_825ABCB0);
REX_HOOK_RAW(sub_825AC908) {
  if(!svr2011::Enabled()){__imp__sub_825AC908(ctx,base);return;}
  // Count the same merged list used by the record accessor (825AC5D0),
  // including only surprise slots that the native merger can insert.
  // All scratch space is owned by this call, above its callees' stack frames.
  auto query=ctx;const auto universe=svr2011::Read(base,ctx.r3.u32+4);
  if(!universe){ctx.r3.u64=0;return;}
  const auto day=svr2011::Read(base,universe+23696);
  const auto frame=ctx.r1.u32-224;query.r1.u64=frame;
  const auto descriptor=frame+16,entries=frame+48;
  std::memset(base+descriptor,0,16);std::memset(base+entries,0,144);
  query.r3.u64=day;sub_825B7788(query,base);const auto show=query.r3.u32;
  query.r3.u64=day;sub_825B7828(query,base);const auto week=query.r3.u32;
  query.r3.u64=descriptor;query.r4.u64=show;query.r5.u64=week;sub_825ABAD0(query,base);
  query.r3.u64=descriptor;query.r4.u64=entries;sub_825ABCB0(query,base);
  ctx.r3.u64=std::min(query.r3.u32,svr2011::kUniversePpvMax);
}

REX_EXTERN(__imp__sub_825ADFB8);
REX_EXTERN(sub_825AC5D0);
REX_HOOK_RAW(sub_825ADFB8){
 auto query=ctx;
 sub_825AC5D0(query,base);
 if(!query.r3.u32){ctx.r3.u64=0;return;}
 __imp__sub_825ADFB8(ctx,base);
}

REX_EXTERN(sub_825ABE98);
REX_EXTERN(sub_825B7788);
REX_EXTERN(sub_825ABCB0);
REX_EXTERN(__imp__sub_825ABE98);
REX_HOOK_RAW(sub_825ABE98){
 const auto& lease=svr2011::manual_result;
 if(lease.active && ctx.r4.u32==lease.slot && svr2011::Read(base,ctx.r3.u32)==lease.show && svr2011::Read(base,ctx.r3.u32+8)==svr2011::Read(lease.descriptor.data(),8)){ctx.r3.u64=lease.record;return;}
 if(svr2011::UniverseWideCardsEnabled(base))svr2011::UniverseWideAccess(ctx,base);else __imp__sub_825ABE98(ctx,base);
}
namespace svr2011 {
ManualResultLease CaptureManualResult(PPCContext& context,uint8_t* b,uint32_t slot){
 ManualResultLease lease;const auto p=Universe(b);if(!Enabled()||!p||slot>=kUniversePpvMax)return lease;
 lease.day=Read(b,p+23696);if(lease.day>=100000)return lease;
 auto query=context;const auto frame=context.r1.u32-256;query.r1.u64=frame;const auto descriptor=frame+16,entries=frame+48;
 std::memset(b+descriptor,0,16);std::memset(b+entries,0,144);
 query.r3.u64=lease.day;sub_825B7788(query,b);lease.show=query.r3.u32;
 query.r3.u64=lease.day;sub_825B7828(query,b);lease.week=query.r3.u32;
 query.r3.u64=descriptor;query.r4.u64=lease.show;query.r5.u64=lease.week;sub_825ABAD0(query,b);
 query.r3.u64=descriptor;query.r4.u64=slot;sub_825ABE98(query,b);lease.record=query.r3.u32;
 if(!lease.record||!b[lease.record+3])return lease;
 std::memcpy(lease.descriptor.data(),b+descriptor,16);lease.slot=slot;lease.active=true;return lease;
}
namespace {
struct CardMenuRefresh {uint32_t day,show,week,slot;};
std::optional<CardMenuRefresh> pending_stakes_card_refresh; // Protected by g_mutex.
}
std::string UniverseTournamentCardLabel(uint32_t day,uint32_t show,const uint8_t* record){
 if(!record || record[2]!=2 || (record[4]&1) || record[18] || record[30])return {};
 const std::array<uint32_t,2> people{uint32_t(record[16])*256+record[17],uint32_t(record[28])*256+record[29]};
 for(const auto& bout:UniverseTournamentBouts(day,show,true))
  if(bout.people==people || (bout.people[0]==people[1] && bout.people[1]==people[0]))return bout.label;
 return {};
}
// Replace only an unplayed ordinary PPV main event once both semifinal
// winners are known. A protected or already played match stays intact.
static bool PublishTournamentFinal(uint8_t* b,UniverseProtectedCard& card){
 if(card.show!=5 || !card.count)return false;
 const auto bouts=UniverseTournamentBouts(card.day,5);
 const auto final=std::ranges::find(bouts,TournamentPlacement::MainEvent,&TournamentScheduledBout::placement);
 if(final==bouts.end())return false;
 const auto index=card.count-1;
 auto* record=card.data.data()+index*88;
 if(UniverseTournamentCardLabel(card.day,5,record)==final->label)return false;
 if(record[3]!=1 || record[4] || record[5]==kNativeContenderChallenge){
  REXLOG_WARN("Universe tournament: final waiting, PPV main-event slot unavailable on day {}",card.day);
  return false;
 }
 for(uint32_t slot=0;slot<index;++slot){
  const auto* other=card.data.data()+slot*88;
  if(other[3]!=1)continue;
  for(uint32_t member=0;member<std::min<uint32_t>(other[2],6);++member){
   const auto* person=other+16+member*12;
   const auto id=uint32_t(person[0])*256+person[1];
   if(std::ranges::find(final->people,id)!=final->people.end()){
    REXLOG_WARN("Universe tournament: final waiting, finalist {} has another pending PPV match",id);
    return false;
   }
  }
 }
 record[0]=0;record[1]=255;record[2]=2;record[4]=0;record[5]=4;
 std::fill(record+16,record+88,0);
 for(uint32_t i=0;i<6;++i){
  auto* member=record+16+i*12;
  const auto id=i<2?final->people[i]:512u;
  member[0]=uint8_t(id>>8);member[1]=uint8_t(id);
  member[2]=i<2?0:14;member[3]=i<2?uint8_t(i):255;member[4]=255;
 }
 RestorePlayedCard(b,card);
 REXLOG_INFO("Universe tournament: published PPV final day {}, slot {}, {} vs {}",
             card.day,index,final->people[0],final->people[1]);
 return true;
}
bool UniverseTournamentSetCardRule(PPCContext& ctx,uint8_t* b,uint32_t slot,uint8_t rule){
 if(rule!=0 && rule!=0x4D && rule!=0x2B && rule!=0x3C)return false;
 std::lock_guard lock(g_mutex);
 const auto lease=CaptureManualResult(ctx,b,slot);
 if(!lease.active || b[lease.record+3]!=1 ||
    UniverseTournamentCardLabel(lease.day,lease.show,b+lease.record).empty())return false;
 auto card=ReadResultCard(b,lease.show,lease.week,lease.day);
 if(!card.address || slot>=card.count)return false;
 card.data[slot*88]=rule;
 card.preserve_prepared=true;
 RestorePlayedCard(b,card);
 completed_cards[{lease.show,lease.day}]=card;
 for(auto& [object,saved]:protected_bookers)
  if(saved.day==lease.day && saved.show==lease.show && saved.count==card.count)saved=card;
 pending_stakes_card_refresh=CardMenuRefresh{lease.day,lease.show,lease.week,slot};
 UniversePpvBeforeSave(b);
 REXLOG_INFO("Universe tournament: changed stipulation on day {}, show {}, slot {}, rule {}",lease.day,lease.show,slot,rule);
 return true;
}
void UniverseCancelTournamentCards(PPCContext& ctx,uint8_t* b,const TournamentBracket& bracket){
 std::lock_guard lock(g_mutex);
 const auto universe=Universe(b);
 if(!universe)return;
 const auto today=Read(b,universe+23696);
 const auto matches_pair=[&](const uint8_t* record,const TournamentMatch& match){
  if(record[3]!=1 || record[2]!=2 || (record[4]&1) || record[18] || record[30] ||
     !match.entrants[0] || !match.entrants[1] || TournamentMatchFinished(match))return false;
  const auto a=uint32_t(record[16])*256+record[17],z=uint32_t(record[28])*256+record[29];
  const auto left=bracket.seeds[*match.entrants[0]].id,right=bracket.seeds[*match.entrants[1]].id;
  return (a==left && z==right) || (a==right && z==left);
 };
 const auto affected=[&](const uint8_t* record,TournamentDate date){
  return std::ranges::any_of(bracket.matches,[&](const auto& match){
   return match.date==date && matches_pair(record,match);
  });
 };
 // The side and native allocations for a weekly show are projections of one
 // card. Invalidate both together after confirming there are no results.
 const auto ranges=FutureTitleCards(b,7);
 std::array<bool,12> reset{},played{};
 for(const auto& range:ranges)if(range.slot<12){
  const uint32_t show=1u<<(range.slot/4);
  played[range.slot]|=TitleCardHasResults({b+range.address,range.count*88});
  for(uint32_t i=0;i<range.count;++i)reset[range.slot]|=affected(b+range.address+i*88,{range.day,show});
 }
 for(const auto& range:ranges)if(range.slot<12 && reset[range.slot] && !played[range.slot]){
  for(uint32_t i=0;i<range.count;++i){
   auto clear=ctx;clear.r3.u64=range.address+i*88;clear.r4.u64=119;sub_825B66C0(clear,b);
  }
  g_initialized[range.slot]=false;
  completed_cards.erase({1u<<(range.slot/4),range.day});
 }
 const auto week=(today/7)%4;
 const auto roster=UniverseRosterDraft({});
 const auto people=UniverseRosterPeople(ctx,b);
 const auto ppvs=UniversePpvSettings();
 for(const uint32_t show:{1u,2u,4u,5u}){
  if(!std::ranges::any_of(bracket.matches,[&](const auto& node){return node.date==TournamentDate{today,show};}))continue;
  auto card=ReadResultCard(b,show,week,today);
  if(!card.address || !card.count)continue;
  const auto* setting=show==5?PpvAt(ppvs,today):nullptr;
  const auto hosts=show==5?(setting?setting->hosts:bracket.rules.brands):show;
  std::array<bool,512> occupied{};
  for(uint32_t i=0;i<card.count;++i){
   const auto* record=card.data.data()+i*88;
   if(!record[3])continue;
   for(uint32_t j=0;j<std::min<uint32_t>(record[2],6);++j){
    const auto n=16+12*j,id=(uint32_t(record[n])<<8)|record[n+1];
    if(id<512)occupied[id]=true;
   }
  }
  bool changed=false;
  for(uint32_t slot=0;slot<card.count;++slot){
   auto* record=card.data.data()+slot*88;
   if(!affected(record,{today,show}))continue;
   std::array<uint32_t,2> replacement{512,512};
   const bool women=bracket.rules.division==TournamentDivision::Women;
   uint32_t count=0;
   for(const auto& person:people){
    const auto home=RosterHome(roster,person);
    if(person.id>=512 || occupied[person.id] || person.woman!=women || home>=3 || !(hosts&(1u<<home)))continue;
    if(count && person.id==replacement[0])continue;
    replacement[count++]=person.id;
    if(count==2)break;
   }
   for(uint32_t i=0;i<count;++i){
    const auto id=replacement[i];
    auto* member=record+16+i*12;
    std::fill(member,member+12,0);
    member[0]=uint8_t(id>>8);member[1]=uint8_t(id);member[3]=uint8_t(i);member[4]=255;
    occupied[id]=true;
   }
   record[0]=0;record[1]=255;record[4]=0;record[5]=4;
   changed=true;
   REXLOG_INFO("Universe tournament: released pending bout day {}, show {}, slot {}, replacement entrants {}",today,show,slot,count);
  }
  if(!changed)continue;
  card.preserve_prepared=true;
  RestorePlayedCard(b,card);
  completed_cards[{show,today}]=card;
  for(auto& [object,saved]:protected_bookers)if(saved.day==today && saved.show==show)saved=card;
  pending_stakes_card_refresh=CardMenuRefresh{today,show,week,0};
 }
 UniversePpvBeforeSave(b);
}

void UniverseResultWritten(uint8_t* b,uint32_t show,uint32_t week,uint32_t slot,bool success,uint32_t second_title){
 const auto p=Universe(b);if(!Enabled()||!p)return;
 {std::lock_guard lock(g_mutex);const int s=Show(show);if(s>=0&&week<4){Sync(b,p,s,week);if(success)weekly_card_days[s*4+week]=Read(b,p+23696);}else if(show==5&&success)native_ppv_day=Read(b,p+23696);}
 if(success && show==5)UniverseRoadRumbleResult(b);
 UniversePpvBeforeSave(b);
 if(success){std::lock_guard lock(g_mutex);const auto day=Read(b,p+23696);auto current=ReadResultCard(b,show,week,day);if(current.valid()){
   if(slot<current.count){
    pending_stakes_card_refresh=CardMenuRefresh{day,show,week,slot};
    const auto* record=current.data.data()+slot*88;
    UniverseRankObserveMatch(record,day,slot,show==5 && !UniverseMinorAt(day),second_title);
    if(record[3]==2 && !UniverseTournamentCardLabel(day,show,record).empty()){
     const std::array<uint32_t,2> people{uint32_t(record[16])*256+record[17],uint32_t(record[28])*256+record[29]};
     const bool first=UniverseRankMatchOutcome(record,UniverseRankKey(people[0]))==1;
     const bool second=UniverseRankMatchOutcome(record,UniverseRankKey(people[1]))==1;
     if(first==second)REXLOG_WARN("Universe tournament: result pending without one winner on day {}, show {}, slot {}",day,show,slot);
     else if(UniverseTournamentRecordResult(day,show,people,people[first?0:1]) &&
        PublishTournamentFinal(b,current)){
      pending_stakes_card_refresh=CardMenuRefresh{day,show,week,current.count-1};
      UniversePpvBeforeSave(b);
     }
    }
   }
    completed_cards[{show,day}]=current;
  }
  for(auto& [object,saved]:protected_bookers)if(saved.day==day&&saved.show==show){std::memcpy(saved.data.data(),b+saved.address,saved.count*88);if(saved.extra_address)std::memcpy(saved.extras.data(),b+saved.extra_address,saved.extras.size());}
 }
 if(manual_result.active){const auto record=manual_result.record;
  UNIVERSE_LOG_INFO("Universe manual result: day {} show {} week {} slot {} native success {} status {} title {} flags {:02X} at {:08X}",manual_result.day,show,week,slot,success,b[record+3],b[record+1],b[record+4],record);
 }
}
}
void SettlePlayedNewTitle(PPCContext& ctx, uint8_t* base, uint32_t match);
REX_EXTERN(__imp__sub_825B2710);
REX_HOOK_RAW(sub_825B2710){
 auto context=ctx;
 const uint32_t match=ctx.r3.u32;
 const auto lease=svr2011::CaptureManualResult(ctx,base,match);
 if(lease.active && base[lease.record+3]==2){
  UNIVERSE_LOG_INFO("Universe manual result: skipped completed day {} show {} slot {} from native dispatcher {:08X}",
                    lease.day,lease.show,lease.slot,svr2011::manual_result_dispatcher);
  if(svr2011::manual_result_dispatcher)svr2011::replayed_manual_slot=lease.slot;
  ctx.r3.u64=1; // The result was accepted on the first pass.
  return;
 }
 const auto previous=svr2011::manual_result;
 svr2011::manual_result=lease;
 if(lease.active){
  svr2011::completed_manual_result={};
  svr2011::manual_settled_belts=0;
 }
 const auto stakes=svr2011::PrepareStakesResult(context,base,svr2011::manual_result);
 __imp__sub_825B2710(ctx,base);
 const auto stakes_written=svr2011::FinishStakesResult(context,base,svr2011::manual_result,stakes);
 if(!stakes.stakes.card.active)SettlePlayedNewTitle(ctx,base,match);
 if(lease.active){
  const bool completed=base[lease.record+3]==2;
  if(completed){
   svr2011::completed_manual_result=lease;
   if(!stakes.stakes.card.active)svr2011::UniverseTitleSettleManualResult(ctx,base,lease.record);
  }
  svr2011::UniverseResultWritten(base,lease.show,lease.week,lease.slot,completed,
                               stakes_written?stakes.stakes.choice.second:255);
  if(stakes_written)svr2011::AwardStakesResult(context,base,stakes);
 }
 svr2011::manual_result=previous;
}


namespace svr2011 {
namespace {
// The selector only marks a contest when a defending champion is present.
// Use the actual card when the completed setup is about to enter the ring.
constexpr uint32_t kUniverseModeObject = 0x82EC4B50;
constexpr uint32_t kNativeMatchSetup = 0x82EDEB48;
constexpr uint32_t kSelectorCommitReturn = 0x827368E4;
constexpr uint32_t kSetupWrestlerStride = 2116;
constexpr uint32_t kSetupTitleAtStake = 468;
constexpr uint32_t kSetupTitleSummary = 0x10CFC;
constexpr uint32_t kSetupSpecialMatchRule = 62;
constexpr uint32_t kSetupTitlePresentation = 174;
constexpr uint32_t kVictoryWinnerSlot = 0;
constexpr uint32_t kVictoryPrimaryTitle = 68;
constexpr uint32_t kVictorySecondaryTitle = 72;
constexpr uint32_t kVictoryTwoTitles = 76;
struct VacantTitleMatch {
 uint32_t setup = 0;
 uint32_t day = 0;
 uint32_t title = 255;
 unsigned contenders = 0;
};
std::mutex vacant_title_mutex;
VacantTitleMatch vacant_title_match;

struct StakesSelection {
 ManualResultLease card;
 std::array<uint8_t,kRecord> original{}, preview{};
 std::array<uint32_t,6> people{};
 std::array<uint32_t,6> teams{};
 std::vector<StakesChoice> options;
 UniverseMatchStakesPopup popup;
 std::array<UniverseRankEntry,3> confirmed_manual{{{512,512},{512,512},{512,512}}};
};
struct BookedStakes {
 StakesChoice choice;
 std::array<uint8_t,kRecord> record{}, baseline{};
 std::array<UniverseRankEntry,3> confirmed_manual{{{512,512},{512,512},{512,512}}};
};
std::mutex stakes_mutex;
StakesSelection stakes_draft;
std::optional<StakesChoice> stakes_pending;
using BookedStakesKey=std::tuple<uint32_t,uint32_t,uint32_t>;
std::map<BookedStakesKey,BookedStakes> booked_stakes;
struct PendingContenderAward {uint32_t title=255;UniverseRankEntry winner{512,512};};
std::map<BookedStakesKey,PendingContenderAward> pending_contender_awards;
struct SavedCardOrder {
 uint32_t day=100000,show=0,count=0,native_count=0;
 std::array<uint8_t,kUniversePpvMax*kRecord> baseline{},ordered{};
};
std::optional<SavedCardOrder> saved_card_order;

UniverseProtectedCard ReadJournalCard(uint8_t* b,const SavedCardOrder& saved){
 const auto week=(saved.day/7)%4;
 auto card=ReadResultCard(b,saved.show,week,saved.day);
 const auto index=Show(saved.show);
 if(index>=0){
  const auto cfg=CalendarConfigAt(g_calendar_history,saved.day);
  if(saved.day%7!=cfg.days[index] || saved.count<kOriginal[index] || saved.count>kUniverseWeeklyMax ||
     saved.native_count!=kOriginal[index] || !card.native_address)return {};
 }else{
  if(saved.native_count!=6 || UniversePpvNativeRoadEvent(b))return {};
  const auto p=Universe(b);
  if(!card.address && p){
   // A custom PPV or minor show may not have a side card until booking.
   // Check the native mirror for actual results before rebuilding it.
   card.day=saved.day;card.show=5;card.native_address=p+18814;card.native_count=6;card.count=6;
   std::memcpy(card.data.data(),b+card.native_address,card.count*kRecord);
  }
 }
 return card;
}

void ResizeJournalWeeklyCard(UniverseProtectedCard& card,uint32_t count){
 if(card.weekly_slot<0)return;
 card.expanded=count>card.native_count?uint8_t(count):0;
 card.count=count;
 card.address=card.expanded?g_cards+uint32_t(card.weekly_slot)*kCard:card.native_address;
}
struct CardPreviewEdit {
 BookedStakesKey key;
 bool full;
 std::optional<StakesChoice> choice;
 std::array<UniverseRankEntry,3> confirmed_manual{{{512,512},{512,512},{512,512}}};
};
std::optional<CardPreviewEdit> participant_edit;
struct PreviewStakesEdit {
 StakesSelection match;
 StakesChoice choice;
};
std::optional<PreviewStakesEdit> preview_stakes_edit;
std::string participant_notice;
std::chrono::steady_clock::time_point participant_notice_until{};

bool CardRecordsMatch(const uint8_t* a,const uint8_t* b,unsigned count){
 for(unsigned i=0;i<count;++i,a+=kRecord,b+=kRecord){
  if(a[3]!=b[3] || !UniverseSameResultMatch(a,b) || a[5]!=b[5])return false;
 }
 return true;
}
bool PendingOrder(const UniverseProtectedCard& card){
 return card.count>=2 && TitleCardPrepared(std::span(card.data).first(card.count*kRecord)) &&
        !TitleCardHasResults(std::span(card.data).first(card.count*kRecord)) &&
        (!card.extra_address || !TitleCardHasResults(card.extras));
}
std::chrono::steady_clock::time_point next_contender_retry;
uint32_t stakes_screen=0,stakes_slot=255;
std::chrono::steady_clock::time_point stakes_last_frame,stakes_native_banner_at;
UniverseMatchStakesBanner stakes_preview_banner;
std::optional<BookedStakesKey> stakes_banner_key;
uint64_t stakes_banner_revision=0;
bool stakes_request=false,stakes_release=false,stakes_departing=false,stakes_tournament_locked=false;
std::optional<BookedStakesKey> launching_stakes;
ActiveStakes active_stakes;

bool SameCard(const ManualResultLease& a,const ManualResultLease& z){
 return a.active && z.active && a.day==z.day && a.show==z.show && a.week==z.week && a.slot==z.slot;
}

BookedStakesKey StakesKey(const ManualResultLease& card){return {card.day,card.show,card.slot};}

std::optional<StakesChoice> FindBookedStakes(uint8_t* b,const ManualResultLease& card){
 if(!card.active || b[card.record+3]!=1)return std::nullopt;
 std::lock_guard lock(stakes_mutex);
 const auto entry=booked_stakes.find(StakesKey(card));
 if(entry==booked_stakes.end())return std::nullopt;
 auto expected=entry->second.record;
 // The native accessor can strip or retag an invalid belt before the
 // custom validation sees the bout. Its lineup still identifies the edit.
 expected[1]=b[card.record+1];
 expected[4]=b[card.record+4];
 if(!UniverseSameResultMatch(expected.data(),b+card.record))return std::nullopt;
 return entry->second.choice;
}

bool CompletedContenderMatches(const BookedStakes& entry,const uint8_t* record){
 if(entry.choice.kind!=StakesKind::Contender || record[3]!=2)return false;
 auto original=entry.record;
 original[1]=record[1];
 original[4]=record[4];
 return UniverseSameResultMatch(original.data(),record);
}

void LoadBookedStakes(uint8_t* b,uint32_t day){
 std::ifstream in(g_file.parent_path()/"match_stakes.cfg");
 std::string magic;
 uint64_t hash=0;
 unsigned count=0;
 if(!(in>>magic>>hash>>count) || (magic!="SVRSTAKES1" && magic!="SVRSTAKES2" && magic!="SVRSTAKES3" && magic!="SVRSTAKES4" && magic!="SVRSTAKES5" && magic!="SVRSTAKES6") || !hash ||
    hash!=UniverseCachedSaveHash(g_save) || count>kUniversePpvMax)return;
 const bool full_card=magic=="SVRSTAKES6";
 const bool has_manual_consent=full_card || magic=="SVRSTAKES4" || magic=="SVRSTAKES5";
 std::map<BookedStakesKey,BookedStakes> loaded;
 std::map<uint32_t,UniverseProtectedCard> restored_cards;
 std::optional<SavedCardOrder> loaded_order;
 if(full_card || magic=="SVRSTAKES5"){
  unsigned exists;
  if(!(in>>exists) || exists>1)return;
  if(exists){
   SavedCardOrder order;
   if(!(in>>order.day>>order.show>>order.count>>order.native_count) || !order.count || order.count>kUniversePpvMax ||
      order.native_count>kUniversePpvMax || (Show(order.show)<0 && order.show!=5))return;
   for(auto* records:{&order.baseline,&order.ordered}){
    for(unsigned i=0;i<order.count*kRecord;++i){
     unsigned value;
     if(!(in>>value) || value>255)return;
     (*records)[i]=uint8_t(value);
    }
   }
   if(order.day==day){
    const auto records=std::span(order.ordered).first(order.count*kRecord);
    auto card=full_card && TitleCardPrepared(records)?ReadJournalCard(b,order):
                                                     ReadResultCard(b,order.show,(day/7)%4,day);
    if(full_card && card.count && TitleCardPrepared(records)){
     auto merged=order.ordered;
     bool compatible=!card.extra_address || !TitleCardHasResults(card.extras) || card.count==order.count;
     for(unsigned i=0;i<card.count && compatible;++i){
      const auto* native=card.data.data()+i*kRecord;
      if(native[3]>1){
       const auto slot=(!card.address || (card.weekly_slot>=0 && !card.expanded))?
                       SideIndex(i,card.native_count,order.count):i;
       if(slot>=order.count){compatible=false;break;}
       auto* saved=merged.data()+slot*kRecord;
       // The native result owns the finish and may change the title flags.
       auto expected=std::array<uint8_t,kRecord>{};
       std::memcpy(expected.data(),saved,kRecord);
       expected[1]=native[1];expected[4]=native[4];
       if(!UniverseSameResultMatch(expected.data(),native)){compatible=false;break;}
       std::memcpy(saved,native,kRecord);
      }
     }
     // Never resurrect a result from a side file after a save rollback.
     if(compatible)for(unsigned i=0;i<order.count;++i){
      if(order.ordered[i*kRecord+3]<2)continue;
      const bool mirror=!card.address || (card.weekly_slot>=0 && !card.expanded);
      const auto slot=mirror && i+1==order.count?card.native_count-1:i;
      if(slot>=card.count || (mirror && i>=card.native_count-1 && i+1!=order.count) ||
         card.data[slot*kRecord+3]<2){compatible=false;break;}
     }
     if(compatible){
      ResizeJournalWeeklyCard(card,order.count);
      card.count=order.count;
      card.data=merged;
      card.preserve_prepared=true;
      restored_cards[order.show]=card;
      loaded_order=order;
     }
    }else if(!full_card && card.count==order.count && PendingOrder(card) &&
      (CardRecordsMatch(card.data.data(),order.baseline.data(),card.count) ||
       CardRecordsMatch(card.data.data(),order.ordered.data(),card.count))){
     card.data=order.ordered;
     card.preserve_prepared=true;
     restored_cards[order.show]=card;
     loaded_order=order;
    }
   }
  }
 }
 for(unsigned i=0;i<count;++i){
  unsigned date,show,slot,kind;
  BookedStakes entry;
  if(!(in>>date>>show>>slot>>kind>>entry.choice.title>>entry.choice.second) ||
     date!=day || (Show(show)<0 && show!=5) || slot>=kUniversePpvMax ||
     kind<1 || kind>unsigned(StakesKind::WinnerTakesAll))return;
  entry.choice.kind=static_cast<StakesKind>(kind);
  if((entry.choice.kind!=StakesKind::NonTitle && entry.choice.title>=14) ||
     (entry.choice.kind==StakesKind::WinnerTakesAll && entry.choice.second>=14))return;
  const auto read_record=[&](auto& record){
   for(auto& byte:record){
    unsigned value;
    if(!(in>>value) || value>255)return false;
    byte=uint8_t(value);
   }
   return true;
  };
  if(!read_record(entry.record) || (magic!="SVRSTAKES1" && !read_record(entry.baseline)))return;
  if(has_manual_consent)for(auto& entry_pair:entry.confirmed_manual){
   if(!(in>>entry_pair[0]>>entry_pair[1]) || entry_pair[0]>512 || entry_pair[1]>512)return;
  }
  const auto week=(day/7)%4;
  auto card=restored_cards.contains(show)?restored_cards.at(show):ReadResultCard(b,show,week,day);
  if(slot>=card.count)continue;
  auto* record=card.data.data()+slot*kRecord;
  if(!CompletedContenderMatches(entry,record)){
   if(record[3]!=1)continue;
   if(!UniverseSameResultMatch(entry.record.data(),record) || entry.record[5]!=record[5]){
    auto same_bout=entry.record;
    same_bout[1]=record[1];same_bout[4]=record[4];
    const bool journal_match=loaded_order && loaded_order->show==show &&
        UniverseSameResultMatch(same_bout.data(),record);
    if(!journal_match && (!UniverseSameResultMatch(entry.baseline.data(),record) ||
                          entry.baseline[5]!=record[5]))continue;
    std::memcpy(record,entry.record.data(),kRecord);
   }
  }
  card.preserve_prepared=true;
  restored_cards[show]=card;
  loaded.emplace(BookedStakesKey{day,show,slot},entry);
 }
 std::map<BookedStakesKey,PendingContenderAward> awards;
 if(magic=="SVRSTAKES3" || has_manual_consent){
  if(!(in>>count) || count>1024)return;
  for(unsigned i=0;i<count;++i){
   uint32_t date,show,slot;
   PendingContenderAward award;
   if(!(in>>date>>show>>slot>>award.title>>award.winner[0]>>award.winner[1]) ||
      date>day || (Show(show)<0 && show!=5) || slot>=kUniversePpvMax || award.title>=14 ||
      award.winner[0]>=512 || award.winner[1]>512)return;
   const BookedStakesKey key{date,show,slot};
   if(date==day){
    const auto edited=loaded.find(key);
    const auto card=restored_cards.find(show);
    // A side file can be written just before the main save. Do not award
    // anything if loading the main save rolls that match back to pending.
    if(edited==loaded.end() || card==restored_cards.end() || slot>=card->second.count)continue;
    const auto* record=card->second.data.data()+slot*kRecord;
    if(edited->second.choice.title!=award.title || !CompletedContenderMatches(edited->second,record) ||
       UniverseRankMatchOutcome(record,award.winner)!=1)continue;
   }
   awards.emplace(key,award);
  }
 }
 for(auto& [show,card]:restored_cards){
  const bool restore_ppv=show==5 && loaded_order && loaded_order->show==show;
  if((restore_ppv && !UniversePpvJournalCard(b,day,card.count,card.address,card.count)) || !card.address){
   std::erase_if(loaded,[show](const auto& entry){return std::get<1>(entry.first)==show;});
   std::erase_if(awards,[day,show](const auto& entry){return std::get<0>(entry.first)==day && std::get<1>(entry.first)==show;});
   if(loaded_order && loaded_order->show==show)loaded_order.reset();
   continue;
  }
  RestorePlayedCard(b,card);
  if(loaded_order && loaded_order->show==show){
   // Keep the in-memory journal aligned with the per-slot edits and native results.
   loaded_order->ordered=card.data;
   REXLOG_INFO("Universe match stakes: restored saved card day {} show {} count {}",day,show,card.count);
  }
  completed_cards[{show,day}]=std::move(card);
 }
 std::lock_guard lock(stakes_mutex);
 booked_stakes=std::move(loaded);
 pending_contender_awards=std::move(awards);
 saved_card_order=std::move(loaded_order);
}

bool SaveBookedStakes(uint32_t day){
 std::lock_guard lock(stakes_mutex);
 std::erase_if(booked_stakes,[&](const auto& item){return std::get<0>(item.first)!=day;});
 const auto path=g_file.parent_path()/"match_stakes.cfg";
 std::error_code error;
 if(booked_stakes.empty() && pending_contender_awards.empty() && (!saved_card_order || saved_card_order->day!=day)){std::filesystem::remove(path,error);return !error;}
 const auto hash=UniverseCachedSaveHash(g_save);
 if(!hash)return false;
 std::filesystem::create_directories(path.parent_path(),error);
 if(error){REXLOG_WARN("Universe match stakes: could not create save directory");return false;}
 auto tmp=path;tmp+=".tmp";
 std::ofstream out(tmp);
 out<<"SVRSTAKES6 "<<hash<<' '<<booked_stakes.size()<<'\n';
 const bool has_order=saved_card_order && saved_card_order->day==day;
 out<<has_order<<'\n';
 if(has_order){
  const auto& order=*saved_card_order;
  out<<order.day<<' '<<order.show<<' '<<order.count<<' '<<order.native_count<<'\n';
  for(const auto* records:{&order.baseline,&order.ordered}){
   for(unsigned i=0;i<order.count*kRecord;++i)out<<unsigned((*records)[i])<<' ';
   out<<'\n';
  }
 }
 for(const auto& [key,entry]:booked_stakes){
  const auto [date,show,slot]=key;
  out<<date<<' '<<show<<' '<<slot<<' '<<unsigned(entry.choice.kind)<<' '<<entry.choice.title<<' '<<entry.choice.second;
  for(auto byte:entry.record)out<<' '<<unsigned(byte);
  for(auto byte:entry.baseline)out<<' '<<unsigned(byte);
  for(const auto& pair:entry.confirmed_manual)out<<' '<<pair[0]<<' '<<pair[1];
  out<<'\n';
 }
 out<<pending_contender_awards.size()<<'\n';
 for(const auto& [key,award]:pending_contender_awards){
  const auto [date,show,slot]=key;
  out<<date<<' '<<show<<' '<<slot<<' '<<award.title<<' '<<award.winner[0]<<' '<<award.winner[1]<<'\n';
 }
 out.close();
 if(out)std::filesystem::rename(tmp,path,error);
 if(!out || error)REXLOG_WARN("Universe match stakes: could not save match options");
 return bool(out) && !error;
}

void ResetMatchStakes(){
 std::lock_guard lock(stakes_mutex);
 stakes_draft={};
 stakes_pending.reset();
 booked_stakes.clear();
 pending_contender_awards.clear();
 saved_card_order.reset();
 participant_edit.reset();
 preview_stakes_edit.reset();
 participant_notice.clear();
 next_contender_retry={};
 stakes_screen=0;
 stakes_slot=255;
 stakes_preview_banner={};
 stakes_request=false;
 stakes_release=false;
 stakes_departing=false;
 launching_stakes.reset();
 active_stakes={};
}

uint32_t StakesHosts(const ManualResultLease& card){
 if(card.show!=5)return card.show==1 || card.show==2 || card.show==4?card.show:0;
 if(auto minor=UniverseMinorAt(card.day))return minor->hosts;
 const auto settings=UniversePpvSettings();
 if(const auto ppv=PpvAt(settings,card.day))return ppv->hosts;
 const auto shows=UniverseRosterShows();
 uint32_t hosts=0;
 for(unsigned i=0;i<shows.size();++i)if(shows[i].kind==RosterShowKind::Major)hosts|=1u<<i;
 return hosts;
}

bool TagStakesRule(uint32_t rule,unsigned count){
 return count==4 && (rule==0x03 || rule==0x09 || rule==0x0F || rule==0x2E ||
                     rule==0x32 || rule==0x38 || rule==0x3D || rule==0x45 ||
                     rule==0x49 || rule==0x4E);
}

bool TagStakesPairs(std::span<const uint32_t> people,std::span<const uint32_t> teams,
                   std::array<UniverseRankEntry,2>& pairs){
 if(people.size()!=4 || teams.size()!=4)return false;
 unsigned ally=4,first_opponent=4,second_opponent=4;
 for(unsigned i=1;i<4;++i){
  if(teams[i]==teams[0]){if(ally!=4)return false;ally=i;}
  else if(first_opponent==4)first_opponent=i;
  else if(teams[i]==teams[first_opponent])second_opponent=i;
 }
 if(ally==4 || first_opponent==4 || second_opponent==4)return false;
 pairs={UniverseRankKey(people[0],people[ally]),UniverseRankKey(people[first_opponent],people[second_opponent])};
 return true;
}

bool SinglesStakesRule(uint32_t rule,unsigned count){
 if(count==2)return rule==0 || rule==0x2B || rule==0x31 || rule==0x36 || rule==0x37 ||
                    rule==0x3B || rule==0x3C || rule==0x40 || rule==0x43 || rule==0x44 ||
                    rule==0x48 || rule==0x4D || rule==0x51;
 if(count==3)return rule==0x0D || rule==0x2F || rule==0x33 || rule==0x39 || rule==0x3E ||
                    rule==0x41 || rule==0x46 || rule==0x4A || rule==0x4F;
 // Four- and six-way free-for-alls are recognized by independent sides
 // below, including Match Creator variants with reused native rule IDs.
 return (count==4 || count==6) && rule<119 && rule!=0x18 && (count!=4 || !TagStakesRule(rule,4));
}

bool StakesMatchFormat(uint32_t rule,std::span<const uint32_t> sides){
 if(rule<119 && rule!=0x18 && sides.size()==4 && std::count(sides.begin(),sides.end(),sides[0])==2 &&
    std::all_of(sides.begin(),sides.end(),[&](auto side){return std::count(sides.begin(),sides.end(),side)==2;}))return true;
 for(size_t i=0;i<sides.size();++i)if(std::count(sides.begin(),sides.end(),sides[i])!=1)return false;
 return SinglesStakesRule(rule,unsigned(sides.size()));
}

bool ReadBookedStakesLineup(const uint8_t* record,unsigned& count,
                           std::array<uint32_t,6>& people,std::array<uint32_t,6>& teams){
 if(record[2]>6)return false;
 std::array<uint32_t,6> booked{512,512,512,512,512,512},sides{};
 unsigned total=0;
 for(unsigned i=0;i<record[2];++i){
  const auto member=record+16+i*12;
  if(member[2])continue;
  const auto id=uint32_t(member[0])*256+member[1];
  if(id>=512 || std::find(booked.begin(),booked.end(),id)!=booked.end())return false;
  booked[total]=id;
  sides[total++]=member[3];
 }
 if(!StakesMatchFormat(record[0],std::span(sides).first(total)))return false;
 count=total;
 people=booked;
 teams=sides;
 return true;
}

// Use the selector's ready lineup. The saved card can still contain the
// original wrestlers until the player starts the bout.
constexpr uint32_t kStakesSelectionManager=0x82EDE630;
bool MatchStakesPreviewRecord(uint8_t* b,uint32_t manager,const std::array<uint8_t,kRecord>& original,
                              std::array<uint8_t,kRecord>& preview){
 if(!manager)return false;
 const auto page=Read(b,manager+13520);
 if(page>=10)return false;
 const auto pane=manager+page*1352;
 const auto rule=Read(b,pane);
 if(rule>=119)return false;
 std::array<uint32_t,6> ids{},sides{};
 unsigned count=0;
 for(unsigned slot=0;slot<6;++slot){
  const auto wrestler=pane+120+slot*204;
  if(!Read(b,wrestler+4))continue;
  const auto id=Read(b,wrestler);
  if(id>=512 || std::find(ids.begin(),ids.begin()+count,id)!=ids.begin()+count)return false;
  ids[count]=id;
  sides[count]=Read(b,wrestler+12);
  ++count;
 }
 if(!StakesMatchFormat(rule,std::span(sides).first(count)))return false;
 const bool tag=count==4 && std::count(sides.begin(),sides.begin()+count,sides[0])==2;
 const auto first_side=sides[0];
 for(unsigned i=0;i<count;++i)sides[i]=tag?unsigned(sides[i]!=first_side):i;
 if(tag && std::count(sides.begin(),sides.begin()+count,0u)!=2)return false;
 preview=original;
 unsigned original_count=0;
 std::array<uint32_t,6> original_ids{},original_sides{};
 if(rule==original[0] && ReadBookedStakesLineup(original.data(),original_count,original_ids,original_sides) && original_count==count){
  bool same=true;
  for(unsigned i=0;i<count;++i){
   const auto end=original_ids.begin()+count;
   const auto where=std::find(original_ids.begin(),end,ids[i]);
   if(where==end || (tag && (original_sides[where-original_ids.begin()]==original_sides[0])!=(sides[i]==0)))same=false;
  }
  if(same)return true;
 }
 preview[0]=uint8_t(rule);
 preview[2]=uint8_t(count);
 std::fill(preview.begin()+16,preview.end(),0);
 for(unsigned i=0;i<6;++i){
  auto* member=preview.data()+16+i*12;
  const auto id=i<count?ids[i]:512;
  member[0]=uint8_t(id>>8);
  member[1]=uint8_t(id);
  member[2]=i<count?0:14;
  member[3]=i<count?uint8_t(sides[i]):255;
  member[4]=255;
 }
 return true;
}

// Full Edit serializes through the game, preserving managers, teams and
// attires even for formats outside the Match Stakes eligibility menu.
bool FullCardPreviewRecord(PPCContext& ctx,uint8_t* b,const std::array<uint8_t,kRecord>& original,
                           std::array<uint8_t,kRecord>& preview){
 const auto manager=Read(b,kStakesSelectionManager);
 if(!manager)return false;
 const auto page=Read(b,manager+13520);
 if(page>=10)return false;
 const auto rule=Read(b,manager+page*1352);
 if(rule>=119)return false;
 auto call=ctx;
 call.r3.u64=rule;sub_828B3E88(call,b);
 if(call.r3.u32==1)return false; // Rumble field is stored separately.
 call=ctx;
 call.r1.u64=ctx.r1.u32-224;
 const auto address=call.r1.u32+80;
 call.r3.u64=address;call.r4.u64=rule;sub_825B66C0(call,b);
 std::memcpy(b+address,original.data(),16);
 b[address]=uint8_t(rule);
 call=ctx;call.r1.u64=address-80;
 call.r3.u64=address;call.r4.u64=manager;sub_825B8618(call,b);
 const auto count=call.r3.u32;
 if(count<2 || count>6)return false;
 b[address+2]=uint8_t(count);
 std::memcpy(preview.data(),b+address,kRecord);
 return true;
}

std::array<UniverseRankEntry,3> ManualContenderConflicts(PPCContext& ctx,uint8_t* b,uint32_t title,std::span<const uint32_t> people){
 std::array<UniverseRankEntry,3> manual;
 manual.fill({512,512});
 uint32_t hosts=0;
 for(const auto id:people)if(id<512){
  const auto home=UniverseTitleRosterHome(ctx,b,id);
  if(home<3)hosts|=1u<<home;
 }
 for(unsigned home=0;home<3;++home)if(hosts&(1u<<home))
  manual[home]=UniverseManualTopChallenger(ctx,b,title,home);
 return manual;
}
bool ContenderAlreadyBooked(uint8_t* b,const ManualResultLease& card,uint32_t title){
 std::lock_guard card_lock(g_mutex);
 std::lock_guard lock(stakes_mutex);
 for(const auto& [key,entry]:booked_stakes){
  const auto [day,show,slot]=key;
  if(day==card.day && show==card.show && slot!=card.slot && entry.choice.kind==StakesKind::Contender && entry.choice.title==title){
   const auto current=ReadResultCard(b,show,card.week,day);
   if(slot>=current.count)continue;
   const auto* match=current.data.data()+slot*kRecord;
   if(match[3]==1 && UniverseSameResultMatch(entry.record.data(),match))return true;
  }
 }
 return false;
}
bool PopulateMatchStakes(PPCContext& ctx,uint8_t* b,uint32_t slot,StakesSelection& selected){
 selected.card=CaptureManualResult(ctx,b,slot);
 const auto& card=selected.card;
 if(!card.active || b[card.record+3]!=1 || (card.show==5 && UniversePpvNativeRoadEvent(b)) ||
    !UniverseTournamentCardLabel(card.day,card.show,b+card.record).empty())return false;
 std::memcpy(selected.original.data(),b+card.record,kRecord);
 const auto hosts=StakesHosts(card);
 unsigned count=0;
 if(!hosts || !MatchStakesPreviewRecord(b,Read(b,kStakesSelectionManager),selected.original,selected.preview) ||
    !ReadBookedStakesLineup(selected.preview.data(),count,selected.people,selected.teams))return false;
 const auto people=std::span(selected.people).first(count);
 const auto tag=count==4 && std::count(selected.teams.begin(),selected.teams.begin()+count,selected.teams[0])==2;
 std::array<UniverseRankEntry,2> pairs{};
 if(tag){
  if(!TagStakesPairs(people,std::span(selected.teams).first(count),pairs))return false;
 }
 std::array<uint32_t,6> home{};
 for(unsigned i=0;i<count;++i){
  home[i]=UniverseTitleRosterHome(ctx,b,people[i]);
  if(home[i]>=3 || !(hosts&(1u<<home[i])))return false;
 }
 auto add=[&](StakesChoice choice,std::string label){
  selected.options.push_back(choice);
  selected.popup.rows.push_back(std::move(label));
 };
 add({},"KEEP CURRENT STAKES");
 std::optional<StakesChoice> staged;
 {
  std::lock_guard lock(stakes_mutex);
  if(participant_edit && participant_edit->full && participant_edit->key==StakesKey(card))
   staged=participant_edit->choice;
  else if(preview_stakes_edit && StakesKey(preview_stakes_edit->match.card)==StakesKey(card))
   staged=preview_stakes_edit->choice;
 }
 // The saved condition and the pending selection are independent. The
 // neutral choice must remain valid when it removes an already saved stake.
 if((selected.original[4]&1) ||
    (staged && (staged->kind==StakesKind::Championship || staged->kind==StakesKind::WinnerTakesAll)))
  add({StakesKind::NonTitle},"NON-TITLE MATCH");
 else if(selected.original[5]==kNativeContenderChallenge || (staged && staged->kind==StakesKind::Contender))
  add({StakesKind::NonTitle},"NORMAL MATCH");
 auto add_contender=[&](uint32_t title,const std::string& name){
  if(ContenderAlreadyBooked(b,card,title)){
   if(selected.popup.notice.empty())selected.popup.notice=name+": A #1 CONTENDER MATCH IS ALREADY BOOKED ON THIS CARD.";
   return;
  }
  for(uint32_t brand=0;brand<3;++brand){
   if(std::find(home.begin(),home.begin()+count,brand)==home.begin()+count ||
      !UniverseBrandHasEarnedShot(ctx,b,title,brand))continue;
   if(selected.popup.notice.empty())
    selected.popup.notice=name+": EARNED TITLE SHOT PENDING FOR THIS BRAND.";
   return;
  }
  add({StakesKind::Contender,title},"#1 CONTENDER  |  "+name);
 };
 std::array<std::vector<uint32_t>,2> belts;
 std::array<std::string,14> names;
 std::array<std::array<uint32_t,2>,14> holders{};
 for(uint32_t title=0;title<holders.size();++title){
  holders[title]={512,512};
  if(!UniverseTitleOwningBrands(title))continue;
  holders[title]=UniverseTitleHolderIds(ctx,b,title);
 }
 for(uint32_t title=0;title<14;++title){
  if(UniverseTitleTag(title)!=tag || !(UniverseTitleOwningBrands(title)&hosts))continue;
  const auto holder=holders[title][0];
  const auto champion=std::find(people.begin(),people.end(),holder);
  if(!std::all_of(people.begin(),people.end(),[&](uint32_t id){
   return UniverseTitleRosterAllows(ctx,b,id,title);
  }))continue;
  names[title]=UniverseEditorChampionshipLabel(UniverseTitleName(ctx,b,title));
  if(tag){
   const auto defending=UniverseRankKey(holders[title][0],holders[title][1]);
   if(!std::all_of(pairs.begin(),pairs.end(),[&](const auto& pair){
    return UniverseTitlePairAllows(ctx,b,pair[0],pair[1],title);
   }))continue;
   if(holder>=512 || defending==pairs[0] || defending==pairs[1]){
    const bool registrable=std::all_of(pairs.begin(),pairs.end(),[&](const auto& pair){
     return UniverseCanRegisterChampionshipTeam(b,pair[0],pair[1]);
    });
    if(registrable)add({StakesKind::Championship,title},(holder>=512?"VACANT CHAMPIONSHIP  |  ":"CHAMPIONSHIP  |  ")+names[title]);
    else if(selected.popup.notice.empty())selected.popup.notice="BOTH SIDES NEED A TEAM SLOT AND MEMBERS WITHOUT ANOTHER PARTNER.";
   }else if(std::none_of(holders[title].begin(),holders[title].end(),[&](auto id){
    return std::find(people.begin(),people.end(),id)!=people.end();
   })){
    const bool registrable=std::all_of(pairs.begin(),pairs.end(),[&](const auto& pair){
     return UniverseCanRegisterChampionshipTeam(b,pair[0],pair[1]);
    });
    if(registrable)add_contender(title,names[title]);
    else if(selected.popup.notice.empty())selected.popup.notice="BOTH SIDES NEED A TEAM SLOT AND MEMBERS WITHOUT ANOTHER PARTNER.";
   }
   continue;
  }
  if(count==2 && champion!=people.end())belts[champion-people.begin()].push_back(title);
  if(champion!=people.end() || holder>=512)
   add({StakesKind::Championship,title},(holder>=512?"VACANT CHAMPIONSHIP  |  ":"CHAMPIONSHIP  |  ")+names[title]);
  else
   add_contender(title,names[title]);
 }
 for(auto first:belts[0])for(auto second:belts[1])if(first!=second)
  add({StakesKind::WinnerTakesAll,first,second},"WINNER TAKES ALL  |  "+names[first]+" + "+names[second]);
 return selected.options.size()>1;
}

bool StakesSelectorVisible(){
 return !stakes_departing && stakes_screen && std::chrono::steady_clock::now()-stakes_last_frame<std::chrono::milliseconds(500);
}

void WriteBookedStakes(uint8_t* record,StakesChoice choice,uint8_t title_category){
 if(choice.kind==StakesKind::Keep)return;
 const bool title=choice.kind==StakesKind::Championship || choice.kind==StakesKind::WinnerTakesAll;
 const bool contender=choice.kind==StakesKind::Contender;
 record[1]=title || contender?uint8_t(choice.title):255;
 record[4]=uint8_t((record[4]&~1u)|unsigned(title));
 record[5]=title?title_category:contender?kNativeContenderChallenge:4;
}

void PublishStakesBanner(PPCContext& ctx,uint8_t* b,StakesChoice choice,const uint8_t* record,
                         std::optional<BookedStakesKey> key=std::nullopt){
 const auto rule=record[0];
 UniverseMatchStakesBanner banner;
 banner.edited=true;
 banner.rule=rule;
 switch(rule){
  case 0x00:banner.stipulation="ONE ON ONE";break;
  case 0x0D:banner.stipulation="TRIPLE THREAT";break;
  case 0x0E:banner.stipulation="FATAL 4-WAY";break;
  default:banner.stipulation=GameString(ctx,b,27400+rule);break;
 }
 if(banner.stipulation.empty())banner.stipulation="NORMAL MATCH";
 if(rule==0){
  unsigned count=0;
  std::array<uint32_t,6> people{},sides{};
  if(ReadBookedStakesLineup(record,count,people,sides) && count==2){
   const auto first=UniverseTitlePersonName(ctx,b,people[0]);
   const auto second=UniverseTitlePersonName(ctx,b,people[1]);
   if(!first.empty() && !second.empty())banner.participants=first+" VS. "+second;
  }
 }
 if(choice.kind==StakesKind::Contender){
  banner.suffix=" #1 CONTENDER";
  banner.contender_title=UniverseEditorChampionshipLabel(UniverseTitleName(ctx,b,choice.title));
 }
 if(choice.kind==StakesKind::Championship || choice.kind==StakesKind::WinnerTakesAll){
  banner.championship=UniverseEditorChampionshipLabel(UniverseTitleName(ctx,b,choice.title));
  if(choice.kind==StakesKind::WinnerTakesAll)
   banner.championship+=" + "+UniverseEditorChampionshipLabel(UniverseTitleName(ctx,b,choice.second));
 }
 std::lock_guard lock(stakes_mutex);
 banner.revision=++stakes_banner_revision;
 stakes_preview_banner=std::move(banner);
 stakes_banner_key=key;
 stakes_native_banner_at={};
}

ActiveStakes ReadActiveStakes(PPCContext&,uint8_t*,const ManualResultLease&);
void LoadStakesBanner(PPCContext& ctx,uint8_t* b,uint32_t slot){
 const auto card=CaptureManualResult(ctx,b,slot);
 if(!card.active || b[card.record+3]!=1)return;
 BookedStakes edited;
 {
  std::lock_guard lock(stakes_mutex);
  const auto found=booked_stakes.find(StakesKey(card));
  if(found==booked_stakes.end())return;
  edited=found->second;
 }
 std::array<uint8_t,kRecord> preview{};
 if(!MatchStakesPreviewRecord(b,Read(b,kStakesSelectionManager),edited.record,preview) || preview!=edited.record)return;
 if(edited.choice.kind==StakesKind::Contender){
  const auto active=ReadActiveStakes(ctx,b,card);
  if(active.card.active && active.choice.kind==StakesKind::NonTitle){
   PublishStakesBanner(ctx,b,active.choice,b+card.record,StakesKey(card));
   std::lock_guard lock(stakes_mutex);
   stakes_draft.card=card;
   stakes_draft.options={{}};
   stakes_draft.popup.rows={"CONTINUE"};
   stakes_draft.popup.notice="THIS IS NOW A NORMAL MATCH. OPEN MATCH STAKES TO REVIEW #1 CONTENDER.";
   return;
  }
 }
 PublishStakesBanner(ctx,b,edited.choice,edited.record.data(),StakesKey(card));
}

bool ApplyBookedStakes(PPCContext& ctx,uint8_t* b,uint32_t slot,
                       const StakesSelection& draft,StakesChoice choice,std::string& notice,bool participant_only=false,bool full_edit=false){
 if(choice.kind==StakesKind::Keep)return true;
 StakesSelection current;
 bool has_options=PopulateMatchStakes(ctx,b,slot,current);
 if(full_edit && current.card.active){
  const bool serialized=FullCardPreviewRecord(ctx,b,current.original,current.preview);
  has_options=serialized && (has_options || choice.kind==StakesKind::NonTitle);
 }else if(!has_options && participant_only && choice.kind==StakesKind::NonTitle && current.card.active){
  has_options=MatchStakesPreviewRecord(b,Read(b,kStakesSelectionManager),current.original,current.preview);
 }
 if(!has_options || !SameCard(draft.card,current.card) || current.original!=draft.original ||
    current.preview!=draft.preview || (choice.kind!=StakesKind::NonTitle &&
    std::find(current.options.begin(),current.options.end(),choice)==current.options.end())){
  if(!current.popup.notice.empty())notice=current.popup.notice;
  return false;
 }
 const auto& lease=current.card;
 std::lock_guard lock(g_mutex);
 auto card=ReadResultCard(b,lease.show,lease.week,lease.day);
 if(slot>=card.count || lease.record!=card.address+slot*kRecord)return false;
 auto* record=card.data.data()+slot*kRecord;
 if(std::memcmp(record,current.original.data(),kRecord)!=0)return false;
 if(!UniverseTournamentCardLabel(lease.day,lease.show,record).empty()){
  notice="TOURNAMENT MATCH. THE CARD IS LOCKED.";return false;
 }
 const auto title_class=UniverseTitleClass(choice.title);
 const bool third=lease.show==4 || (lease.show==5 && UniverseTitleOwningBrands(choice.title)==4);
 const bool smackdown=lease.show==2 || (lease.show==5 && UniverseTitleBrand(choice.title)==1);
 const uint8_t category=title_class==0?(third?24:smackdown?14:11):title_class==1?(third?25:15):
                        title_class==3?(smackdown?13:10):(smackdown?12:9);
 std::memcpy(record,current.preview.data(),kRecord);
 WriteBookedStakes(record,choice,category);
 if(participant_only && choice.kind==StakesKind::NonTitle && !(current.original[4]&1) &&
    current.original[5]!=kNativeContenderChallenge)record[5]=current.original[5];
 std::optional<BookedStakes> previous;
 std::optional<SavedCardOrder> previous_card;
 const auto key=StakesKey(lease);
 {
  std::lock_guard stakes_lock(stakes_mutex);
  auto [entry,added]=booked_stakes.try_emplace(key);
  if(!added)previous=entry->second;
  if(!entry->second.baseline[3])entry->second.baseline=current.original;
  entry->second.choice=choice;
  entry->second.confirmed_manual=draft.confirmed_manual;
  std::memcpy(entry->second.record.data(),record,kRecord);
  previous_card=saved_card_order;
  auto baseline=card.data;
  std::memcpy(baseline.data()+slot*kRecord,current.original.data(),kRecord);
  if(previous_card && previous_card->day==lease.day && previous_card->show==lease.show &&
     previous_card->count==card.count)baseline=previous_card->baseline;
  saved_card_order=SavedCardOrder{lease.day,lease.show,card.count,card.native_count,baseline,card.data};
 }
 if(!SaveBookedStakes(lease.day)){
  std::lock_guard stakes_lock(stakes_mutex);
  if(previous)booked_stakes[key]=*previous;
  else booked_stakes.erase(key);
  saved_card_order=std::move(previous_card);
  notice="COULD NOT SAVE MATCH STAKES. TRY AGAIN.";
  return false;
 }
 card.preserve_prepared=true;
 RestorePlayedCard(b,card);
 completed_cards[{lease.show,lease.day}]=card;
 if(card.weekly_slot>=0)weekly_card_days[card.weekly_slot]=lease.day;
 for(auto& [object,prior]:protected_bookers)
  if(prior.day==lease.day && prior.show==lease.show && prior.count==card.count)prior=card;
 // The VS preview owns this frame. Refresh only from the actual match-list update.
 pending_stakes_card_refresh=CardMenuRefresh{lease.day,lease.show,lease.week,lease.slot};
 UniversePpvBeforeSave(b);
 PublishStakesBanner(ctx,b,choice,record,key);
 UNIVERSE_LOG_INFO("Universe match stakes: updated card day {} show {} slot {} kind {} title {}",
                   lease.day,lease.show,slot,unsigned(choice.kind),choice.title);
 return true;
}

bool ActiveStakesEligible(PPCContext& c,uint8_t* b,const ActiveStakes& active,unsigned count){
 const auto choice=active.choice;
 if(choice.kind==StakesKind::NonTitle)return true;
 const auto hosts=StakesHosts(active.card);
 const auto people=std::span(active.participants).first(count);
 const auto title_ok=[&](uint32_t title){
  if(!(UniverseTitleOwningBrands(title)&hosts))return false;
  return std::all_of(people.begin(),people.end(),[&](auto id){
   const auto home=UniverseTitleRosterHome(c,b,id);
   return home<3 && (hosts&(1u<<home)) && UniverseTitleRosterAllows(c,b,id,title);
  });
 };
 if(!title_ok(choice.title))return false;
 const auto holders=UniverseTitleHolderIds(c,b,choice.title);
 const bool vacant=UniverseTitleVacant(c,b,choice.title);
 const auto includes=[&](auto id){return std::find(people.begin(),people.end(),id)!=people.end();};
 if(choice.kind==StakesKind::WinnerTakesAll){
  const auto second=UniverseTitleHolderIds(c,b,choice.second);
  return count==2 && title_ok(choice.second) && !vacant && !UniverseTitleVacant(c,b,choice.second) &&
         second[0]!=holders[0] && includes(holders[0]) && includes(second[0]);
 }
 if(UniverseTitleTag(choice.title)){
  if(!std::all_of(active.teams.begin(),active.teams.end(),[&](const auto& pair){
   return UniverseTitlePairAllows(c,b,pair[0],pair[1],choice.title);
  }))return false;
  if(choice.kind==StakesKind::Championship){
   const auto champion=UniverseRankKey(holders[0],holders[1]);
   return (vacant || champion==active.teams[0] || champion==active.teams[1]) &&
    std::all_of(active.teams.begin(),active.teams.end(),[&](const auto& pair){
     return UniverseCanRegisterChampionshipTeam(b,pair[0],pair[1]);
    });
  }
  if(!std::all_of(active.teams.begin(),active.teams.end(),[&](const auto& pair){
   return UniverseCanRegisterChampionshipTeam(b,pair[0],pair[1]);
  }))return false;
 }
 if(choice.kind==StakesKind::Championship)return vacant || includes(holders[0]);
 if(vacant || includes(holders[0]) || includes(holders[1]))return false;
 return std::none_of(people.begin(),people.end(),[&](auto id){
  return UniverseBrandHasEarnedShot(c,b,choice.title,UniverseTitleRosterHome(c,b,id));
 });
}

ActiveStakes ReadActiveStakes(PPCContext& ctx,uint8_t* b,const ManualResultLease& card){
 // A native preview can briefly expose a pending copy after the result was saved.
 if(card.active){
  std::lock_guard lock(g_mutex);
  const auto saved=completed_cards.find({card.show,card.day});
  if(saved!=completed_cards.end() && card.slot<saved->second.count){
   const auto* finished=saved->second.data.data()+card.slot*kRecord;
   std::array<uint8_t,kRecord> candidate;
   std::memcpy(candidate.data(),b+card.record,kRecord);
   candidate[1]=finished[1];
   candidate[4]=finished[4];
   if(finished[3]==2 && UniverseSameResultMatch(finished,candidate.data()))return {};
  }
 }
 const auto choice=FindBookedStakes(b,card);
 if(!choice)return {};
 ActiveStakes active{card,*choice};
 active.vacant=choice->kind==StakesKind::Championship && UniverseTitleVacant(ctx,b,choice->title);
 std::array<uint32_t,6> teams{};
 unsigned count=0;
 if(!ReadBookedStakesLineup(b+card.record,count,active.participants,teams))return {};
 const bool valid_pairs=!UniverseTitleTag(choice->title) ||
    TagStakesPairs(std::span(active.participants).first(count),std::span(teams).first(count),active.teams);
 bool consent=true;
 if(choice->kind==StakesKind::Contender){
  const auto manual=ManualContenderConflicts(ctx,b,choice->title,std::span(active.participants).first(count));
  std::lock_guard lock(stakes_mutex);
  const auto booked=booked_stakes.find(StakesKey(card));
  if(booked!=booked_stakes.end())for(unsigned i=0;i<manual.size();++i)
   if(manual[i][0]<512 && manual[i]!=booked->second.confirmed_manual[i])consent=false;
 }
 if(consent && valid_pairs && ActiveStakesEligible(ctx,b,active,count))return active;
 active.choice={StakesKind::NonTitle};
 active.vacant=false;
 std::lock_guard card_lock(g_mutex);
 WriteBookedStakes(b+card.record,active.choice,4);
 const auto refresh=[&](auto& saved){
  if(saved.day==card.day && saved.show==card.show && card.slot<saved.count)
   WriteBookedStakes(saved.data.data()+card.slot*kRecord,active.choice,4);
 };
 if(auto saved=completed_cards.find({card.show,card.day});saved!=completed_cards.end())refresh(saved->second);
 for(auto& [object,saved]:protected_bookers)refresh(saved);
 {
  std::lock_guard lock(stakes_mutex);
  const auto booked=booked_stakes.find(StakesKey(card));
  if(booked!=booked_stakes.end()){
   booked->second.choice=active.choice;
   std::memcpy(booked->second.record.data(),b+card.record,kRecord);
   if(saved_card_order && saved_card_order->day==card.day && saved_card_order->show==card.show &&
      card.slot<saved_card_order->count)
    std::memcpy(saved_card_order->ordered.data()+card.slot*kRecord,booked->second.record.data(),kRecord);
  }
 }
 if(!SaveBookedStakes(card.day))
  REXLOG_WARN("Universe match stakes: could not persist invalidation for day {} slot {}",card.day,card.slot);
 UNIVERSE_LOG_INFO("Universe match stakes: invalidated title {} on day {} slot {}; match will be non-title",
                   choice->title,card.day,card.slot);
 return active;
}

bool CommitMatchStakes(PPCContext& ctx,uint8_t* b,uint32_t setup,const ManualResultLease& card){
 {
  std::lock_guard lock(stakes_mutex);
  active_stakes={};
 }
 auto active=ReadActiveStakes(ctx,b,card);
 if(!active.card.active)return false;
 const auto choice=active.choice;
 const auto selected_people=active.participants;
 active.setup=setup;
 active.participants.fill(512);
 active.belts.fill(255);
 unsigned matched=0;
 std::array<uint32_t,6> live_people{},live_teams{};
 for(unsigned i=0;i<active.participants.size();++i){
  const auto wrestler=setup+i*kSetupWrestlerStride;
  const auto appearance=Read(b,wrestler+440);
  if(appearance==51200 || Read(b,wrestler+432)!=0)continue;
  auto who=ctx;
  who.r3.u64=appearance;
  sub_828B7028(who,b);
  const auto id=who.r3.u32;
  const auto selected_slot=std::find(selected_people.begin(),selected_people.end(),id);
  if(id>=512 || selected_slot==selected_people.end() ||
     std::find(active.participants.begin(),active.participants.end(),id)!=active.participants.end())return false;
  active.participants[i]=id;
  live_people[matched]=id;
  live_teams[matched]=b[wrestler+437];
  ++matched;
 }
 if(matched!=std::count_if(selected_people.begin(),selected_people.end(),[](auto id){return id<512;}))return false;
 if(UniverseTitleTag(choice.title)){
  const auto selected_teams=active.teams;
  if(!TagStakesPairs(std::span(live_people).first(matched),std::span(live_teams).first(matched),active.teams))return false;
  if(std::find(selected_teams.begin(),selected_teams.end(),active.teams[0])==selected_teams.end())return false;
 }
 if(choice.kind==StakesKind::Championship || choice.kind==StakesKind::WinnerTakesAll){
  const auto first=UniverseTitleHolderIds(ctx,b,choice.title)[0];
  auto slot=std::find(active.participants.begin(),active.participants.end(),first);
  if(first>=512)slot=std::find_if(active.participants.begin(),active.participants.end(),[](auto id){return id<512;});
  if(slot==active.participants.end())return false;
  active.belts[slot-active.participants.begin()]=choice.title;
  if(choice.kind==StakesKind::WinnerTakesAll){
   const auto other=UniverseTitleHolderIds(ctx,b,choice.second)[0];
   const auto second=std::find(active.participants.begin(),active.participants.end(),other);
   if(other>=512 || second==active.participants.end() || slot==second)return false;
   active.belts[second-active.participants.begin()]=choice.second;
  }
 }
 for(unsigned i=0;i<active.belts.size();++i)b[setup+i*kSetupWrestlerStride+kSetupTitleAtStake]=uint8_t(active.belts[i]);
 auto recalculate=ctx;
 sub_828BB418(recalculate,b);
 const auto primary=Read(b,setup+kSetupTitleSummary);
 if(choice.kind==StakesKind::WinnerTakesAll && primary==choice.second){
  active.choice.title=choice.second;
  active.choice.second=choice.title;
 }
 if(primary<14 && b[setup+kSetupSpecialMatchRule]==0)b[setup+kSetupTitlePresentation]=0;
 {
  std::lock_guard lock(stakes_mutex);
  active_stakes=active;
 }
 UNIVERSE_LOG_INFO("Universe match stakes: day {} show {} slot {} kind {} belts {} / {}",
                   card.day,card.show,card.slot,int(choice.kind),active.choice.title,active.choice.second);
 if(active.vacant)UNIVERSE_LOG_INFO("Universe vacant title presentation: title {} setup title {} intro state {}",
                                    choice.title,primary,b[setup+kSetupTitlePresentation]);
 return true;
}

StakesResult PrepareStakesRecord(uint8_t* b,const ManualResultLease& card,const ActiveStakes& active){
 if(!SameCard(active.card,card) || b[card.record+3]!=1)return {};
 auto* record=b+card.record;
 StakesResult result{active,{record[1],record[4],record[5]}};
 const auto choice=active.choice;
 const bool title=choice.kind==StakesKind::Championship || choice.kind==StakesKind::WinnerTakesAll;
 record[1]=title?uint8_t(choice.title):255;
 record[4]=uint8_t((record[4]&~1u)|unsigned(title));
 // Route the manual contender award after native result processing. Native
 // category 10 iterates winners and is not safe for every stipulation.
 if(!title)record[5]=4;
 return result;
}

StakesResult PrepareStakesResult(PPCContext&,uint8_t* b,const ManualResultLease& card){
 std::lock_guard lock(stakes_mutex);
 return PrepareStakesRecord(b,card,active_stakes);
}

bool FinishStakesResult(PPCContext& ctx,uint8_t* b,const ManualResultLease& card,const StakesResult& result){
 if(!result.stakes.card.active)return false;
 auto* record=b+card.record;
 bool same_lineup=record[2]>=2 && record[2]<=6;
 auto unmatched=result.stakes.participants;
 for(unsigned i=0;same_lineup && i<record[2];++i){
  const auto member=record+16+i*12;
  if(member[2])continue;
  const auto id=uint32_t(member[0])*256+member[1];
  const auto match=std::find(unmatched.begin(),unmatched.end(),id);
  if(id>=512 || match==unmatched.end())same_lineup=false;
  else *match=512;
 }
 same_lineup&=std::all_of(unmatched.begin(),unmatched.end(),[](auto id){return id==512;});
 if(record[3]==2){
  std::lock_guard lock(stakes_mutex);
  active_stakes={};
 }
 if(record[3]!=2 || !same_lineup){
  record[1]=result.original[0];
  record[4]=result.original[1];
  record[5]=result.original[2];
  return false;
 }
 const auto choice=result.stakes.choice;
 const bool championship=choice.kind==StakesKind::Championship || choice.kind==StakesKind::WinnerTakesAll;
 record[1]=championship?uint8_t(choice.title):255;
 record[4]=uint8_t((record[4]&~1u)|unsigned(championship));
 // Category 10 is replayed by the native show-results pass. Retaining it
 // would let that pass re-award an opportunity the player already overrode.
 if(!championship)record[5]=4;
 if(championship){
  if(choice.kind==StakesKind::WinnerTakesAll &&
     std::count_if(result.stakes.participants.begin(),result.stakes.participants.end(),[&](auto id){
      return id<512 && UniverseRankMatchOutcome(record,UniverseRankKey(id))==1;
     })!=1)return true;
  if(UniverseTitleTag(choice.title))for(const auto& team:result.stakes.teams){
   if(UniverseRankMatchOutcome(record,team)!=1)continue;
   if(!UniverseRegisterChampionshipTeam(ctx,b,team[0],team[1])){
    REXLOG_ERROR("Universe match stakes: could not register winning team {} / {}",team[0],team[1]);
    WriteBookedStakes(record,{StakesKind::NonTitle},4);
    return false;
   }
   break;
  }
  auto settle=ctx;
  settle.r3.u64=card.record;
  sub_825B7EB0(settle,b);
  settled_stakes={card.record,choice.title};
  if(choice.kind==StakesKind::WinnerTakesAll){
   const auto scratch=ctx.r1.u32-128;
   std::memcpy(b+scratch,record,kRecord);
   b[scratch+1]=uint8_t(choice.second);
   settle=ctx;
   settle.r1.u64=ctx.r1.u32-256;
   settle.r3.u64=scratch;
   sub_825B7EB0(settle,b);
  }
 }
 return true;
}

void AwardStakesResult(PPCContext& ctx,uint8_t* b,const StakesResult& result){
 const auto& active=result.stakes;
 if(active.vacant){
  const auto title=active.choice.title;
  const auto champion=UniverseTitleHolderIds(ctx,b,title)[0];
  if(champion<512 && UniverseRankMatchOutcome(b+active.card.record,UniverseRankKey(champion))==1)
   UniverseRosterEnrollCrownedChampion(ctx,b,champion,title);
  return;
 }
 if(active.choice.kind!=StakesKind::Contender)return;
 UniverseRankEntry winner{512,512};
 unsigned count=0;
 const auto check=[&](auto entry){
  if(entry[0]<512 && UniverseRankMatchOutcome(b+active.card.record,entry)==1){winner=entry;++count;}
 };
 if(UniverseTitleTag(active.choice.title))for(const auto& team:active.teams)check(team);
 else for(const auto id:active.participants)check(UniverseRankKey(id));
 if(count!=1)return;
 const auto key=StakesKey(active.card);
 {
  std::lock_guard lock(stakes_mutex);
  pending_contender_awards[key]={active.choice.title,winner};
 }
 SaveBookedStakes(active.card.day);
 if(AwardBookedContender(ctx,b,active.choice.title,winner)){
  {
   std::lock_guard lock(stakes_mutex);
   pending_contender_awards.erase(key);
  }
  SaveBookedStakes(active.card.day);
 }
}

bool PrepareStakesVictory(PPCContext& ctx,uint8_t* b,uint32_t scene){
 ActiveStakes active;
 {
  std::lock_guard lock(stakes_mutex);
  active=active_stakes;
 }
 if(!active.setup || active.setup!=Read(b,kNativeMatchSetup))return false;
 const auto universe=Universe(b);
 const auto winner=Read(b,scene+kVictoryWinnerSlot);
 if(!universe || active.card.day!=Read(b,universe+23696) ||
    winner>=active.participants.size() || active.participants[winner]>=512)return false;
 const auto choice=active.choice;
 if(choice.kind==StakesKind::WinnerTakesAll){
  const auto own=active.belts[winner];
  if(own!=choice.title && own!=choice.second)return false;
  Write(b,scene+kVictoryPrimaryTitle,own);
  Write(b,scene+kVictorySecondaryTitle,own==choice.title?choice.second:choice.title);
  Write(b,scene+kVictoryTwoTitles,1);
  return true;
 }
 if(choice.kind==StakesKind::Championship && active.vacant &&
    Read(b,active.setup+kSetupTitleSummary)==choice.title){
  Write(b,scene+kVictoryPrimaryTitle,choice.title);
  Write(b,scene+kVictorySecondaryTitle,255);
  Write(b,scene+kVictoryTwoTitles,0);
  return true;
 }
 return false;
}

VacantTitleMatch ReadVacantMatch() {
 std::lock_guard lock(vacant_title_mutex);
 return vacant_title_match;
}
void SetVacantMatch(VacantTitleMatch match) {
 std::lock_guard lock(vacant_title_mutex);
 vacant_title_match = match;
}

unsigned MarkVacantTitleOnSetup(PPCContext& ctx, uint8_t* b, uint32_t setup, uint32_t record) {
 const auto count = b[record + 2];
 if (count < 2 || count > 6) return 0;
 const auto title = b[record + 1];
 uint32_t title_field = 0;
 std::array<bool, 6> matched{};
 unsigned expected = 0;
 unsigned contenders = 0;
 for (unsigned j = 0; j < count; ++j) expected += b[record + 18 + j * 12] == 0;
 for (unsigned i = 0; i < 6; ++i) {
  const auto wrestler = setup + i * kSetupWrestlerStride;
  const auto appearance = Read(b, wrestler + 440);
  if (appearance == 51200 || Read(b, wrestler + 432) != 0) continue;
  // The in-ring setup stores an appearance key and, for some modded slots,
  // a separate raw ID. The key is what the native live result decodes.
  auto query = ctx;
  query.r3.u64 = appearance;
  sub_828B7028(query, b);
  const auto id = query.r3.u32;
  bool included = false;
  for (unsigned j = 0; j < count; ++j) {
   const auto member = record + 16 + j * 12;
   if (matched[j] || b[member + 2] != 0 || (uint32_t(b[member]) << 8 | b[member + 1]) != id) continue;
   if (!UniverseTitleGenderAllows(ctx, b, id, title)) return 0;
   matched[j] = true;
   if (!contenders) title_field = wrestler + kSetupTitleAtStake;
   contenders |= 1u << i;
   included = true;
   break;
  }
  if (!included) return 0;
 }
 if (expected < 2 || unsigned(std::popcount(contenders)) != expected) return 0;
 // The contest needs a single title entry. The adjacent byte is the belt
 // worn during entrances and must retain the wrestler's actual title.
 b[title_field] = uint8_t(title);
 return contenders;
}

void PrepareVacantTitleVictory(uint8_t* b, uint32_t scene) {
 const auto selected = ReadVacantMatch();
 if (!selected.setup || selected.setup != Read(b, kNativeMatchSetup) ||
     Read(b, selected.setup + kSetupTitleSummary) != selected.title) return;
 const auto universe = Universe(b);
 if (!universe || Read(b, universe + 23696) != selected.day) return;
 const auto winner = Read(b, scene + kVictoryWinnerSlot);
 if (winner >= 6 || !(selected.contenders & (1u << winner))) return;
 // Native victory data can report this belt both as retained and gained.
 // Supply the disputed belt once and let native choreography handle tag teams.
 Write(b, scene + kVictoryPrimaryTitle, selected.title);
 Write(b, scene + kVictorySecondaryTitle, 255);
 Write(b, scene + kVictoryTwoTitles, 0);
}

}

void UniverseCommitVacantTitleMatch(PPCContext& ctx, uint8_t* b) {
 SetVacantMatch({});
 const auto setup = ctx.r3.u32;
 if (uint32_t(ctx.lr) != kSelectorCommitReturn || !setup || setup != Read(b, kNativeMatchSetup)) return;
 auto mode = ctx;
 sub_825A6CD0(mode, b);
 const auto universe = Read(b, kUniverseModeObject);
 const auto data=Universe(b);
 if (!mode.r3.u32 || !universe || !data) return;
 const auto slot = Read(b, universe + 24);
 const auto day = Read(b,data+23696);
 std::optional<BookedStakesKey> launch;
 {
  std::lock_guard lock(stakes_mutex);
  launch=std::exchange(launching_stakes,std::nullopt);
 }
 if(launch && std::get<0>(*launch)==day){
  const auto booked=CaptureManualResult(ctx,b,std::get<2>(*launch));
  if(booked.active && StakesKey(booked)==*launch && CommitMatchStakes(ctx,b,setup,booked)){
   Write(b,universe+24,booked.slot);
   return;
  }
 }
 const auto card = CaptureManualResult(ctx, b, slot);
 if(CommitMatchStakes(ctx,b,setup,card))return;
 if (!card.active || b[card.record + 3] != 1 || !(b[card.record + 4] & 1)) return;
 const auto title = b[card.record + 1];
 if (title >= 14 || UniverseTitleEnabled(title) != 1 || !UniverseTitleVacant(ctx, b, title)) return;
 const auto contenders = MarkVacantTitleOnSetup(ctx, b, setup, card.record);
 if (!contenders) {
  REXLOG_WARN("Universe vacant title {}: day {} slot {} could not match live wrestlers to card", title, card.day, slot);
  return;
 }
 auto title_setup = ctx;
 sub_828BB418(title_setup, b);
 const auto live_title = Read(b, setup + kSetupTitleSummary);
 if (live_title == title) {
  // The first native pass classified the vacant match as untitled. On normal
  // rules a valid title leaves this byte at its initial value of zero, which
  // tells the stage loader to load the belt's native presentation.
  if (b[setup + kSetupSpecialMatchRule] == 0 && b[setup + kSetupTitlePresentation] == 2)
   b[setup + kSetupTitlePresentation] = 0;
  SetVacantMatch({setup, card.day, title, contenders});
 }
 UNIVERSE_LOG_INFO("Universe vacant title {}: day {} show {} slot {} committed title {} ({} contenders)",
             title, card.day, card.show, slot, live_title, std::popcount(contenders));
}

void RetryContenderAwards(PPCContext& ctx,uint8_t* b){
 const auto data=Universe(b);
 if(!data || !Enabled())return;
 std::map<BookedStakesKey,PendingContenderAward> pending;
 {
  std::lock_guard lock(stakes_mutex);
  const auto now=std::chrono::steady_clock::now();
  if(pending_contender_awards.empty() || now<next_contender_retry)return;
  next_contender_retry=now+std::chrono::seconds(2);
  pending=pending_contender_awards;
 }
 const auto day=Read(b,data+23696);
 // Keep the recovery record even if the current day's card was replaced.
 SaveBookedStakes(day);
 bool changed=false;
 for(const auto& [key,award]:pending){
  if(!AwardBookedContender(ctx,b,award.title,award.winner))continue;
  std::lock_guard lock(stakes_mutex);
  changed|=pending_contender_awards.erase(key)!=0;
 }
 if(changed)SaveBookedStakes(day);
}

void RoutePlayedMatchStakes(PPCContext& ctx,uint8_t* b){
 const auto universe=Read(b,kUniverseModeObject);
 const auto data=Universe(b);
 if(!universe || !data)return;
 ActiveStakes active;
 {
  std::lock_guard lock(stakes_mutex);
  active=active_stakes;
 }
 if(!active.setup || active.setup!=Read(b,kNativeMatchSetup) || active.card.day!=Read(b,data+23696))return;
 const auto card=CaptureManualResult(ctx,b,active.card.slot);
 if(!SameCard(active.card,card) || !FindBookedStakes(b,card))return;
 // In custom-match mode the result dispatcher normally uses the first
 // unplayed slot. An explicit stakes edit belongs to its booked match.
 Write(b,universe+24,card.slot);
 Write(b,universe+28,0);
}

void UniverseMatchStakesRetryAwards(PPCContext& ctx,uint8_t* b){RetryContenderAwards(ctx,b);}

void UniverseMatchStakesCardTick(PPCContext& ctx,uint8_t* b,uint32_t screen,uint32_t slot){
 if(!screen || slot>=kUniversePpvMax || !Enabled())return;
 bool lookup=false,tournament=false;
 {
  std::lock_guard lock(stakes_mutex);
  lookup=!StakesSelectorVisible() || stakes_screen!=screen || stakes_slot!=slot;
  tournament=stakes_tournament_locked;
 }
 if(lookup){
  const auto active=CaptureManualResult(ctx,b,slot);
  tournament=active.active && !UniverseTournamentCardLabel(active.day,active.show,b+active.record).empty();
 }
 std::optional<StakesChoice> pending;
 StakesSelection accepted;
 bool entered=false,open=false;
 {
  std::lock_guard lock(stakes_mutex);
  if(stakes_departing && stakes_screen==screen)return;
  stakes_departing=false;
  if(stakes_screen && (stakes_screen!=screen || stakes_slot!=slot))preview_stakes_edit.reset();
  entered=!StakesSelectorVisible() || stakes_screen!=screen || stakes_slot!=slot;
  if(entered){
   if(!StakesSelectorVisible() || stakes_screen!=screen)
    UNIVERSE_LOG_INFO("Universe match stakes: active card {:08X} slot {}",screen,slot);
   stakes_draft={};
   stakes_preview_banner={};
   stakes_pending.reset();
   stakes_request=false;
   stakes_release=false;
  }
  stakes_tournament_locked=tournament;
  if(tournament){
   stakes_draft={};
   stakes_pending.reset();
   stakes_request=stakes_release=false;
  }
  stakes_screen=screen;
  stakes_slot=slot;
  stakes_last_frame=std::chrono::steady_clock::now();
  pending=std::exchange(stakes_pending,std::nullopt);
  if(pending)accepted=std::exchange(stakes_draft,{});
  open=!pending && std::exchange(stakes_request,false);
 }
 if(tournament)return;
 if(entered){
  std::optional<StakesChoice> staged;
  {
   std::lock_guard lock(stakes_mutex);
   if(participant_edit && participant_edit->full)staged=participant_edit->choice;
   else if(preview_stakes_edit)staged=preview_stakes_edit->choice;
  }
  if(staged){
   StakesSelection preview;
   if(PopulateMatchStakes(ctx,b,slot,preview) &&
      std::find(preview.options.begin(),preview.options.end(),*staged)!=preview.options.end()){
    WriteBookedStakes(preview.preview.data(),*staged,preview.preview[5]);
    PublishStakesBanner(ctx,b,*staged,preview.preview.data(),StakesKey(preview.card));
   }
  }else LoadStakesBanner(ctx,b,slot);
 }
 if(!pending && !open)return;
 if(pending){
  if(pending->kind==StakesKind::Keep)return;
  if(pending->kind==StakesKind::Contender){
   const auto manual=ManualContenderConflicts(ctx,b,pending->title,accepted.people);
   if(accepted.confirmed_manual!=manual && std::any_of(manual.begin(),manual.end(),[](auto entry){return entry[0]<512;})){
    accepted.confirmed_manual=manual;
    accepted.options={*pending,{}};
    accepted.popup.rows={"CONFIRM #1 CONTENDER MATCH","CANCEL"};
    accepted.popup.focus=1;
    accepted.popup.notice="A DIFFERENT WINNER WILL REPLACE YOUR MANUALLY SELECTED #1 CONTENDER.";
    std::lock_guard lock(stakes_mutex);
    stakes_draft=std::move(accepted);
    return;
   }
  }
  auto preview=accepted.preview;
  const auto key=StakesKey(accepted.card);
  {
   std::lock_guard lock(stakes_mutex);
   if(participant_edit && participant_edit->full && participant_edit->key==key){
    participant_edit->choice=pending;
    participant_edit->confirmed_manual=accepted.confirmed_manual;
   }else preview_stakes_edit=PreviewStakesEdit{std::move(accepted),*pending};
  }
  WriteBookedStakes(preview.data(),*pending,preview[5]);
  PublishStakesBanner(ctx,b,*pending,preview.data(),key);
  UNIVERSE_LOG_INFO("Universe match stakes: pending SAVE day {} show {} slot {} kind {} title {}",
                    std::get<0>(key),std::get<1>(key),std::get<2>(key),unsigned(pending->kind),pending->title);
  return;
 }
 StakesSelection draft;
 if(!PopulateMatchStakes(ctx,b,slot,draft)){
  draft.options={{}};
  draft.popup.rows={"KEEP CURRENT STAKES"};
  if(draft.popup.notice.empty())draft.popup.notice="NO ELIGIBLE STAKES FOR THESE PICKS. CHECK THE WRESTLERS AND MATCH TYPE.";
 }
 std::lock_guard lock(stakes_mutex);
 UNIVERSE_LOG_INFO("Universe match stakes card: screen {:08X} day {} show {} slot {} rule {} picks {}/{}/{}/{} choices {}",
                   screen,draft.card.day,draft.card.show,draft.card.slot,draft.original[0],
                   draft.people[0],draft.people[1],draft.people[2],draft.people[3],draft.options.size());
 stakes_draft=std::move(draft);
}

bool UniverseBeginCardParticipantEdit(PPCContext& ctx,uint8_t* b,uint32_t slot,bool full){
 const auto lease=CaptureManualResult(ctx,b,slot);
 if(!lease.active || b[lease.record+3]!=1)return false;
 std::lock_guard lock(stakes_mutex);
 participant_edit=CardPreviewEdit{StakesKey(lease),full};
 participant_notice.clear();
 return true;
}

void UniverseCancelCardParticipantEdit(){
 std::lock_guard lock(stakes_mutex);
 participant_edit.reset();
}

std::string UniverseCardParticipantNotice(){
 std::lock_guard lock(stakes_mutex);
 return std::chrono::steady_clock::now()<participant_notice_until?participant_notice:std::string{};
}

static std::string FullEditStakesRemovalNotice(PPCContext& ctx,uint8_t* b,const uint8_t* record,StakesChoice choice){
 unsigned count=0;
 std::array<uint32_t,6> people{},sides{};
 const bool contender=choice.kind==StakesKind::Contender;
 if(!ReadBookedStakesLineup(record,count,people,sides))
  return contender?"#1 CONTENDER REMOVED: THIS MATCH TYPE IS INELIGIBLE.":
                   "TITLE REMOVED: THIS MATCH TYPE IS INELIGIBLE.";

 const bool tag=count==4 && std::count(sides.begin(),sides.begin()+count,sides[0])==2;
 if(tag!=UniverseTitleTag(choice.title) || (choice.kind==StakesKind::WinnerTakesAll && count!=2))
  return contender?"#1 CONTENDER REMOVED: THIS MATCH TYPE IS INELIGIBLE.":
                   "TITLE REMOVED: THIS MATCH TYPE IS INELIGIBLE.";

 const auto missing_champion=[&](uint32_t belt){
  const auto holders=UniverseTitleHolderIds(ctx,b,belt);
  const auto end=people.begin()+count;
  return (holders[0]<512 && std::find(people.begin(),end,holders[0])==end) ||
         (tag && holders[1]<512 && std::find(people.begin(),end,holders[1])==end);
 };
 if(!contender && (missing_champion(choice.title) ||
    (choice.kind==StakesKind::WinnerTakesAll && missing_champion(choice.second))))
  return "TITLE REMOVED: THE DEFENDING CHAMPION IS NOT IN THE MATCH.";

 return contender?"#1 CONTENDER REMOVED: THE EDITED MATCH IS INELIGIBLE.":
                  "TITLE REMOVED: THE EDITED MATCH IS INELIGIBLE.";
}

static bool CommitCardParticipantPreview(PPCContext& ctx,uint8_t* b,uint32_t slot,bool explicit_save=false){
 std::optional<CardPreviewEdit> target;
 {
  std::lock_guard lock(stakes_mutex);
  target=participant_edit;
 }
 if(!target)return false;
 if(target->full!=explicit_save)return false;
 const auto lease=CaptureManualResult(ctx,b,slot);
 if(!lease.active || StakesKey(lease)!=target->key){
  std::lock_guard lock(stakes_mutex);
  participant_edit.reset();
  return false;
 }
 StakesSelection selected;
 const bool has_stakes=PopulateMatchStakes(ctx,b,slot,selected);
 if(!selected.card.active || b[lease.record+3]!=1)return false;
 if(target->full){
  if(!FullCardPreviewRecord(ctx,b,selected.original,selected.preview))return false;
 }else if(!has_stakes && !MatchStakesPreviewRecord(
     b,Read(b,kStakesSelectionManager),selected.original,selected.preview))return false;
 if(!target->full && (selected.original==selected.preview ||
     selected.preview[0]!=selected.original[0] || selected.preview[2]!=selected.original[2]))return false;
 if(target->full && selected.original==selected.preview && !target->choice)return true;
 auto requested=target->choice?target->choice:FindBookedStakes(b,lease);
 if(!requested && selected.original[1]<14){
  if(selected.original[4]&1)requested=StakesChoice{StakesKind::Championship,selected.original[1]};
  else if(selected.original[5]==kNativeContenderChallenge)
   requested=StakesChoice{StakesKind::Contender,selected.original[1]};
 }
 auto choice=requested.value_or(StakesChoice{StakesKind::NonTitle});
 const bool invalid=choice.kind!=StakesKind::NonTitle &&
     std::find(selected.options.begin(),selected.options.end(),choice)==selected.options.end();
 const auto removal_notice=invalid && target->full?
     FullEditStakesRemovalNotice(ctx,b,selected.preview.data(),choice):std::string{};
 if(invalid)choice={StakesKind::NonTitle};
 if(choice.kind==StakesKind::Contender){
  std::lock_guard lock(stakes_mutex);
  const auto previous=booked_stakes.find(target->key);
  if(target->choice)selected.confirmed_manual=target->confirmed_manual;
  else if(previous!=booked_stakes.end())selected.confirmed_manual=previous->second.confirmed_manual;
 }
 std::string notice;
 const bool committed=ApplyBookedStakes(ctx,b,slot,selected,choice,notice,true,target->full);
 {
  std::lock_guard lock(stakes_mutex);
  if(!target->full)participant_edit.reset();
  else if(committed && participant_edit)participant_edit->choice.reset();
  if(!committed || !removal_notice.empty()){
   participant_notice=committed?removal_notice:"COULD NOT SAVE MATCH CHANGES. TRY AGAIN.";
   participant_notice_until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  }
 }
 UNIVERSE_LOG_INFO("Universe match edit: confirmed preview day {} show {} slot {} full {} saved {} removed stakes {}",
                   lease.day,lease.show,lease.slot,target->full,committed,invalid);
 return committed;
}
bool UniverseSaveCustomCardPreview(PPCContext& ctx,uint8_t* b,uint32_t slot){
 return CommitCardParticipantPreview(ctx,b,slot,true);
}

bool UniverseHasPendingPreviewStakes(){
 std::lock_guard lock(stakes_mutex);
 return preview_stakes_edit.has_value();
}

bool UniverseSavePendingPreviewStakes(PPCContext& ctx,uint8_t* b,uint32_t slot){
 std::optional<PreviewStakesEdit> edit;
 {
  std::lock_guard lock(stakes_mutex);
  edit=preview_stakes_edit;
 }
 if(!edit)return true;
 std::string notice="THE MATCH HAS CHANGED. GO BACK AND SELECT IT AGAIN.";
 const bool saved=ApplyBookedStakes(ctx,b,slot,edit->match,edit->choice,notice);
 std::lock_guard lock(stakes_mutex);
 if(saved)preview_stakes_edit.reset();
 else{
  participant_notice=std::move(notice);
  participant_notice_until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 }
 return saved;
}

void UniverseDiscardPendingPreviewStakes(){
 std::lock_guard lock(stakes_mutex);
 preview_stakes_edit.reset();
 if(participant_edit && participant_edit->full)participant_edit->choice.reset();
}

static void PublishMatchCardRows(uint8_t* b,uint32_t screen,const UniverseProtectedCard& card){
 const auto cache=UniverseMenuRecordCache(screen);
 const auto capacity=cache==screen+3984?8u:kUniversePpvMax;
 for(uint32_t slot=0;slot<std::min(card.count,capacity);++slot){
  const auto* source=card.data.data()+slot*kRecord;
  auto* row=b+cache+slot*kRecord;
  std::memcpy(row,source,kRecord);
  // Native display records group entrants by side. A raw card record can
  // interleave them, and the menu renders teammates in adjacent slots.
  if(row[3]!=1 || row[2]<4 || row[2]>6)continue;
  const auto count=row[2];
  std::array<unsigned,2> wrestlers{};
  bool two_sides=true;
  for(unsigned i=0;i<count;++i){
   const auto* entrant=source+16+i*12;
   if(entrant[3]>=wrestlers.size()){two_sides=false;break;}
   if(!entrant[2])++wrestlers[entrant[3]];
  }
  if(!two_sides || wrestlers[0]<2 || wrestlers[1]<2)continue;
  unsigned output=0;
  for(unsigned side=0;side<2;++side)for(unsigned i=0;i<count;++i){
   const auto* entrant=source+16+i*12;
   if(entrant[3]==side)std::memcpy(row+16+12*output++,entrant,12);
  }
 }
 Write(b,screen+840,0xFFFFFFFF);
}

void UniverseRefreshMatchStakesCardMenu(PPCContext& ctx,uint8_t* b,uint32_t screen){
 std::lock_guard lock(g_mutex);
 if(!pending_stakes_card_refresh)return;
 const auto pending=*pending_stakes_card_refresh;
 pending_stakes_card_refresh.reset();
 const auto current=CaptureManualResult(ctx,b,pending.slot);
 if(!current.active || current.day!=pending.day || current.show!=pending.show ||
    current.week!=pending.week)return;
 const auto card=ReadResultCard(b,current.show,current.week,current.day);
 if(!card.address || pending.slot>=card.count || card.count>kUniversePpvMax ||
    current.record!=card.address+pending.slot*kRecord)return;
 PublishMatchCardRows(b,screen,card);
}

void UniverseMatchStakesPreviewFrame(PPCContext& ctx,uint8_t* b,uint32_t bar){
 if(!bar || !Enabled())return;
 const auto universe=Read(b,kUniverseModeObject);
 const auto slot=universe?Read(b,universe+24):kUniversePpvMax;
 if(slot>=kUniversePpvMax || !Read(b,0x82EDE628))return;
 auto mode=ctx;
 sub_825A6CD0(mode,b);
 if(!mode.r3.u32 || UniversePpvNativeRoadEvent(b))return;
 UniverseMatchStakesCardTick(ctx,b,bar,slot);
 CommitCardParticipantPreview(ctx,b,slot);
}

void UniverseMatchStakesLeavePreview(bool play){
 std::lock_guard lock(stakes_mutex);
 participant_edit.reset();
 preview_stakes_edit.reset();
 if(!StakesSelectorVisible())return;
 launching_stakes=play?stakes_banner_key:std::nullopt;
 stakes_departing=true;
 stakes_request=false;
 stakes_pending.reset();
 stakes_draft={};
}

void UniverseMatchStakesPreviewClosed(uint32_t bar){
 std::lock_guard lock(stakes_mutex);
 if(!bar || bar!=stakes_screen)return;
 stakes_departing=false;
 stakes_last_frame={};
 stakes_screen=0;
 stakes_preview_banner={};
 stakes_request=false;
 stakes_release=false;
 stakes_pending.reset();
 stakes_draft={};
}

UniverseMatchStakesBanner UniverseMatchStakesPreviewBanner(){
 std::lock_guard lock(stakes_mutex);
 return StakesSelectorVisible()?stakes_preview_banner:UniverseMatchStakesBanner{};
}

UniverseMatchStakesBanner UniverseMatchStakesFallbackBanner(){
 std::lock_guard lock(stakes_mutex);
 if(!StakesSelectorVisible() || (stakes_preview_banner.championship.empty() && stakes_preview_banner.suffix.empty()) ||
    std::chrono::steady_clock::now()-stakes_native_banner_at<std::chrono::milliseconds(180))
  return {};
 return stakes_preview_banner;
}

void UniverseMatchStakesNativeBannerDrawn(uint64_t revision){
 std::lock_guard lock(stakes_mutex);
 if(stakes_preview_banner.revision==revision)stakes_native_banner_at=std::chrono::steady_clock::now();
}

UniverseMatchStakesPopup UniverseMatchStakesMenu(){
 std::lock_guard lock(stakes_mutex);
 return StakesSelectorVisible() && !stakes_pending?stakes_draft.popup:UniverseMatchStakesPopup{};
}

bool UniverseMatchStakesCompletedContender(uint8_t* b,uint32_t slot,const uint8_t* record){
 if(record[3]!=2)return false;
 const auto universe=Universe(b);
 if(!universe)return false;
 const auto day=Read(b,universe+23696);
 std::lock_guard lock(stakes_mutex);
 const auto first=booked_stakes.lower_bound({day,0,0});
 for(auto entry=first;entry!=booked_stakes.end() && std::get<0>(entry->first)==day;++entry)
  if(std::get<2>(entry->first)==slot && CompletedContenderMatches(entry->second,record))return true;
 return false;
}

bool UniverseSuppressPlayedRankingReplay(uint32_t slot,uint32_t caller){
 return caller==0x825B5C64 && replayed_manual_slot==slot;
}

bool UniverseAlreadySettledPlayedTitle(uint8_t* b,uint32_t record,uint32_t belt,uint32_t caller){
 if(!record || belt>=14 || b[record+3]!=2)return false;
 const auto& result=manual_result.active?manual_result:completed_manual_result;
 if(!result.active || record!=result.record || (!manual_result.active && caller!=0x825AAD20))return false;
 const auto universe=Universe(b);
 if(!universe || Read(b,universe+23696)!=result.day)return false;
 const auto flag=1u<<belt;
 const bool duplicate=(manual_settled_belts&flag)!=0;
 manual_settled_belts|=flag;
 if(duplicate)
  UNIVERSE_LOG_INFO("Universe title settlement: skipped completed title {} day {} slot {} caller {:08X}",
                    belt,result.day,result.slot,caller);
 return duplicate;
}

bool UniverseMatchStakesSuppressSecondSettlement(uint32_t record,uint32_t belt,uint32_t caller){
 if(caller!=0x825AAD20 && caller!=0x825B5688 && caller!=0x825B577C)return false;
 if(settled_stakes!=std::pair{record,belt} || !record || belt>=14)return false;
 settled_stakes={0,255};
 return true;
}

bool UniverseReadEditableCard(PPCContext& context,uint8_t* b,UniverseCardEditSnapshot& snapshot,std::string& notice){
 const auto lease=CaptureManualResult(context,b,0);
 if(!lease.active){notice="NO ACTIVE MATCH CARD.";return false;}
 const auto card=ReadResultCard(b,lease.show,lease.week,lease.day);
 if(!card.address || !card.count){notice="NO ACTIVE MATCH CARD.";return false;}
 snapshot={card.day,card.show,card.count,card.data};
 if(card.show==5 && (PpvProtectedDate(card.day) || PpvNativeRoadDate(card.day))){
  notice="THIS EVENT'S MATCH ORDER IS PROTECTED.";
 }else if(!PendingOrder(card)){
  notice="MATCH ORDER IS LOCKED AFTER RESULTS ARE RECORDED.";
 }
 return true;
}

uint32_t UniverseRankPositionFactor(PPCContext& context,uint8_t* b,uint32_t slot,std::array<uint16_t,6>& winners){
 const auto lease=CaptureManualResult(context,b,slot);
 if(!lease.active)return 100;
 const auto card=ReadResultCard(b,lease.show,lease.week,lease.day);
 if(slot>=card.count || b[lease.record+3]!=2)return 100;
 const auto show=lease.show==5?(UniverseMinorAt(lease.day)?MatchOrderShow::Minor:MatchOrderShow::Ppv):MatchOrderShow::Major;
 const auto factor=MatchOrderPositionFactor(show,slot,card.count);
 if(factor==100)return factor;
 unsigned found=0;
 const auto* record=b+lease.record;
 for(uint32_t i=0;i<std::min<uint32_t>(record[2],6);++i){
  const auto* person=record+16+i*12;
  const auto id=uint32_t(person[0])<<8|person[1];
  if(id<512 && UniverseRankMatchOutcome(record,UniverseRankKey(id))==1)winners[found++]=uint16_t(id);
 }
 return factor;
}

std::string UniverseCardMatchType(PPCContext& context,uint8_t* b,uint8_t rule){
 if(rule==0)return "ONE ON ONE";
 if(rule==0x0D)return "TRIPLE THREAT";
 if(rule==0x0E)return "FATAL 4-WAY";
 return GameString(context,b,27400+rule);
}

std::string UniverseCardStakesLabel(PPCContext& context,uint8_t* b,uint32_t day,uint32_t show,uint32_t slot){
 std::lock_guard lock(stakes_mutex);
 const auto it=booked_stakes.find({day,show,slot});
 if(it==booked_stakes.end())return {};
 const auto& choice=it->second.choice;
 if(choice.kind==StakesKind::Contender)return "#1 CONTENDER | "+UniverseTitleName(context,b,choice.title);
 if(choice.kind==StakesKind::WinnerTakesAll)return "WINNER TAKES ALL | "+UniverseTitleName(context,b,choice.second);
 return {};
}

bool UniverseSaveCardOrder(PPCContext& context,uint8_t* b,const UniverseCardEditSnapshot& snapshot,
                           std::span<const uint8_t> order,uint32_t screen,std::string& notice){
 UniverseCardEditSnapshot current;
 if(!UniverseReadEditableCard(context,b,current,notice) || !notice.empty())return false;
 if(snapshot.day!=current.day || snapshot.show!=current.show || snapshot.count!=current.count ||
    snapshot.records!=current.records || order.size()!=current.count){
  notice="THE MATCH CARD CHANGED. REOPEN MATCH ORDER.";return false;
 }
 std::array<uint8_t,kUniversePpvMax> destination{};
 uint32_t seen=0;
 bool changed=false;
 auto card=ReadResultCard(b,current.show,(current.day/7)%4,current.day);
 for(unsigned i=0;i<order.size();++i){
  const auto source=order[i];
  if(source>=order.size() || (seen&(1u<<source))){
   notice="INVALID MATCH ORDER.";return false;
  }
  changed|=source!=i;
  seen|=1u<<source;
  destination[source]=uint8_t(i);
  std::memcpy(card.data.data()+i*kRecord,current.records.data()+source*kRecord,kRecord);
 }
 if(!changed)return true;
 card.preserve_prepared=true;
 decltype(booked_stakes) old_stakes;
 decltype(pending_contender_awards) old_awards;
 std::optional<SavedCardOrder> old_order;
 {
  std::lock_guard lock(stakes_mutex);
  old_stakes=booked_stakes;
  old_awards=pending_contender_awards;
  old_order=saved_card_order;
  const auto rekey=[&](const auto& previous,auto& entries){
   std::erase_if(entries,[&](const auto& entry){
    const auto [date,show,slot]=entry.first;
    return date==card.day && show==card.show && slot<card.count;
   });
   for(const auto& [key,value]:previous){
    const auto [date,show,slot]=key;
    if(date==card.day && show==card.show && slot<card.count)
     entries.emplace(BookedStakesKey{date,show,destination[slot]},value);
   }
  };
  rekey(old_stakes,booked_stakes);
  rekey(old_awards,pending_contender_awards);
  const bool same_card=old_order && old_order->day==card.day && old_order->show==card.show && old_order->count==card.count;
  const auto baseline=same_card?old_order->baseline:current.records;
  saved_card_order=SavedCardOrder{card.day,card.show,card.count,card.native_count,baseline,card.data};
 }
 if(!SaveBookedStakes(card.day)){
  std::lock_guard lock(stakes_mutex);
  booked_stakes=std::move(old_stakes);
  pending_contender_awards=std::move(old_awards);
  saved_card_order=std::move(old_order);
  notice="COULD NOT SAVE MATCH ORDER. TRY AGAIN.";
  REXLOG_WARN("Universe match order: save failed day {} show {}",card.day,card.show);
  return false;
 }
 {
  std::lock_guard lock(g_mutex);
  RestorePlayedCard(b,card);
  completed_cards[{card.show,card.day}]=card;
  if(card.weekly_slot>=0)weekly_card_days[card.weekly_slot]=card.day;
  for(auto& [object,prior]:protected_bookers)
   if(prior.day==card.day && prior.show==card.show && prior.count==card.count)prior=card;
 }
 if(const auto mode=Read(b,0x82EC4B50)){
  const auto slot=Read(b,mode+24);
  if(slot<card.count)Write(b,mode+24,destination[slot]);
 }
 if(screen)PublishMatchCardRows(b,screen,card);
 UniverseStoryReorder(card.day,card.show,order);
 UniversePpvBeforeSave(b);
 UNIVERSE_LOG_INFO("Universe match order: saved day {} show {} count {} main event moved from slot {} to {}",card.day,card.show,card.count,order.back(),card.count-1);
 return true;
}

bool UniverseMatchStakesAvailable(){
 std::lock_guard lock(stakes_mutex);
 return StakesSelectorVisible() && !stakes_tournament_locked;
}

void UniverseMatchStakesRequest(){
 std::lock_guard lock(stakes_mutex);
 if(StakesSelectorVisible() && !stakes_tournament_locked && stakes_draft.options.empty())stakes_request=true;
}

bool UniverseMatchStakesHoldsInput(){
 std::lock_guard lock(stakes_mutex);
 return StakesSelectorVisible() && (stakes_request || stakes_release || !stakes_draft.options.empty());
}

void UniverseMatchStakesInputReleased(){
 std::lock_guard lock(stakes_mutex);
 stakes_release=false;
}

void UniverseMatchStakesInput(int movement,bool confirm,bool keep){
 std::lock_guard lock(stakes_mutex);
 const auto size=int(stakes_draft.options.size());
 if(!StakesSelectorVisible() || !size || stakes_pending)return;
 if(movement)stakes_draft.popup.focus=(int(stakes_draft.popup.focus)+movement+size)%size;
 if(confirm || keep){
  if(confirm && !keep && stakes_draft.card.active)
   stakes_pending=stakes_draft.options[stakes_draft.popup.focus];
  else stakes_draft={};
  stakes_release=true;
 }
}

void UniverseSimulateMatchStakes(PPCContext& ctx,uint8_t* b,void (*simulate)(PPCContext&,uint8_t*)){
 const auto show=ctx.r4.u32,week=ctx.r5.u32,slot=ctx.r6.u32;
 auto before=ctx;
 ManualResultLease card;
 const auto universe=Universe(b);
 if(universe){
  const auto day=Read(b,universe+23696);
  bool edited;
  {std::lock_guard lock(stakes_mutex);edited=booked_stakes.contains({day,show,slot});}
  if(edited)card=CaptureManualResult(before,b,slot);
 }
 const auto active=card.show==show && card.week==week?ReadActiveStakes(ctx,b,card):ActiveStakes{};
 const auto result=PrepareStakesRecord(b,card,active);
 simulate(ctx,b);
 const bool success=ctx.r3.u32==1;
 const auto applied=FinishStakesResult(before,b,card,result);
 UniverseResultWritten(b,show,week,slot,success,applied?active.choice.second:255);
 if(success && applied)AwardStakesResult(before,b,result);
}
}

REX_EXTERN(__imp__sub_82331DF8);
REX_HOOK_RAW(sub_82331DF8) {
 const auto scene = ctx.r3.u32;
 auto before=ctx;
 __imp__sub_82331DF8(ctx, base);
 if(!svr2011::PrepareStakesVictory(before,base,scene))svr2011::PrepareVacantTitleVictory(base, scene);
}

REX_EXTERN(__imp__sub_825B5A98);
REX_HOOK_RAW(sub_825B5A98){
 const auto previous=std::exchange(svr2011::manual_result_dispatcher,uint32_t(ctx.lr));
 const auto previous_replay=std::exchange(svr2011::replayed_manual_slot,std::nullopt);
 svr2011::RoutePlayedMatchStakes(ctx,base);
 __imp__sub_825B5A98(ctx,base);
 svr2011::replayed_manual_slot=previous_replay;
 svr2011::manual_result_dispatcher=previous;
}
