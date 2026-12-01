#include "universe_card_limits.h"
#include "universe_edit_transaction.h"
#include "universe_card_engine.h"
#include "universe_version.h"
#include "universe_logging.h"
#include "universe_locale.h"
#include "universe_appearance.h"
#include <cctype>
#include <map>
#include <set>
#include <random>
#include "universe_titles.h"
#include "universe_title_booking_model.h"
#include "universe_result_model.h"
#include "universe_shows.h"
#include "universe_stories.h"
#include "universe_rosters.h"
#include "universe_native_editor.h"
#include "universe_match_stakes.h"
#include "universe_tournaments.h"
#include "universe_tournament_navigation.h"
#include "universe_schedule_native.h"
#include "universe_native_editor_model.h"
#include "universe_calendar_page.h"
#include "universe_ppv.h"
#include "big_roster.h"
#include "superstar_mods.h"
#include "pad_types.h"
#include "svr2011_pch.h"
#include <rex/hook.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <array>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <fstream>
#include <thread>
#include <string>
#include <vector>
#include <utility>
#include <functional>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <tuple>
#ifdef _WIN32
#include <windows.h>
#endif

REX_EXTERN(sub_82493858);
REX_EXTERN(sub_828B8038);
REX_EXTERN(sub_823D76E8);
REX_EXTERN(sub_824A12A0);
REX_EXTERN(sub_824A1960);
REX_EXTERN(sub_824A1A80);
REX_EXTERN(__imp__sub_824A1E88);
REX_EXTERN(sub_823CBCB8);
REX_EXTERN(sub_827023A0);
REX_EXTERN(__imp__sub_82493F88);
REX_EXTERN(__imp__sub_823D4008);

REX_EXTERN(sub_82498080);
REX_EXTERN(sub_8248AC48);
REX_EXTERN(__imp__sub_824965B8);
REX_EXTERN(__imp__sub_8247AFC8);
REX_EXTERN(sub_8247AFC8);
REX_EXTERN(sub_827323D8);
REX_EXTERN(__imp__sub_8247A3D8);
REX_EXTERN(__imp__sub_824796C0);
REX_EXTERN(__imp__sub_82733EF8);
REX_EXTERN(__imp__sub_82735A20);
REX_EXTERN(__imp__sub_82465728);
REX_EXTERN(sub_825B5600);
REX_EXTERN(__imp__sub_825B5700);
REX_EXTERN(sub_825A6CD0);
REX_EXTERN(__imp__sub_82498408);
REX_EXTERN(sub_82496A88);
REX_EXTERN(__imp__sub_824A3E08);
REX_EXTERN(sub_8243AF30);
REX_EXTERN(sub_8286E4B8);
REX_EXTERN(sub_8286E4C8);
REX_EXTERN(sub_8286E4D8);
REX_EXTERN(__imp__sub_825B11D8);
REX_EXTERN(sub_825AC1E8);
REX_EXTERN(sub_825B05E8);
REX_EXTERN(sub_8249CAC8);
REX_EXTERN(sub_825AC248);
REX_EXTERN(sub_825AC5D0);
REX_EXTERN(sub_825AC278);
REX_EXTERN(sub_825AC488);
REX_EXTERN(sub_825AE520);
REX_EXTERN(sub_825B6798);
REX_EXTERN(sub_828B3E88);
REX_EXTERN(sub_826AB848);
namespace svr2011 {
namespace {
enum class Page {Idle,Home,Weekly,Ppv,Message,WaitWeekly,WaitPpv,ReturnHome,Name,ArenaGallery,LogoGallery,TitleGallery,TitleShared,TitleChampion,TitleRebook,RivalryList,RivalryEdit,RivalryPeople,RivalryEvents,RivalryTitles,RivalryRemove,Rosters,RosterPicker,RosterSave,RosterShow,RosterRank,RosterAssign,DivisionMenu,DivisionPicker,Minor,CreateEvent,ResetWarning,ResetConfirm,Options,ConvertConfirm,Simulate,RemoveShow,RankEdit,MatchOrder,MatchEdit,PlayAs,TournamentHub,TournamentBracket,TournamentAnnual,TournamentCreate,TournamentEdition,TournamentKings};
Page page=Page::Idle,message_back=Page::Idle;
Page options_parent=Page::Idle;uint32_t options_row=0;
std::string options_title;std::vector<std::pair<std::string,uint32_t>> options_values;
bool options_replay=false,options_checkboxes=false;uint32_t options_mask=0;std::string options_notice;
std::atomic<bool> editing{false};
std::atomic<bool> form_open{false},release_guard{false};
std::atomic<uint32_t> input_actions{0};
std::atomic<bool> rank_available{false},rank_requested{false};
uint32_t rank_painted=0,rank_active_screen=0,rank_edit_title=512,rank_records=0;
UniverseRankDraft rank_draft;
std::string rank_notice;
UniverseRankEntry rank_replace_earned{512,512};
std::map<UniverseRankEntry,std::string> rank_labels;
UniverseRankingPopup rank_popup;
uint32_t owner=0,schedule=0,cell=0,pool=0,cursor=0,canvas=0,preview=0,scratch=0;
uint32_t paused_screen=0,paused_input=0,focus=0,preview_month=0xffffffff;
uint32_t form_ui=0,form_font=0;
std::array<uint8_t,76> form_parent{};
bool form_anchor=false;
UniverseCalendarSnapshot snapshot;
TournamentArchive tournament_hub;
std::optional<size_t> tournament_editing;
bool tournament_locked=false,tournament_replacing=false,tournament_event_detail=false,tournament_event_review=false;
uint32_t tournament_calendar_cursor=0;
uint32_t tournament_replace_brand=0,tournament_replace_cursor=0,tournament_delete=0;
struct TournamentReplacementRow {TournamentEntrant entrant;std::string reason;};
std::vector<TournamentReplacementRow> tournament_replacements;
uint32_t tournament_selected=0,tournament_round=0,tournament_current=0;
uint32_t tournament_month=0,tournament_calendar_year=0;
int tournament_slide=1;
TournamentStep tournament_step=TournamentStep::Brands;
TournamentRules tournament_rules;
std::vector<TournamentEntrant> tournament_candidates,tournament_seeds;
std::optional<TournamentBracket> tournament_draft,tournament_event_preview;
std::optional<uint32_t> tournament_ppv;
std::string tournament_name,tournament_notice;
uint32_t tournament_event_focus=0,tournament_pick=0,tournament_seed_focus=0,tournament_participant_mode=0;
bool tournament_manual=false,tournament_annual=false,tournament_replace_confirmed=true,tournament_custom_name=false,tournament_manage=false,tournament_cancel=false;
std::chrono::steady_clock::time_point tournament_opened,tournament_leave_at;
std::optional<std::pair<Page,uint32_t>> tournament_leave;
std::atomic<bool> tournament_page_open{false};
AnnualTournamentPlacement tournament_annual_mode=AnnualTournamentPlacement::ReplacePpv;
uint32_t show=0,weekday=0,matches=5;
UniversePpvSetting ppv,original_ppv;
bool creating_ppv=false;
bool event_brand_editor=false,event_appearance_relocated=false,conversion_confirmed=false;
ShowAppearance appearance;
Page appearance_parent=Page::Weekly;
int minor_conversion_day=-1;
ShowAppearance minor_conversion_appearance;
std::vector<UniverseArenaChoice> arena_choices,logo_choices;
std::string name_draft;
UniverseTitleSlots title_draft{};
uint32_t title_role=0,title_index=0,title_page=0;
std::string title_notice;
bool title_category_focus=false;
uint32_t title_candidate=0,champion_page=0,champion_cursor=0,champion_slot=0;
std::array<uint32_t,2> champion_ids{512,512};
std::vector<UniverseTitlePerson> champion_candidates;
UniverseTitleHolderDrafts holder_drafts;
bool title_rebook_confirmed=false;
uint32_t title_rebook_count=0;
StoryRivalry feud_draft;
uint32_t feud_member=0;
std::vector<StoryPerson> feud_roster;
std::vector<StoryEvent> feud_events;
std::vector<int32_t> feud_titles;
std::string feud_notice;
UniverseRosterPlan roster_plan;
std::optional<UniverseRosterPlan> roster_save_candidate;
bool roster_save_additions=false;
std::vector<StoryPerson> roster_people;
std::vector<uint32_t> roster_contenders;
std::array<uint32_t,3> roster_live_days{};
uint32_t roster_brand=0,roster_role=0;
bool roster_apply=false;
bool roster_rank_detail=false;
std::map<std::string,uint32_t> roster_pending;
bool ranking_preview_art=false,ranking_preview_pending=false;
thread_local uint32_t profile_art_ui=0,profile_art_id=512;
std::map<uint32_t,uint32_t> profile_native_home;
void CacheProfileHome(PPCContext& ctx,uint8_t* b,uint32_t id){
 if(id>=512)return;
 auto c=ctx;c.r3.u64=id;c.r4.u64=1;sub_828B8038(c,b);profile_native_home[id]=c.r3.u32;
}
bool profile_art_seen=false;
bool brand_event=false;
uint32_t roster_profile=0,roster_superstar=0,universe_root=0;
std::string roster_notice,roster_capacity_warning,roster_warning_ack;
std::chrono::steady_clock::time_point name_opened,brand_opened;
struct SimulationSide {
  uint32_t team, representative;
  std::string label;
};
struct SimulationMatch {
  uint32_t slot=0, day=0;
  bool rumble=false;
  std::array<uint8_t,88> record{};
  std::vector<SimulationSide> sides;
};
SimulationMatch simulation_match;
UniverseCardEditSnapshot match_order_snapshot;
UniverseMatchOrderPopup match_order_popup;
std::vector<UniverseMatchOrderRow> match_order_rows;
std::vector<uint8_t> match_order;
uint32_t match_order_screen=0;
std::atomic_bool match_order_requested=false,match_edit_requested=false,match_order_grab=false;
uint32_t match_edit_row=0,match_edit_focus=0;
uint32_t match_edit_focus_screen=0;
std::atomic<int64_t> match_card_seen=0;
int64_t MatchCardTicks(){
 return std::chrono::duration_cast<std::chrono::milliseconds>(
     std::chrono::steady_clock::now().time_since_epoch()).count();
}
uint32_t simulation_screen=0;
bool simulation_from_preview=false;
uint32_t play_as_screen=0;
bool play_as_confirmed=false;
struct PlayAsParticipant {
  uint32_t position,id,side=255;
  bool operator==(const PlayAsParticipant&)const=default;
};
std::vector<PlayAsParticipant> play_as_participants;
struct PlayAsLaunch {
  std::vector<std::pair<uint32_t,int>> controllers;
  bool armed=false;
  std::chrono::steady_clock::time_point expires;
};
PlayAsLaunch play_as_launch;
std::atomic<uint64_t> finished_preview_simulation=0;
// Read ahead into the host file cache. Native guest resources still belong
// to their own screens, so the worker only receives copied host file paths.
class PreviewFileWarmup {
public:
  void Request(std::vector<std::filesystem::path> files) {
    {
      std::lock_guard lock(mutex_);
      ++generation_;
      queued_=std::move(files);
    }
    changed_.notify_one();
  }

  PreviewFileWarmup():worker_([this](std::stop_token stop){Run(stop);}) {}

private:
  void Run(std::stop_token stop) {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN);
#endif
    using Clock=std::chrono::steady_clock;
    constexpr size_t max_batch=80*1024*1024;
    constexpr size_t max_file=24*1024*1024;
    std::array<char,128*1024> buffer;
    std::map<std::filesystem::path,Clock::time_point> warmed;
    while(!stop.stop_requested()){
      std::vector<std::filesystem::path> files;
      uint64_t generation;
      {
        std::unique_lock lock(mutex_);
        if(!changed_.wait(lock,stop,[&]{return !queued_.empty();}))break;
        files=std::exchange(queued_,{});
        generation=generation_.load();
      }
      const auto now=Clock::now();
      std::erase_if(warmed,[now](const auto& entry){return now-entry.second>std::chrono::seconds(30);});
      const auto active=[&]{return !stop.stop_requested() && generation_.load()==generation;};
      size_t bytes=0;
      unsigned ready=0;
      for(const auto& path:files){
        if(!active() || bytes==max_batch)break;
        if(warmed.contains(path))continue;
        std::ifstream in(path,std::ios::binary);
        if(!in)continue;
        size_t remaining=std::min(max_file,max_batch-bytes);
        size_t read=0;
        while(remaining && active()){
          const auto count=std::min(remaining,buffer.size());
          in.read(buffer.data(),std::streamsize(count));
          const auto size=size_t(in.gcount());
          bytes+=size;
          read+=size;
          remaining-=size;
          if(size!=count)break;
        }
        if(read && active()){
          warmed[path]=Clock::now();
          ++ready;
        }
      }
      if(ready && active())
        UNIVERSE_LOG_INFO("Universe match preview: read ahead {} files ({} KiB)",ready,bytes/1024);
    }
  }

  std::mutex mutex_;
  std::condition_variable_any changed_;
  std::atomic<uint64_t> generation_=0;
  std::vector<std::filesystem::path> queued_;
  std::jthread worker_;
};
struct PreviewWarmupSelection {
  uint32_t screen=0,slot=0;
  std::array<uint8_t,88> record{};
  std::chrono::steady_clock::time_point changed_at;
  bool requested=false;
};
PreviewWarmupSelection preview_warmup_selection;
std::optional<PreviewFileWarmup> preview_file_warmup;

void ClearPreviewWarmup(){
  if(preview_warmup_selection.requested && preview_file_warmup)
    preview_file_warmup->Request({});
  preview_warmup_selection={};
}

std::optional<std::pair<uint32_t,uint32_t>> direct_match_preview;
uint32_t direct_preview_frontend=0, direct_preview_preloaded_screen=0;
std::chrono::steady_clock::time_point direct_preview_selected_at;
std::optional<std::pair<uint32_t,uint32_t>> full_match_edit_target;
std::array<uint8_t,88> full_match_edit_original{};
uint32_t full_edit_saved_screen=0;
bool full_edit_entered_selector=false;
thread_local const SimulationMatch* simulation_override=nullptr;
thread_local uint32_t simulation_choice=0;
thread_local bool simulation_committed=false;

std::atomic<bool> name_open{false};
std::mutex editor_bridge_mutex;
UniverseSimulationPopup simulation_popup;
UniversePlayAsPopup play_as_popup;
std::string typed, preview_mod;
std::vector<UniverseEditorArtwork> settings_preview_pending,settings_preview_artwork;
std::chrono::steady_clock::time_point editor_artwork_completed{};
bool EditorArtworkLive(){return editor_artwork_completed!=std::chrono::steady_clock::time_point{} && std::chrono::steady_clock::now()-editor_artwork_completed<=std::chrono::milliseconds(250);}
std::vector<UniverseEditorArtwork> editor_artwork,profile_logo_artwork,calendar_card_artwork,profile_logo_pending,calendar_card_pending;
std::vector<UniverseEditorOutline> editor_outlines;
bool native_simulation_modal=false;
thread_local bool profile_brand_focused=false,profile_details=false;
thread_local uint32_t superstar_list_ui=0,superstar_list_selected=512;
uint32_t king_caption_guest=0;
constexpr std::array<uint32_t,5> king_caption_fields{
   23*256+216,23*256+236,23*256+196,6*256+196,5*256+196};
thread_local uint32_t king_caption_nodes=0;
thread_local std::array<uint32_t,king_caption_fields.size()> king_caption_original{};
thread_local uint32_t king_caption_name_baseline=0;
UniverseTournamentMenuArtwork tournament_menu_artwork;
std::atomic<bool> tournament_edition_open=false,tournament_hub_open=false;
thread_local std::array<uint32_t,11> superstar_list_rows{};
thread_local uint32_t info_panel_ui=0,info_panel_id=512;
std::vector<UniverseEditorOutline> profile_outlines,profile_outlines_pending;
uint32_t native_profile_popup=0;
int preview_arena=-1;
UniverseArenaChoice preview_logo{-1,{},{}};
std::vector<UniverseArenaChoice> gallery_visible_arenas, gallery_arena_images;
uint32_t gallery_page=0, gallery_index=0;
uint32_t gallery_textures=0;
std::array<bool,12> gallery_loaded{};
constexpr uint32_t gallery_columns=4, gallery_size=12;
ShowAppearance original_appearance;
std::atomic<UniverseEditorFooter> editor_footer{UniverseEditorFooter::None};
// These are the game's private-use button glyphs. pad_icons.cpp resolves them
// to the active device and the player's current keybind settings.
constexpr uint16_t help_text_id=0xEF30;
enum HelpText { SelectIcon, BackIcon, ChangeIcons, PageIcons, StartIcon,
                SelectText, BackText, ChangeText, PageText, SaveNameText, CancelText, SaveText, RemoveText, RemoveIcon, EditRanksText, PickText, DiscardText, PlaceText, SwapText, MoveModeText, SwapModeText, ModeIcon, MatchStakesText, EntranceOnAndStakesText, EntranceOffAndStakesText, EditMatchIcon, ReorderText, EditMatchText, SimulateText, CardActionsText, TournamentOpenText, ReplaceSeedText, ContinueText, MonthText, SwapSeedsText, PlacementText, RoundText, ToggleText, ReviewText };
constexpr const char* help_strings[]={
  "\xEE\x80\x89", "\xEE\x80\x88", "\xEE\x80\xB0 \xEE\x80\xAF",
  "\xEE\x80\x8B \xEE\x80\x8E", "\xEE\x80\x80",
  "SELECT", "BACK", "CHANGE", "PAGES", "ACCEPT", "CANCEL", "SAVE", "REMOVE", "\xEE\x80\x8A",
  "EDIT RANKINGS", "PICK", "DISCARD", "PLACE", "SWAP", "MOVE MODE", "SWAP MODE", "\xEE\x80\x87",
  "MATCH STAKES", "ENTRANCE ON \xEE\x80\x87 MATCH STAKES", "ENTRANCE OFF \xEE\x80\x87 MATCH STAKES",
  "\xEE\x80\x8E", "REORDER", "EDIT", "SIMULATE", "REORDER   \xEE\x80\x8E EDIT",
  "OPEN", "REPLACE", "CONTINUE", "MONTH", "SWAP", "PLACEMENT", "ROUND", "TOGGLE", "REVIEW",
};
constexpr uint32_t help_stride=64;
uint32_t help_strings_guest=0;
thread_local UniverseEditorFooter building_help=UniverseEditorFooter::None;
thread_local uint32_t building_help_id=0;
// The VS screen sets these in sub_824749B0 and again after its option dialogs.
constexpr uint32_t kVsEntranceOnHelp=82, kVsEntranceOffHelp=85;
bool NativePreMatchHelp(uint32_t id){return id==kVsEntranceOnHelp || id==kVsEntranceOffHelp;}

bool save_appearance_after_booking=false;

constexpr const char* logo_names[]={"RAW","SMACKDOWN","NXT"};
uint32_t AppearanceShow(){return appearance_parent==Page::Minor?6:appearance_parent==Page::Ppv?5:show;}
uint32_t AppearanceDay(){return appearance_parent==Page::Minor?ppv.day%7:appearance_parent==Page::Ppv?ppv.day:0;}
std::string LogoName(int logo){return logo<0?"DEFAULT":logo<3?logo_names[logo]:logo==15?"ECW":logo==16?"SUPERSTARS":PpvTemplateName(logo-3);}
std::string ArenaChoiceName(){
  for(const auto& choice:arena_choices)if(choice.arena==appearance.arena && choice.mod==appearance.arena_mod)return choice.name;
  return appearance.arena_mod.empty()?"DEFAULT":"MOD MISSING - BASE ARENA";
}
std::string message,message_title;
constexpr const char* days[]={"MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY"};
std::string RosterSources(uint32_t mask);
constexpr const char* hosts[]={"","RAW","SMACKDOWN","RAW + SMACKDOWN","NXT","RAW + NXT","SMACKDOWN + NXT","ALL SHOWS"};
constexpr uint32_t templates[]={kPpvDefaultTemplate,3,4,5,6,8,9,11};
constexpr uint32_t calendar_names[]={0x8201FA6C,0x8201FA5C,0x8201FA50,0x8201FA40,0x8201FA34,0x8201FA24,0x8201FA14,0x8201F9F4,0x8201F9E4,0x8201F9D4,0x8201F9C4,0x8201FA04};
uint32_t Read(uint8_t* b,uint32_t a){return uint32_t(b[a])<<24|uint32_t(b[a+1])<<16|uint32_t(b[a+2])<<8|b[a+3];}
uint32_t CurrentMatchDay(uint8_t* b){
 const auto save=Read(b,0x82E407B4);
 return save?Read(b,save+0x364B4+23696):100000;
}
void Write(uint8_t* b,uint32_t a,uint32_t v){b[a]=v>>24;b[a+1]=v>>16;b[a+2]=v>>8;b[a+3]=v;}
void Float(uint8_t* b,uint32_t a,float f){uint32_t v;std::memcpy(&v,&f,4);Write(b,a,v);}
std::string BrandSaveError();
bool DraftBrandTitles(){return show==4 && roster_plan.shows[2].kind==RosterShowKind::Major;}
bool WeeklyMinor(){const auto index=CalendarShowIndex(show);return index>=0 && roster_plan.shows[index].kind==RosterShowKind::Minor;}
bool InlineTitles(){return page==Page::Weekly && !WeeklyMinor() && (show==1 || show==2 || DraftBrandTitles());}
Page EventDone(){return brand_event?Page::RosterShow:Page::Idle;}
void FinishBrandEvent(){
  if(!brand_event)return;
  auto& brand=roster_plan.shows[roster_brand];
  brand.day=weekday;
  roster_live_days[roster_brand]=weekday;
  if(show==1 || show==2 || DraftBrandTitles())brand.titles=title_draft;
}
std::vector<uint32_t> EventTitleOptions(uint32_t role){
  auto options=UniverseTitleOptions(role);
  if(role)options.insert(options.begin(),kRosterNoTitle);
  return options;
}
bool IsEvent(Page p){return p==Page::Weekly || p==Page::Ppv || p==Page::Minor;}
bool RosterPage(Page p){return p>=Page::Rosters && p<=Page::DivisionPicker;}
bool TournamentPage(Page p){return p==Page::TournamentHub || p==Page::TournamentBracket ||
                                   p==Page::TournamentAnnual || p==Page::TournamentCreate || p==Page::TournamentEdition || p==Page::TournamentKings;}
bool FullscreenPage(){return form_open.load() && (TournamentPage(page) || page==Page::RemoveShow || page==Page::Ppv || page==Page::ArenaGallery || page==Page::LogoGallery || page==Page::TitleGallery || page==Page::TitleChampion || page==Page::ConvertConfirm || page==Page::Options || page==Page::Weekly || page==Page::Minor || page==Page::Name || page==Page::Message || page==Page::RosterSave || page==Page::RosterShow || page==Page::RosterPicker || page==Page::DivisionMenu || page==Page::DivisionPicker || (page==Page::RosterAssign && roster_profile));}
// Set once the full-screen form has been drawn in this root paint; only the
// root-layout elements drawn AFTER it are hidden (earlier ones keep the
// native render state the form relies on).
bool fullscreen_drawn=false;
bool IsForm(Page p){return p!=Page::Idle && p!=Page::ReturnHome;}
void Publish(Page next,uint32_t selection=0){
  if(page!=next && TournamentPage(next))tournament_opened=std::chrono::steady_clock::now();
  if(next==Page::Name && page!=next)name_opened=std::chrono::steady_clock::now();
  if(page!=next && RosterPage(next))
    brand_opened=std::chrono::steady_clock::now();
  const bool open=IsForm(next);
  if(form_open.load() && !open)release_guard=true;
  if(page!=next)UNIVERSE_LOG_INFO("Universe editor v0.13.5: page {} -> {}, editing {}",int(page),int(next),editing.load());
  page=next;focus=selection;input_actions=0;form_open=open;
  tournament_page_open=TournamentPage(next);
  tournament_edition_open=next==Page::TournamentEdition;
  tournament_hub_open=next==Page::TournamentHub;
  tournament_leave.reset();
  name_open=next==Page::Name;
  auto footer=UniverseEditorFooter::None;
  if(open)footer=(IsEvent(next)||next==Page::RivalryEdit)?UniverseEditorFooter::Event:next==Page::Name?UniverseEditorFooter::Name:
    (next==Page::ArenaGallery || next==Page::LogoGallery || next==Page::TitleGallery || next==Page::TitleChampion || next==Page::RivalryList || next==Page::RivalryPeople || next==Page::RivalryEvents || next==Page::RivalryTitles || next==Page::RosterPicker)?UniverseEditorFooter::Gallery:
    (next==Page::WaitWeekly || next==Page::WaitPpv)?UniverseEditorFooter::Waiting:UniverseEditorFooter::Menu;
  if(next==Page::Idle && editing.load())footer=UniverseEditorFooter::Menu;
  if(next==Page::RankEdit)footer=UniverseEditorFooter::RankEdit;
  if(next==Page::MatchEdit)footer=UniverseEditorFooter::MatchEdit;
  if(next==Page::DivisionPicker)footer=UniverseEditorFooter::DivisionPicker;
  if(next==Page::RosterShow)footer=UniverseEditorFooter::RosterBrand;
  if(TournamentPage(next))footer=UniverseEditorFooter::TournamentHub;
  if(next==Page::TournamentBracket)footer=UniverseEditorFooter::TournamentBracket;
  if(next==Page::TournamentAnnual)footer=UniverseEditorFooter::TournamentCalendar;
  if(next==Page::TournamentKings)footer=UniverseEditorFooter::TournamentHistory;
  editor_footer=footer;
  if(next==Page::LogoGallery)gallery_loaded.fill(false);
  if(next==Page::Idle)save_appearance_after_booking=false;
  {
    std::lock_guard lock(editor_bridge_mutex);
    if(next!=Page::Simulate && next!=Page::MatchEdit)simulation_popup={};
    if(next!=Page::PlayAs)play_as_popup={};
    if(next!=Page::RankEdit)rank_popup={};
    editor_artwork.clear();editor_outlines.clear();
    settings_preview_pending.clear();settings_preview_artwork.clear();
    if(!IsEvent(next)){preview_arena=-1;preview_logo={-1,{},{}};}
    if(next!=Page::Name)typed.clear();
    if(next!=Page::ArenaGallery && next!=Page::LogoGallery)gallery_arena_images.clear();
  }
}
void Pause(uint8_t* b){
  if(!paused_screen){paused_screen=(editing?schedule:owner)+28;paused_input=Read(b,paused_screen+224);}
  Write(b,paused_screen+224,0);
}
void Resume(uint8_t* b){if(paused_screen)Write(b,paused_screen+224,paused_input);paused_screen=0;}
void Close(uint8_t* b){std::string error;if(!UniverseFinishEdit(false,error))REXLOG_ERROR("Universe rollback: {}",error);Resume(b);Publish(Page::Idle);}
void CancelEvent(uint8_t* b){std::string error;if(!UniverseFinishEdit(false,error))REXLOG_ERROR("Universe rollback: {}",error);if(brand_event)Publish(Page::RosterShow,1);else Close(b);}
bool rollback_refresh_pending=false;
void Message(uint8_t* b,const std::string& text,Page back=Page::Idle,const char* title="UNIVERSE"){
  UNIVERSE_LOG_INFO("Universe editor message: {}: {}",title,text);
  std::string restore_error;const bool restored=UniverseFinishEdit((std::string(title)=="CHANGES SAVED" || std::string(title)=="SHOW REMOVED" || std::string(title)=="PPV REMOVED"),restore_error);
  rollback_refresh_pending=std::string(title)!="CHANGES SAVED";
  message=text;if(!restored)message+="\n"+restore_error;message_title=title;message_back=back;if(message_title=="ATTENTION")roster_notice.clear();Pause(b);Publish(Page::Message);
}
void UpdateArenaPreview();
uint32_t EventInitialFocus();
void OpenEvent(uint8_t* b,Page event){
  conversion_confirmed=false;event_appearance_relocated=false;appearance_parent=event;
  original_appearance=appearance=event==Page::Ppv && creating_ppv?ShowAppearance{}:GetUniverseAppearance(AppearanceShow(),AppearanceDay());
  if(event==Page::Minor && appearance==ShowAppearance{}){appearance.logo=16;appearance.arena=17;appearance.name="MINOR SHOW";}
  if(event==Page::Weekly){
    // EDIT CALENDAR > EDIT SHOW of the third MAJOR show edits its titles too.
    if(!brand_event){
      const auto config=CalendarConfigAt(snapshot.history,(snapshot.current_day/7+1)*7);
      roster_plan=UniverseRosterDraft(config.days);
      for(uint32_t i=0;i<3;++i)roster_plan.shows[i].day=config.days[i];
    }
    if(DraftBrandTitles())title_draft=roster_plan.shows[2].titles;
    else if(show==1 || show==2)title_draft=UniverseTitlesFor(show);
  }
  title_notice.clear();holder_drafts.clear();title_rebook_confirmed=false;
  arena_choices=UniverseArenaChoices();logo_choices=UniverseLogoChoices();arena_choices.insert(arena_choices.begin(),{-1,{},"DEFAULT"});
  event_brand_editor=false;preview_month=0xffffffff;Pause(b);Publish(event,event==Page::Ppv && PpvProtectedDate(ppv.day)?1:0);if(event!=Page::Ppv)focus=EventInitialFocus();UpdateArenaPreview();
}
std::string RosterValidationNotice(const UniverseRosterPlan&,const std::vector<StoryPerson>&);
std::string RosterCapacityWarning(const UniverseRosterPlan&,const std::vector<StoryPerson>&);
void Weekly(uint8_t* b){roster_warning_ack.clear();OpenEvent(b,Page::Weekly);}
void Ppv(uint8_t* b){
  // Resolve creation from this date even after editing an existing PPV.
  const auto settings=UniversePpvSettings();
  creating_ppv=ppv.day%28!=27 && !PpvAt(settings,ppv.day);
  if(PpvRumbleDate(ppv.day))ppv.matches=6;
  original_ppv=ppv;
  OpenEvent(b,Page::Ppv);
}
void EnterSchedule(PPCContext& context,uint8_t* b){
  snapshot=UniverseCalendarReadSnapshot();
  if(!snapshot.ready || !snapshot.editing){Message(b,"The calendar is not available.");return;}
  schedule=Read(b,owner+280);
  if(!schedule || Read(b,schedule)!=0x8201F7B8){Message(b,"The Schedule screen could not be identified.");return;}
  Resume(b);Publish(Page::Idle);Write(b,owner+56,2);
  auto c=context;c.r3.u64=owner;c.r4.u64=2;c.r5.u64=1;sub_82493858(c,b);
  editing=true;cell=snapshot.current_day%28;
  c=context;c.r3.u64=owner+28;__imp__sub_82493F88(c,b);
  UNIVERSE_LOG_INFO("Universe editor: independent native forms, Schedule day {}",snapshot.current_day);
}
UniverseArenaChoice ExternalLogo(const ShowAppearance& look){
  if(!look.logo_mod.empty())for(const auto& choice:logo_choices)if(choice.mod==look.logo_mod)
    return {choice.arena,choice.mod,choice.name,true};
  if(look.logo==15 || look.logo==16)return {look.logo==15?2:17,{},LogoName(look.logo),true};
  return {-1,{},{}};
}
void UpdateArenaPreview(){
  constexpr int ppv_arenas[]={9,10,11,12,16,15,14,4,6,18,7,8};
  const bool ppv_form=appearance_parent==Page::Ppv;
  const auto& current=appearance;
  const auto default_arena=ppv_form?ppv_arenas[PpvNativeTemplate(ppv.template_month)]:show==1?1:show==2?0:show==6?17:50;
  const auto logo=ExternalLogo(current);
  std::lock_guard lock(editor_bridge_mutex);
  if(IsEvent(appearance_parent)){preview_arena=-1;preview_mod.clear();preview_logo={-1,{},{}};return;}
  preview_arena=current.arena>=0?current.arena:default_arena;
  preview_mod=current.arena_mod;preview_logo=logo;
}
uint32_t ArenaGalleryPages(){
  uint32_t native=0;
  for(const auto& choice:arena_choices)if(choice.mod.empty())++native;
  return (native+gallery_size-1)/gallery_size+(uint32_t(arena_choices.size())-native+gallery_size-1)/gallery_size;
}
void RefreshArenaGallery(){
  std::vector<UniverseArenaChoice> native,mods;
  for(const auto& choice:arena_choices)(choice.mod.empty()?native:mods).push_back(choice);
  const auto native_pages=(uint32_t(native.size())+gallery_size-1)/gallery_size;
  const auto& entries=gallery_page<native_pages?native:mods;
  const auto start=(gallery_page<native_pages?gallery_page:gallery_page-native_pages)*gallery_size;
  gallery_visible_arenas.clear();
  for(uint32_t i=start;i<entries.size() && i<start+gallery_size;++i)gallery_visible_arenas.push_back(entries[i]);
  std::lock_guard lock(editor_bridge_mutex);gallery_arena_images=gallery_visible_arenas;
}
bool GameLogo(const UniverseArenaChoice& c){return c.mod.starts_with("builtin-");}
std::vector<UniverseArenaChoice> GameLogoChoices(){
 std::vector<UniverseArenaChoice> result{{-1,{},"DEFAULT",true}};
 constexpr int native[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
 for(unsigned i=0;i<std::size(native);++i)result.push_back({native[i],{},LogoName(int(i)),true});
 for(auto c:logo_choices)if(GameLogo(c)){c.logo_image=true;result.push_back(std::move(c));}
 return result;
}
uint32_t LogoGamePages(){return uint32_t((GameLogoChoices().size()+gallery_size-1)/gallery_size);}
uint32_t LogoModPages(){
 const auto count=std::count_if(logo_choices.begin(),logo_choices.end(),[](const auto& c){return !c.mod.empty() && !GameLogo(c) && !c.mod.starts_with("paint-");});
 return (uint32_t(count)+gallery_size-1)/gallery_size;
}
uint32_t LogoGalleryPages(){
 const auto count=std::count_if(logo_choices.begin(),logo_choices.end(),[](const auto& c){return c.mod.starts_with("paint-");});
 return LogoGamePages()+LogoModPages()+(uint32_t(count)+gallery_size-1)/gallery_size;
}
void RefreshLogoGallery(){
 auto entries=GameLogoChoices();const auto native_pages=LogoGamePages(),paint_start=native_pages+LogoModPages();
 const bool paint=gallery_page>=paint_start;
 uint32_t start=gallery_page*gallery_size;
 if(gallery_page>=native_pages){entries.clear();start=(gallery_page-(paint?paint_start:native_pages))*gallery_size;
  for(auto c:logo_choices)if(!c.mod.empty() && !GameLogo(c) && c.mod.starts_with("paint-")==paint){c.logo_image=true;entries.push_back(std::move(c));}
 }
 gallery_visible_arenas.clear();
 for(uint32_t i=start;i<entries.size() && i<start+gallery_size;++i)gallery_visible_arenas.push_back(entries[i]);
 std::lock_guard lock(editor_bridge_mutex);gallery_arena_images=gallery_visible_arenas;
}
std::string GalleryCategory(bool arena){
 const uint32_t native=arena?uint32_t((std::count_if(arena_choices.begin(),arena_choices.end(),[](const auto& c){return c.mod.empty();})+gallery_size-1)/gallery_size):LogoGamePages();
 const uint32_t mods=arena?ArenaGalleryPages()-native:LogoModPages();
 const uint32_t start=gallery_page<native?0:gallery_page<native+mods?native:native+mods;
 const uint32_t pages=start==0?native:start==native?mods:LogoGalleryPages()-native-mods;
 const std::string category=start==0?(arena?"GAME ARENAS":"GAME LOGOS"):start==native?"INSTALLED MODS":"PAINT TOOL LOGOS";
 return category+" - PAGE "+std::to_string(gallery_page-start+1)+" / "+std::to_string(pages);
}
void OpenGallery(Page next){
 gallery_page=0;gallery_index=0;const bool arena=next==Page::ArenaGallery;
 const auto pages=arena?ArenaGalleryPages():LogoGalleryPages();
 for(uint32_t i=0;i<pages;++i){gallery_page=i;if(arena)RefreshArenaGallery();else RefreshLogoGallery();
  bool found=false;
  for(uint32_t j=0;j<gallery_visible_arenas.size();++j){const auto& c=gallery_visible_arenas[j];
   const bool match=arena?c.arena==appearance.arena && c.mod==appearance.arena_mod:
    !appearance.logo_mod.empty()?c.mod==appearance.logo_mod:c.mod.empty() && i*gallery_size+j==uint32_t(appearance.logo+1);
   if(match){gallery_index=j;found=true;break;}
  }
  if(found)break;
  if(i+1==pages){gallery_page=0;if(arena)RefreshArenaGallery();else RefreshLogoGallery();}
 }
 Publish(next);
}
uint32_t GalleryCount(bool){return uint32_t(gallery_visible_arenas.size());}
void HandleGallery(uint32_t action){
  const bool arena=page==Page::ArenaGallery;
  if(action&EditorBack){Publish(appearance_parent,arena?2:1);UpdateArenaPreview();return;}
  if(action&(EditorPrevMonth|EditorNextMonth)){
    const auto count=arena?ArenaGalleryPages():LogoGalleryPages();
    if(count){gallery_page=NativeCycle(gallery_page,0,count,action&EditorPrevMonth?-1:1);gallery_index=0;
      if(arena)RefreshArenaGallery();else RefreshLogoGallery();}
  }
  auto count=GalleryCount(arena);if(!count)return;
  const auto turn=[&](int delta,uint32_t column,bool vertical){
    const auto pages=arena?ArenaGalleryPages():LogoGalleryPages();
    if(pages<=1)return false;
    gallery_page=NativeCycle(gallery_page,0,pages,delta);
    if(arena)RefreshArenaGallery();else RefreshLogoGallery();
    count=GalleryCount(arena);if(!count){gallery_index=0;return true;}
    gallery_index=delta>0?(vertical?std::min(column,count-1):0):
      (vertical?std::min(((count-1)/gallery_columns)*gallery_columns+column,count-1):count-1);
    return true;
  };
  if(action&EditorLeft){if(gallery_index) --gallery_index;else if(!turn(-1,0,false))gallery_index=count-1;}
  if(action&EditorRight){if(gallery_index+1<count)++gallery_index;else if(!turn(1,0,false))gallery_index=0;}
  if(action&EditorUp){if(gallery_index>=gallery_columns)gallery_index-=gallery_columns;else turn(-1,gallery_index%gallery_columns,true);}
  if(action&EditorDown){if(gallery_index+gallery_columns<count)gallery_index+=gallery_columns;else turn(1,gallery_index%gallery_columns,true);}
  if(action&EditorConfirm){
    if(arena){const auto& choice=gallery_visible_arenas[gallery_index];appearance.arena=choice.arena;appearance.arena_mod=choice.mod;}
    else if(!gallery_visible_arenas[gallery_index].mod.empty()){appearance.logo=-1;appearance.logo_mod=gallery_visible_arenas[gallery_index].mod;}
    else {appearance.logo=int(gallery_page*gallery_size+gallery_index)-1;appearance.logo_mod.clear();}
    preview_month=0xffffffff;Publish(appearance_parent,arena?2:1);UpdateArenaPreview();
  }
}
struct Row {std::string name,value;bool adjustable=false;};
std::string FeudPerson(PPCContext& ctx,uint8_t* b,const std::string& key){const auto id=UniverseStoryPersonId(key);return id<512?UniverseTitlePersonName(ctx,b,id):key.empty()?"SELECT SUPERSTAR":"UNAVAILABLE";}
std::string FeudEventName(uint32_t day){
 if(!day)return "AUTO NEXT PPV";
 auto look=GetUniverseAppearance(5,day);return "DAY "+std::to_string(day)+" / "+UniverseEventDisplayName(5,day,look);
}
void OpenFeudEditor(const StoryRivalry* existing=nullptr){
 snapshot=UniverseCalendarReadSnapshot();feud_notice.clear();
 if(existing)feud_draft=*existing;else {feud_draft={};feud_draft.start=snapshot.current_day;}
 Publish(Page::RivalryEdit);
}
bool FeudPage(Page p){return p==Page::RivalryList||p==Page::RivalryEdit||p==Page::RivalryPeople||p==Page::RivalryEvents||p==Page::RivalryTitles||p==Page::RivalryRemove;}
std::vector<Row> Rows(){
  switch(page){
#if defined(SVR2011_WITHOUT_TOURNAMENTS)
    case Page::Home:return {{"EDIT CALENDAR","",false},{"EDIT BRANDS","",false},{"RESET UNIVERSE","",false},{"BACK","",false}};
#else
    case Page::Home:return {{"EDIT CALENDAR","",false},{"EDIT BRANDS","",false},{"TOURNAMENTS","",!UniverseTournamentsReady()},{"RESET UNIVERSE","",false},{"BACK","",false}};
#endif
    case Page::ResetWarning:return {{"CANCEL","",false},{"CONTINUE TO FINAL WARNING","",false}};
    case Page::ResetConfirm:return {{"CANCEL","",false},{"RESET UNIVERSE NOW","",false}};
    case Page::CreateEvent:return {{"CREATE MINOR SHOW","",false},{"CREATE PPV","",false},{"CANCEL","",false}};
    case Page::Minor:return {{"SHOW NAME",appearance.name.empty()?"MINOR SHOW":appearance.name,false},
      {"SHOW LOGO",LogoName(appearance.logo),false},{"ARENA",ArenaChoiceName(),false},
      {"MATCHES",std::to_string(ppv.matches),true},{"PARTICIPATING BRANDS",RosterSources(ppv.hosts),true},
      {"SHOW TYPE","MINOR",true},{"SAVE CHANGES","",false},{"CANCEL","",false}};
    case Page::Weekly:
    case Page::Ppv:{
      const bool is_ppv=page==Page::Ppv;
      const auto default_name=is_ppv?(ppv.template_month==kPpvDefaultTemplate?"PAY-PER-VIEW":PpvTemplateName(ppv.template_month)):show==1?"RAW":show==2?"SMACKDOWN":"NXT";
      const auto external=ExternalLogo(appearance);
      std::vector<Row> rows={{"EVENT NAME",appearance.name.empty()?default_name:appearance.name,false},
        {"SHOW LOGO",external.arena>=0?external.name:LogoName(appearance.logo),false},
        {"ARENA",ArenaChoiceName(),false}};
      if(is_ppv && PpvWrestlemaniaDate(ppv.day)){
        rows.push_back({"MATCHES",std::to_string(ppv.matches),true});
        rows.push_back({"PARTICIPATING SHOWS",RosterSources(ppv.hosts),true});
        rows.push_back({"SAVE CHANGES","",false});rows.push_back({"CANCEL","",false});return rows;
      }
      if(is_ppv && PpvRumbleDate(ppv.day)){
        rows.push_back({"PARTICIPATING SHOWS",RosterSources(ppv.hosts),true});
        rows.push_back({"SAVE CHANGES","",false});rows.push_back({"CANCEL","",false});return rows;
      }
      if(is_ppv && PpvProtectedDate(ppv.day)){
        rows.push_back({"MATCHES",std::to_string(ppv.matches),true});
        rows.push_back({"PARTICIPATING SHOWS",RosterSources(ppv.hosts),true});
        rows.push_back({"SAVE CHANGES","",false});rows.push_back({"CANCEL","",false});
        return rows;
      }
      if(!is_ppv && WeeklyMinor()){
        rows.push_back({"SHOW DAY",days[weekday],true});
        rows.push_back({"MATCHES",std::to_string(matches),true});
        rows.push_back({"PARTICIPATING BRANDS",RosterSources(roster_plan.shows[CalendarShowIndex(show)].sources),true});
        rows.push_back({"SHOW TYPE","MINOR",true});
      rows.push_back({"SAVE CHANGES","",false});rows.push_back({"CANCEL","",false});return rows;
      }
      if(InlineTitles())for(const auto* role:kUniverseTitleRoles)rows.push_back({role,"",false});
      rows.push_back({is_ppv?"EVENT TEMPLATE":"SHOW DAY",is_ppv?PpvTemplateName(ppv.template_month):days[weekday],true});
      rows.push_back({"MATCHES",std::to_string(is_ppv?ppv.matches:matches),true});
      if(is_ppv)rows.push_back({"PARTICIPATING SHOWS",RosterSources(ppv.hosts),true});
      if(!is_ppv){if(InlineTitles())rows.push_back({"EDIT BRAND","",false});rows.push_back({"SHOW TYPE","MAJOR",true});}
      rows.push_back({"SAVE CHANGES","",false});rows.push_back({"CANCEL","",false});return rows;
    }
    case Page::Message:return {{message_back==Page::Idle?"RETURN TO CALENDAR":"RETURN TO EDITOR","",false}};
    default:return {};
  }
}
uint32_t EventInitialFocus(){
 const auto rows=Rows();const auto it=std::find_if(rows.begin(),rows.end(),[](const auto& r){return r.name=="SHOW TYPE";});
 return it==rows.end()?0u:uint32_t(it-rows.begin());
}
float EventFocusX(uint32_t i,bool titles,uint32_t last){
 if(i==1 || i==last-1)return 165.f;if(i==2 || i==last)return 475.f;
 if(titles){if(i>=3 && i<=6)return 87.5f+155.f*(i-3);if(i==9)return 110.f;if(i==8)return 540.f;}
 return 320.f;
}
std::vector<std::vector<uint32_t>> EventFocusRows(uint32_t type,uint32_t last,bool titles){
 if(titles)return {{type},{0},{1,2},{3,4,5,6},{9,7,8},{last-1,last}};
 std::vector<std::vector<uint32_t>> groups;if(type!=0xffffffffu)groups.push_back({type});groups.push_back({0});groups.push_back({1,2});
 for(uint32_t i=3;i+2<=last;++i)if(i!=type)groups.push_back({i});
 groups.push_back({last-1,last});return groups;
}
uint32_t EventVerticalFocus(uint32_t current,uint32_t type,uint32_t last,bool titles,bool down,uint32_t){
 const auto groups=EventFocusRows(type,last,titles);
 for(size_t g=0;g<groups.size();++g)if(std::find(groups[g].begin(),groups[g].end(),current)!=groups[g].end()){
  const auto& target=groups[(g+groups.size()+(down?1:-1))%groups.size()];
  const auto x=EventFocusX(current,titles,last);
  return *std::min_element(target.begin(),target.end(),[&](auto a,auto b){return std::abs(EventFocusX(a,titles,last)-x)<std::abs(EventFocusX(b,titles,last)-x);});
 }
 return type;
}
uint32_t EventHorizontalFocus(uint32_t current,uint32_t type,uint32_t last,bool titles,bool right){
 for(const auto& row:EventFocusRows(type,last,titles)){
  const auto it=std::find(row.begin(),row.end(),current);if(it==row.end())continue;
  if(right)return it+1==row.end()?current:*(it+1);
  return it==row.begin()?current:*(it-1);
 }
 return current;
}

void Change(int delta){
  if(page==Page::Minor){if(focus==3)ppv.matches=NativeCycle(ppv.matches,3,5,delta);else if(focus==4)ppv.hosts=NativeCycle(ppv.hosts,1,7,delta);return;}
  if(page==Page::Weekly){
    if(WeeklyMinor() && focus==5){roster_plan.shows[CalendarShowIndex(show)].sources=NativeCycle(roster_plan.shows[CalendarShowIndex(show)].sources,1,7,delta);return;}
    if(focus==(InlineTitles()?7u:3u))weekday=NativeCycle(weekday,0,6,delta);
    else if(focus==(InlineTitles()?8u:4u))matches=NativeCycle(matches,show==4?3:4,show==4?5:4,delta);
  }else if(page==Page::Ppv && !PpvProtectedDate(ppv.day)){
    if(focus==3){
      uint32_t i=0;for(uint32_t n=0;n<std::size(templates);++n)if(templates[n]==ppv.template_month)i=n;
      ppv.template_month=templates[NativeCycle(i,0,uint32_t(std::size(templates)),delta)];preview_month=0xffffffff;UpdateArenaPreview();
    }else if(focus==4)ppv.matches=NativeCycle(ppv.matches,3,10,delta);
    else if(focus==5)ppv.hosts=NativeCycle(ppv.hosts,1,7,delta);
  }
}
bool TitleDraftChanged(){return appearance_parent==Page::Weekly && (show==1||show==2) && (title_draft!=UniverseTitlesFor(show) || !holder_drafts.empty());}
uint32_t TitleDraftBrands(){
 UniverseTitleBrands before{UniverseTitlesFor(1),UniverseTitlesFor(2)},after=before;after[show==2?1:0]=title_draft;
 auto mask=TitleChangedBrands(before,after);
 for(const auto& [title,ids]:holder_drafts)for(unsigned b=0;b<2;++b)for(auto t:after[b])if(t==title)mask|=1u<<b;
 return mask;
}
bool CommitEventDraft(PPCContext& ctx,uint8_t* b,std::string& error){
  const auto previous_roster=UniverseRosterDraft({});const auto previous_people=UniverseRosterPeople(ctx,b);bool roster_saved=false,committed=false;
  struct RestoreRosterOnFailure{std::function<void()> restore;~RestoreRosterOnFailure(){restore();}} restore_roster{[&]{
   if(roster_saved&&!committed){std::string why;if(!SaveUniverseRoster(previous_roster,UniverseRosterPeople(ctx,b),false,why))REXLOG_ERROR("Universe champion transfer rollback: {}",why);}
  }};
  if(appearance_parent==Page::Weekly && DraftBrandTitles())roster_plan.shows[2].titles=title_draft;
  if(appearance_parent==Page::Weekly && WeeklyMinor()){
    const auto slot=uint32_t(CalendarShowIndex(show));
    for(const auto& person:UniverseRosterPeople(ctx,b))if(RosterHome(roster_plan,person)==slot)roster_plan.moves[person.key]=kRosterNone;
  }
  if(appearance_parent==Page::Weekly){
    const auto slot=CalendarShowIndex(show);if(slot>=0)roster_plan.shows[slot].titles=title_draft;
    if(!UniverseRosterReconcileChampions(ctx,b,roster_plan,error))return false;
  }
  const bool roster_changed=appearance_parent==Page::Weekly && roster_plan!=UniverseRosterDraft({});
  if(roster_changed){
    const auto slot=CalendarShowIndex(show);if(slot>=0 && roster_plan.shows[slot].kind==RosterShowKind::Major)roster_plan.shows[slot].titles=title_draft;
    if(!SaveUniverseRosterChecked(ctx,b,roster_plan,UniverseRosterPeople(ctx,b),false,error,true))return false;
    roster_saved=true;
  }
  const bool title_change=TitleDraftChanged();const auto brands=title_change?TitleDraftBrands():0u;
  uint32_t prepared=0;
  if(title_change && !UniverseTitleCardsCheck(b,brands,prepared,error))return false;
  if(title_change && prepared && !title_rebook_confirmed){error="Future cards changed. Reopen SAVE CHANGES to confirm rebooking.";return false;}
  if((event_appearance_relocated || appearance!=original_appearance || (appearance_parent==Page::Ppv && creating_ppv)) && !SaveUniverseAppearance(AppearanceShow(),AppearanceDay(),appearance)){
    error="Could not save event appearance.";return false;
  }
  if(title_change){
    UNIVERSE_LOG_INFO("Universe titles requested: show {} slots {} {} {} {}",show,title_draft[0],title_draft[1],title_draft[2],title_draft[3]);
    UniverseTitleHolderDrafts selected;
    for(auto& [title,ids]:holder_drafts)if(std::find(title_draft.begin(),title_draft.end(),title)!=title_draft.end())selected[title]=ids;
    if(!SaveUniverseChampionships(ctx,b,show,title_draft,selected,error))return false;
    UniverseTitleCardsRebook(ctx,b,brands);
    UniverseStoryValidate(ctx,b);
    holder_drafts.clear();
  }
  if(DraftBrandTitles() && !holder_drafts.empty()){
    UniverseTitleHolderDrafts selected;
    for(const auto& [title,ids]:holder_drafts)if(std::find(title_draft.begin(),title_draft.end(),title)!=title_draft.end())selected[title]=ids;
    if(!UniverseTitleSaveVacantHolders(ctx,b,selected,error))return false;
    holder_drafts.clear();UniverseTitleCardsRebook(ctx,b,4);
  }
  if(appearance_parent==Page::Weekly && minor_conversion_day>=0){
    if(!UniverseMinorRetire(uint32_t(minor_conversion_day),error))return false;
    minor_conversion_day=-1;
  }
  if(roster_saved){
    uint32_t changed_brands=0;
    for(unsigned h=0;h<3;++h)if(previous_roster.shows[h]!=roster_plan.shows[h])changed_brands|=1u<<h;
    for(const auto& person:previous_people){const auto before=RosterHome(previous_roster,person),after=RosterHome(roster_plan,person);if(before!=after){if(before<3)changed_brands|=1u<<before;if(after<3)changed_brands|=1u<<after;}}
    if(changed_brands)UniverseTitleCardsRebook(ctx,b,changed_brands);
  }
  event_appearance_relocated=false;committed=true;
  return true;
}
void SaveEvent(PPCContext& ctx,uint8_t* b){
  std::string transaction_error;if(!UniverseBeginEdit(b,transaction_error)){Message(b,transaction_error,page,"SAVE FAILED");return;}
  if(page==Page::Minor){
   std::string error;const auto current=UniverseCalendarReadSnapshot();
   const auto config=CalendarConfigAt(current.history,ppv.day);
   if(std::find(config.days.begin(),config.days.end(),ppv.day%7)!=config.days.end()){Message(b,"This weekday is occupied by a major show.",Page::Minor,"DAY UNAVAILABLE");return;}
   const auto plan=UniverseRosterDraft({});unsigned men=0,women=0;
   for(const auto& person:UniverseRosterPeople(ctx,b)){const auto home=RosterHome(plan,person);if(home<3 && (ppv.hosts&(1u<<home)))(person.woman?women:men)++;}
   if(const auto reason=UniverseCapacityError(ppv.matches,men,women,0,kUniverseWeeklyMax);!reason.empty()){Message(b,reason,Page::Minor,"ROSTER TOO SMALL");return;}
   while(ppv.day<=current.current_day)ppv.day+=7;
   if(!SaveUniverseAppearance(6,ppv.day%7,appearance)){Message(b,"Could not save minor show appearance.",Page::Minor,"SAVE FAILED");return;}
   if(!UniverseMinorSubmit(current.current_day,ppv,error)){Message(b,error,Page::Minor,"SAVE FAILED");return;}
   if(editing && schedule){auto c=ctx;c.r3.u64=schedule;sub_824A12A0(c,b);}
   Message(b,"Weekly minor show saved. Less-used Superstars from the selected brands receive priority. No championship matches.",Page::Idle,"CHANGES SAVED");return;
  }

  if(page==Page::Weekly){
   const auto index=CalendarShowIndex(show);const auto draft=roster_plan;std::set<uint32_t> ids;uint32_t men=0,women=0;
   const auto& selected=draft.shows[index];
   for(const auto& person:UniverseRosterPeople(ctx,b)){const auto home=RosterHome(draft,person);
    if(home<3 && (selected.kind==RosterShowKind::Minor?(selected.sources&(1u<<home))!=0:home==uint32_t(index)) && ids.insert(person.id).second)(person.woman?women:men)++;
   }
   const auto reason=UniverseCapacityError(matches,men,women,0,kUniverseWeeklyMax);
   if(!reason.empty()){Message(b,reason,page,"ROSTER TOO SMALL");return;}
  }
  if(page==Page::Weekly)roster_plan.shows[CalendarShowIndex(show)].day=weekday;
  if(brand_event){
    const auto error=BrandSaveError();
    if(!error.empty()){Message(b,error,page,"ATTENTION");return;}
  }
  const bool is_ppv=page==Page::Ppv;
  const bool protected_ppv=is_ppv && PpvProtectedDate(ppv.day);
  if(is_ppv){const auto reason=UniversePpvRosterError(ctx,b,ppv);if(!reason.empty()){Message(b,reason,page,reason.starts_with("Night of Champions")?"CHAMPIONSHIP REQUIREMENTS":"ROSTER TOO SMALL");return;}}
  if(protected_ppv)appearance.name=original_appearance.name;
  const auto weekly_slot=CalendarShowIndex(show);
  const bool kind_changed=page==Page::Weekly && weekly_slot>=0 && roster_plan.shows[weekly_slot].kind!=UniverseRosterDraft({}).shows[weekly_slot].kind;
  if(kind_changed && roster_plan.shows[weekly_slot].kind==RosterShowKind::Major)roster_plan.shows[weekly_slot].titles=title_draft;
  const bool minor_sources_changed=page==Page::Weekly && WeeklyMinor() && roster_plan.shows[CalendarShowIndex(show)].sources!=UniverseRosterDraft({}).shows[CalendarShowIndex(show)].sources;
  const bool changed=event_appearance_relocated || appearance!=original_appearance || minor_sources_changed || kind_changed || roster_plan!=UniverseRosterDraft({}) || (DraftBrandTitles() && !holder_drafts.empty());
  if(page==Page::Weekly && roster_plan!=UniverseRosterDraft({})){
    const auto members=UniverseRosterPeople(ctx,b);
    const auto reason=RosterValidationNotice(roster_plan,members);
    if(!reason.empty()){Message(b,reason,page,"ROSTER REQUIRED");return;}
    const auto warning=RosterCapacityWarning(roster_plan,members);
    if(!warning.empty() && roster_warning_ack!=warning){roster_warning_ack=warning;Message(b,warning+"\nChoose SAVE CHANGES again to continue.",page,"ROSTER CAPACITY");return;}
  }
  const bool titles_changed=TitleDraftChanged();
  const bool draft_titles_changed=DraftBrandTitles() && (title_draft!=UniverseRosterDraft({}).shows[2].titles || !holder_drafts.empty());
  bool booking_changed=false;
  std::string error;
  if(titles_changed){UniverseTitleBrands brands{UniverseTitlesFor(1),UniverseTitlesFor(2)};brands[show==2?1:0]=title_draft;
    if(!UniverseTitleValidate(brands,error)){Message(b,error,page,"TITLE UNAVAILABLE");return;}
    uint32_t prepared=0;if(!UniverseTitleCardsCheck(b,TitleDraftBrands(),prepared,error)){Message(b,error,page,"CHAMPIONSHIPS NOT CHANGED");return;}
    if(prepared && !title_rebook_confirmed){title_rebook_count=prepared;Publish(Page::TitleRebook,1);return;}
  }
  if(is_ppv){
    const auto settings=UniversePpvSettings();
    const bool missing_event=!PpvAt(settings,ppv.day);
    booking_changed=missing_event || original_ppv.matches!=ppv.matches || original_ppv.hosts!=ppv.hosts || (!protected_ppv &&
      (creating_ppv || original_ppv.template_month!=ppv.template_month));
  }else{
    const auto config=CalendarConfigAt(snapshot.history,(snapshot.current_day/7+1)*7);
    const auto index=CalendarShowIndex(show);
    booking_changed=config.days[index]!=weekday || config.matches[index]!=matches;
    if(booking_changed){
      UniverseCalendarConfig proposal;
      if(!CalendarPrepareChange(snapshot,show,weekday,matches,proposal,error,minor_conversion_day)){Message(b,error,page,"DAY UNAVAILABLE");return;}
    }
  }
  if((kind_changed || minor_conversion_day>=0) && !conversion_confirmed){Publish(Page::ConvertConfirm,0);return;}
  if(booking_changed){
    const bool queued=is_ppv?UniversePpvSubmit(snapshot.current_day,ppv,error,&ctx):UniverseCalendarSubmit(snapshot.revision,snapshot.current_day,show,weekday,matches,minor_conversion_day);
    if(queued){save_appearance_after_booking=changed || titles_changed || draft_titles_changed || (is_ppv && creating_ppv);Publish(is_ppv?Page::WaitPpv:Page::WaitWeekly);}
    else Message(b,is_ppv?error:UniverseCalendarGetReply().message,page,"SAVE FAILED");
    return;
  }
  if(!changed && !titles_changed && !draft_titles_changed){
    if(!is_ppv){UniverseCalendarConfig proposal;CalendarPrepareChange(snapshot,show,weekday,matches,proposal,error,minor_conversion_day);}
    Message(b,error.empty()?"This event already uses these settings.":error,page,"NO CHANGES NEEDED");return;
  }
  if(!CommitEventDraft(ctx,b,error)){Message(b,error,page,"SAVE FAILED");return;}
  if(draft_titles_changed && !brand_event){
    // From the calendar there is no BRANDS draft to save later: save now.
    roster_plan.shows[2].titles=title_draft;
    if(roster_plan.shows[2].titles[0]==kRosterNoTitle){Message(b,"Assign a World Championship before saving this major show.",page,"ATTENTION");return;}
    if(!SaveUniverseRosterChecked(ctx,b,roster_plan,UniverseRosterPeople(ctx,b),false,error)){Message(b,error,page,"SAVE FAILED");return;}
    UniverseTitleCardsRebook(ctx,b,4);
    if(editing && schedule){auto c=ctx;c.r3.u64=schedule;sub_824A12A0(c,b);}
    Message(b,"Championships saved. Future cards of this show will use the selected titles.",EventDone(),"CHANGES SAVED");return;
  }
  if(editing && schedule){auto c=ctx;c.r3.u64=schedule;sub_824A12A0(c,b);}
  FinishBrandEvent();
  Message(b,draft_titles_changed?"Championship choices staged. Save the draft in BRANDS.":titles_changed?"Championships saved. Future cards will use the selected titles. Current and past cards were preserved.":"Show settings saved.",EventDone(),"CHANGES SAVED");
}
void ReturnToEvent(uint32_t selection=0){Publish(appearance_parent,selection);UpdateArenaPreview();}
void OpenTitlePicker(uint32_t role){
 title_category_focus=false;title_role=role;const auto options=EventTitleOptions(role);title_index=0;
 for(uint32_t i=0;i<options.size();++i)if(options[i]==title_draft[role])title_index=i;
 title_page=title_index/6;title_notice.clear();Publish(Page::TitleGallery);
}
std::string RosterName(uint32_t brand);
void CompleteTitleChoice(){title_draft[title_role]=title_candidate;title_notice.clear();ReturnToEvent(3+title_role);}
void AcceptChampionTransfer(PPCContext& ctx,uint8_t* b){
 const auto home=CalendarShowIndex(show);if(home<0 || home>=3)return;
 const auto holders=UniverseTitleHolderIds(ctx,b,title_candidate);
 for(const auto& person:UniverseRosterPeople(ctx,b))if(person.id==holders[0] || (UniverseTitleTag(title_candidate)&&person.id==holders[1])){
  const auto prior=RosterHome(roster_plan,person);const auto owners=UniverseTitleOwningBrands(title_candidate)&UniverseMajorBrandMask();
  if(prior>=3 || !(owners&(1u<<prior)))roster_plan.moves[person.key]=uint32_t(home);
 }
 CompleteTitleChoice();
}
void ContinueTitleChoice(PPCContext& ctx,uint8_t* b){
 if(!UniverseTitleVacant(ctx,b,title_candidate)){
  const auto home=CalendarShowIndex(show);const auto people=UniverseRosterPeople(ctx,b);const auto holders=UniverseTitleHolderIds(ctx,b,title_candidate);
  std::string moving;bool confirmation=false;
  for(const auto& person:people)if(person.id==holders[0] || (UniverseTitleTag(title_candidate)&&person.id==holders[1])){
   const auto prior=RosterHome(roster_plan,person);if(home<0 || prior==uint32_t(home) || (prior<3 && (UniverseTitleOwningBrands(title_candidate)&UniverseMajorBrandMask()&(1u<<prior))))continue;
   if(!moving.empty())moving+="\n";moving+=person.name+": "+(prior<3?RosterName(prior):std::string("FREE AGENT"))+" -> "+RosterName(uint32_t(home));
   confirmation|=prior<3;
  }
  if(confirmation){
   options_title="MOVE CURRENT CHAMPIONS?";options_parent=Page::TitleGallery;options_row=focus;options_checkboxes=false;
   options_values={{"MOVE CHAMPIONS TO THIS BRAND",1},{"CANCEL",0}};options_notice=moving;
   Publish(Page::Options,1);return;
  }
  AcceptChampionTransfer(ctx,b);return;
 }
 champion_candidates=UniverseTitleCandidates(ctx,b,title_candidate,show,&roster_plan);champion_page=champion_cursor=champion_slot=0;champion_ids={512,512};Publish(Page::TitleChampion);
}
void HandleTitleChampion(PPCContext& ctx,uint8_t* b,uint32_t action){
 if(action&EditorBack){Publish(Page::TitleGallery);return;}
 std::vector<UniverseTitlePerson> eligible;for(auto& p:champion_candidates)if(champion_slot==0 || p.id!=champion_ids[0])eligible.push_back(p);
 const auto pages=std::max(1u,uint32_t((eligible.size()+5)/6));
 if(action&(EditorPrevMonth|EditorNextMonth)){champion_page=NativeCycle(champion_page,0,pages,action&EditorPrevMonth?-1:1);champion_cursor=0;}
 auto start=champion_page*6,count=uint32_t(std::min<size_t>(6,eligible.size()-std::min<size_t>(start,eligible.size())));
 if((action&EditorDown) && champion_cursor==count && count){
   if(champion_page+1<pages){++champion_page;champion_cursor=1;}else{champion_page=0;champion_cursor=0;}
 }else if((action&EditorUp) && champion_cursor==1 && champion_page){--champion_page;champion_cursor=6;}
 else champion_cursor=NativeFormMove(champion_cursor,count+1,action);
 start=champion_page*6;count=uint32_t(std::min<size_t>(6,eligible.size()-std::min<size_t>(start,eligible.size())));
 champion_cursor=std::min(champion_cursor,count);
 if(!(action&EditorConfirm))return;
 if(champion_cursor==0){holder_drafts[title_candidate]={512,512};CompleteTitleChoice();return;}
 champion_ids[champion_slot]=eligible[start+champion_cursor-1].id;
 if(UniverseTitleTag(title_candidate) && champion_slot==0){champion_slot=1;champion_page=champion_cursor=0;return;}
 holder_drafts[title_candidate]=champion_ids;CompleteTitleChoice();
}
void HandleTitles(PPCContext& ctx,uint8_t* b,uint32_t action){
 if(action&EditorBack){ReturnToEvent(3+title_role);return;}
 if(title_category_focus){
  if(action&(EditorLeft|EditorRight)){
   const auto next=NativeCycle(title_role,0,4,action&EditorLeft?-1:1);OpenTitlePicker(next);title_category_focus=true;
  }
  if(action&(EditorConfirm|EditorDown))title_category_focus=false;
  return;
 }
 const auto options=EventTitleOptions(title_role);const auto count=uint32_t(options.size());
 if(action&EditorBack){ReturnToEvent(3+title_role);return;}
 if(action&EditorPrevMonth)title_index=title_index>=6?title_index-6:title_index;
 if(action&EditorNextMonth)title_index=std::min(count-1,title_index+6);
 if(action&EditorLeft)title_index=NativeCycle(title_index,0,count,-1);
 if(action&EditorRight)title_index=NativeCycle(title_index,0,count,1);
 if(action&EditorUp){if(title_index>=3)title_index-=3;else{title_category_focus=true;return;}}
 if(action&EditorDown){if(title_index+3<count)title_index+=3;else if(count>6)title_index%=3;}
 title_page=title_index/6;
 if(action&EditorConfirm){
  auto candidate=title_draft;candidate[title_role]=options[title_index];
  if(DraftBrandTitles()){
    const auto title=options[title_index];
    for(uint32_t role=0;role<4;++role)if(role!=title_role && title!=kRosterNoTitle && candidate[role]==title){
      title_notice="This championship already fills another division.";return;
    }
    if(title_role==0 && (title==roster_plan.shows[0].titles[0] || title==roster_plan.shows[1].titles[0])){
      title_notice="Choose a different World Championship.";return;
    }
    title_candidate=title;if(title==kRosterNoTitle)CompleteTitleChoice();else ContinueTitleChoice(ctx,b);return;
  }
  UniverseTitleBrands brands{UniverseTitlesFor(1),UniverseTitlesFor(2)};brands[show==2?1:0]=candidate;
  std::string error;if(!UniverseTitleValidate(brands,error)){title_notice=error;return;}
  title_candidate=options[title_index];
  // Selecting a shared belt is explicit; only an actual champion transfer needs confirmation.
  ContinueTitleChoice(ctx,b);
 }
}
std::string RosterName(uint32_t brand){
  if(brand==kRosterLegend)return "LEGENDS";
  if(brand>=kRosterShows.size())return "FREE AGENT";
  const auto id=kRosterShows[brand];
  return UniverseEventDisplayName(id,0,GetUniverseAppearance(id,0));
}
const char* RosterKindName(RosterShowKind kind){
  constexpr const char* labels[]={"INACTIVE","MINOR SHOW","MAJOR SHOW"};
  return labels[uint32_t(kind)];
}
std::string RosterSources(uint32_t mask){
  std::string text;
  for(uint32_t i=0;i<3;++i)if(mask&(1u<<i)){if(!text.empty())text+=" + ";text+=RosterName(i);}
  return text.empty()?"NONE":text;
}
void OpenRosters(PPCContext& ctx,uint8_t* b,Page next){
  brand_event=false;
  snapshot=UniverseCalendarReadSnapshot();
  if(!snapshot.ready || !snapshot.editing){Message(b,"Load an active Universe save first.",Page::Home);return;}
  roster_live_days=CalendarConfigAt(snapshot.history,(snapshot.current_day/7+1)*7).days;
  roster_plan=UniverseRosterDraft(roster_live_days);
  roster_people=UniverseRosterPeople(ctx,b);
  roster_notice.clear();
  logo_choices=UniverseLogoChoices();
  Publish(next);
}
std::vector<uint32_t> RosterRows(bool members_only){
  std::vector<uint32_t> rows;
  for(uint32_t i=0;i<roster_people.size();++i)
    if((RosterHome(roster_plan,roster_people[i])==roster_brand)==members_only)rows.push_back(i);
  return rows;
}
std::vector<uint32_t> MajorRosters(){
  std::vector<uint32_t> rows;
  for(uint32_t i=0;i<3;++i)if(roster_plan.shows[i].kind==RosterShowKind::Major)rows.push_back(i);
  return rows;
}
constexpr uint32_t kRosterPageSize=11;
std::string BrandSaveError(){
  const auto& brand=roster_plan.shows[roster_brand];
  if(brand.kind!=RosterShowKind::Major)return {};
  if(RosterRows(true).size()<kRosterMinimum)return "A major show needs at least 8 eligible Superstars. Add more members before saving.";
  if((brand_event && InlineTitles()?title_draft[0]:brand.titles[0])==kRosterNoTitle)
    return "Assign a World Championship before saving this major show.";
  return {};
}
std::vector<Row> RosterShowRows(){
  const auto& brand=roster_plan.shows[roster_brand];
  std::vector<Row> rows={{"SHOW TYPE",RosterKindName(brand.kind),!event_brand_editor},{event_brand_editor?"RETURN TO EDIT SHOW":"EDIT SHOW",days[brand.day],false}};
  if(brand.kind==RosterShowKind::Major){
    rows.push_back({"ADD OR MOVE SUPERSTAR","",false});
    rows.push_back({"EDIT DIVISIONS","",false});
    for(auto i:RosterRows(true))rows.push_back({roster_people[i].name,"REMOVE",false});
  }else if(brand.kind==RosterShowKind::Minor)rows.push_back({"SOURCE ROSTERS",RosterSources(brand.sources),true});
  return rows;
}
void Handle(PPCContext&,uint8_t*,uint32_t);
void HandleRosters(PPCContext&,uint8_t*,uint32_t);
void OpenOptions(const Row& row){
 options_parent=page;options_row=focus;options_title=row.name;options_values.clear();options_checkboxes=false;options_notice.clear();uint32_t current=0;
 const auto add=[&](const std::string& text,uint32_t value){options_values.push_back({text,value});};
 if(row.name=="SHOW DAY"){
  current=weekday;for(uint32_t i=0;i<6;++i)add(days[i],i);add("SUNDAY - RESERVED FOR PPV",6);
 }else if(row.name=="MATCHES"){
  current=page==Page::Minor || page==Page::Ppv?ppv.matches:matches;
  const uint32_t low=page==Page::Ppv?(PpvWrestlemaniaDate(ppv.day)?6u:3u):page==Page::Minor || show==4?3:4,high=page==Page::Ppv?kUniversePpvMax:kUniverseWeeklyMax;
  for(uint32_t n=low;n<=high;++n)add(std::to_string(n)+" MATCHES",n);
 }else if(row.name=="SHOW TYPE"){
  current=page==Page::Minor?uint32_t(RosterShowKind::Minor):uint32_t(roster_plan.shows[page==Page::RosterShow?roster_brand:CalendarShowIndex(show)].kind);
  if(page==Page::RosterShow)add("OFF",uint32_t(RosterShowKind::Off));
  add("MINOR",uint32_t(RosterShowKind::Minor));add("MAJOR",uint32_t(RosterShowKind::Major));
 }else if(row.name=="EVENT TEMPLATE"){
  current=ppv.template_month;for(auto n:templates)add(PpvTemplateName(n),n);
 }else{
  current=page==Page::Minor || page==Page::Ppv?ppv.hosts:roster_plan.shows[page==Page::RosterShow?roster_brand:CalendarShowIndex(show)].sources;
  options_checkboxes=true;options_mask=current;
  const auto plan=page==Page::Minor || page==Page::Ppv?UniverseRosterDraft({}):roster_plan;
  uint32_t available=0;
  for(uint32_t brand=0;brand<3;++brand)if(plan.shows[brand].kind==RosterShowKind::Major){add(RosterName(brand),1u<<brand);available|=1u<<brand;}
  options_mask&=available;add("SAVE CHANGES",0);
 }
 uint32_t selected=0;if(!options_checkboxes)for(uint32_t i=0;i<options_values.size();++i)if(options_values[i].second==current)selected=i;
 Publish(Page::Options,selected);
}
void HandleOptions(PPCContext& ctx,uint8_t* b,uint32_t action){
 if(action&EditorBack){Publish(options_parent,options_row);if(IsEvent(page))UpdateArenaPreview();return;}
 focus=NativeFormMove(focus,uint32_t(options_values.size()),action);
 if(!(action&(EditorConfirm|EditorAcceptName)) || options_values.empty())return;
 if(options_checkboxes){
  if((action&EditorConfirm) && options_values[focus].second){options_mask^=options_values[focus].second;options_notice.clear();return;}
  if(options_parent==Page::Ppv && PpvRumbleDate(ppv.day) && !(options_mask&(options_mask-1))){options_notice="Select at least two participating brands for Royal Rumble.";return;}
  if(!options_mask){options_notice="Select at least one participating brand.";return;}
 }
 const auto value=options_checkboxes?options_mask:options_values[focus].second;Publish(options_parent,options_row);
 if(options_title=="MOVE CURRENT CHAMPIONS?"){if(value)AcceptChampionTransfer(ctx,b);else Publish(Page::TitleGallery);return;}
 if(options_title=="SHOW DAY"){if(value==6){Publish(Page::Options,6);return;}weekday=value;}
 else if(options_title=="MATCHES"){if(page==Page::Minor || page==Page::Ppv)ppv.matches=value;else matches=value;}
 else if(options_title=="EVENT TEMPLATE"){ppv.template_month=value;preview_month=0xffffffff;}
 else if(options_title=="SHOW TYPE"){
  options_replay=true;
  if(page==Page::RosterShow){
   for(unsigned n=0;n<3 && uint32_t(roster_plan.shows[roster_brand].kind)!=value;++n)HandleRosters(ctx,b,EditorConfirm);
  }else{
   const auto current=page==Page::Minor?RosterShowKind::Minor:roster_plan.shows[CalendarShowIndex(show)].kind;
   if(uint32_t(current)!=value)Handle(ctx,b,EditorConfirm);
  }
  options_replay=false;
 }else if(page==Page::Minor || page==Page::Ppv)ppv.hosts=value;
 else roster_plan.shows[page==Page::RosterShow?roster_brand:CalendarShowIndex(show)].sources=value;
 if(IsEvent(page))UpdateArenaPreview();
}
std::string RosterValidationNotice(const UniverseRosterPlan& plan,const std::vector<StoryPerson>& people){
 uint32_t invalid_brand=512;auto reason=ValidateUniverseRoster(plan,people,&invalid_brand);
 if(!reason.empty() && invalid_brand<3){
  const auto count=UniverseRosterCardCapacities(plan,people)[invalid_brand];
  UNIVERSE_LOG_INFO("Universe roster validation: brand {} ({}) men {} women {}: {}",invalid_brand,RosterName(invalid_brand),count.men,count.women,reason);
  reason=RosterName(invalid_brand)+"\n"+reason+"\nEligible men: "+std::to_string(count.men)+" / Eligible women: "+std::to_string(count.women);
 }
 return reason;
}
std::string RosterCapacityWarning(const UniverseRosterPlan& plan,const std::vector<StoryPerson>& people){
 std::string warning;
  const auto before=UniverseRosterCardCapacities(UniverseRosterDraft({}),people);
  const auto after=UniverseRosterCardCapacities(plan,people);
  const auto calendar=UniverseCalendarReadSnapshot();
  auto targets=CalendarConfigAt(calendar.history,calendar.current_day+1).matches;
  for(const auto& setting:calendar.history)if(setting.from_day>calendar.current_day)for(uint32_t brand=0;brand<3;++brand)targets[brand]=std::max(targets[brand],setting.matches[brand]);
  for(uint32_t brand=0;brand<3;++brand)if(plan.shows[brand].kind!=RosterShowKind::Off && after[brand].maximum<targets[brand] && after[brand].maximum<before[brand].maximum){
    if(warning.empty())warning="Future weekly cards will be reduced:\n";
    else warning+="\n";
    warning+=RosterName(brand)+": "+std::to_string(targets[brand])+" -> "+std::to_string(after[brand].maximum);
  }
 return warning;
}
Page RosterSaveParent(){
  if(roster_save_additions)return Page::RosterPicker;
  return roster_profile?Page::RosterAssign:Page::RosterShow;
}

void RequestRosterSave(uint8_t* b,std::optional<UniverseRosterPlan> candidate={},bool additions=false){
  roster_save_candidate=std::move(candidate);
  roster_save_additions=additions;
  const auto& plan=roster_save_candidate?*roster_save_candidate:roster_plan;
  roster_capacity_warning=RosterCapacityWarning(plan,roster_people);
  roster_notice=RosterValidationNotice(plan,roster_people);
  if(!roster_notice.empty()){Message(b,roster_notice,RosterSaveParent(),"ATTENTION");return;}
  roster_apply=UniverseRosterCanApply(plan,roster_live_days) &&
    std::none_of(roster_people.begin(),roster_people.end(),[&](const auto& p){
      return p.brand>=2 && RosterHome(plan,p)<2;
    });
  Pause(b);Publish(Page::RosterSave,1);
}
constexpr uint32_t kEditDivisionsRow=3, kFirstRosterMember=4, kDivisionPageSize=5;
RosterDivision selected_division=RosterDivision::MainEvent;
std::array<uint32_t,2> division_champions{512,512};
std::array<uint32_t,2> division_titles{255,255};
std::array<std::string,2> division_title_names;
std::array<std::string,2> division_champion_names;
std::array<UniverseRankOrder,2> division_rankings;
UniverseRosterPlan division_roster;
RosterDivisions division_preview,division_draft;
std::string division_notice;

UniverseRankOrder ReadEditorRanking(PPCContext& ctx,uint8_t* b,uint32_t title){
  if(!rank_records || title>=14)return {};
  const auto records=rank_records+64;
  std::memset(b+rank_records,0,64+kUniverseRankLimit*36);
  auto query=ctx;query.r3.u64=rank_records;sub_825AC1E8(query,b);
  query=ctx;query.r3.u64=rank_records;query.r4.u64=title;query.r5.u64=records;
  query.r6.u64=kUniverseRankLimit;query.r7.u64=2;sub_825B05E8(query,b);
  const auto count=std::min(query.r3.u32,kUniverseRankLimit);
  query=ctx;query.r3.u64=rank_records;sub_825AC248(query,b);
  const bool tag=UniverseTitleTag(title);
  UniverseRankOrder rows;
  for(uint32_t i=0;i<count;++i){
    const auto row=records+i*36,first=Read(b,row),second=tag?Read(b,row+4):512u;
    if(first<512 && (!tag || (second<512 && second!=first)))rows.push_back(UniverseRankKey(first,second));
  }
  return rows;
}

std::vector<uint32_t> DivisionRows(bool ranked=false){
  std::vector<uint32_t> rows;
  for(uint32_t i=0;i<roster_people.size();++i){
    const auto& person=roster_people[i];
    if(!person.woman && person.id<512 && RosterHome(division_roster,person)==roster_brand)rows.push_back(i);
  }
  if(ranked){
    const auto role=uint32_t(selected_division);
    const auto& ranking=division_rankings[role];
    const auto position=[&](uint32_t i){
      const auto id=roster_people[i].id;
      return id==division_champions[role]?0u:1u+UniverseRankPosition(ranking,UniverseRankKey(id));
    };
    std::stable_sort(rows.begin(),rows.end(),[&](auto a,auto z){return position(a)<position(z);});
  }
  return rows;
}

void SeedNewDivisionMembers(PPCContext& ctx,uint8_t* b,const UniverseRosterPlan& before,
                            const UniverseRosterPlan& after,uint32_t brand,RosterDivisions& divisions){
  const auto joining=[&](const StoryPerson& p){
    return !p.woman && p.id<512 && RosterHome(before,p)!=brand && RosterHome(after,p)==brand;
  };
  if(std::none_of(roster_people.begin(),roster_people.end(),joining))return;
  auto defaults=after;
  defaults.divisions[brand].enabled=false;
  const auto titles=brand<2?UniverseTitlesFor(brand+1):defaults.shows[brand].titles;
  const auto world=UniverseRosterDivision(ctx,b,titles[0],defaults,roster_people);
  for(const auto& person:roster_people){
    if(!joining(person))continue;
    const bool main=std::find(world.begin(),world.end(),person.id)!=world.end();
    if(!main && titles[1]>=14)continue;
    divisions.main_event.erase(person.key);divisions.midcard.erase(person.key);
    (main?divisions.main_event:divisions.midcard).emplace(person.key,0);
  }
}

void LoadDivisionPreview(PPCContext& ctx,uint8_t* b){
  division_preview={};
  std::array<std::vector<uint32_t>,2> fallback;
  for(uint32_t role=0;role<2;++role){
    division_rankings[role]=ReadEditorRanking(ctx,b,division_titles[role]);
    if(division_rankings[role].empty())
      fallback[role]=UniverseRosterDivision(ctx,b,division_titles[role],division_roster,roster_people);
  }
  const auto listed=[&](uint32_t role,uint32_t id){
    const auto& ranking=division_rankings[role];
    return UniverseRankPosition(ranking,UniverseRankKey(id))<ranking.size() ||
           std::find(fallback[role].begin(),fallback[role].end(),id)!=fallback[role].end();
  };
  for(auto i:DivisionRows()){
    const auto& person=roster_people[i];
    if(person.id==division_champions[0] || person.id==division_champions[1])continue;
    if(listed(0,person.id))division_preview.main_event.emplace(person.key,0);
    else if(listed(1,person.id))division_preview.midcard.emplace(person.key,0);
  }
  SeedNewDivisionMembers(ctx,b,UniverseRosterDraft(roster_live_days),division_roster,roster_brand,division_preview);
}

void SaveDivisionChanges(PPCContext& ctx,uint8_t* b){
  if(division_draft==division_roster.divisions[roster_brand]){
    division_notice="NO CHANGES TO SAVE";
    return;
  }
  const auto& configured=division_roster.divisions[roster_brand];
  const auto& before=configured.enabled?configured:division_preview;
  for(const auto& person:roster_people){
   if(RosterHome(division_roster,person)!=roster_brand || !IsTournamentParticipant(person.id))continue;
   if(UniverseDivisionFor(before,person,division_champions)!=
      UniverseDivisionFor(division_draft,person,division_champions)){
    division_notice="A TOURNAMENT PARTICIPANT CANNOT CHANGE DIVISIONS.";
    return;
   }
  }
  auto live=UniverseRosterDraft(roster_live_days);
  auto saved=division_draft;
  bool pending=false;
  for(const auto& p:roster_people){
    if(RosterHome(live,p)==roster_brand || RosterHome(division_roster,p)!=roster_brand)continue;
    pending=true;
    saved.main_event.erase(p.key);saved.midcard.erase(p.key);
  }
  if(live.shows[roster_brand].kind==RosterShowKind::Major && saved!=live.divisions[roster_brand]){
    live.divisions[roster_brand]=std::move(saved);
    std::string error;
    if(!UniverseBeginEdit(b,error) || !SaveUniverseRoster(live,roster_people,false,error)){
      Message(b,error,Page::DivisionMenu,"SAVE FAILED");
      return;
    }
    UniverseTitleCardsRebook(ctx,b,1u<<roster_brand);
    UniverseStoryValidate(ctx,b);
    UniverseFinishEdit(true,error);
  }
  division_roster.divisions[roster_brand]=division_draft;
  roster_plan.divisions[roster_brand]=division_draft;
  division_notice=pending?"CONFIRM TRANSFERS IN EDIT BRANDS":"DIVISIONS SAVED";
}

void HandleRosters(PPCContext& ctx,uint8_t* b,uint32_t action){
  const bool accept=action&EditorConfirm, back=action&EditorBack;
  if(!action)return;
  if(page==Page::DivisionMenu){
    if(back){Publish(Page::RosterShow,kEditDivisionsRow);return;}
    if(action&(EditorLeft|EditorRight|EditorUp|EditorDown))focus=1-focus;
    if(accept && division_titles[focus]<14){
      selected_division=RosterDivision(focus);
      Publish(Page::DivisionPicker);
    }
    return;
  }
  if(page==Page::DivisionPicker){
    if(back){
      division_draft=division_roster.divisions[roster_brand];division_notice.clear();
      Publish(Page::DivisionMenu,uint32_t(selected_division));return;
    }
    if(action&EditorAcceptName){SaveDivisionChanges(ctx,b);return;}
    const auto rows=DivisionRows(true);
    const auto count=uint32_t(rows.size());
    if(action&EditorPrevMonth)focus=focus>=kDivisionPageSize?focus-kDivisionPageSize:0;
    else if(action&EditorNextMonth)focus=std::min(focus+kDivisionPageSize,count?count-1:0);
    else focus=NativeFormMove(focus,count+1,action);
    if(!accept)return;
    if(focus==count){SaveDivisionChanges(ctx,b);return;}
    const auto& person=roster_people[rows[focus]];
    if(person.id==division_champions[0] || person.id==division_champions[1])return;
    auto& divisions=division_draft;
    if(!divisions.enabled){
      divisions.main_event=division_preview.main_event;
      divisions.midcard=division_preview.midcard;
      divisions.enabled=true;
    }
    if(divisions.legacy_midcard){
      for(auto i:rows){
        const auto& member=roster_people[i];
        if(!divisions.main_event.contains(member.key))divisions.midcard.emplace(member.key,0);
      }
      divisions.legacy_midcard=false;
    }
    auto& selected=selected_division==RosterDivision::MainEvent?divisions.main_event:divisions.midcard;
    auto& other=selected_division==RosterDivision::MainEvent?divisions.midcard:divisions.main_event;
    if(!selected.erase(person.key)){other.erase(person.key);selected.emplace(person.key,0);}
    division_notice.clear();
    return;
  }
  if(page==Page::RosterSave){
    const auto parent=RosterSaveParent();
    if(back){Publish(parent);return;}
    focus=NativeFormMove(focus,2,action);
    if(!accept)return;
    if(focus==0){
      const auto& plan=roster_save_candidate?*roster_save_candidate:roster_plan;
      uint32_t prepared=0;
      std::string error;
      if(roster_apply){
        for(uint32_t brand=0;brand<2;++brand)for(auto title:plan.shows[brand].titles){
          const auto holders=UniverseTitleHolderIds(ctx,b,title);
          for(auto id:holders){
            const auto person=std::find_if(roster_people.begin(),roster_people.end(),[id](const auto& p){return p.id==id;});
            if(person==roster_people.end() || RosterHome(plan,*person)==person->brand)continue;
            const auto other=RosterHome(plan,*person);
            if(other==brand || other>=2)continue;
            const auto& titles=plan.shows[other].titles;
            if(std::find(titles.begin(),titles.end(),title)!=titles.end())continue;
            roster_notice="Move or vacate this Superstar's championship before transferring: "+person->name;
            Message(b,roster_notice,parent,"ATTENTION");return;
          }
        }
      }
      if(roster_apply && !UniverseTitleCardsCheck(b,3,prepared,error)){roster_notice=error;Message(b,roster_notice,parent,"ATTENTION");return;}
      // Third-show membership is saved even when one of its cards already has
      // results: those cards are kept, only untouched future cards are rebooked.
      if(plan.shows[2].kind==RosterShowKind::Major && !UniverseTitleCardsCheck(b,4,prepared,error))
        UNIVERSE_LOG_INFO("Universe rosters: saving anyway, protected cards kept ({})",error);
      if(!roster_save_additions && minor_conversion_day>=0 && plan.shows[2].kind==RosterShowKind::Major){
        const auto calendar=UniverseCalendarReadSnapshot();UniverseCalendarConfig proposed;
        if(!CalendarPrepareChange(calendar,4,uint32_t(minor_conversion_day),3,proposed,error)){
          Message(b,error,parent,"DAY UNAVAILABLE");return;
        }
      }
      const auto previous_divisions=UniverseRosterDraft({}).divisions;
      uint32_t updated_divisions=0;
      for(uint32_t i=0;i<3;++i)if(plan.divisions[i]!=previous_divisions[i])updated_divisions|=1u<<i;
      if(!UniverseBeginEdit(b,error)){Message(b,error,parent,"SAVE FAILED");return;}
      if(!SaveUniverseRosterChecked(ctx,b,plan,roster_people,roster_apply,error)){Message(b,error,parent,"ATTENTION");return;}
      else{
        if(!roster_save_additions && minor_conversion_day>=0 && plan.shows[2].kind==RosterShowKind::Major){
          if(!SaveUniverseAppearance(4,0,minor_conversion_appearance) || !UniverseMinorRetire(uint32_t(minor_conversion_day),error)){
            Message(b,error.empty()?"Could not save show artwork.":error,parent,"CONVERSION INCOMPLETE");return;
          }
          const auto calendar=UniverseCalendarReadSnapshot();
          if(!UniverseCalendarSubmit(calendar.revision,calendar.current_day,4,uint32_t(minor_conversion_day),3)){
            Message(b,UniverseCalendarGetReply().message,parent,"SCHEDULE UPDATE REQUIRED");return;
          }
          minor_conversion_day=-1;
          save_appearance_after_booking=false;Publish(Page::WaitWeekly);return;
        }
        const auto rebook_mask=updated_divisions|(roster_apply?3u:0u)|(UniverseThirdBrandVisible()?4u:0u);
        if(rebook_mask)UniverseTitleCardsRebook(ctx,b,rebook_mask);
        if(roster_apply || updated_divisions)UniverseStoryValidate(ctx,b);
        roster_notice=roster_apply?"Roster transfers applied. Future cards will use the new roster.":"Brand settings saved. New third-major weekly cards use the assigned roster. Previously started cards are protected.";
        if(!roster_capacity_warning.empty())roster_notice+="\n"+roster_capacity_warning;
        if(!roster_profile){
          if(!UniverseFinishEdit(true,error)){Message(b,error,parent,"SAVE FAILED");return;}
          const auto saved=UniverseRosterDraft(roster_live_days);
          if(roster_save_additions){
            // Commit this selection separately from pending releases and show edits.
            for(const auto& [key,brand]:roster_pending)roster_plan.moves[key]=brand;
            roster_plan.divisions=saved.divisions;
            roster_pending.clear();
          }else if(!event_brand_editor){
            roster_plan=saved;
          }else{
            roster_plan.divisions=saved.divisions;
          }
          roster_notice="CHANGES SAVED";
          UNIVERSE_LOG_INFO("Universe rosters: {} saved for brand {}",roster_save_additions?"additions":"brand changes",roster_brand);
          Publish(Page::RosterShow,2);
          focus=std::min(focus,uint32_t(RosterShowRows().size()-1));
          return;
        }
      }
    }
    if(focus==0)Message(b,roster_notice,parent,"CHANGES SAVED");
    else Publish(parent);
    return;
  }
  if(page==Page::RosterAssign){
    const auto brands=MajorRosters();const auto count=uint32_t(brands.size());
    focus=NativeFormMove(focus,count+2,action);
    if(back || (accept && focus==count+1)){roster_profile=0;Close(b);return;}
    if(accept){
      const auto& person=roster_people[roster_superstar];
      const auto target=focus==count?kRosterNone:brands[focus];
      if(RosterHome(roster_plan,person)==target){
        Message(b,person.name+" is already "+(target==kRosterNone?std::string("a Free Agent."):"on "+RosterName(target)+"."),Page::RosterAssign,"NO CHANGES");return;
      }
      roster_plan.moves[person.key]=target;
      RequestRosterSave(b);
      // One confirmation only: from the profile, save directly.
      if(page==Page::RosterSave && roster_profile && roster_capacity_warning.empty()){focus=0;HandleRosters(ctx,b,EditorConfirm);}
    }
    return;
  }
  if(page==Page::Rosters){
    focus=NativeFormMove(focus,4,action);
    if(back || (accept && focus==3)){if(editing)Close(b);else Publish(Page::Home,1);return;}
    if(accept){roster_brand=focus;Publish(Page::RosterShow);}
    return;
  }
  if(page==Page::RosterShow){
    const auto rows=RosterShowRows();
    const auto count=uint32_t(rows.size());
    if(action&EditorPrevMonth)focus=focus>=kRosterPageSize?focus-kRosterPageSize:0;
    else if(action&EditorNextMonth)focus=std::min(focus+kRosterPageSize,count-1);
    else focus=NativeFormMove(focus,count,action);
    if(back || (event_brand_editor && accept && focus==1)){
      if(event_brand_editor){
        const auto live=UniverseRosterDraft(roster_live_days);
        if(live.shows[roster_brand].kind==RosterShowKind::Major){
          for(const auto& person:roster_people){
            if(RosterHome(live,person)!=roster_brand || RosterHome(roster_plan,person)!=kRosterNone)continue;
            const auto saved=live.moves.find(person.key);
            if(saved==live.moves.end())roster_plan.moves.erase(person.key);
            else roster_plan.moves[person.key]=saved->second;
          }
        }
        event_brand_editor=false;title_draft=roster_plan.shows[roster_brand].titles;
        roster_notice.clear();ReturnToEvent(9);
      }
      else{roster_plan=UniverseRosterDraft(roster_live_days);roster_notice.clear();Publish(Page::Rosters,roster_brand);}
      return;
    }
    if(action&EditorAcceptName){
      const auto live=UniverseRosterDraft(roster_live_days);
      auto candidate=roster_plan;
      if(event_brand_editor){
        candidate=live;
        for(const auto& person:roster_people)
          if(RosterHome(live,person)==roster_brand && RosterHome(roster_plan,person)==kRosterNone)
            candidate.moves[person.key]=kRosterNone;
      }
      if(candidate!=live){
        RequestRosterSave(b,std::move(candidate));
        if(page==Page::RosterSave && roster_capacity_warning.empty()){focus=0;HandleRosters(ctx,b,EditorConfirm);}
      }
      return;
    }
    if(accept && rows[focus].adjustable && !options_replay){OpenOptions(rows[focus]);return;}
    const int step=accept?1:0;
    auto& brand=roster_plan.shows[roster_brand];
    {const bool member=brand.kind==RosterShowKind::Major && focus>=kFirstRosterMember;
     const auto want=member?UniverseEditorFooter::RosterBrandRemove:UniverseEditorFooter::RosterBrand;
     if(editor_footer.load()!=want)editor_footer=want;}
    if(step && focus==0 && !event_brand_editor){
      const auto before=brand.kind;brand.kind=RosterShowKind(NativeCycle(uint32_t(brand.kind),0,3,step));
      if(brand.kind==RosterShowKind::Minor){
        brand.sources=0;
        for(uint32_t source=0;source<3;++source)if(source!=roster_brand && roster_plan.shows[source].kind==RosterShowKind::Major)brand.sources|=1u<<source;
      }
      // A brand that stops being MAJOR releases its members as free agents.
      if(before==RosterShowKind::Major && brand.kind!=RosterShowKind::Major){uint32_t released=0;
        for(const auto& p:roster_people)if(RosterHome(roster_plan,p)==roster_brand){roster_plan.moves[p.key]=kRosterNone;++released;}
        roster_notice=std::to_string(released)+" members become Free Agents when saved.";}
    }
    else if(accept && focus==1){
      brand_event=true;show=kRosterShows[roster_brand];
      snapshot=UniverseCalendarReadSnapshot();
      const auto config=CalendarConfigAt(snapshot.history,(snapshot.current_day/7+1)*7);
      weekday=brand.day;matches=config.matches[CalendarShowIndex(show)];Weekly(b);
    }else if(step && focus==2 && brand.kind==RosterShowKind::Minor)brand.sources=NativeCycle(brand.sources?brand.sources:1,1,7,step);
    else if(accept && brand.kind==RosterShowKind::Major){
      if(focus==2){roster_pending.clear();Publish(Page::RosterPicker);return;}
      const auto members=RosterRows(true);
      if(focus==kEditDivisionsRow){
        roster_people=UniverseRosterPeople(ctx,b);
        division_roster=roster_plan;
        division_draft=division_roster.divisions[roster_brand];
        division_notice.clear();
        division_champions=UniverseDivisionChampions(ctx,b,division_roster,roster_brand);
        const auto titles=roster_brand<2?UniverseTitlesFor(roster_brand+1):division_roster.shows[roster_brand].titles;
        for(uint32_t i=0;i<2;++i){
          division_titles[i]=titles[i];
          division_title_names[i]=titles[i]<14?UniverseTitleName(ctx,b,titles[i]):"NO CHAMPIONSHIP ASSIGNED";
          division_champion_names[i]=division_champions[i]<512?UniverseTitlePersonName(ctx,b,division_champions[i]):"VACANT";
        }
        LoadDivisionPreview(ctx,b);
        Publish(Page::DivisionMenu,division_titles[0]<14?0:1);return;
      }
      if(focus>=kFirstRosterMember && focus-kFirstRosterMember<members.size()){
        const auto& person=roster_people[members[focus-kFirstRosterMember]];
        roster_plan.moves[person.key]=kRosterNone;
        roster_notice=person.name+" removed from roster.";
        if(const auto warning=RosterCapacityWarning(roster_plan,roster_people);!warning.empty())roster_notice+="\n"+warning;
        focus=std::min(focus,count-2);
      }
    }
    return;
  }
  if(page==Page::RosterPicker){
    if(back){roster_pending.clear();Publish(Page::RosterShow,2);return;}
    const auto rows=RosterRows(false);
    const auto count=uint32_t(rows.size())+1;
    if(action&EditorPrevMonth)focus=focus>=kRosterPageSize?focus-kRosterPageSize:0;
    else if(action&EditorNextMonth)focus=std::min(focus+kRosterPageSize,count-1);
    else focus=NativeFormMove(focus,count,action);
    if(!(accept || (action&EditorAcceptName)))return;
    if(focus==0 || (action&EditorAcceptName)){
      if(roster_pending.empty()){Publish(Page::RosterShow,2);return;}
      const auto live=UniverseRosterDraft(roster_live_days);
      // A new major show needs its roster to meet the minimum before it can be saved.
      const bool new_major=live.shows[roster_brand].kind!=RosterShowKind::Major;
      auto candidate=new_major?roster_plan:live;
      for(const auto& [key,brand]:roster_pending)candidate.moves[key]=brand;
      auto& divisions=candidate.divisions[roster_brand];
      if(divisions.enabled)
        SeedNewDivisionMembers(ctx,b,new_major?roster_plan:live,candidate,roster_brand,divisions);
      if(new_major){
        roster_plan=std::move(candidate);
        roster_pending.clear();
        roster_notice="SAVE THE NEW MAJOR SHOW TO APPLY THESE ROSTER CHANGES.";
        Publish(Page::RosterShow,2);
      }else{
        RequestRosterSave(b,std::move(candidate),true);
        if(page==Page::RosterSave && roster_capacity_warning.empty()){focus=0;HandleRosters(ctx,b,EditorConfirm);}
      }
      return;
    }
    const auto& person=roster_people[rows[focus-1]];
    if(roster_pending.contains(person.key))roster_pending.erase(person.key);
    else roster_pending[person.key]=roster_brand;
    return;
  }
  if(back){if(roster_rank_detail){roster_rank_detail=false;return;}Close(b);return;}
  if(accept && !roster_rank_detail){
    roster_rank_detail=true;
    roster_contenders=UniverseRosterContenders(ctx,b,roster_plan.shows[roster_brand].titles[roster_role],roster_brand,roster_plan,roster_people);
    return;
  }
  const auto role=NativeFormMove(roster_role,4,action);
  if(role!=roster_role){
    roster_role=role;
    roster_contenders=UniverseRosterContenders(ctx,b,roster_plan.shows[roster_brand].titles[role],roster_brand,roster_plan,roster_people);
  }
}
// Use the same merged current-card accessor as the native simulator.
bool ReadSimulationMatch(PPCContext& context,uint8_t* b,uint32_t slot,SimulationMatch& result,bool labels){
  if(slot>=kUniversePpvMax || !Read(b,0x82E407B4))return false;
  auto c=context;
  c.r1.u64=context.r1.u32-160;
  const auto access=c.r1.u32+80, participant=access+24;
  c.r3.u64=access;sub_825AC1E8(c,b);
  c.r3.u64=access;c.r4.u64=slot;sub_825AC5D0(c,b);
  const auto record=c.r3.u32;
  const auto data=Read(b,access+4);
  bool valid=record && data && b[record+3]==1;
  if(valid){
    result.slot=slot;result.day=Read(b,data+23696);
    std::memcpy(result.record.data(),b+record,result.record.size());
    c.r3.u64=result.record[0];sub_828B3E88(c,b);
    result.rumble=c.r3.u32==1;
    const uint32_t count=result.record[2];
    valid=count>=2 && count<=(result.rumble?30u:6u);
    for(uint32_t i=0;valid && i<count;++i){
      c.r3.u64=record;c.r4.u64=participant;c.r5.u64=i;sub_825B6798(c,b);
      if(!c.r3.u32){valid=false;break;}
      if(b[participant+2])continue; // Managers are not eligible winners.
      const auto id=(uint32_t(b[participant])<<8)|b[participant+1];
      if(id>=512){valid=false;break;}
      const auto team=result.rumble?i:uint32_t(b[participant+3]);
      auto side=std::find_if(result.sides.begin(),result.sides.end(),
                            [team](const auto& entry){return entry.team==team;});
      if(side==result.sides.end()){
        result.sides.push_back({team,i,{}});
        side=std::prev(result.sides.end());
      }
      if(labels){
        auto name=UniverseTitlePersonName(c,b,id);
        if(name.empty())name="SUPERSTAR "+std::to_string(id);
        if(!side->label.empty())side->label+=" & ";
        side->label+=name;
      }
    }
  }
  c.r3.u64=access;sub_825AC248(c,b);
  return valid && result.sides.size()>=2;
}
uint32_t SimulationSlot(uint8_t* b,uint32_t screen){
  const auto row=Read(b,screen+816);
  return row<kUniversePpvMax?Read(b,UniverseMenuRowMap(screen)+row*4):kUniversePpvMax;
}
void PlayEditorSound(PPCContext& ctx,uint8_t* b,uint32_t id){
  auto sound=ctx;
  sound.r3.u64=id;
  sound.r4.u64=0;
  sub_823D76E8(sound,b);
}
void PublishMatchOrder(){
 std::lock_guard lock(editor_bridge_mutex);
 match_order_popup.rows.clear();
 for(const auto source:match_order)match_order_popup.rows.push_back(match_order_rows[source]);
 match_order_popup.focus=focus;
 match_order_popup.held=match_order_grab.load();
}
bool OpenMatchOrder(PPCContext& ctx,uint8_t* b,uint32_t screen){
 UniverseCardEditSnapshot snapshot;
 std::string notice;
 if(!UniverseReadEditableCard(ctx,b,snapshot,notice))return false;
 match_order_snapshot=snapshot;
 match_order_screen=screen;
 match_order_rows.clear();
 match_order.clear();
 for(uint32_t i=0;i<snapshot.count;++i){
  const auto* record=snapshot.records.data()+i*88;
  UniverseMatchOrderRow row;
  row.played=record[3]==2;
  if(record[3]){
   row.type=UniverseCardMatchType(ctx,b,record[0]);
   if(row.type.empty())row.type="MATCH";
   row.stakes=UniverseCardStakesLabel(ctx,b,snapshot.day,snapshot.show,i);
   if((record[4]&1) && record[1]<14){
    row.belt=UniverseTitleRankingPicture(record[1]);
    const auto title=UniverseEditorChampionshipLabel(UniverseTitleName(ctx,b,record[1]));
    row.stakes=row.stakes.empty()?title:title+" | "+row.stakes;
   }
   for(uint32_t p=0;p<std::min<uint32_t>(record[2],6);++p){
    const auto* person=record+16+p*12;
    const auto id=(uint32_t(person[0])<<8)|person[1];
    if(id>=512)continue;
    auto name=UniverseTitlePersonName(ctx,b,id);
    if(!row.name.empty())row.name+=" VS ";
    row.name+=name;
    row.portraits.push_back(UniverseTitlePortrait(id,name));
   }
  }else row.type="UNBOOKED";
  match_order_rows.push_back(std::move(row));
  match_order.push_back(uint8_t(i));
 }
 const auto selected=SimulationSlot(b,screen);
 Publish(Page::MatchOrder,selected<snapshot.count?selected:0);
 match_order_grab=false;
 {
  std::lock_guard lock(editor_bridge_mutex);
  match_order_popup={};
  match_order_popup.visible=true;
  match_order_popup.notice=std::move(notice);
 }
 PublishMatchOrder();
 PlayEditorSound(ctx,b,0);
 UNIVERSE_LOG_INFO("Universe match order: opened day {} show {} count {}",snapshot.day,snapshot.show,snapshot.count);
 return true;
}
void CloseMatchOrder(){
 match_order_grab=false;
 {
  std::lock_guard lock(editor_bridge_mutex);
  match_order_popup={};
 }
 Publish(Page::Idle);
}
void HandleMatchOrder(PPCContext& ctx,uint8_t* b,uint32_t action){
 if(action&EditorBack){
  UNIVERSE_LOG_INFO("Universe match order: discarded day {} show {}",match_order_snapshot.day,match_order_snapshot.show);
  PlayEditorSound(ctx,b,1);
  CloseMatchOrder();
  return;
 }
 if(action&EditorConfirm){
  if(!UniverseNativeEditorMatchOrder().notice.empty())PlayEditorSound(ctx,b,3);
  else {match_order_grab=!match_order_grab.load();PlayEditorSound(ctx,b,0);}
 }
 const auto previous=focus;
 const bool limited=!UniverseNativeEditorMatchOrder().notice.empty();
 if((action&EditorUp) && focus>0)--focus;
 if((action&EditorDown) && focus+1<match_order.size())++focus;
 if(previous!=focus)PlayEditorSound(ctx,b,2);
 const bool held=match_order_grab.load();
 if(previous!=focus && held && !limited){
  std::swap(match_order[previous],match_order[focus]);
  UNIVERSE_LOG_INFO("Universe match order: moved slot {} to {}",previous,focus);
 }
 if((action&EditorAcceptName) && !limited){
  std::string notice;
  if(UniverseSaveCardOrder(ctx,b,match_order_snapshot,match_order,match_order_screen,notice)){
   const auto map=UniverseMenuRowMap(match_order_screen);
   for(uint32_t row=0;row<match_order.size();++row)if(Read(b,map+row*4)==focus){
    Write(b,match_order_screen+56,row);
    Write(b,match_order_screen+816,row);
    break;
   }
   PlayEditorSound(ctx,b,0);
   CloseMatchOrder();
   return;
  }
  PlayEditorSound(ctx,b,3);
  std::lock_guard lock(editor_bridge_mutex);
  match_order_popup.notice=std::move(notice);
 }
 PublishMatchOrder();
}
bool tournament_match_edit=false;
constexpr std::array<uint8_t,4> tournament_match_rules{0,0x4D,0x2B,0x3C};
void OpenMatchEdit(PPCContext& ctx,uint8_t* b,uint32_t screen){
 match_edit_row=Read(b,screen+56);
 match_order_screen=screen;
 UniverseCardEditSnapshot snapshot;
 std::string notice;
 const auto slot=SimulationSlot(b,screen);
 tournament_match_edit=UniverseReadEditableCard(ctx,b,snapshot,notice) && slot<snapshot.count &&
  !UniverseTournamentCardLabel(snapshot.day,snapshot.show,snapshot.records.data()+slot*88).empty();
 uint32_t selected=0;
 if(tournament_match_edit){
  const auto current=std::ranges::find(tournament_match_rules,snapshot.records[slot*88]);
  if(current!=tournament_match_rules.end())selected=uint32_t(current-tournament_match_rules.begin());
 }
 {
  std::lock_guard lock(editor_bridge_mutex);
  simulation_popup=tournament_match_edit?UniverseSimulationPopup{{"NORMAL","EXTREME RULES","FALLS COUNT ANYWHERE","STEEL CAGE"},selected}:
     UniverseSimulationPopup{{"JUST CHANGE THE PARTICIPANTS","CUSTOMIZE FREELY"},0};
 }
 Publish(Page::MatchEdit,selected);
 PlayEditorSound(ctx,b,0);
 UNIVERSE_LOG_INFO("Universe match edit: RB opened popup on row {}",match_edit_row);
}
void HandleMatchEdit(PPCContext& ctx,uint8_t* b,uint32_t root,uint32_t screen,uint32_t action){
 if(!(action&(EditorBack|EditorConfirm))){
  const auto next=NativeFormMove(focus,tournament_match_edit?uint32_t(tournament_match_rules.size()):2u,action);
  if(next==focus)return;
  focus=next;
  PlayEditorSound(ctx,b,2);
  std::lock_guard lock(editor_bridge_mutex);
  simulation_popup.focus=focus;
  return;
 }
 direct_match_preview.reset();
 full_match_edit_target.reset();
 const auto choice=focus;
 Publish(Page::Idle);
 if(action&EditorBack){PlayEditorSound(ctx,b,1);return;}
 if(match_edit_row>=Read(b,screen+60))return;
 Write(b,screen+56,match_edit_row);
 Write(b,screen+816,match_edit_row);
 const auto slot=SimulationSlot(b,screen);
 UniverseCardEditSnapshot snapshot;
 std::string notice;
 if(!UniverseReadEditableCard(ctx,b,snapshot,notice) || slot>=snapshot.count ||
    snapshot.records[slot*88+3]!=1 || (snapshot.show==5 && PpvProtectedDate(snapshot.day))){
  PlayEditorSound(ctx,b,3);
  UNIVERSE_LOG_INFO("Universe match edit: rejected locked slot {}",slot);
  return;
 }
 if(!UniverseTournamentCardLabel(snapshot.day,snapshot.show,snapshot.records.data()+slot*88).empty()){
  const bool changed=tournament_match_edit && choice<tournament_match_rules.size() &&
   UniverseTournamentSetCardRule(ctx,b,slot,tournament_match_rules[choice]);
  if(changed)UniverseRefreshMatchStakesCardMenu(ctx,b,screen);
  PlayEditorSound(ctx,b,changed?0:3);return;
 }
 if(tournament_match_edit){PlayEditorSound(ctx,b,3);return;}
 UNIVERSE_LOG_INFO("Universe match edit: confirmed mode {} day {} show {} slot {}",choice,snapshot.day,snapshot.show,slot);
 match_edit_focus=match_edit_row;
 match_edit_focus_screen=screen;
 if(choice==1){
  full_match_edit_target=std::pair{snapshot.day,slot};
  full_edit_entered_selector=false;
  std::copy_n(snapshot.records.begin()+slot*88,88,full_match_edit_original.begin());
  if(!UniverseBeginCardParticipantEdit(ctx,b,slot,true) ||
     !UniverseOpenNativeCardCustomization(ctx,b,root,screen)){
   UniverseCancelCardParticipantEdit();
   full_match_edit_target.reset();
   match_edit_focus_screen=0;
   PlayEditorSound(ctx,b,3);
   UNIVERSE_LOG_INFO("Universe match edit: CUSTOMIZE FREELY could not open slot {}",slot);
  }else UNIVERSE_LOG_INFO("Universe match edit: CUSTOMIZE FREELY pinned to day {} slot {}",snapshot.day,slot);
 }else if(UniverseBeginCardParticipantEdit(ctx,b,slot)){
  auto call=ctx;
  call.r3.u64=screen;
  sub_82496A88(call,b);
  const auto universe=Read(b,0x82EC4B50);
  if(universe)Write(b,universe+24,slot);
 }
}
uint32_t PreviewSimulationSlot(uint8_t* b){
  const auto universe=Read(b,0x82EC4B50);
  if(!universe)return kUniversePpvMax;
  if(full_match_edit_target && full_match_edit_target->first==CurrentMatchDay(b)){
    const auto slot=full_match_edit_target->second;
    Write(b,universe+24,slot);
    return slot;
  }
  return Read(b,universe+24);
}
bool OpenSimulation(PPCContext& ctx,uint8_t* b,uint32_t screen,bool preview=false){
  const auto root=Read(b,0x82EDE628);
  if(!root || !screen || editing || form_open || !canvas || !pool)return false;
  SimulationMatch match;
  const auto slot=preview?PreviewSimulationSlot(b):SimulationSlot(b,screen);
  if(!ReadSimulationMatch(ctx,b,slot,match,true)){
    UNIVERSE_LOG_INFO("Universe simulation picker: no eligible pending bout at slot {}",slot);
    if(UniverseWideCardsEnabled(b)){PlayEditorSound(ctx,b,3);return true;}
    return false;
  }
  if(match.rumble && PpvNativeRoadDate(match.day)){UNIVERSE_LOG_INFO("Universe native Road to WrestleMania: native simulation retained for day {} slot {}",match.day,slot);return false;}
  UNIVERSE_LOG_INFO("Universe simulation picker: opened for day {} slot {} with {} sides",match.day,slot,match.sides.size());
  simulation_screen=screen;
  simulation_from_preview=preview;
  simulation_match=std::move(match);
  owner=root;form_anchor=false;form_font=0;
  // The host input bridge holds the pad while the match update handles
  // the popup. Keep the native widget active so its update still runs.
  {
    std::lock_guard lock(editor_bridge_mutex);
    simulation_popup={};
    for(const auto& side:simulation_match.sides)simulation_popup.rows.push_back(side.label);
    simulation_popup.rows.emplace_back("RANDOM WINNER");
    simulation_popup.rows.emplace_back("CANCEL");
  }
  Publish(Page::Simulate);
  PlayEditorSound(ctx,b,0);
  return true;
}
// The native match setup reads the controller at +44. The selector's
// controller badges read the companion value at +56.
uint32_t PlayAsRecord(uint8_t* b,uint32_t position){
  const auto manager=Read(b,0x82EDE630);
  if(!manager || position>5)return 0;
  const auto mode=Read(b,manager+13520);
  return mode<10?manager+120+mode*1352+position*204:0;
}
void SetPlayAsController(uint8_t* b,uint32_t record,int port){
  if(!record)return;
  Write(b,record+44,uint32_t(port));
  Write(b,record+56,uint32_t(port));
}
// The first native count is the number of competitors. The second
// describes manager positions, which can retain IDs from an earlier match.
std::vector<PlayAsParticipant> PlayAsLineup(uint8_t* b,uint32_t pane,
                                            std::span<const uint8_t> booked={}){
  const auto slots=Read(b,pane+88);
  if(!slots || slots>6)return {};
  std::vector<PlayAsParticipant> lineup;
  for(uint32_t i=0;i<slots;++i){
    const auto record=pane+120+i*204;
    const auto id=Read(b,record);
    if(id>=512 || id==322 || !Read(b,record+4))continue;
    if(std::none_of(lineup.begin(),lineup.end(),[id](auto player){return player.id==id;}))
      lineup.push_back({i,id,Read(b,record+12)});
  }
  if(booked.empty())return lineup;
  if(booked.size()!=88 || booked[2]>6)return {};
  std::vector<PlayAsParticipant> ordered;
  for(unsigned i=0;i<booked[2];++i){
    const auto member=booked.data()+16+i*12;
    if(member[2])continue;
    const auto id=uint32_t(member[0])*256+member[1];
    const auto match=std::find_if(lineup.begin(),lineup.end(),[id](auto player){return player.id==id;});
    if(match==lineup.end())return {};
    ordered.push_back({match->position,id,member[3]});
    lineup.erase(match);
  }
  return ordered;
}
std::vector<PlayAsParticipant> ReadPlayAsLineup(PPCContext& ctx,uint8_t* b,uint32_t input){
  const auto manager=Read(b,0x82EDE630);
  if(!manager)return {};
  auto query=ctx;query.r3.u64=manager;sub_827323D8(query,b);
  const auto pane=query.r3.u32;
  if(!pane)return {};
  query=ctx;query.r3.u64=Read(b,pane);sub_828B3E88(query,b);
  // Rumble uses the native entrant selector and a separate (up to 30)
  // entrant list. Its controller assignments are not these six slots.
  if(query.r3.u32==1)return {};
  if(direct_preview_frontend && Read(b,direct_preview_frontend)==input-28){
    SimulationMatch match;
    if(!ReadSimulationMatch(ctx,b,PreviewSimulationSlot(b),match,false) || match.rumble)return {};
    return PlayAsLineup(b,pane,match.record);
  }
  return PlayAsLineup(b,pane);
}
bool OpenPlayAs(PPCContext& ctx,uint8_t* b,uint32_t input){
  const auto root=Read(b,0x82EDE628);
  if(!root || !input || editing || form_open)return false;
  auto lineup=ReadPlayAsLineup(ctx,b,input);
  if(lineup.size()<2)return false;
  UniversePlayAsPopup popup;
  for(uint32_t port=0;port<kMaxPlayers;++port){
    const auto type=PlayerPadType(port);
    if(type!=PadType::kNone)popup.pads.push_back({int(port),uint8_t(type)});
  }
  const auto connected=[&](int port){
    return std::any_of(popup.pads.begin(),popup.pads.end(),[&](const auto& pad){return pad.port==port;});
  };
  for(const auto& [position,id,side]:lineup){
    const auto record=PlayAsRecord(b,position);
    if(!record)return false;
    int port=int32_t(Read(b,record+44));
    if(port<0 || port>3 || !connected(port))port=-1;
    for(const auto& row:popup.rows)if(row.port==port)port=-1;
    auto name=UniverseTitlePersonName(ctx,b,id);
    if(name.empty())name="SUPERSTAR "+std::to_string(id);
    popup.rows.push_back({std::move(name),port,side});
  }
  if(popup.pads.empty())return false;
  std::array<unsigned,6> side_counts{};
  for(const auto& row:popup.rows)
    if(row.side<side_counts.size() && ++side_counts[row.side]>1)popup.has_partners=true;
  play_as_launch={};
  play_as_participants=std::move(lineup);
  play_as_screen=input;
  owner=root;form_anchor=false;form_font=0;
  UNIVERSE_LOG_INFO("Universe PLAY AS: opened with {} participants and {} controllers",popup.rows.size(),popup.pads.size());
  {
    std::lock_guard lock(editor_bridge_mutex);
    play_as_popup=std::move(popup);
  }
  Publish(Page::PlayAs);
  PlayEditorSound(ctx,b,0);
  return true;
}
void HandlePlayAs(PPCContext& ctx,uint8_t* b,uint32_t action){
  if(!action)return;
  if(action&EditorBack){PlayEditorSound(ctx,b,1);Close(b);return;}
  UniversePlayAsPopup popup;
  {
    std::lock_guard lock(editor_bridge_mutex);
    popup=play_as_popup;
  }
  const auto count=uint32_t(popup.rows.size());
  if(!count){Close(b);return;}
  popup.notice.clear();
  const auto previous=popup.focus;
  const auto watch_row=count+unsigned(popup.has_partners);
  popup.focus=NativeFormMove(popup.focus,watch_row+1,action&(EditorUp|EditorDown));
  const bool watch=popup.focus==watch_row;
  const bool partners=popup.has_partners && popup.focus==count;
  if((action&EditorAcceptName) || (watch && (action&EditorConfirm))){
    if(ReadPlayAsLineup(ctx,b,play_as_screen)!=play_as_participants){
      popup.notice="THE MATCH LINEUP CHANGED. REOPEN PLAY AS.";
      PlayEditorSound(ctx,b,3);
    }else{
      const bool all_cpu=watch || std::none_of(popup.rows.begin(),popup.rows.end(),[](const auto& row){return row.port>=0;});
      if(all_cpu)for(uint32_t i=0;i<6;++i)SetPlayAsController(b,PlayAsRecord(b,i),-1);
      play_as_launch={};
      for(uint32_t i=0;i<count;++i){
        const auto& participant=play_as_participants[i];
        const auto position=participant.position;
        const int port=all_cpu?-1:popup.EffectivePort(popup.rows[i]);
        play_as_launch.controllers.emplace_back(participant.id,port);
        if(!all_cpu)SetPlayAsController(b,PlayAsRecord(b,position),port);
        UNIVERSE_LOG_INFO("Universe PLAY AS: position {} '{}' controller {}",position,popup.rows[i].name,
                          port<0?std::string("CPU"):std::to_string(port+1)+"P");
      }
      if(all_cpu)UNIVERSE_LOG_INFO("Universe PLAY AS: starting CPU VS CPU");
      const auto input=play_as_screen;
      Close(b);
      PlayEditorSound(ctx,b,0);
      play_as_confirmed=true;
      auto native=ctx;
      native.r3.u64=input;
      sub_8247AFC8(native,b);
      play_as_confirmed=false;
      if(!play_as_launch.armed)play_as_launch={};
      return;
    }
  }else{
    if(partners && (action&(EditorConfirm|EditorRight|EditorLeft))){
      popup.control_partners=!popup.control_partners;
      PlayEditorSound(ctx,b,0);
    }else if(!watch && (action&(EditorConfirm|EditorRight|EditorLeft))){
      // Cycle the row's controller: CPU, then each connected player in order.
      std::vector<int> choices{-1};
      for(const auto& pad:popup.pads)choices.push_back(pad.port);
      auto& row=popup.rows[popup.focus];
      const auto at=std::find(choices.begin(),choices.end(),row.port);
      size_t index=at==choices.end()?0:size_t(at-choices.begin());
      index=(action&EditorLeft)?(index+choices.size()-1)%choices.size():(index+1)%choices.size();
      row.port=choices[index];
      if(row.port>=0)for(uint32_t i=0;i<count;++i)
        if(i!=popup.focus && popup.rows[i].port==row.port)popup.rows[i].port=-1;
      PlayEditorSound(ctx,b,0);
    }else if(popup.focus!=previous)PlayEditorSound(ctx,b,2);
  }
  std::lock_guard lock(editor_bridge_mutex);
  play_as_popup=std::move(popup);
}
bool SameSimulation(const SimulationMatch& a,const SimulationMatch& b){
  return a.slot==b.slot && a.day==b.day && a.rumble==b.rumble &&
         (a.rumble?a.record==b.record:UniverseSameResultMatch(a.record.data(),b.record.data()));
}
void HandleSimulation(PPCContext& ctx,uint8_t* b,uint32_t action){
  if(!action)return;
  if(action&EditorBack){PlayEditorSound(ctx,b,1);Close(b);return;}
  const auto count=uint32_t(simulation_match.sides.size());
  const auto previous=focus;
  focus=NativeFormMove(focus,count+2,action);
  {
    std::lock_guard lock(editor_bridge_mutex);
    simulation_popup.focus=focus;
  }
  if(!(action&EditorConfirm)){
    if(focus!=previous)PlayEditorSound(ctx,b,2);
    return;
  }
  if(focus==count+1){PlayEditorSound(ctx,b,1);Close(b);return;}
  SimulationMatch current;
  const auto slot=simulation_from_preview?PreviewSimulationSlot(b):SimulationSlot(b,simulation_screen);
  if(!ReadSimulationMatch(ctx,b,slot,current,false) ||
     !SameSimulation(simulation_match,current)){
    REXLOG_WARN("Universe simulation picker: selected match changed");
    PlayEditorSound(ctx,b,3);
    Close(b);
    return;
  }
  if(simulation_from_preview && UniverseHasPendingPreviewStakes()){
    if(!UniverseSavePendingPreviewStakes(ctx,b,slot) || !ReadSimulationMatch(ctx,b,slot,current,false)){
      PlayEditorSound(ctx,b,3);
      Close(b);
      return;
    }
    simulation_match.record=current.record;
  }
  simulation_choice=focus;
  simulation_override=&simulation_match;
  simulation_committed=false;
  Close(b);
  auto native=ctx;
  if(simulation_from_preview){
    // Run the same single-match action used by the card menu while the
    // chosen winner is still in scope. Then return from the VS screen.
    native.r3.u64=Read(b,0x82EC4B54);
    native.r4.u64=slot;
    native.r5.u64=0;
    if(native.r3.u32)sub_825B5600(native,b);
    if(simulation_committed){
      UniverseMatchStakesLeavePreview(false);
      finished_preview_simulation=(uint64_t(current.day+1)<<32)|slot;
      native=ctx;
      native.r3.u64=simulation_screen;
      __imp__sub_8247AFC8(native,b);
    }
  }else{
    native.r3.u64=simulation_screen;native.r4.u64=1;
    if(UniverseWideCardsEnabled(b))UniverseWideSimulateAction(native,b);
    else __imp__sub_824965B8(native,b);
  }
  simulation_override=nullptr;
  if(!simulation_committed){
    PlayEditorSound(ctx,b,3);
    REXLOG_WARN("Universe simulation picker: native result was not saved");
  } // The native callback already plays its success cue.
}
// Called only inside the native single-match callback. Native post-match
// processing follows this function, including titles, card refresh and save.
bool CommitSimulationWinner(PPCContext& context,uint8_t* b){
  if(!simulation_override)return false;
  const auto& match=*simulation_override;
  const auto slot=context.r3.u32;
  if(slot!=match.slot)return false;
  SimulationMatch current;
  if(!ReadSimulationMatch(context,b,slot,current,false) || !SameSimulation(match,current)){
    context.r3.u64=0;
    return true;
  }
  const auto count=uint32_t(current.sides.size());
  auto c=context;
  uint32_t choice=simulation_choice;
  if(choice>=count){sub_826AB848(c,b);choice=c.r3.u32%count;}
  const auto& winner=current.sides[choice];
  const auto& opponent=current.sides[(choice+1)%count];
  c=context;c.r1.u64=context.r1.u32-144;
  const auto access=c.r1.u32+80;
  c.r3.u64=access;sub_825AC1E8(c,b);
  c.r3.u64=access;sub_825AC278(c,b);const auto show=c.r3.u32;
  c.r3.u64=access;sub_825AC488(c,b);const auto week=c.r3.u32;
  c.r3.u64=access;c.r4.u64=show;c.r5.u64=week;c.r6.u64=slot;
  c.r7.u64=winner.representative;c.r8.u64=opponent.representative;c.r9.u64=1;
  sub_825AE520(c,b);
  simulation_committed=c.r3.u32==1;
  c.r3.u64=access;sub_825AC248(c,b);
  UNIVERSE_LOG_INFO("Universe simulation: day {} show {} slot {} winner side {} saved {}",match.day,show,slot,winner.team,simulation_committed);
  context.r3.u64=simulation_committed?1:0;
  return true;
}
// Text from the game can include private-use logo glyphs unsupported by the
// host font. Spell out the championship logo and keep wrestler names intact.
std::string RankDisplayText(std::string text,bool championship=false){
#ifdef _WIN32
 if(text.empty())return text;
 const auto size=int(text.size());
 const auto count=MultiByteToWideChar(CP_UTF8,0,text.data(),size,nullptr,0);
 if(count>0){
  std::wstring wide(count,L'\0');
  MultiByteToWideChar(CP_UTF8,0,text.data(),size,wide.data(),count);
  std::wstring clean;
  for(wchar_t ch:wide){
   if((ch>=0xE000 && ch<=0xF8FF) || ch==0xFFFD){if(championship && clean.empty())clean=L"WWE ";continue;}
   if(ch==L' ' && (clean.empty() || clean.back()==L' '))continue;
   if(ch>=0x20)clean+=ch;
  }
  if(clean.empty())return {};
  std::wstring upper(clean.size()+8,L'\0');
  const auto n=LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_UPPERCASE,clean.data(),int(clean.size()),upper.data(),int(upper.size()),nullptr,nullptr,0);
  if(n>0){upper.resize(n);clean=std::move(upper);}
  const auto bytes=WideCharToMultiByte(CP_UTF8,0,clean.data(),int(clean.size()),nullptr,0,nullptr,nullptr);
  if(bytes>0){text.resize(bytes);WideCharToMultiByte(CP_UTF8,0,clean.data(),int(clean.size()),text.data(),bytes,nullptr,nullptr);return text;}
 }
#else
 if(championship && !text.empty() && static_cast<unsigned char>(text.front())==0x80)text.replace(0,1,"WWE");
#endif
 for(char& ch:text)if(static_cast<unsigned char>(ch)<128)ch=char(std::toupper(static_cast<unsigned char>(ch)));
 return text;
}
void PublishRankEditor(){
 UniverseRankingPopup data;data.focus=rank_draft.focus;data.held=rank_draft.held;
 data.swap=rank_draft.swap;data.notice=rank_notice;
 {
  std::lock_guard lock(editor_bridge_mutex);
  data.title=rank_popup.title;data.champion=rank_popup.champion;data.belt=rank_popup.belt;
  data.brand=rank_popup.brand;data.brand_logo=rank_popup.brand_logo;
  data.champion_first=rank_popup.champion_first;data.champion_partner=rank_popup.champion_partner;
 }
 editor_footer=data.held>=rank_draft.rows.size()?UniverseEditorFooter::RankEdit:
   data.swap?UniverseEditorFooter::RankSwap:UniverseEditorFooter::RankMove;
 const auto count=uint32_t(rank_draft.rows.size());
 constexpr auto visible=UniverseRankingPopup::visible_rows;
 data.first_visible=count>visible?std::min(data.focus>2?data.focus-2:0u,count-visible):0;
 for(uint32_t i=0;i<count;++i){
  const auto& entry=rank_draft.rows[i];UniverseRankingRow row;
  row.label=rank_labels.at(entry);
  if(i>=data.first_visible && i<data.first_visible+visible){
   const auto split=entry[1]<512?row.label.find(" & "):std::string::npos;
   row.first=UniverseTitlePortrait(entry[0],row.label.substr(0,split));
   if(split!=std::string::npos)row.partner=UniverseTitlePortrait(entry[1],row.label.substr(split+3));
  }
  row.label=RankDisplayText(std::move(row.label));
  data.rows.push_back(std::move(row));
 }
 std::lock_guard lock(editor_bridge_mutex);rank_popup=std::move(data);
}
void HandleRankEditor(PPCContext& ctx,uint8_t* b,uint32_t action){
 if(!action)return;
 rank_notice.clear();
 if(action&EditorBack){
  if(rank_replace_earned[0]<512){rank_replace_earned={512,512};PublishRankEditor();return;}
  if(!rank_draft.CancelPick()){Close(b);return;}
 }else if(action&EditorAcceptName){
  if(!rank_draft.rows.empty()){
   const bool changed=UniverseEffectiveRankOrder(ctx,b,rank_edit_title)!=rank_draft.rows;
   const auto earned=changed?UniverseEarnedContender(ctx,b,rank_edit_title):UniverseRankEntry{512,512};
   if(earned[0]<512 && earned!=rank_draft.rows.front() && rank_replace_earned!=earned){
    rank_replace_earned=earned;
    const auto name=[&](UniverseRankEntry entry){
     auto label=UniverseTitlePersonName(ctx,b,entry[0]);
     if(entry[1]<512)label+=" & "+UniverseTitlePersonName(ctx,b,entry[1]);
     return RankDisplayText(std::move(label));
    };
    rank_notice=name(earned)+" WILL LOSE THEIR EARNED TITLE SHOT.\nSTART AGAIN TO CONFIRM "+
       name(rank_draft.rows.front())+" AS #1 CONTENDER.";
    PublishRankEditor();PlayEditorSound(ctx,b,3);return;
   }
   if(!changed || SaveUniverseRankOrder(ctx,b,rank_edit_title,rank_draft.rows,rank_notice,rank_replace_earned)){
    if(changed)UniverseRankingCardsRebook(ctx,b,rank_edit_title);
    const auto screen=rank_active_screen;Close(b);
    if(screen && Read(b,screen+940)==1 && Read(b,screen+2944)==rank_edit_title){
     auto refresh=ctx;refresh.r3.u64=screen;sub_8249CAC8(refresh,b);
    }
    return;
   }
  }
 }else{
  rank_replace_earned={512,512};
  if((action&EditorSwap) && rank_draft.held<rank_draft.rows.size()){rank_draft.swap=!rank_draft.swap;if(!rank_draft.swap)rank_draft.focus=rank_draft.held;}
  if(action&EditorUp)rank_draft.Move(-1);
  if(action&EditorDown)rank_draft.Move(1);
  if(action&EditorConfirm)rank_draft.Select();
 }
 PublishRankEditor();
 PlayEditorSound(ctx,b,!rank_notice.empty()?3u:action&EditorBack?1u:action&(EditorConfirm|EditorSwap)?0u:2u);
}
std::optional<TournamentDate> NextTournamentDate(const TournamentBracket& bracket){
 std::optional<TournamentDate> next;
 for(const auto& match:bracket.matches)
  if(!TournamentMatchFinished(match) && match.date && (!next || match.date->day<next->day))next=match.date;
 return next;
}

std::vector<uint32_t> TournamentCurrentEditions(uint32_t day){
 std::vector<uint32_t> rows;
 for(uint32_t i=0;i<tournament_hub.tournaments.size();++i){
  const auto& bracket=tournament_hub.tournaments[i];
  if(bracket.rules.type==TournamentType::KingOfTheRing && !bracket.cancelled && (!TournamentComplete(bracket) || bracket.rules.annual_month))
   rows.push_back(i);
 }
 const auto key=[&](uint32_t i){
  const auto next=NextTournamentDate(tournament_hub.tournaments[i]);
  return next?std::pair{next->day>day,next->day}:std::pair{false,UINT32_MAX};
 };
 std::stable_sort(rows.begin(),rows.end(),[&](uint32_t a,uint32_t z){return key(a)<key(z);});
 return rows;
}

bool TournamentScheduleDraft(TournamentBracket&,uint32_t final,uint32_t today);

void OpenTournaments(PPCContext& ctx,uint8_t* b){
 tournament_notice.clear();
 const auto day=CurrentMatchDay(b);
 if(!UniverseTournamentsReady() || day>=100000){
  Message(b,"LOAD A UNIVERSE TO USE TOURNAMENTS",Page::Home);
  return;
 }
 if(UniverseTournamentDemoEnabled() && !UniverseTournamentHasDemo()){
  const auto first=(day/28+1)*28;
  const auto available=UniverseMajorBrandMask();
  const auto people=UniverseRosterPeople(ctx,b);
  const auto roster=UniverseRosterDraft({});
  if(std::popcount(available)>=2 && first+27<100000){
   TournamentRules rules;rules.type=TournamentType::KingOfTheRing;rules.brands=available;
   rules.scope=TournamentScope::Mixed;rules.quotas=TournamentDefaultQuotas(available,8);
   std::vector<TournamentEntrant> seeds;
   for(const auto& p:people){
    const auto home=RosterHome(roster,p);
    if(home>=3 || p.woman || !rules.quotas[home])continue;
    if(std::ranges::count(seeds,home,&TournamentEntrant::brand)<rules.quotas[home])seeds.push_back({p.id,home});
   }
   auto bracket=CreateTournamentBracket(rules,seeds);
   if(bracket && TournamentScheduleDraft(*bracket,first+27,day)){
    bracket->name="KING OF THE RING - DEMO";UniverseTournamentSetDemo(std::move(*bracket));
   }
  }
  if(!UniverseTournamentHasDemo())REXLOG_WARN("Universe tournament: could not create demo from the loaded roster");
 }
 tournament_hub=UniverseTournamentsSnapshot();
 tournament_current=0;
 Publish(Page::TournamentHub);
 REXLOG_INFO("Universe tournament: hub opened");
}


struct TournamentEventRow {
 uint32_t day,hosts;
 std::string name;
 bool protected_ppv=false,replaceable=false;
 std::string reason;
};
constexpr const char* tournament_months[]={"JANUARY","FEBRUARY","MARCH","APRIL","MAY","JUNE",
                                         "JULY","AUGUST","SEPTEMBER","OCTOBER","NOVEMBER","DECEMBER"};
constexpr const char* tournament_days[]={"MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY","SUNDAY"};
// Stipulation codes are stored with the bracket for phase 4.
constexpr const char* tournament_final_rules[]={"NORMAL","NO DISQUALIFICATION","FALLS COUNT ANYWHERE","STEEL CAGE"};

uint32_t TournamentMonthStart(uint32_t today){
 if(page==Page::TournamentAnnual)return tournament_calendar_year*336+tournament_month*28;
 auto first=today/336*336+tournament_month*28;
 if(first+27<=today)first+=336;
 return first;
}

std::vector<UniversePpvSetting> TournamentBasePpvs(){
 if(tournament_editing && *tournament_editing<tournament_hub.tournaments.size()){
  const auto& old=tournament_hub.tournaments[*tournament_editing];
  if(old.matches.back().date)return UniversePpvSettingsWithoutTournament(old.matches.back().date->day);
 }
 return UniversePpvSettings();
}

std::vector<TournamentEventRow> TournamentMonthEvents(uint32_t today){
 const auto first=TournamentMonthStart(today);
 const auto settings=page==Page::TournamentCreate?TournamentBasePpvs():UniversePpvSettings();
 const auto plan=UniverseRosterDraft({});
 const auto calendar=UniverseCalendarReadSnapshot();
 std::vector<TournamentEventRow> events;
 for(const auto day:TournamentWeekendDates(first)){
  if(day>=100000)continue;
  const auto ppv=PpvAt(settings,day);
  const auto minor=UniverseMinorAt(day);
  const bool main_ppv=(ppv && ppv->template_month!=kMinorShowTemplate) || day%28==27;
  if(main_ppv){
   const auto look=GetUniverseAppearance(5,day);
   const auto theme=ppv?ppv->template_month:tournament_month;
   const bool protected_ppv=PpvProtectedDate(day);
   const bool reserved=!UniverseTournamentEventName(day).empty() &&
       !(page==Page::TournamentCreate && tournament_editing &&
         [&]{
           const auto& own=tournament_hub.tournaments[*tournament_editing];
           const auto date=own.matches.back().date;
           return date && (date->day==day || (TournamentComplete(own) && own.rules.annual_month &&
                         day>date->day && day%336==date->day%336));
         }());
   bool enough=day>today;
   if(enough && page==Page::TournamentCreate && tournament_draft && !protected_ppv && !reserved){
    auto bracket=*tournament_draft;
    enough=TournamentScheduleDraft(bracket,day,today);
   }
   const bool own=page==Page::TournamentCreate && tournament_editing &&
         tournament_hub.tournaments[*tournament_editing].matches.back().date==TournamentDate{day,5};
   events.push_back({day,ppv?ppv->hosts:UniverseMajorBrandMask(),
     look.name.empty() || own?PpvTemplateName(theme):UniverseEventDisplayName(5,day,look),
     protected_ppv,!protected_ppv && !reserved && enough,
     protected_ppv?"PROTECTED":reserved?"IN ANOTHER TOURNAMENT":!enough?"NOT ENOUGH WEEKS":""});
  }else if(const auto dated_minor=minor?minor:ppv){
   events.push_back({day,dated_minor->hosts,UniverseEventDisplayName(6,day,GetUniverseAppearance(6,day)),false,false,"MINOR SHOW / SERIES RESERVED"});
  }
  else if(!main_ppv && !minor && !ppv){
   const auto cfg=CalendarConfigAt(calendar.history,day);
   for(uint32_t home=0;home<3;++home)if(plan.shows[home].kind==RosterShowKind::Minor && cfg.days[home]==day%7){
    const auto code=kRosterShows[home];
    events.push_back({day,plan.shows[home].sources,UniverseEventDisplayName(code,0,GetUniverseAppearance(code,0)),false,false,"MINOR SHOW / WEEKLY SLOT"});
   }
  }
 }
 return events;
}

std::vector<TournamentShow> TournamentEventCalendar(const TournamentRules& rules,uint32_t final_day){
 const auto plan=UniverseRosterDraft({});
 const auto calendar=UniverseCalendarReadSnapshot();
 const auto lead=tournament_detail::KotrLeadWeeks(rules);
 const auto final_week=final_day/7;
 std::vector<TournamentShow> events;
 if(final_week<lead)return events;
 for(uint32_t day=(final_week-lead)*7;day<final_day;++day){
  const auto cfg=CalendarConfigAt(calendar.history,day);
  for(uint32_t brand=0;brand<3;++brand)if((rules.brands&(1u<<brand)) && cfg.days[brand]==day%7 &&
      plan.shows[brand].kind==RosterShowKind::Major)
   events.push_back({{day,kRosterShows[brand]},1u<<brand,2});
 }
 events.push_back({{final_day,5},rules.brands,3,0,true});
 return events;
}

bool TournamentScheduleDraft(TournamentBracket& bracket,uint32_t final,uint32_t today){
 const auto availability=TournamentEventCalendar(bracket.rules,final);
 const TournamentDate date{final,5};
 return ScheduleTournament(bracket,availability,{today+1,final,date})==TournamentScheduleStatus::Scheduled;
}

void TournamentWizardFooter(){
 auto footer=UniverseEditorFooter::TournamentContinue;
 switch(tournament_step){
 case TournamentStep::Brands:
  footer=TournamentBrandsReady(UniverseMajorBrandMask(),tournament_rules.brands)?
      UniverseEditorFooter::TournamentToggleContinue:UniverseEditorFooter::TournamentToggle;
  break;
 case TournamentStep::Size:footer=UniverseEditorFooter::TournamentToggleContinue;break;
 case TournamentStep::Participants:
  if(tournament_manual)footer=UniverseEditorFooter::TournamentPick;
  break;
 case TournamentStep::Seeding:footer=tournament_replacing?UniverseEditorFooter::TournamentReplace:tournament_rules.scope==TournamentScope::Mixed?UniverseEditorFooter::TournamentMixedSeeds:UniverseEditorFooter::TournamentSeeds;break;
 case TournamentStep::Event:footer=tournament_event_review?UniverseEditorFooter::TournamentEventReview:UniverseEditorFooter::TournamentChooseEvent;break;
 case TournamentStep::Rules:footer=UniverseEditorFooter::TournamentRules;break;
 case TournamentStep::Name:footer=UniverseEditorFooter::TournamentName;break;
 case TournamentStep::Confirm:footer=UniverseEditorFooter::TournamentSave;break;
 default:break;
 }
 editor_footer=footer;
}

void TournamentWizardStep(TournamentStep step){
 tournament_slide=step<tournament_step?-1:1;
 tournament_step=step;focus=0;name_open=step==TournamentStep::Name;
 if(step==TournamentStep::Format)focus=tournament_rules.scope==TournamentScope::Mixed;
 if(step==TournamentStep::Brands && tournament_rules.brands)focus=std::countr_zero(tournament_rules.brands);
 if(step==TournamentStep::Size)focus=0;
 if(step==TournamentStep::Division)focus=tournament_rules.division==TournamentDivision::Women;
 if(step==TournamentStep::Participants)focus=tournament_participant_mode;
 if(step==TournamentStep::Event){
  tournament_event_review=false;tournament_event_detail=false;
  if(!tournament_ppv)tournament_event_focus=UINT32_MAX;
 }
 if(step==TournamentStep::Confirm){tournament_calendar_cursor=0;tournament_event_detail=false;}
 tournament_notice.clear();
 tournament_opened=std::chrono::steady_clock::now();
 TournamentWizardFooter();
 REXLOG_INFO("Universe tournament: CREATE step {}",tournament_steps[size_t(step)]);
}

void TournamentAdvance(){TournamentWizardStep(TournamentAdjacentStep(tournament_step,1));}
void ClearTournamentPicks(){
 tournament_seeds.clear();tournament_candidates.clear();tournament_draft.reset();tournament_event_preview.reset();
 tournament_manual=false;tournament_pick=0;tournament_seed_focus=0;
}

void TournamentCandidates(PPCContext& ctx,uint8_t* b,bool ranked){
 tournament_candidates.clear();
 const auto plan=UniverseRosterDraft({});
 const auto people=UniverseRosterPeople(ctx,b);
 for(uint32_t home=0;home<3;++home)if(tournament_rules.brands&(1u<<home)){
  const auto world=plan.shows[home].titles[0];
  const auto champion=world<14?UniverseTitleHolderIds(ctx,b,world)[0]:512u;
  const auto title=plan.shows[home].titles[tournament_rules.division==TournamentDivision::Women?3:0];
  const auto eligible=[&](const auto& person){
   return person.id<512 && person.id!=champion && RosterHome(plan,person)==home &&
          !UniverseTournamentParticipantElsewhere(person.id,tournament_editing) &&
          person.woman==(tournament_rules.division==TournamentDivision::Women);
  };
  if(ranked){
   for(const auto& row:ReadEditorRanking(ctx,b,title)){
    auto found=std::ranges::find(people,row[0],&StoryPerson::id);
    if(found!=people.end() && eligible(*found) && std::ranges::find(tournament_candidates,found->id,&TournamentEntrant::id)==tournament_candidates.end())
     tournament_candidates.push_back({found->id,home,tournament_rules.division});
   }
  }
  auto remaining=people;
  if(ranked)std::ranges::sort(remaining,{},&StoryPerson::id);
  for(const auto& person:remaining)if(eligible(person) &&
     std::ranges::find(tournament_candidates,person.id,&TournamentEntrant::id)==tournament_candidates.end())
   tournament_candidates.push_back({person.id,home,tournament_rules.division});
 }
}

bool TournamentPrepareSeeds(){
 auto bracket=CreateTournamentBracket(tournament_rules,tournament_seeds);
 if(!bracket){
  tournament_notice="SELECT THE REQUIRED ELIGIBLE SUPERSTARS WITH THE REQUIRED BRAND QUOTAS.";
  for(uint32_t brand=0;brand<3;++brand)if(tournament_rules.brands&(1u<<brand)){
   const auto quota=tournament_rules.scope==TournamentScope::Mixed?tournament_rules.quotas[brand]:tournament_rules.size/2;
   const auto found=std::ranges::count(tournament_seeds,brand,&TournamentEntrant::brand);
   if(found<quota){
    tournament_notice=RosterName(brand)+" / "+std::to_string(found)+" OF "+std::to_string(quota)+" ELIGIBLE PICKS.";
    REXLOG_INFO("Universe tournament: {} incomplete, {} of {}",RosterName(brand),found,quota);
    break;
   }
  }
  return false;
 }
 if(!tournament_draft){tournament_draft=std::move(bracket);tournament_seed_focus=0;}
 REXLOG_INFO("Universe tournament: selected {} participants",tournament_seeds.size());
 TournamentAdvance();
 return true;
}

std::vector<const TournamentMatch*> TournamentCalendarMatches(const TournamentBracket& bracket){
 std::vector<const TournamentMatch*> rows;
 for(const auto& match:bracket.matches)if(match.date)rows.push_back(&match);
 std::stable_sort(rows.begin(),rows.end(),[](const auto* a,const auto* z){
  return std::tie(a->date->day,a->date->show,a->round,a->index)<
         std::tie(z->date->day,z->date->show,z->round,z->index);
 });
 return rows;
}

void HandleTournamentCalendarRows(const TournamentBracket* bracket,uint32_t action,bool detail){
 if(!bracket)return;
 const auto count=uint32_t(TournamentCalendarMatches(*bracket).size());
 tournament_calendar_cursor=NativeFormMove(std::min(tournament_calendar_cursor,count?count-1:0),count,action);
 if((action&EditorConfirm) && count && detail)tournament_event_detail=!tournament_event_detail;
}

void HandleTournamentEvent(uint8_t* b,uint32_t action,bool wizard){
 const auto today=CurrentMatchDay(b);
 const int horizontal=int(bool(action&EditorRight))-int(bool(action&EditorLeft));
 if(horizontal){
  if(!wizard){
   const auto next=std::clamp(int(tournament_calendar_year*12+tournament_month)+horizontal,0,99999/28);
   tournament_calendar_year=uint32_t(next)/12;
   tournament_month=uint32_t(next)%12;
  }else tournament_month=uint32_t((int(tournament_month)+12+horizontal)%12);
 }
 const bool change_mode=wizard && (action&(EditorPrevMonth|EditorNextMonth));
 if(change_mode)tournament_annual_mode=tournament_annual_mode==AnnualTournamentPlacement::ReplacePpv?
      AnnualTournamentPlacement::AddPpv:AnnualTournamentPlacement::ReplacePpv;
 if(horizontal || change_mode){
  tournament_event_focus=UINT32_MAX;tournament_notice.clear();
 }
 if(!action)return;
 if(action&(EditorUp|EditorDown))tournament_notice.clear();
 const auto events=TournamentMonthEvents(today);
 if(!events.empty()){
  if(tournament_event_focus>=events.size()){
   auto selected=std::ranges::find_if(events,[](const auto& event){
    return event.replaceable && tournament_ppv==event.day;
   });
   if(selected==events.end())selected=std::ranges::find_if(events,[](const auto& event){return event.replaceable;});
   tournament_event_focus=selected==events.end()?0:uint32_t(selected-events.begin());
  }
  tournament_event_focus=NativeFormMove(tournament_event_focus,uint32_t(events.size()),action);
 }
 const bool replace=tournament_annual_mode==AnnualTournamentPlacement::ReplacePpv;
 if(!wizard || !(action&EditorConfirm) || !tournament_draft)return;
 const auto picked=replace && !events.empty()?&events[tournament_event_focus]:nullptr;
 if(picked && !picked->replaceable){
  tournament_notice=picked->reason.empty()?"THIS EVENT CANNOT BE REPLACED.":picked->reason;return;
 }
 const auto saturday=TournamentMonthStart(today)+26;
 const bool own_add=tournament_editing && !tournament_replace_confirmed && tournament_ppv==saturday;
 const bool occupied=(!own_add && std::ranges::any_of(events,[&](const auto& event){return event.day==saturday;})) || (UniverseWeeklyShowOn(saturday)&UniverseWeeklyShowMask());
 const std::array blocked{saturday};
 const auto day=AnnualTournamentDate(today,tournament_month,tournament_annual_mode,
                   picked?std::optional(picked->day):std::nullopt,
                   occupied?std::span<const uint32_t>(blocked):std::span<const uint32_t>{});
 if(!day){tournament_notice=replace?"NO REPLACEABLE PPV THIS MONTH":"THE FINAL SATURDAY IS NOT AVAILABLE.";return;}
 auto schedule=*tournament_draft;
 if(!TournamentScheduleDraft(schedule,*day,today)){tournament_notice="THE SELECTED BRANDS CANNOT HOST THIS BRACKET.";return;}
 tournament_ppv=*day;tournament_replace_confirmed=replace;
 tournament_event_preview=std::move(schedule);tournament_calendar_cursor=0;
 tournament_event_review=true;tournament_event_detail=false;TournamentWizardFooter();
 REXLOG_INFO("Universe tournament: selected event day {}, replace {}",*day,replace);
 for(const auto& match:tournament_event_preview->matches)if(match.date)
  REXLOG_INFO("Universe tournament: planned round {} match {}, day {}, show {}, host {}",
     match.round+1,match.index+1,match.date->day,match.date->show,match.host_brand.value_or(255));
}

void StartTournamentWizard(uint32_t today){
 tournament_editing.reset();tournament_locked=false;tournament_replacing=false;
 tournament_rules={};tournament_rules.type=TournamentType::KingOfTheRing;
 tournament_rules.brands=0;tournament_rules.scope=TournamentScope::BrandVsBrand;ClearTournamentPicks();tournament_participant_mode=0;
 tournament_month=(today/28+1)%12;tournament_ppv.reset();tournament_event_focus=UINT32_MAX;
 tournament_annual_mode=AnnualTournamentPlacement::ReplacePpv;tournament_replace_confirmed=true;
 tournament_manual=false;tournament_annual=false;tournament_custom_name=false;tournament_name.clear();
 Publish(Page::TournamentCreate);
 TournamentWizardStep(TournamentStep::Brands);
 REXLOG_INFO("Universe tournament: opened CREATE wizard");
}

void StartTournamentEdit(size_t index,uint32_t today){
 const auto& saved=tournament_hub.tournaments[index];
 if(!saved.matches.back().date)return;
 if(TournamentConfigurationLocked(saved,today)){
  tournament_notice="EDITING OPENS AFTER THE TOURNAMENT FINAL.";return;
 }
 const bool legacy=saved.rules.scope==TournamentScope::SingleBrand;
 tournament_editing=index;tournament_locked=false;tournament_replacing=false;
 tournament_rules=saved.rules;tournament_seeds=saved.seeds;tournament_draft=saved;tournament_event_preview=saved;
 if(legacy){
  tournament_rules.scope=TournamentScope::BrandVsBrand;
  tournament_rules.brands=0;ClearTournamentPicks();
 }
 tournament_candidates.clear();tournament_participant_mode=2;tournament_manual=false;
 tournament_pick=0;tournament_seed_focus=0;
 tournament_ppv=saved.matches.back().date->day;
 if(TournamentComplete(saved) && saved.rules.annual_month){
  while(*tournament_ppv<=today)*tournament_ppv+=336;
  tournament_draft=CreateTournamentBracket(tournament_rules,tournament_seeds);
  tournament_event_preview.reset();
 }
 tournament_month=(*tournament_ppv/28)%12;
 tournament_annual=saved.rules.annual_month.has_value();tournament_name=saved.name;tournament_custom_name=true;
 const auto edit=tournament_hub.ppvs.find(saved.matches.back().date->day);
 tournament_replace_confirmed=(*tournament_ppv%28==27 || (edit!=tournament_hub.ppvs.end() &&
         (edit->second.original || edit->second.continuation)));
 tournament_annual_mode=tournament_replace_confirmed?AnnualTournamentPlacement::ReplacePpv:AnnualTournamentPlacement::AddPpv;
 tournament_event_focus=UINT32_MAX;
 if(!tournament_locked && tournament_draft)for(auto& match:tournament_draft->matches){match.date.reset();match.state=TournamentMatchState::Tbd;}
 Publish(Page::TournamentCreate);
 TournamentWizardStep(TournamentStep::Brands);
 if(legacy)tournament_notice="SELECT TWO OR THREE MAJOR BRANDS TO UPDATE THIS EDITION.";
 REXLOG_INFO("Universe tournament: opened EDIT edition {}, started {}",index,tournament_locked);
}

uint8_t& TournamentFinalRule(){
 return tournament_rules.rounds[std::countr_zero(tournament_rules.size)-1].stipulation;
}

void LoadTournamentReplacement(PPCContext& ctx,uint8_t* b){
 tournament_replacements.clear();
 const auto plan=UniverseRosterDraft({});
 const bool women=tournament_rules.division==TournamentDivision::Women;
 const auto target=*tournament_draft->matches[tournament_seed_focus/2].entrants[tournament_seed_focus%2];
 const auto target_brand=tournament_draft->seeds[target].brand;
 const auto title=plan.shows[tournament_replace_brand].titles[0];
 const auto champion=title<14?UniverseTitleHolderIds(ctx,b,title)[0]:512u;
 for(const auto& person:UniverseRosterPeople(ctx,b)){
  if(person.id>=512 || RosterHome(plan,person)!=tournament_replace_brand)continue;
  const bool present=std::ranges::find(tournament_draft->seeds,person.id,&TournamentEntrant::id)!=tournament_draft->seeds.end();
  const auto reason=present?"ALREADY IN BRACKET":person.woman!=women?"WRONG DIVISION":
   person.id==champion?"WORLD CHAMPION":UniverseTournamentParticipantElsewhere(person.id,tournament_editing)?"ACTIVE TOURNAMENT":
   tournament_replace_brand!=target_brand?"BRAND PLACES ARE FULL":"";
  tournament_replacements.push_back({{person.id,tournament_replace_brand,tournament_rules.division},reason});
 }
 tournament_replace_cursor=0;
}

void HandleTournamentReplacement(PPCContext& ctx,uint8_t* b,uint32_t action){
 if(action&EditorBack){tournament_replacing=false;tournament_notice.clear();TournamentWizardFooter();return;}
 if(action&(EditorPrevMonth|EditorNextMonth)){
  for(uint32_t offset=1;offset<3;++offset){
   const auto brand=(tournament_replace_brand+(action&EditorNextMonth?offset:3-offset))%3;
   if(tournament_rules.brands&(1u<<brand)){tournament_replace_brand=brand;LoadTournamentReplacement(ctx,b);break;}
  }
 }
 if(tournament_replacements.empty())return;
 const int delta=(action&EditorRight)?1:(action&EditorLeft)?-1:(action&EditorDown)?3:(action&EditorUp)?-3:0;
 tournament_replace_cursor=uint32_t(std::clamp(int(tournament_replace_cursor)+delta,0,int(tournament_replacements.size()-1)));
 if(!(action&EditorConfirm))return;
 const auto& next=tournament_replacements[tournament_replace_cursor];
 if(!next.reason.empty()){tournament_notice=next.reason;return;}
 auto& bracket=*tournament_draft;
 const auto seed=*bracket.matches[tournament_seed_focus/2].entrants[tournament_seed_focus%2];
 const auto old=bracket.seeds[seed].id;
 if(!ReplaceTournamentSeed(bracket,tournament_seed_focus,next.entrant))return;
 tournament_event_preview.reset();tournament_seeds=bracket.seeds;tournament_replacing=false;tournament_notice.clear();TournamentWizardFooter();
 REXLOG_INFO("Universe tournament: replaced seed {} {} -> {}",seed+1,old,next.entrant.id);
}

void LeaveTournamentPage(Page target,uint32_t selection=0){
 tournament_leave={{target,selection}};
 tournament_leave_at=std::chrono::steady_clock::now();
}

void HandleTournamentWizard(PPCContext& ctx,uint8_t* b,uint32_t action){
 const bool select=action&EditorConfirm;
 const auto today=CurrentMatchDay(b);
 if(tournament_replacing){HandleTournamentReplacement(ctx,b,action);return;}
 if(tournament_step==TournamentStep::Event && tournament_event_review){
  if(action&EditorBack){
   if(tournament_event_detail)tournament_event_detail=false;
   else{tournament_event_review=false;TournamentWizardFooter();}
  }else if(action&EditorAcceptName)TournamentAdvance();
  else HandleTournamentCalendarRows(tournament_event_preview?&*tournament_event_preview:nullptr,action,true);
  return;
 }
 if(action&EditorBack){
  if(tournament_step==TournamentStep::Confirm && tournament_event_detail){tournament_event_detail=false;return;}
  if(tournament_step==TournamentStep::Brands || (tournament_locked && tournament_step==TournamentStep::Rules)){LeaveTournamentPage(Page::TournamentEdition,1);return;}
  if(tournament_step==TournamentStep::Participants && tournament_manual){tournament_manual=false;focus=tournament_participant_mode;TournamentWizardFooter();return;}
  TournamentWizardStep(TournamentAdjacentStep(tournament_step,-1));return;
 }
 switch(tournament_step){
 case TournamentStep::Brands:{
  focus=NativeFormMove(focus,3,action);
  if(action&(EditorLeft|EditorRight))focus=NativeFormMove(focus,3,action&EditorLeft?EditorUp:EditorDown);
  const auto majors=UniverseMajorBrandMask();
  if(select){
   if(!(majors&(1u<<focus))){tournament_notice="CHOOSE A MAJOR BRAND.";return;}
   tournament_rules.brands=TournamentToggleBrand(majors,tournament_rules.brands,focus);
   tournament_rules.quotas=TournamentDefaultQuotas(tournament_rules.brands,tournament_rules.size);
   ClearTournamentPicks();tournament_notice.clear();
   TournamentWizardFooter();
   REXLOG_INFO("Universe tournament: selected brand mask {}",tournament_rules.brands);
  }
  if(action&EditorAcceptName){
   if(!TournamentBrandsReady(majors,tournament_rules.brands)){tournament_notice="SELECT AT LEAST TWO MAJOR BRANDS.";return;}
   if(std::popcount(tournament_rules.brands)==3)tournament_rules.scope=TournamentScope::Mixed;
   TournamentAdvance();
  }
  return;
 }
 case TournamentStep::Format:{
  const bool mixed_only=std::popcount(tournament_rules.brands)==3;
  if(mixed_only)focus=1;
  else{
   focus=NativeFormMove(focus,2,action);
   if(action&(EditorLeft|EditorRight))focus=bool(action&EditorRight);
  }
  if(!select)return;
  const auto format=focus?TournamentScope::Mixed:TournamentScope::BrandVsBrand;
  if(tournament_rules.scope!=format){
   tournament_rules.scope=format;
   tournament_rules.quotas=TournamentDefaultQuotas(tournament_rules.brands,tournament_rules.size);
   ClearTournamentPicks();
  }
  REXLOG_INFO("Universe tournament: format {}",focus?"MIXED":"BRAND VS BRAND");
  TournamentAdvance();return;
 }
 case TournamentStep::Size:{
  const bool mixed=tournament_rules.scope==TournamentScope::Mixed;
  const auto previous=focus;
  focus=NativeFormMove(focus,mixed?4:1,action);
  if(action&(EditorUp|EditorDown))
   while(focus && !(tournament_rules.brands&(1u<<(focus-1))))focus=NativeFormMove(focus,4,action);
  if(previous!=focus)tournament_notice.clear();
  if(!focus && ((action&(EditorLeft|EditorRight)) || select)){
   tournament_rules.size=tournament_rules.size==8?16:8;
   tournament_rules.quotas=TournamentDefaultQuotas(tournament_rules.brands,tournament_rules.size);
   ClearTournamentPicks();
  }else if(focus && (action&(EditorLeft|EditorRight))){
   if(TournamentAdjustQuota(tournament_rules.quotas,focus-1,action&EditorRight?1:-1))ClearTournamentPicks();
  }
  if(action&EditorAcceptName){
   if(!TournamentValidRules(tournament_rules)){tournament_notice="CHECK THE BRAND PLACES.";return;}
   const auto& q=tournament_rules.quotas;
   REXLOG_INFO("Universe tournament: size {}, quotas {} / {} / {}",tournament_rules.size,q[0],q[1],q[2]);
   TournamentAdvance();
  }
  return;
 }
 case TournamentStep::Division:
  focus=NativeFormMove(focus,2,action);
  if(select){
   const auto division=focus?TournamentDivision::Women:TournamentDivision::Men;
   if(tournament_rules.division!=division){ClearTournamentPicks();tournament_rules.division=division;}
   REXLOG_INFO("Universe tournament: division {}",focus?"WOMEN":"MEN");
   TournamentAdvance();
  }
  return;
 case TournamentStep::Participants:{
  const auto quota=[&](uint32_t brand){
   return tournament_rules.scope==TournamentScope::Mixed?tournament_rules.quotas[brand]:tournament_rules.size/2;
  };
  if(tournament_manual){
   const auto size=uint32_t(tournament_candidates.size());
   if(size){
    const int delta=(action&EditorRight)?1:(action&EditorLeft)?-1:(action&EditorDown)?3:(action&EditorUp)?-3:0;
    tournament_pick=uint32_t(std::clamp(int(tournament_pick)+delta,0,int(size)-1));
    if(select){
     const auto& candidate=tournament_candidates[tournament_pick];
     const auto prior=std::ranges::find(tournament_seeds,candidate.id,&TournamentEntrant::id);
     if(prior==tournament_seeds.end() && std::ranges::count(tournament_seeds,candidate.brand,&TournamentEntrant::brand)>=quota(candidate.brand)){
      tournament_notice=RosterName(candidate.brand)+" IS FULL. REMOVE A PICK OR CHOOSE ANOTHER BRAND.";return;
     }
     if(prior!=tournament_seeds.end())tournament_seeds.erase(prior);
     else tournament_seeds.push_back(candidate);
     tournament_draft.reset();tournament_notice.clear();
    }
   }
   if(action&EditorAcceptName)TournamentPrepareSeeds();
   return;
  }
  focus=NativeFormMove(focus,3,action);
  if(!select)return;
  if(focus!=tournament_participant_mode){ClearTournamentPicks();tournament_participant_mode=focus;}
  REXLOG_INFO("Universe tournament: participant mode {}",focus==0?"AUTO":focus==1?"RANDOM":"MANUAL");
  if(focus==2){
   if(tournament_candidates.empty())TournamentCandidates(ctx,b,false);
   tournament_manual=true;TournamentWizardFooter();return;
  }
  if(tournament_draft){TournamentPrepareSeeds();return;}
  tournament_seeds.clear();TournamentCandidates(ctx,b,focus==0);
  if(focus==1){std::mt19937 rng(std::random_device{}());std::ranges::shuffle(tournament_candidates,rng);}
  for(const auto& candidate:tournament_candidates)
   if(std::ranges::count(tournament_seeds,candidate.brand,&TournamentEntrant::brand)<quota(candidate.brand))tournament_seeds.push_back(candidate);
  TournamentPrepareSeeds();return;
 }
 case TournamentStep::Seeding:{
  if(!tournament_draft){TournamentWizardStep(TournamentStep::Participants);return;}
  const int delta=(action&EditorRight)?(tournament_rules.size==16?8:1):(action&EditorLeft)?(tournament_rules.size==16?-8:-1):
                  (action&EditorDown)?1:(action&EditorUp)?-1:0;
  tournament_seed_focus=uint32_t(std::clamp(int(tournament_seed_focus)+delta,0,int(tournament_rules.size)-1));
  if((action&EditorRemove) && tournament_rules.scope==TournamentScope::Mixed){
   tournament_rules.cross_brand_first=!tournament_rules.cross_brand_first;
   tournament_event_preview.reset();tournament_draft=CreateTournamentBracket(tournament_rules,tournament_seeds);
   REXLOG_INFO("Universe tournament: cross-brand first round {}",tournament_rules.cross_brand_first);
   return;
  }
  if(action&(EditorSwap|EditorAcceptName)){
   const auto seed=*tournament_draft->matches[tournament_seed_focus/2].entrants[tournament_seed_focus%2];
   tournament_replace_brand=tournament_draft->seeds[seed].brand;
   LoadTournamentReplacement(ctx,b);tournament_replacing=true;TournamentWizardFooter();return;
  }
  const int adjacent=int(tournament_seed_focus)+(action&EditorNextMonth?1:-1);
  if((action&(EditorPrevMonth|EditorNextMonth)) && adjacent>=0 && adjacent<int(tournament_rules.size) &&
     SwapTournamentSeedPositions(*tournament_draft,tournament_seed_focus,uint32_t(adjacent))){
   tournament_seed_focus=uint32_t(adjacent);tournament_event_preview.reset();
  }
  if(select){
   if(tournament_ppv){
    auto schedule=*tournament_draft;
    if(TournamentScheduleDraft(schedule,*tournament_ppv,today))tournament_event_preview=std::move(schedule);
    else tournament_event_preview.reset();
   }
   REXLOG_INFO("Universe tournament: seeding confirmed");TournamentAdvance();
  }
  return;
 }
 case TournamentStep::Event:HandleTournamentEvent(b,action,true);return;
 case TournamentStep::Rules:
  focus=NativeFormMove(focus,4,action);
  if(!select)return;
  if(focus==0)tournament_rules.locked=!tournament_rules.locked;
  if(focus==1)TournamentFinalRule()=(TournamentFinalRule()+1)%std::size(tournament_final_rules);
  if(focus==2){
   if(tournament_locked){tournament_notice="LOCKED: THE TOURNAMENT HAS STARTED";return;}
   tournament_annual=!tournament_annual;
  }
  if(focus==3){
   if(!tournament_ppv){TournamentWizardStep(TournamentStep::Event);return;}
   if(!tournament_custom_name)tournament_name=std::string(tournament_rules.division==TournamentDivision::Women?
      "QUEEN OF THE RING ":"KING OF THE RING ")+std::to_string(*tournament_ppv/336+1);
   REXLOG_INFO("Universe tournament: rules locked {}, stipulation {}, annual {}",tournament_rules.locked,
               TournamentFinalRule(),tournament_annual);
   TournamentAdvance();
  }
  return;
 case TournamentStep::Name:{
  std::lock_guard lock(editor_bridge_mutex);
  if(!typed.empty())tournament_custom_name=true;
  for(const unsigned char ch:typed){
   if(ch==8){if(!tournament_name.empty())tournament_name.pop_back();}
   else if(tournament_name.size()<80)tournament_name+=char(ch);
  }
  typed.clear();
  if((action&(EditorAcceptName|EditorConfirm)) && !tournament_name.empty()){
   REXLOG_INFO("Universe tournament: name accepted {}",tournament_name);TournamentAdvance();return;}
  if(action&(EditorAcceptName|EditorConfirm))tournament_notice="ENTER A TOURNAMENT NAME.";
  return;
 }
 case TournamentStep::Confirm:{
  HandleTournamentCalendarRows(tournament_event_preview?&*tournament_event_preview:nullptr,action,true);
  if(tournament_rules.size==16 && (action&(EditorLeft|EditorRight)))tournament_seed_focus=action&EditorRight?8:0;
  if(!(action&EditorAcceptName))return;
  if(!tournament_draft || !tournament_ppv){tournament_notice="REVIEW THE BRACKET AND EVENT.";return;}
  auto bracket=*tournament_draft;
  if(tournament_locked && tournament_editing){
   bracket.rules=tournament_rules;bracket.name=tournament_name;
   if(CommitTournamentUpdate(b,today,*tournament_editing,std::move(bracket),false,0,tournament_notice)){
    tournament_hub=UniverseTournamentsSnapshot();Publish(Page::TournamentEdition,1);
   }
   return;
  }
  TournamentCandidates(ctx,b,false);
  for(const auto& seed:bracket.seeds)if(!std::ranges::any_of(tournament_candidates,[&](const auto& item){
   return item.id==seed.id && item.brand==seed.brand;
  })){tournament_notice="THE ROSTER CHANGED. REVIEW THE PARTICIPANTS.";return;}
  const auto settings=TournamentBasePpvs();
  auto event=PlanTournamentPpv(settings,*tournament_ppv,tournament_rules.brands,tournament_annual,
                              tournament_replace_confirmed);
  if(!event){tournament_notice="THIS PPV IS NO LONGER AVAILABLE.";return;}
  while(event->applied.matches>3 && !UniversePpvRosterError(ctx,b,event->applied).empty())--event->applied.matches;
  if(!UniversePpvRosterError(ctx,b,event->applied).empty()){
   tournament_notice="THE HOST ROSTERS ARE TOO SMALL FOR THIS PPV.";
   return;
  }
  bracket.rules=tournament_rules;
  bracket.rules.annual_month=tournament_annual?std::optional((*tournament_ppv/28)%12):std::nullopt;
  bracket.name=tournament_name;
  if(!TournamentScheduleDraft(bracket,*tournament_ppv,today)){tournament_notice="THE TOURNAMENT DATES ARE NO LONGER AVAILABLE.";return;}
  REXLOG_INFO("Universe tournament: confirming edition on day {}",*tournament_ppv);
  const bool committed=tournament_editing?
    CommitTournamentUpdate(b,today,*tournament_editing,std::move(bracket),tournament_replace_confirmed,event->applied.matches,tournament_notice):
    CommitTournamentCreation(b,today,std::move(bracket),tournament_replace_confirmed,event->applied.matches,tournament_notice);
  if(!committed)return;
  tournament_hub=UniverseTournamentsSnapshot();tournament_current=0;
  Publish(Page::TournamentEdition);return;
 }
 }
}

void HandleTournamentPage(PPCContext& ctx,uint8_t* b,uint32_t action){
 if(tournament_leave){
  if(std::chrono::steady_clock::now()-tournament_leave_at>=std::chrono::milliseconds(120)){
   const auto [target,selection]=*tournament_leave;
   Publish(target,selection);
  }
  return;
 }
 const int direction=int(bool(action&EditorRight))-int(bool(action&EditorLeft));
 const auto today=CurrentMatchDay(b);
 if(page==Page::TournamentCreate){HandleTournamentWizard(ctx,b,action);return;}
 if(page==Page::TournamentAnnual){
  if(action&EditorBack){
   if(tournament_event_detail)tournament_event_detail=false;
   else LeaveTournamentPage(Page::TournamentEdition,3);
   return;
  }
  const auto rows=TournamentCurrentEditions(today);
  HandleTournamentCalendarRows(rows.empty()?nullptr:&tournament_hub.tournaments[rows[tournament_current%rows.size()]],action,true);
  return;
 }
 if(page==Page::TournamentKings){
  if(action&EditorBack){LeaveTournamentPage(Page::TournamentEdition,4);return;}
  if(!tournament_hub.kings.history.empty())
   focus=NativeFormMove(focus,uint32_t(tournament_hub.kings.history.size()),action);
  return;
 }
 if(page==Page::TournamentEdition){
  if(tournament_delete){
   if(action&EditorBack){tournament_delete=0;focus=2;return;}
   focus=NativeFormMove(focus,2,action);
   if(!(action&EditorConfirm))return;
   if(focus==0){tournament_delete=0;focus=2;return;}
   if(tournament_delete==1){tournament_delete=2;focus=0;return;}
   const auto retired=tournament_hub.tournaments[tournament_selected];
   if(CommitTournamentCancellation(b,today,tournament_selected,tournament_notice)){
    UniverseCancelTournamentCards(ctx,b,retired);
    tournament_delete=0;tournament_hub=UniverseTournamentsSnapshot();tournament_current=0;Publish(Page::TournamentEdition);
   }
   return;
  }
  if(action&EditorBack){LeaveTournamentPage(Page::TournamentHub);return;}
  focus=NativeFormMove(focus,6,action);
  const auto rows=TournamentCurrentEditions(today);
  if(focus==0 && !rows.empty()){
   if(direction)tournament_current=uint32_t((int(tournament_current)+direction+int(rows.size()))%int(rows.size()));
   if(action&EditorConfirm){
    tournament_selected=rows[tournament_current%rows.size()];
    tournament_round=0;tournament_manage=false;tournament_cancel=false;
    Publish(Page::TournamentBracket);
    REXLOG_INFO("Universe tournament: opened bracket '{}'",tournament_hub.tournaments[tournament_selected].name);
   }
   return;
  }
  if(!(action&EditorConfirm))return;
  if(focus==1){
   if(rows.empty() || !TournamentHasEdition(tournament_hub.tournaments))StartTournamentWizard(today);
   else{
    const auto index=rows[tournament_current%rows.size()];
    if(UniverseTournamentCanManage(index))StartTournamentEdit(index,today);
   }
   return;
  }
  if(focus==2){
   if(!rows.empty()){
    const auto index=rows[tournament_current%rows.size()];
    if(UniverseTournamentCanManage(index)){tournament_selected=index;tournament_delete=1;focus=0;tournament_notice.clear();}
   }
   return;
  }
  if(focus==3){
   auto calendar_day=(today/28+1)*28;
   if(!rows.empty()){
    const auto& bracket=tournament_hub.tournaments[rows[tournament_current%rows.size()]];
    if(bracket.matches.back().date)calendar_day=bracket.matches.back().date->day;
   }
   tournament_month=(calendar_day/28)%12;
   tournament_calendar_year=calendar_day/336;
   tournament_event_focus=0;tournament_calendar_cursor=0;tournament_event_detail=false;tournament_notice.clear();
   Publish(Page::TournamentAnnual);
   REXLOG_INFO("Universe tournament: opened read-only EVENT & CALENDAR");return;
  }
  if(focus==4){Publish(Page::TournamentKings);return;}
  if(focus==5)LeaveTournamentPage(Page::TournamentHub);
  return;
 }
 if(page==Page::TournamentBracket){
  if(action&EditorBack){
   if(tournament_manage){tournament_manage=false;tournament_cancel=false;tournament_notice.clear();return;}
   LeaveTournamentPage(Page::TournamentEdition);return;
  }
  if(tournament_manage){
   if(action&EditorConfirm){
    if(!tournament_cancel){tournament_cancel=true;return;}
    const auto retired=tournament_hub.tournaments[tournament_selected];
    if(CommitTournamentCancellation(b,today,tournament_selected,tournament_notice)){
     UniverseCancelTournamentCards(ctx,b,retired);
     tournament_hub=UniverseTournamentsSnapshot();tournament_current=0;Publish(Page::TournamentEdition);
    }
   }
   return;
  }
  const auto& bracket=tournament_hub.tournaments[tournament_selected];
  if(action&EditorConfirm && UniverseTournamentCanManage(tournament_selected)){
   Publish(Page::TournamentEdition,1);return;
  }
  const int rounds=std::countr_zero(bracket.rules.size);
  if(direction){tournament_round=uint32_t((int(tournament_round)+direction+rounds)%rounds);focus=0;}
  if(bracket.rules.size==16 && (action&(EditorUp|EditorDown)))focus=1-focus;
  return;
 }
 if(action&EditorBack){LeaveTournamentPage(Page::Home,2);return;}
 focus=NativeFormMove(focus,5,action);
 if(direction)focus=NativeFormMove(focus,5,direction<0?EditorUp:EditorDown);
 if(action&EditorConfirm){
  if(focus==0){Publish(Page::TournamentEdition);REXLOG_INFO("Universe tournament: opened KING OF THE RING");}
 }

}

void Handle(PPCContext& ctx,uint8_t* b,uint32_t action){
#if !defined(SVR2011_WITHOUT_TOURNAMENTS)
  if(TournamentPage(page)){
    const auto old_notice=tournament_notice;
    HandleTournamentPage(ctx,b,action);
    if(!tournament_notice.empty() && old_notice!=tournament_notice)PlayEditorSound(ctx,b,3);
    else if(action&EditorBack)PlayEditorSound(ctx,b,1);
    else if(action&(EditorConfirm|EditorAcceptName|EditorRemove|EditorSwap))PlayEditorSound(ctx,b,0);
    else if(action&(EditorUp|EditorDown|EditorLeft|EditorRight|EditorPrevMonth|EditorNextMonth))PlayEditorSound(ctx,b,2);
    return;
  }
#endif
  if(page==Page::RankEdit){HandleRankEditor(ctx,b,action);return;}
  if(page==Page::RemoveShow){
    if(action&EditorBack){Close(b);return;}
    focus=NativeFormMove(focus,2,action);
    if(!(action&EditorConfirm))return;
    if(focus==0){Close(b);return;}
    std::string error;
    if(!UniverseBeginEdit(b,error)){Message(b,error,Page::Idle,"SAVE FAILED");return;}
    if(show==5){
      if(!UniversePpvRetire(b,ppv.day,error)){Message(b,error,Page::Idle,"PPV NOT REMOVED");return;}
      snapshot.ppvs=UniversePpvSettings();
      snapshot.ppv_ready_days=UniversePpvReadyDays();
      if(schedule){auto refresh=ctx;refresh.r3.u64=schedule;sub_824A12A0(refresh,b);}
      Message(b,"The custom PPV and its future editions were removed.",Page::Idle,"PPV REMOVED");
      return;
    }
    const bool removed=show==6?UniverseMinorRetire(ppv.day%7,error):UniverseRemoveWeeklyShow(ctx,b,show,error);
    if(!removed){Message(b,error,Page::Idle,"SHOW NOT REMOVED");return;}
    profile_native_home.clear();profile_art_id=512;profile_art_ui=info_panel_ui=0;info_panel_id=512;
    roster_plan={};roster_people.clear();roster_contenders.clear();roster_pending.clear();
    if(schedule){auto refresh=ctx;refresh.r3.u64=schedule;sub_824A12A0(refresh,b);}
    Message(b,"Show removed. Released members are Free Agents. PPVs with no remaining host use both major brands. Save the game to keep this change.",Page::Idle,"SHOW REMOVED");
    return;
  }
  if(page==Page::Simulate){HandleSimulation(ctx,b,action);return;}
  if(page==Page::PlayAs){HandlePlayAs(ctx,b,action);return;}
  if(page==Page::ConvertConfirm){
    if(action&EditorBack){Publish(Page::Weekly,0);focus=EventInitialFocus();return;}
    focus=NativeFormMove(focus,2,action);
    if(action&EditorConfirm){if(focus==0){Publish(Page::Weekly,0);focus=EventInitialFocus();}else{conversion_confirmed=true;Publish(Page::Weekly,0);SaveEvent(ctx,b);}}
    return;
  }
  if(page==Page::Options){HandleOptions(ctx,b,action);return;}
  if(RosterPage(page)){HandleRosters(ctx,b,action);return;}
  if(FeudPage(page)){
    if(page==Page::RivalryRemove){
      if(action&EditorBack){Publish(Page::RivalryEdit,8);return;}focus=NativeFormMove(focus,2,action);
      if(action&EditorConfirm){if(focus==0){std::string error;if(UniverseStoryDelete(feud_draft.id,error))Publish(Page::RivalryList);else feud_notice=error;}else Publish(Page::RivalryEdit,8);}return;
    }
    if(action&EditorBack){if(page==Page::RivalryList)Publish(Page::Home,1);else if(page==Page::RivalryEdit)Publish(Page::RivalryList);else Publish(Page::RivalryEdit,feud_member+1);return;}
    if(page==Page::RivalryList){
      auto stories=UniverseStoryState();const auto count=uint32_t(stories.rivalries.size()+3);
      focus=NativeFormMove(focus,count,action);
      if(action&EditorPrevMonth)focus=focus>=8?focus-8:0;if(action&EditorNextMonth)focus=std::min(count-1,focus+8);
      if(action&EditorConfirm){if(focus==0)OpenFeudEditor();else if(focus==1){std::string error;if(!UniverseStoryAutomatic(!stories.auto_titles,error))feud_notice=error;}
       else if(focus==count-1)Publish(Page::Home,1);else OpenFeudEditor(&stories.rivalries[focus-2]);}return;
    }
    if(page==Page::RivalryPeople||page==Page::RivalryEvents||page==Page::RivalryTitles){
      const auto count=uint32_t(page==Page::RivalryPeople?feud_roster.size():page==Page::RivalryEvents?feud_events.size()+1:feud_titles.size());if(!count)return;
      focus=NativeFormMove(focus,count,action);if(action&EditorPrevMonth)focus=focus>=6?focus-6:0;if(action&EditorNextMonth)focus=std::min(count-1,focus+6);
      if(action&EditorConfirm){if(page==Page::RivalryPeople)feud_draft.people[feud_member]=feud_roster[focus].key;
        else if(page==Page::RivalryEvents)feud_draft.target=focus?feud_events[focus-1].day:0;
        else feud_draft.title=feud_titles[focus];
        Publish(Page::RivalryEdit,feud_member+1);
      }return;
    }
    const auto count=feud_draft.id?9u:8u;focus=NativeFormMove(focus,count,action);
    if((action&(EditorLeft|EditorRight)) && focus==0){feud_draft.brand=1-feud_draft.brand;feud_draft.people={};feud_draft.title=-1;feud_draft.target=0;feud_draft.phase=StoryPhase::Start;}
    if((action&(EditorLeft|EditorRight)) && focus==5)feud_draft.phase=StoryPhase(NativeCycle(uint32_t(feud_draft.phase),0,7,action&EditorLeft?-1:1));
    if(!(action&EditorConfirm))return;
    if(focus==0){feud_draft.brand=1-feud_draft.brand;feud_draft.people={};feud_draft.title=-1;feud_draft.target=0;}
    else if(focus==1||focus==2){feud_member=focus-1;feud_roster=UniverseStoryRoster(ctx,b,feud_draft.brand);Publish(Page::RivalryPeople);}
    else if(focus==3){feud_member=2;feud_titles={-1};const auto slots=UniverseTitlesFor(feud_draft.brand+1);for(auto role:{0u,1u,3u})if(std::find(feud_titles.begin(),feud_titles.end(),int32_t(slots[role]))==feud_titles.end())feud_titles.push_back(int32_t(slots[role]));Publish(Page::RivalryTitles);}
    else if(focus==4){feud_member=3;feud_events.clear();for(auto e:UniverseStoryEvents())if(e.day>snapshot.current_day&&e.bookable&&StoryHosts(e.hosts,feud_draft.brand))feud_events.push_back(e);Publish(Page::RivalryEvents);}
    else if(focus==5)feud_draft.phase=StoryPhase(NativeCycle(uint32_t(feud_draft.phase),0,7,1));
    else if(focus==6){std::string error;if(UniverseStorySave(ctx,b,feud_draft,error)){feud_notice="Rivalry saved. Existing cards were preserved.";Publish(Page::RivalryList);}else feud_notice=error;}
    else if(focus==7)Publish(Page::RivalryList);
    else Publish(Page::RivalryRemove,1);
    return;
  }
  if(page==Page::TitleRebook){
    if(action&EditorBack){Publish(appearance_parent,9);UpdateArenaPreview();return;}
    focus=NativeFormMove(focus,2,action);
    if(action&EditorConfirm){
      if(focus==0){Publish(appearance_parent,9);title_rebook_confirmed=true;SaveEvent(ctx,b);if(page==Page::Message)title_rebook_confirmed=false;}
      else {Publish(appearance_parent,9);UpdateArenaPreview();}
    }return;
  }
  if(page==Page::TitleGallery){HandleTitles(ctx,b,action);return;}
  if(page==Page::TitleChampion){HandleTitleChampion(ctx,b,action);return;}
  if(page==Page::TitleShared){
    if(action&EditorBack){Publish(Page::TitleGallery);return;}
    focus=NativeFormMove(focus,2,action);
    if(action&EditorConfirm){if(focus==0)ContinueTitleChoice(ctx,b);else Publish(Page::TitleGallery);}return;
  }
  if(page==Page::CreateEvent){
    if(action&EditorBack){Close(b);return;}
    focus=NativeFormMove(focus,3,action);
    if(action&EditorConfirm){
     if(focus==0){ppv.template_month=kMinorShowTemplate;ppv.matches=3;ppv.hosts=7;show=6;OpenEvent(b,Page::Minor);}
     else if(focus==1){ppv.template_month=kPpvDefaultTemplate;ppv.matches=6;ppv.hosts=UniverseMajorBrandMask();Ppv(b);}
     else Close(b);
    }return;
  }
  if(page==Page::ResetWarning || page==Page::ResetConfirm){
    if(action&EditorBack){Publish(Page::Home,3);return;}
    focus=NativeFormMove(focus,2,action);
    if(action&EditorConfirm){
     if(focus==0)Publish(Page::Home,3);
     else if(page==Page::ResetWarning)Publish(Page::ResetConfirm,0);
     else {
       std::string result;
       const bool ok=UniverseResetMode(ctx,b,result);
       if(ok){
         profile_native_home.clear();
         profile_art_ui=0;profile_art_id=512;profile_art_seen=false;
         info_panel_ui=0;info_panel_id=512;
         roster_plan={};roster_people.clear();roster_contenders.clear();roster_pending.clear();
         const auto matches=Read(b,owner+260);
         if(matches){auto refresh=ctx;refresh.r3.u64=matches;sub_82498080(refresh,b);}
       }
       Message(b,result,Page::Home,ok?"UNIVERSE RESET":"RESET FAILED");
     }
    }return;
  }
  if(page==Page::WaitWeekly || page==Page::WaitPpv)return;
  if(page==Page::ArenaGallery || page==Page::LogoGallery){HandleGallery(action);return;}
  if(action&EditorBack){
    if(page==Page::Name)ReturnToEvent();
    else if(page==Page::Message && message_back!=Page::Idle){Publish(message_back);if(IsEvent(page))UpdateArenaPreview();}
    else if(IsEvent(page))CancelEvent(b);
    else Close(b);
    return;
  }
  if(page==Page::Name){
    {std::lock_guard lock(editor_bridge_mutex);
      for(unsigned char ch:typed){if(ch==8){if(!name_draft.empty())name_draft.pop_back();}else if(name_draft.size()<kUniverseEventNameLimit)name_draft+=char(ch);}
      typed.clear();}
    if(action&(EditorAcceptName|EditorConfirm)){appearance.name=name_draft;ReturnToEvent();}
    return;
  }
  const auto rows=Rows();if(rows.empty())return;
  if(IsEvent(page)){
    const uint32_t last=uint32_t(rows.size()-1);
    const auto type_row=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.name=="SHOW TYPE";});
    const bool top_type=type_row!=rows.end();
    const auto type_index=uint32_t(type_row-rows.begin());
    if(top_type){
      if(action&(EditorUp|EditorDown))focus=EventVerticalFocus(focus,type_index,last,InlineTitles(),bool(action&EditorDown),title_role);
      else if(action&(EditorLeft|EditorRight))focus=EventHorizontalFocus(focus,type_index,last,InlineTitles(),bool(action&EditorRight));
      if(InlineTitles() && focus>=3 && focus<=6)title_role=focus-3;
    }else{
      // PPV forms retain their vertical list and two-column artwork/buttons.
      if((action&EditorRight) && (focus==1 || focus==last-1))++focus;
      else if((action&EditorLeft) && (focus==2 || focus==last))--focus;
      else if(action&(EditorDown|EditorUp)){
        focus=EventVerticalFocus(focus,0xffffffffu,last,false,bool(action&EditorDown),0);
        if(PpvProtectedDate(ppv.day) && focus==0)focus=action&EditorDown?1:last;
      }
    }
    if((action&EditorConfirm) && rows[focus].adjustable && !options_replay){OpenOptions(rows[focus]);return;}
    if((action&EditorConfirm) && rows[focus].name=="EDIT BRAND"){
      roster_brand=uint32_t(CalendarShowIndex(show));roster_people=UniverseRosterPeople(ctx,b);
      roster_plan.shows[roster_brand].titles=title_draft;
      roster_plan.shows[roster_brand].day=weekday;
      event_brand_editor=true;Publish(Page::RosterShow,2);return;
    }
    if((action&EditorConfirm) && rows[focus].name=="SHOW TYPE"){
      // Materialize defaults before changing the identity used to resolve them.
      if(appearance.logo<0 && appearance.logo_mod.empty())appearance.logo=show==1?0:show==2?1:show==6?16:2;
      if(appearance.arena<0 && appearance.arena_mod.empty())appearance.arena=show==1?1:show==2?0:show==6?17:50;
      if(page==Page::Minor){
        const auto config=CalendarConfigAt(snapshot.history,(snapshot.current_day/7+1)*7);
        roster_plan=UniverseRosterDraft(config.days);roster_people=UniverseRosterPeople(ctx,b);
        for(uint32_t i=0;i<3;++i)roster_plan.shows[i].day=config.days[i];
        if(roster_plan.shows[2].kind==RosterShowKind::Major){Message(b,"Three major brand slots are already in use. Change a brand to Minor in BRANDS first.",Page::Minor,"MAJOR SLOT REQUIRED");return;}
        minor_conversion_day=int(ppv.day%7);minor_conversion_appearance=appearance;event_appearance_relocated=true;
        roster_brand=2;roster_plan.shows[2].kind=RosterShowKind::Major;roster_plan.shows[2].day=ppv.day%7;
        roster_plan.shows[2].titles={9,255,255,255};
      }else{
        roster_brand=uint32_t(CalendarShowIndex(show));roster_people=UniverseRosterPeople(ctx,b);
      }
      conversion_confirmed=false;show=kRosterShows[roster_brand];
      auto& edited=roster_plan.shows[roster_brand];
      if(page!=Page::Minor){
        edited.kind=edited.kind==RosterShowKind::Minor?RosterShowKind::Major:RosterShowKind::Minor;
        if(edited.kind==RosterShowKind::Minor){edited.sources=0;for(uint32_t i=0;i<3;++i)if(i!=roster_brand && roster_plan.shows[i].kind==RosterShowKind::Major)edited.sources|=1u<<i;}
      }
      if(edited.kind==RosterShowKind::Major && edited.titles[0]>=14)edited.titles={9,255,255,255};
      title_draft=edited.titles;
      weekday=edited.day;if(page==Page::Minor)matches=ppv.matches;
      appearance_parent=Page::Weekly;Publish(Page::Weekly,0);focus=EventInitialFocus();UpdateArenaPreview();return;
    }
    if(!(action&EditorConfirm))return;
    if(focus==0 && page==Page::Ppv && PpvProtectedDate(ppv.day))return;
    if(focus==0){name_draft=(page==Page::Ppv && appearance.name.empty() && appearance.logo<0 && appearance.logo_mod.empty()?Rows()[0].value:UniverseEventDisplayName(AppearanceShow(),AppearanceDay(),appearance)).substr(0,kUniverseEventNameLimit);Publish(Page::Name);}
    else if(focus==1)OpenGallery(Page::LogoGallery);
    else if(focus==2)OpenGallery(Page::ArenaGallery);
    else if(InlineTitles() && focus>=3 && focus<=6)OpenTitlePicker(focus-3);
    else if(rows[focus].adjustable)Change(1);
    else if(rows[focus].name=="CANCEL")CancelEvent(b);
    else SaveEvent(ctx,b);
    return;
  }
  focus=NativeFormMove(focus,uint32_t(rows.size()),action);
  if(!(action&EditorConfirm))return;
  if(page==Page::Home){if(focus==0)EnterSchedule(ctx,b);else if(focus==1)OpenRosters(ctx,b,Page::Rosters);
#if defined(SVR2011_WITHOUT_TOURNAMENTS)
    else if(focus==2)Publish(Page::ResetWarning,0);else Close(b);}
#else
    else if(focus==2)OpenTournaments(ctx,b);
    else if(focus==3)Publish(Page::ResetWarning,0);else Close(b);}
#endif
  else if(page==Page::Message){
    if(message_back==Page::Idle)Close(b);
    else {Publish(message_back);if(IsEvent(page))UpdateArenaPreview();}
  }
}
uint32_t Element(uint8_t* b,uint32_t ui,uint32_t group,uint32_t index){
  const auto table=Read(b,ui+12);if(!table || group>=66)return 0;
  const auto d=table+group*12;if(index>=Read(b,d))return 0;
  const auto elements=Read(b,d+4);return elements?elements+index*256:0;
}
// Own primitives only: native fonts, textures, and parent coordinate space.
// No shared table, cache, or original element is modified.
constexpr uint32_t kFormDrawSlots=128;
struct FormDraw {
  PPCContext context;uint8_t* b;uint32_t ui,font,slot=0;bool fullscreen=false,settings_preview=false;float opacity=1.f;std::vector<UniverseEditorArtwork> artwork;std::vector<UniverseEditorOutline> outlines;std::array<uint8_t,76> parent{};
  float content_y=0.f;
  FormDraw(PPCContext& c,uint8_t* base,uint32_t layout,uint32_t text):context(c),b(base),ui(layout),font(text){std::memcpy(parent.data(),b+ui+144,parent.size());}
  ~FormDraw(){
    std::memcpy(b+ui+144,parent.data(),parent.size());
    std::lock_guard lock(editor_bridge_mutex);
    if(!artwork.empty() || !outlines.empty())editor_artwork_completed=std::chrono::steady_clock::now();
    if(settings_preview){
      if(!editing.load() && !form_open.load())settings_preview_pending=std::move(artwork);
      return;
    }
    editor_artwork=std::move(artwork);editor_outlines=std::move(outlines);
  }
  void Art(const UniverseNativeImage* image,float x,float y,float width,float height){
    if(!image || image->image.rgba.empty())return;
    const auto value=[&](uint32_t offset){uint32_t bits=Read(parent.data(),offset-144);float result;std::memcpy(&result,&bits,4);return result;};
    const float px=fullscreen?0.f:value(144),py=fullscreen?0.f:value(148);
    const float sx=fullscreen?1.f:value(160),sy=fullscreen?1.f:value(164);
    if(sx<=0.f || sy<=0.f)return;
    artwork.push_back({image,px+(x-width*.5f)*sx,py+(y+content_y-height*.5f)*sy,width*sx,height*sy,opacity});
  }
  uint32_t Copy(uint32_t source,float x,float y,float sx,float sy){
    if(!source || slot>=kFormDrawSlots || !Read(b,source+192))return 0;
    const auto node=canvas+slot++*256;std::memcpy(b+node,b+source,256);
    Float(b,node+4,x);Float(b,node+8,y+content_y);Float(b,node+12,sx);Float(b,node+16,sy);
    for(auto offset:{40,44,48,52,176,180,184,200,204,208,212})Float(b,node+offset,1.f);
    for(auto offset:{160,164,168})Float(b,node+offset,0.f);
    // Stock widgets can be restricted to a draw pass by their signed byte 145.
    // Our independent controls are valid in every pass; the root draw context
    // does not carry the label's original r5 selector.
    b[node+145]=0;
    Write(b,node+196,0);return node;
  }
  void Draw(uint32_t node){
    if(!node)return;
    std::memcpy(b+ui+144,parent.data(),parent.size());
    if(fullscreen){for(auto offset:{144,148,152})Float(b,ui+offset,0.f);for(auto offset:{160,164,168})Float(b,ui+offset,1.f);}
    for(auto offset:{192,196,200,204,212})Float(b,ui+offset,1.f);
    Float(b,ui+204,opacity);
    auto c=context;c.r3.u64=ui;c.r4.u64=node;__imp__sub_823D4008(c,b);
  }
  void Sprite(uint32_t source,float x,float y,float sx=1.f,float sy=1.f,uint32_t image=0){
    const auto node=Copy(source,x,y,sx,sy);if(!node)return;
    if(image)Write(b,node+220,image);Draw(node);
  }
  float Pulse()const{
    const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    return .675f+.325f*std::cos(std::fmod(seconds,1.2)*5.23598776f);
  }
  void FocusBox(uint32_t,float x,float y,float width,float height){
    // A real outline is drawn after the card artwork: never tint its interior.
    const auto value=[&](uint32_t offset){uint32_t bits=Read(parent.data(),offset-144);float result;std::memcpy(&result,&bits,4);return result;};
    const float px=fullscreen?0.f:value(144),py=fullscreen?0.f:value(148),sx=fullscreen?1.f:value(160),sy=fullscreen?1.f:value(164);
    if(sx>0.f && sy>0.f)outlines.push_back({px+(x-width*.5f)*sx,py+(y+content_y-height*.5f)*sy,width*sx,height*sy,opacity});
  }
  void PulseBar(uint32_t source,float x,float y,float sx,float sy){
    const float saved=opacity;opacity*=Pulse();Sprite(source,x,y,sx,sy);opacity=saved;
  }
  void Rect(uint32_t source,float x,float y,float w,float h,float shade,float alpha){
    const auto node=Copy(source,x,y,1.f,1.f);if(!node)return;
    Float(b,node+20,w);Float(b,node+24,h);
    for(auto offset:{40,44,48})Float(b,node+offset,shade);
    Float(b,node+52,alpha);Float(b,node+224,-1.f);Draw(node);
  }
  void ColorRect(uint32_t source,float x,float y,float w,float h,float r,float g,float blue){
    const auto node=Copy(source,x,y,1.f,1.f);if(!node)return;
    Float(b,node+20,w);Float(b,node+24,h);
    Float(b,node+40,r);Float(b,node+44,g);Float(b,node+48,blue);
    Float(b,node+224,-1.f);Draw(node);
  }
  void Text(const std::string& value,float x,float y,float scale=.65f,float width=290.f){
    // Native glyph drawing does not advance a line on newline characters.
    // Emit separate text nodes with explicit baseline spacing.
    if(value.find('\n')!=std::string::npos){
      size_t start=0;float line_y=y;
      do{const auto end=value.find('\n',start);Text(value.substr(start,end-start),x,line_y,scale,width);line_y+=16.f*scale;
        if(end==std::string::npos)break;start=end+1;
      }while(start<value.size());return;
    }
    const auto index=slot;const auto node=Copy(font,x,y,scale,scale);if(!node)return;
    const auto localized=UniverseUiText(value);
    if(UniverseSpanish()){const auto length=UniverseTextColumns(localized);if(length)Float(b,node+12,std::min(scale,width/(9.f*length))),Float(b,node+16,std::min(scale,width/(9.f*length)));}
    auto address=pool+index*256;auto n=std::min<size_t>(localized.size(),255);
    if(UniverseSpanish() && n<localized.size())while(n && (uint8_t(localized[n])&0xC0)==0x80)--n;
    std::memcpy(b+address,localized.data(),n);b[address+n]=0;
    Write(b,node+216,address);Write(b,node+236,0);Float(b,node+224,-1.f);Float(b,node+20,width);Draw(node);
  }
};
void ResolvePreview(PPCContext& ctx,uint8_t* b,uint32_t month){
  if(month>=12 || preview_month==month || !editing || !preview || !scratch)return;
  const auto root=Read(b,0x82EDE628);if(!root || !Read(b,root+228))return;
  std::memcpy(b+preview,b+schedule+624,320);
  auto c=ctx;c.r3.u64=scratch;c.r4.u64=Read(b,root+228);c.r5.u64=calendar_names[month];sub_823CBCB8(c,b);
  auto result=c.r3.u32;if(!result || !(Read(b,result)|Read(b,result+4)))return;
  c=ctx;c.r3.u64=preview;c.r4.u64=(uint64_t(Read(b,result))<<32)|Read(b,result+4);sub_827023A0(c,b);preview_month=month;
}
uint32_t GalleryLogo(PPCContext& ctx,uint8_t* b,uint32_t month){
  if(!gallery_textures || !scratch || month>=12)return 0;
  const auto root=Read(b,0x82EDE628);
  const auto native_schedule=root?Read(b,root+280):0;
  if(!native_schedule || Read(b,native_schedule)!=0x8201F7B8)return 0;
  const auto texture=gallery_textures+month*320;
  if(gallery_loaded[month])return texture;
  if(!Read(b,root+228))return 0;
  std::memcpy(b+texture,b+native_schedule+624,320);
  auto c=ctx;c.r3.u64=scratch;c.r4.u64=Read(b,root+228);c.r5.u64=calendar_names[month];sub_823CBCB8(c,b);
  const auto result=c.r3.u32;if(!result || !(Read(b,result)|Read(b,result+4)))return 0;
  c=ctx;c.r3.u64=texture;c.r4.u64=(uint64_t(Read(b,result))<<32)|Read(b,result+4);sub_827023A0(c,b);
  gallery_loaded[month]=true;return texture;
}
std::string Wrapped(const std::string& source){
  const auto text=UniverseUiText(source);
  std::string out;size_t line=0;
  for(char ch:text){if(ch==' ' && line>47){out+='\n';line=0;}else{out+=ch;line=ch=='\n'?0:line+1;}}
  return out;
}
std::string DraftTitleHolders(PPCContext& c,uint8_t* b,uint32_t title){
 auto it=holder_drafts.find(title);if(it==holder_drafts.end())return UniverseTitleHolders(c,b,title);
 std::string text;for(auto id:it->second)if(id<512){if(!text.empty())text+=" & ";text+=UniverseTitlePersonName(c,b,id);}
 return text.empty()?"VACANT":text;
}
void DrawBrandRankings(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t ui,
                       const UniverseRosterPlan& plan,uint32_t brand,bool active,uint32_t selected){
  const auto background=Element(b,ui,53,0),border=Element(b,ui,59,1),red=Element(b,ui,7,5);
  d.Sprite(background,338,147,1.f,298.f/274.f);
  d.Sprite(background,338,147,1.f,298.f/274.f);
  d.Sprite(red,188,10,298.f/164.f,1.f);
  const auto show=kRosterShows[brand];
  const auto look=GetUniverseAppearance(show,0);
  const auto name=UniverseEventDisplayName(show,0,look);
  d.Text(name+" RANKINGS",194,11,.8f,288);
  for(uint32_t role=0;role<4;++role){
    const float y=58+53.f*role;
    d.Rect(background,338,y,298,50,.82f,1.f);
    d.Rect(background,338,y,294,46,.015f,1.f);
    if(active && role==selected)d.FocusBox(border,338,y,298,50);
    const auto title=plan.shows[brand].titles[role];
    const auto title_name=title==kRosterNoTitle?std::string("UNASSIGNED"):UniverseTitleName(ctx,b,title);
    d.Text(title_name,196,y-16,std::min(.6f,208.f/(9.f*std::max<size_t>(1,title_name.size()))),210);
    if(title>=14)continue;
    const auto holders=UniverseTitleHolderIds(ctx,b,title);
    const auto champion=UniverseTitleHolders(ctx,b,title);
    d.Text(champion,196,y+2,std::min(.65f,192.f/(9.f*std::max<size_t>(1,champion.size()))),193);
    d.Art(UniverseTitleRankingPicture(title),416,y+3,102,40);
    if(holders[0]<512)d.Art(UniverseTitlePortrait(holders[0]),469,y+1,43,44);
    if(holders[1]<512)d.Art(UniverseTitlePortrait(holders[1]),442,y+1,39,44);
  }
}
void BrandLogo(FormDraw& d,uint32_t brand,float x,float y,float w,float h){
  const auto id=kRosterShows[brand];const auto look=event_brand_editor && id==show?appearance:GetUniverseAppearance(id,0);
  auto choice=ExternalLogo(look);
  if(choice.arena<0){constexpr int arena[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
    choice={look.logo>=0?arena[look.logo]:arena[brand],{},RosterName(brand),true};}
  d.Art(UniversePresentationImage(choice,false),x,y,w,h);
}
// Free agents use the generic WWE logo, as the native brand selector does.
void FreeAgentLogo(FormDraw& d,float x,float y,float w,float h){
  d.Art(UniverseFreeAgentLogo(),x,y,w,h);
}
float FitScale(const std::string& text,float scale,float width){const auto label=UniverseUiText(text);return std::min(scale,width/(9.f*std::max<size_t>(1,UniverseSpanish()?UniverseTextColumns(label):text.size())));}
void CenterText(FormDraw& d,const std::string& text,float cx,float y,float scale,float width){
  const auto label=UniverseUiText(text);const float s=FitScale(label,scale,width);d.Text(label,cx-4.5f*s*float(UniverseSpanish()?UniverseTextColumns(label):text.size()),y,s,width);
}
// Three reference-style cards share one renderer between the landing preview
// and the interactive settings page. Artwork belongs to the native form pass.
const char* TournamentRoundName(const TournamentBracket& bracket,uint32_t round){
 const auto remaining=bracket.rules.size>>round;
 return remaining==2?"FINAL":remaining==4?"SEMIFINALS":remaining==8?"QUARTERFINALS":"ROUND OF 16";
}
std::string TournamentShowName(const TournamentBracket& bracket,TournamentDate date){
 if(date.show==5 && bracket.rules.type==TournamentType::KingOfTheRing)
  return bracket.rules.division==TournamentDivision::Women?"QUEEN OF THE RING":"KING OF THE RING";
 return UniverseEventDisplayName(date.show,date.show==5?date.day:0,
                                GetUniverseAppearance(date.show,date.show==5?date.day:0));
}
std::string TournamentDateLabel(const TournamentBracket& bracket,TournamentDate date){
 return TournamentShowName(bracket,date)+" - WEEK "+std::to_string((date.day%28)/7+1);
}

void TournamentText(FormDraw& d,const std::string& label,float x,float y,float scale,float width){
 const auto columns=UniverseTextColumns(label);
 if(columns)d.Text(label,x,y,std::min(scale,width/(10.f*columns)),width);
}


void DrawTournamentScroll(FormDraw& d,uint32_t background,TournamentListWindow window,float x,float top,float height){
 if(window.total<=window.visible)return;
 const auto thumb=std::max(9.f,height*float(window.visible)/window.total);
 const auto offset=(height-thumb)*float(window.first)/float(window.total-window.visible);
 d.Rect(background,x,top+height/2,4,height,.24f,1.f);
 d.ColorRect(background,x,top+offset+thumb/2,3,thumb,.96f,.025f,.045f);
 for(int i=0;i<3;++i){
  if(window.MoreAbove())d.ColorRect(background,x,top-7+i,1.f+2*i,1,.96f,.025f,.045f);
  if(window.MoreBelow())d.ColorRect(background,x,top+height+6-i,1.f+2*i,1,.96f,.025f,.045f);
 }
}

void TournamentCheck(FormDraw& d,uint32_t background,float x,float y){
 d.ColorRect(background,x,y,13,13,.87f,.035f,.06f);
 for(int i=0;i<3;++i)d.Rect(background,x-4+i,y+i,2,2,1.f,1.f);
 for(int i=0;i<5;++i)d.Rect(background,x-1+i,y+2-i,2,2,1.f,1.f);
}

void TournamentCard(FormDraw& d,uint32_t background,uint32_t red,float x,float y,float w,float h,
                    bool highlighted,bool chosen=false){
 d.Rect(background,x+w/2,y+h/2,w,h,highlighted?.58f:chosen?.40f:.28f,1.f);
 d.Rect(background,x+w/2,y+h/2,w-2,h-2,chosen?.14f:.055f,1.f);
 if(highlighted){
  const auto opacity=d.opacity;d.opacity*=d.Pulse();
  d.ColorRect(background,x+w/2,y+1.5f,w-2,2,.9f,.04f,.06f);
  d.ColorRect(background,x+2,y+h/2,2,h-3,.9f,.04f,.06f);
  d.opacity=opacity;
 }
 if(chosen)TournamentCheck(d,background,x+w-12,y+h-11);
}

const TournamentBracket* ViewedTournament(uint32_t day){
 const auto rows=TournamentCurrentEditions(day);
 return rows.empty()?nullptr:&tournament_hub.tournaments[rows[tournament_current%rows.size()]];
}

std::string TournamentEventTitle(uint32_t day){
 const auto look=tournament_editing?UniverseAppearanceWithoutTournament(5,day):GetUniverseAppearance(5,day);
 const auto events=tournament_editing?TournamentBasePpvs():UniversePpvSettings();
 const auto event=PpvAt(events,day);
 if(!look.name.empty() || look.logo>=0 || !look.logo_mod.empty())return UniverseEventDisplayName(5,day,look);
 return PpvTemplateName(event?event->template_month:(day/28)%12);
}

std::string EditorTournamentMatchLabel(const TournamentBracket& bracket,const TournamentMatch& match){
 std::string brand;
 if(bracket.rules.scope==TournamentScope::BrandVsBrand && match.placement!=TournamentPlacement::MainEvent){
  const auto seed=tournament_detail::ProjectedSeed(bracket,uint32_t(&match-bracket.matches.data()));
  if(seed)brand=RosterName(bracket.seeds[*seed].brand);
 }
 return TournamentMatchLabel(bracket,match,brand);
}

std::string TournamentEntrantLabel(const TournamentBracket& bracket,const TournamentMatch& match,uint32_t side){
 if(!match.sources[side])return "AWAITING PARTICIPANT";
 const auto& source=bracket.matches[*match.sources[side]];
 auto label=EditorTournamentMatchLabel(bracket,source);
 if(const auto dash=label.find(" - ");dash!=std::string::npos)label.erase(0,dash+3);
 return "WINNER OF "+label;
}
std::string TournamentPlacementLabel(const TournamentMatch& match){
 if(match.placement==TournamentPlacement::MainEvent)return "MAIN EVENT";
 if(match.placement==TournamentPlacement::SemiMain && match.date && match.date->show==5)return "SEMI-MAIN";
 return "CARD";
}

void DrawTournamentEditionCalendar(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,uint32_t red,
                                  const TournamentBracket* bracket,float width,bool compact){
 if(!bracket || bracket->matches.empty() || !bracket->matches.back().date){
  TournamentText(d,"NO EDITION SCHEDULED - CREATE ONE FIRST",31,61,.69f,width-6);return;
 }
 const auto ppv=*bracket->matches.back().date;
 const auto day=CurrentMatchDay(b);
 const auto month=(ppv.day/28)%12;
 TournamentText(d,std::string(tournament_months[month])+"   /   YEAR "+std::to_string(ppv.day/336+1),31,compact?53.f:39.f,.68f,width);
 const auto rows=TournamentCalendarMatches(*bracket);
 const auto next=NextTournamentDate(*bracket);
 const auto next_match=std::ranges::find_if(rows,[&](const auto* match){
  return next && match->date==next && !TournamentMatchFinished(*match);
 });
 const auto alpha=d.opacity;
 const auto label=[&](const std::string& value,float x,float y,float scale,float w){TournamentText(d,value,x,y,scale,w);};
 const auto replace_info=[&]()->std::string{
  if(page==Page::TournamentCreate && !tournament_locked)
   return tournament_replace_confirmed?"REPLACES "+TournamentEventTitle(ppv.day):"ADDED ON SATURDAY";
  const auto saved=tournament_hub.ppvs.find(ppv.day);
  if(saved==tournament_hub.ppvs.end())return "PPV";
  const auto& edit=saved->second;
  if(!edit.original && !edit.continuation && ppv.day%28==26)return "ADDED ON SATURDAY";
  const auto look=UniverseAppearanceWithoutTournament(5,ppv.day);
  if(!look.name.empty() || look.logo>=0 || !look.logo_mod.empty())return "REPLACES "+UniverseEventDisplayName(5,ppv.day,look);
  return "REPLACES "+std::string(PpvTemplateName(edit.original?edit.original->template_month:
                                             edit.continuation?edit.continuation->template_month:month));
 };
 if(tournament_event_detail && tournament_calendar_cursor<rows.size()){
  const auto& match=*rows[tournament_calendar_cursor];const auto date=*match.date;
  const auto y=compact?83.f:74.f;
  TournamentCard(d,background,red,30,y,width,143,true);
  label(EditorTournamentMatchLabel(*bracket,match),41,y+10,.65f,width-20);
  d.Art(UniversePresentationImage(UniverseShowLogo(date.show,date.show==5?date.day:0),false),55,y+42,35,20);
  label(TournamentShowName(*bracket,date)+" / "+tournament_days[date.day%7]+" "+
      std::to_string(date.day%28+1),78,y+36,.56f,width-58);
  label(TournamentPlacementLabel(match)+" / "+(TournamentMatchFinished(match)?"PLAYED":
      match.entrants[0] && match.entrants[1]?"SCHEDULED":"AWAITING WINNERS"),41,y+58,.51f,width-20);
  const float w=(width-38)/2;
  for(uint32_t side=0;side<2;++side){
   const float x=40+side*(w+17);
   const auto seed=match.entrants[side];
   const bool winner=seed && match.winner==seed;
   TournamentCard(d,background,red,x,y+76,w,48,false,winner);
   if(!seed){label(TournamentEntrantLabel(*bracket,match,side),x+7,y+94,.5f,w-13);continue;}
   const auto& entry=bracket->seeds[*seed];
   const auto name=UniverseTitlePersonName(ctx,b,entry.id);
   d.Art(UniverseTitlePortrait(entry.id,name),x+26,y+101,48,44);
   d.Art(UniversePresentationImage(UniverseShowLogo(kRosterShows[entry.brand],0),false),x+w-23,y+111,38,16);
   label(name,x+54,y+85,.52f,w-59);
   if(winner)label("WINNER",x+54,y+103,.48f,w-90);
   else if(match.host_brand && entry.brand!=*match.host_brand)label("GUEST",x+54,y+103,.48f,w-90);
  }
  if(date.show==5)label(replace_info(),41,y+127,.46f,width-20);
  return;
 }
 const auto window=TournamentWindow(tournament_calendar_cursor,uint32_t(rows.size()),3);
 for(uint32_t local=0;local<window.visible;++local){
  const auto index=window.first+local;
  const auto& match=*rows[index];
  const auto date=*match.date;
  const auto y=(compact?68.f:56.f)+62*local;
  const bool new_show=local==0 || rows[index-1]->date!=date;
  if(new_show){
   uint32_t length=1;
   while(local+length<window.visible && rows[index+length]->date==date)++length;
   TournamentCard(d,background,red,30,y,width,62.f*length-4,false);
  }
  if(index==tournament_calendar_cursor)d.ColorRect(background,34,y+30,3,53,.92f,.03f,.06f);
  if(new_show){
   d.Art(UniversePresentationImage(UniverseShowLogo(date.show,date.show==5?date.day:0),false),55,y+9,32,13);
   const auto show=date.show==5?TournamentShowName(*bracket,date)+" / "+replace_info():
        std::string(tournament_months[(date.day/28)%12])+" W"+std::to_string((date.day%28)/7+1)+
        " / "+TournamentShowName(*bracket,date)+" / "+tournament_days[date.day%7]+" "+std::to_string(date.day%28+1);
   label(show,74,y+3,.49f,width-51);
  }
  label(EditorTournamentMatchLabel(*bracket,match),39,y+17,.50f,width-115);
  label((next_match!=rows.end() && *next_match==&match?"NEXT / ":"")+TournamentPlacementLabel(match),
        30+width-99,y+17,.47f,94);
  for(uint32_t side=0;side<2;++side){
   const auto x=39+side*(width-20)/2;
   if(!match.entrants[side]){label(TournamentEntrantLabel(*bracket,match,side),x+4,y+40,.52f,width/2-12);continue;}
   const auto seed=*match.entrants[side];const auto& wrestler=bracket->seeds[seed];
   const auto name=UniverseTitlePersonName(ctx,b,wrestler.id);
   const bool guest=match.host_brand && wrestler.brand!=*match.host_brand;
   const bool winner=match.winner==seed;
   if(winner)d.ColorRect(background,x+(width-24)/4,y+42,(width-33)/2,24,.35f,.19f,.035f);
   d.Art(UniverseTitlePortrait(wrestler.id,name),x+15,y+43,28,24);
   d.Art(UniversePresentationImage(UniverseShowLogo(kRosterShows[wrestler.brand],0),false),x+43,y+42,23,12);
   label(name,x+58,y+32,.48f,width/2-70);
   if(guest || winner)label(winner?(guest?"WINNER / GUEST":"WINNER"):"GUEST",x+58,y+45,.45f,width/2-70);
  }
 }
 DrawTournamentScroll(d,background,window,39+width,compact?76.f:64.f,165);
 d.opacity=alpha;
 if(!compact)TournamentText(d,bracket->rules.annual_month?"ANNUAL / ON":"ANNUAL / OFF",31,259,.53f,width);
}
void DrawTournamentSchedule(FormDraw& d,uint32_t background,const TournamentBracket* bracket,
                            uint32_t day,float x,float y,float width,bool compact){
 if(!bracket){
  TournamentText(d,"SELECT A PPV TO PREVIEW THE SCHEDULE",x,y,.52f,width);
  return;
 }
 const auto final_week=day/7;
 const auto lead=tournament_detail::KotrLeadWeeks(bracket->rules);
 if(final_week<lead)return;
 const auto first=final_week-lead;
 std::array<std::string,8> bouts;
 for(const auto& match:bracket->matches){
  const auto offset=tournament_detail::KotrWeeksBeforePpv(bracket->rules,match);
  if(!offset || *offset>lead)continue;
  auto& line=bouts[lead-*offset];
  unsigned round=bracket->rules.size>>match.round;
  std::string short_label=round==16?"R16 ":round==8?"QF ": "SF ";
  if(bracket->rules.scope==TournamentScope::BrandVsBrand && round==4)short_label="BRAND FINALS";
  else if(bracket->rules.scope==TournamentScope::BrandVsBrand && bracket->rules.size==8)
   short_label="SF "+std::to_string(match.index%2+1);
  else short_label+=std::to_string(match.index+1);
  if(line.find(short_label)==std::string::npos)line+=(line.empty()?"":" / ")+short_label;
 }
 if(!compact){
  const uint32_t cols=lead>3?4:lead+1;
  const float cell=width/cols;
  for(uint32_t i=0;i<=lead;++i){
   const float left=x+(i%cols)*cell,top=y+(i/cols)*31;
   const auto first_day=(first+i)*7;
   d.Rect(background,left+cell/2,top+13,cell-2,27,.16f,1.f);
   TournamentText(d,std::string(tournament_months[(first_day/28)%12])+" W"+std::to_string((first_day%28)/7+1),
                  left+4,top+2,.48f,cell-8);
   TournamentText(d,bouts[i],left+4,top+14,.47f,cell-8);
  }
 }
 const std::string ppv_rounds=bracket->rules.scope==TournamentScope::BrandVsBrand?"INTERBRAND FINAL":"SF1 / SF2 / FINAL";
 const float last=y+(compact?0:lead>3?66:35);
 TournamentText(d,"PPV / "+std::string(tournament_months[(day/28)%12])+" "+std::to_string(day%28+1)+
                 " / "+ppv_rounds,x+3,last,.55f,width-6);
}
std::optional<uint32_t> DrawTournamentEvent(FormDraw& d,uint8_t* b,uint32_t background,uint32_t red,bool wizard){
 const auto today=CurrentMatchDay(b);
 const auto first=TournamentMonthStart(today),saturday=first+26;
 const auto events=TournamentMonthEvents(today);
 const auto edition=wizard?nullptr:ViewedTournament(today);
 const auto saved_final=edition?edition->matches.back().date:std::optional<TournamentDate>{};
 const bool annual=edition && edition->rules.annual_month.has_value();
 const bool replacing=tournament_annual_mode==AnnualTournamentPlacement::ReplacePpv;
 const auto saturday_event=std::ranges::find(events,saturday,&TournamentEventRow::day);
 const auto weekly=saturday_event==events.end()?UniverseWeeklyShowOn(saturday)&UniverseWeeklyShowMask():0;
 auto preferred=std::ranges::find_if(events,[&](const auto& event){
  return wizard && event.replaceable && tournament_ppv==event.day;
 });
 if(preferred==events.end())preferred=std::ranges::find_if(events,[](const auto& event){return event.replaceable;});
 const auto cursor=tournament_event_focus>=events.size()?
     (preferred==events.end()?0u:uint32_t(preferred-events.begin())):tournament_event_focus;
 std::optional<uint32_t> final;
 if(wizard){
  if(replacing && !events.empty() && events[cursor].replaceable)final=events[cursor].day;
  if(!replacing && saturday_event==events.end() && !weekly && saturday<100000)final=saturday;
 }else if(saved_final && ((saved_final->day/28)%12)==tournament_month &&
           (annual || saved_final->day/28*28==first)){
  final=first+saved_final->day%28;
 }
 const auto saved_edit=saved_final?tournament_hub.ppvs.find(saved_final->day):tournament_hub.ppvs.end();
 const bool added=!wizard && saved_edit!=tournament_hub.ppvs.end() &&
                  saved_edit->first%28==26 && !saved_edit->second.original;
 const float width=wizard?383.f:580.f;
 const auto label=[&](const std::string& value,float y,float scale=.60f){
  TournamentText(d,value,31,y,scale,width-6);
 };
 label(std::string("<  ")+tournament_months[tournament_month]+"  >   /   YEAR "+std::to_string(first/336+1),53,.68f);
 if(wizard)label(replacing?"REPLACE EXISTING PPV":"ADD SEPARATE PPV",69,.54f);
 else label(std::string("READ ONLY   /   ANNUAL ")+(annual?"ON":"OFF"),69,.56f);
 const auto window=TournamentWindow(cursor,uint32_t(events.size()),4);
 for(uint32_t offset=0;offset<window.visible;++offset){
  const auto index=window.first+offset;
  const auto& event=events[index];
  const float y=88+16.f*offset;
  const bool chosen=final && *final==event.day;
  d.Rect(background,30+width/2,y+6,width,15,chosen?.22f:.095f,1.f);
  if(index==cursor)d.PulseBar(red,31,y+1,(width-2)/164.f,.68f);
  const auto opacity=d.opacity;
  if(event.protected_ppv)d.opacity*=.60f;
  TournamentText(d,"W"+std::to_string((event.day%28)/7+1)+" "+tournament_days[event.day%7],36,y+1,.47f,77);
  TournamentText(d,event.name+" / "+RosterSources(event.hosts),115,y+1,.53f,width-192);
  TournamentText(d,chosen?(added?"ADDED PPV":"WILL BE REPLACED"):
                 event.replaceable?"REPLACEABLE":event.reason.empty()?"UNAVAILABLE":event.reason,30+width-104,y+1,.48f,102);
  d.opacity=opacity;
 }
 DrawTournamentScroll(d,background,window,37+width,89,60);
 if(wizard && !replacing)label("WEEK 4 SATURDAY / "+std::string(saturday_event!=events.end()?
      "OCCUPIED BY "+saturday_event->name:weekly?"OCCUPIED BY "+RosterSources(weekly):"AVAILABLE TO ADD"),156,.55f);
 else if(!final){
  const bool available=std::ranges::any_of(events,&TournamentEventRow::replaceable);
  label(!wizard?"NO TOURNAMENT PPV IN THIS MONTH":available?
        "CHOOSE A REPLACEABLE PPV IN WEEK 4":"NO REPLACEABLE PPV THIS MONTH",156,.54f);
 }else label((wizard?"REPLACES ":added?"ADDED EVENT / ":"EDITION EVENT / ")+TournamentEventTitle(*final),156,.54f);
 if(final){
  std::optional<TournamentBracket> preview;
  if(wizard && tournament_draft){preview=*tournament_draft;if(!TournamentScheduleDraft(*preview,*final,today))preview.reset();}
  else if(edition){preview=*edition;if(saved_final && saved_final->day!=*final)for(auto& match:preview->matches)
    if(match.date)match.date->day=first+match.date->day%28;}
  DrawTournamentSchedule(d,background,preview?&*preview:nullptr,*final,31,174,width,false);
 }else DrawTournamentSchedule(d,background,nullptr,first+27,31,174,width,true);
 return final;
}

void DrawTournamentBracketDiagram(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,uint32_t red,
                                  const TournamentBracket& bracket,float top,float row,bool editing){
 const auto y=[&](float slot){return top+row*slot;};
 const uint32_t half=bracket.rules.size==16?tournament_seed_focus/8:0;
 const uint32_t offset=half*8;
 if(bracket.rules.size==16){
  TournamentText(d,"<  HALF "+std::to_string(half+1)+" / 2  >",252,55,.55f,150);
  d.Rect(background,210,246,366,3,.24f,1.f);
  d.ColorRect(background,118+184.f*half,246,182,3,.96f,.025f,.045f);
 }
 constexpr float left=29,quarter=157,semi=249,final=325;
 for(uint32_t i=0;i<4;++i){
  const auto center=y(2*i+.5f);
  d.Rect(background,quarter-5,center,1,row,.58f,1.f);
  for(uint32_t j=0;j<2;++j)d.Rect(background,quarter-11,y(2*i+j),13,1,.58f,1.f);
  d.Rect(background,(quarter+semi-5)/2,center,semi-quarter-5,1,.58f,1.f);
 }
 for(uint32_t i=0;i<2;++i){
  const auto center=y(4*i+1.5f);
  d.Rect(background,semi-5,center,1,row*2,.58f,1.f);
  d.Rect(background,(semi+final-5)/2,center,final-semi-5,1,.58f,1.f);
 }
 d.Rect(background,final-5,y(3.5f),1,4*row,.58f,1.f);
 for(uint32_t i=0;i<8;++i){
  const auto seed=*bracket.matches[(i+offset)/2].entrants[i%2];
  const auto id=bracket.seeds[seed].id;
  const auto cy=y(float(i));
  const auto name=UniverseTitlePersonName(ctx,b,id);
  const bool active=editing && i+offset==tournament_seed_focus;
  d.Rect(background,left+57,cy,114,row-2,active?.37f:.15f,1.f);
  if(active)d.PulseBar(red,left,cy-row*.35f,111.f/164.f,.75f);
  d.Art(UniverseTitlePortrait(id,name),left+16,cy,24,row-1);
  TournamentText(d,std::to_string(seed+1),left+28,cy-4,.48f,13);
  const auto& wrestler=bracket.seeds[seed];
  const auto preferred=tournament_detail::ProjectedSeed(bracket,(i+offset)/2);
  const auto host=tournament_event_preview?tournament_event_preview->matches[(i+offset)/2].host_brand:
      preferred?std::optional(bracket.seeds[*preferred].brand):std::nullopt;
  const bool guest=bracket.rules.scope==TournamentScope::Mixed && host && wrestler.brand!=*host;
  TournamentText(d,guest?name+" / GUEST":name,left+44,cy-4,.46f,67);
  if(bracket.rules.scope==TournamentScope::Mixed)
   d.Art(UniversePresentationImage(UniverseShowLogo(kRosterShows[wrestler.brand],0),false),left+106,cy+6,18,8);
 }
 for(uint32_t i=0;i<4;++i){
  const auto cy=y(2*i+.5f);
  d.Rect(background,(quarter+semi-7)/2,cy,semi-quarter-7,15,.19f,1.f);
  TournamentText(d,std::string(bracket.rules.size==16?"R16 ":bracket.rules.scope==TournamentScope::BrandVsBrand?"SF ":"QF ")+std::to_string(i+1+half*4),quarter+8,cy-4,.53f,67);
 }
 for(uint32_t i=0;i<2;++i){
  const auto cy=y(4*i+1.5f);
  d.Rect(background,(semi+final-7)/2,cy,final-semi-7,16,.23f,1.f);
  TournamentText(d,std::string(bracket.rules.size==16?"QF ":bracket.rules.scope==TournamentScope::BrandVsBrand?"BRAND FINAL ":"SF ")+std::to_string(i+1+half*2),semi+8,cy-4,.55f,57);
 }
 d.Rect(background,366,y(3.5f),80,21,.31f,1.f);
 TournamentText(d,bracket.rules.size==16?(bracket.rules.scope==TournamentScope::BrandVsBrand?"BRAND FINAL":"SEMIFINAL"):"FINAL",330,y(3.5f)-4,.53f,72);
}

void DrawTournamentSummary(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,
                           std::optional<uint32_t> event_preview){
 d.Rect(background,523,151,173,224,.31f,1.f);
 d.Rect(background,523,151,170,221,.075f,1.f);
 const auto line=[&](const std::string& label,float y,float size=.53f){
  TournamentText(d,label,445,y,size,157);
 };
 line("EDITION SUMMARY",47,.66f);
 line(tournament_rules.scope==TournamentScope::Mixed?"MIXED":tournament_rules.scope==TournamentScope::BrandVsBrand?"BRAND VS BRAND":"LEGACY EDITION",65);
 uint32_t logo=0;
 for(uint32_t brand=0;brand<3;++brand)if(tournament_rules.brands&(1u<<brand)){
  const auto x=466+53.f*logo++;
  d.Art(UniversePresentationImage(UniverseShowLogo(kRosterShows[brand],0),false),x,91,49,18);
  TournamentText(d,RosterName(brand)+" "+std::to_string(tournament_rules.quotas[brand]),x-23,102,.46f,53);
 }
 if(!logo)line("BRANDS / PENDING",87);
 line(tournament_rules.division==TournamentDivision::Women?"WOMEN'S / QUEEN":"MEN'S / KING",115);
 line("PARTICIPANTS  "+std::to_string(tournament_seeds.size())+" / "+std::to_string(tournament_rules.size),133);
 for(uint32_t i=0;i<tournament_seeds.size() && i<16;++i){
  const auto id=tournament_seeds[i].id;
  d.Art(UniverseTitlePortrait(id,UniverseTitlePersonName(ctx,b,id)),452+21.f*(i%8),154+20.f*(i/8),20,19);
 }
 const bool browsing=tournament_step==TournamentStep::Event;
 const auto day=browsing?event_preview:tournament_ppv;
 const auto month=day?(*day/28)%12:tournament_month;
 const bool replace=browsing?tournament_annual_mode==AnnualTournamentPlacement::ReplacePpv:tournament_replace_confirmed;
 line(std::string(tournament_months[month])+" / "+(day?"DAY "+std::to_string(*day%28+1):"PPV PENDING"),189);
 if(day)line(replace?TournamentEventTitle(*day):tournament_rules.division==TournamentDivision::Women?
      "ADD QUEEN OF THE RING":"ADD KING OF THE RING",206);
 line(std::string(tournament_rules.locked?"LOCKED":"FLEXIBLE")+" / "+
      (tournament_annual?"ANNUAL":"ONE TIME"),224);
 line(std::string("FINAL / ")+tournament_final_rules[TournamentFinalRule()],241);
}

void DrawTournamentWizard(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,uint32_t red){
 const auto current=unsigned(tournament_step);
 constexpr float width=381;
 TournamentText(d,std::to_string(current+1)+" / "+std::to_string(tournament_steps.size())+"   "+tournament_steps[current],31,33,.72f,377);
 for(uint32_t i=0;i<tournament_steps.size();++i){
  const float x=36+13.f*i;
  if(i<=current)d.ColorRect(background,x,47,10,2,.96f,.025f,.045f);
  else d.Rect(background,x,47,10,2,.24f,1.f);
 }
 std::optional<uint32_t> event_preview;
 const auto row=[&](uint32_t index,const std::string& value,const char* help){
  const float y=65+36.f*index;
  TournamentCard(d,background,red,30,y,width,30,index==focus);
  TournamentText(d,value,41,y+3,.64f,353);
  TournamentText(d,help,41,y+16,.45f,351);
 };
 std::string help;
 switch(tournament_step){
 case TournamentStep::Format:{
  const bool only_mixed=std::popcount(tournament_rules.brands)==3;
  for(uint32_t i=only_mixed?1:0;i<2;++i){
   const auto x=only_mixed?30.f:30+193.f*i;
   const auto card=only_mixed?381.f:187.f;
   const auto y=84.f;
   TournamentCard(d,background,red,x,y,card,100,i==focus || only_mixed,
                   (tournament_rules.scope==TournamentScope::Mixed)==bool(i));
   TournamentText(d,i?"MIXED":"BRAND VS BRAND",x+10,y+10,.66f,card-20);
   TournamentText(d,i?"BRAND A vs BRAND B":"BRAND A | BRAND B",x+10,y+37,.55f,card-20);
   TournamentText(d,i?"BEST SEED HOSTS GUEST":"SHARED PPV FINAL",x+10,y+61,.54f,card-20);
  }
  help=only_mixed || focus?"Mix the brands. The other brand can enter as a guest.":"Each brand plays its half at home, then meets at the PPV.";
  break;
 }
 case TournamentStep::Brands:{
  const auto majors=UniverseMajorBrandMask();
  for(uint32_t i=0;i<3;++i){
   const auto x=30+128.f*i;
   const bool enabled=majors&(1u<<i);
   TournamentCard(d,background,red,x,76,123,112,i==focus,(tournament_rules.brands&(1u<<i))!=0);
   const auto old=d.opacity;if(!enabled)d.opacity*=.55f;
   d.Art(UniversePresentationImage(UniverseShowLogo(kRosterShows[i],0),false),x+61,121,95,31);
   TournamentText(d,RosterName(i),x+9,147,.59f,103);
   TournamentText(d,enabled?"MAJOR BRAND":"MINOR BRAND",x+9,161,.48f,104);
   d.opacity=old;
  }
  TournamentText(d,std::to_string(std::popcount(tournament_rules.brands))+" / 3 SELECTED",32,205,.62f,width);
  help="Select two or three major brands and press Continue.";
  break;
 }
 case TournamentStep::Size:{
  const bool mixed=tournament_rules.scope==TournamentScope::Mixed;
  row(0,std::to_string(tournament_rules.size)+" SUPERSTARS","Select or use Left/Right to switch size.");
  for(uint32_t brand=0;brand<3;++brand)if(tournament_rules.brands&(1u<<brand))
   row(brand+1,RosterName(brand)+" / "+std::to_string(tournament_rules.quotas[brand]),
       mixed?"Left/Right transfers a place. Each brand keeps at least two.":"Both brands get equal places.");
  help=mixed?"Move places between brands. Continue accepts the distribution.":"Continue to accept equal brand places.";break;
 }
 case TournamentStep::Division:
  row(0,"MEN'S / KING OF THE RING","Use eligible men from the selected rosters.");
  row(1,"WOMEN'S / QUEEN OF THE RING","Use eligible women from the selected rosters.");
  help=focus?"Create a Queen of the Ring bracket.":"Create a King of the Ring bracket.";break;
 case TournamentStep::Participants:{
  if(!tournament_manual){
   row(0,"AUTO","Use the highest eligible contenders.");
   row(1,"RANDOM","Draw eligible Superstars from the selected rosters.");
   row(2,"MANUAL","Pick each Superstar and fill each brand quota.");
   help=focus==0?"Use native rankings.":focus==1?"Use an eligible random draw.":"Open the wrestler grid.";break;
  }
  const auto quota=[&](uint32_t brand){
   return tournament_rules.scope==TournamentScope::Mixed?tournament_rules.quotas[brand]:tournament_rules.size/2;
  };
  uint32_t column=0;
  for(uint32_t brand=0;brand<3;++brand)if(tournament_rules.brands&(1u<<brand)){
   const auto picks=std::ranges::count(tournament_seeds,brand,&TournamentEntrant::brand);
   TournamentText(d,RosterName(brand)+" "+std::to_string(picks)+" / "+std::to_string(quota(brand)),30+121.f*column++,56,.55f,155);
  }
  const auto count=uint32_t((tournament_candidates.size()+2)/3);
  const auto window=TournamentWindow(tournament_pick/3,count,3);
  for(uint32_t i=window.first*3;i<tournament_candidates.size() && i<(window.first+window.visible)*3;++i){
   const auto& candidate=tournament_candidates[i];
   const auto name=UniverseTitlePersonName(ctx,b,candidate.id);
   const float x=30+126.f*(i%3),y=73+54.f*(i/3-window.first);
   const bool marked=std::ranges::any_of(tournament_seeds,[&](const auto& seed){return seed.id==candidate.id;});
   TournamentCard(d,background,red,x,y,120,50,i==tournament_pick);
   d.Art(UniverseTitlePortrait(candidate.id,name),x+56,y+18,54,34);
   if(marked)TournamentCheck(d,background,x+106,y+11);
   TournamentText(d,name,x+5,y+36,.46f,109);
  }
  DrawTournamentScroll(d,background,window,414,77,149);
  help=tournament_candidates.empty()?"No eligible Superstars. Go back and change the brands or division.":
       "Pick or remove the focused Superstar. Continue when all places are filled.";
  break;
 }
 case TournamentStep::Seeding:
  if(tournament_replacing){
   TournamentText(d,"REPLACE SUPERSTAR",31,51,.58f,160);
   float tab_x=191;
   for(uint32_t home=0;home<3;++home)if(tournament_rules.brands&(1u<<home)){
    d.Rect(background,tab_x+54,56,106,14,home==tournament_replace_brand?.43f:.13f,1.f);
    TournamentText(d,RosterName(home),tab_x+5,51,.50f,97);
    tab_x+=109;
   }
   const auto window=TournamentWindow(tournament_replace_cursor/3,uint32_t((tournament_replacements.size()+2)/3),3);
   for(uint32_t i=window.first*3;i<tournament_replacements.size() && i<(window.first+window.visible)*3;++i){
    const auto& candidate=tournament_replacements[i];
    const auto id=candidate.entrant.id;
    const auto name=UniverseTitlePersonName(ctx,b,id);
    const float x=30+126.f*(i%3),y=70+55.f*(i/3-window.first);
    TournamentCard(d,background,red,x,y,120,52,i==tournament_replace_cursor);
    const auto alpha=d.opacity;if(!candidate.reason.empty())d.opacity*=.52f;
    d.Art(UniverseTitlePortrait(id,name),x+55,y+15,47,27);
    if(candidate.reason=="ALREADY IN BRACKET")TournamentCheck(d,background,x+106,y+13);
    TournamentText(d,name,x+5,y+29,.50f,110);
    TournamentText(d,candidate.reason,x+5,y+41,.43f,110);
    d.opacity=alpha;
   }
   DrawTournamentScroll(d,background,window,418,76,148);
   help=tournament_replacements.empty()?"No Superstars in this tab.":"Choose a replacement. Use the footer controls to switch brands or cancel.";
  }else{
   if(tournament_draft)DrawTournamentBracketDiagram(d,ctx,b,background,red,*tournament_draft,69,22,true);
   help=tournament_rules.scope==TournamentScope::Mixed?
       std::string("CROSS-BRAND FIRST ROUND / ")+(tournament_rules.cross_brand_first?"ON":"OFF")+"   /   X OR DELETE TO TOGGLE":
       "Use Start or Y/T to replace a wrestler. LB/RB swaps seeds.";
  }
  break;
 case TournamentStep::Event:
  if(tournament_event_review){
   DrawTournamentEditionCalendar(d,ctx,b,background,red,tournament_event_preview?&*tournament_event_preview:nullptr,width,true);
   event_preview=tournament_ppv;
   help="Browse matches, open details or continue to Rules.";
  }else{
   event_preview=DrawTournamentEvent(d,b,background,red,true);
   help="Left/Right changes month. Select an event to review its matches.";
  }break;
 case TournamentStep::Rules:
  row(0,tournament_rules.locked?"RULES / LOCKED":"RULES / FLEXIBLE","Choose how strictly the bracket uses the configured rules.");
  row(1,std::string("FINAL / ")+tournament_final_rules[TournamentFinalRule()],"Cycle the stipulation for the final.");
  row(2,tournament_locked?"LOCKED: THE TOURNAMENT HAS STARTED":tournament_annual?"ANNUAL / ON":"ANNUAL / OFF",
      tournament_locked?"Format, roster, calendar and annual status are locked.":"Keep the PPV on the calendar each year.");
  row(3,"CONTINUE","Set the name of this edition.");
  help=focus==3?"Continue to Name.":"Select the focused setting to change it.";break;
 case TournamentStep::Name:
  row(0,tournament_name,"Type to rename this edition.");
  help="Accept the name to review the bracket and calendar.";break;
 case TournamentStep::Confirm:
  DrawTournamentEditionCalendar(d,ctx,b,background,red,tournament_event_preview?&*tournament_event_preview:nullptr,width,true);
  help="Review the schedule. Select a match for details or use Save to confirm.";break;
 }
 DrawTournamentSummary(d,ctx,b,background,event_preview);
 d.Rect(background,320,269,582,16,.10f,1.f);
 TournamentText(d,tournament_notice.empty()?help:tournament_notice,35,265,.53f,568);
}

void DrawTournamentPage(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,uint32_t red){
 d.fullscreen=true;
 const bool chrome_menu=page==Page::TournamentHub || (page==Page::TournamentEdition && !tournament_delete);
 if(!chrome_menu)d.Rect(background,320,146,640,292,.025f,.995f);
 const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-tournament_opened).count()/.18f,0.f,1.f);
 const float eased=t*t*(3.f-2.f*t);
 d.opacity=eased;
 if(tournament_leave)d.opacity*=std::clamp(1.f-std::chrono::duration<float>(
     std::chrono::steady_clock::now()-tournament_leave_at).count()/.12f,0.f,1.f);
 if(!chrome_menu)d.Sprite(red,20,9,600.f/164.f,1.f);
 std::string path="TOURNAMENTS";
 if(page!=Page::TournamentHub)path+=" > KING OF THE RING";
 if(page==Page::TournamentCreate)path+=tournament_editing?" > EDIT EDITION":" > CREATE";
 if(page==Page::TournamentAnnual)path+=" > EVENT & CALENDAR";
 if(page==Page::TournamentKings)path+=" > KINGS";
 if(page==Page::TournamentBracket)path+=tournament_manage?" > MANAGE":" > BRACKET";
 if(!chrome_menu)TournamentText(d,path,31,11,.75f,573);
 const auto day=CurrentMatchDay(b);
 if(page==Page::TournamentCreate){d.content_y=(1.f-eased)*7.f*tournament_slide;DrawTournamentWizard(d,ctx,b,background,red);return;}
 if(page==Page::TournamentAnnual){DrawTournamentEditionCalendar(d,ctx,b,background,red,ViewedTournament(day),574,false);return;}
 const auto wrestler=[&](uint32_t id){
  auto name=UniverseTitlePersonName(ctx,b,id);
  return name.empty()?"SUPERSTAR "+std::to_string(id):name;
 };
 if(page==Page::TournamentKings){
  const auto& kings=tournament_hub.kings;
  const auto count=uint32_t(kings.history.size());
  const auto window=TournamentWindow(focus,count,5);
  const auto current=kings.CurrentKing(day);
  if(!count)TournamentText(d,"NO KINGS CROWNED",32,50,.70f,570);
  for(uint32_t i=0;i<window.visible;++i){
   const auto index=window.first+i;
   const auto& king=kings.history[count-index-1];
   const auto name=wrestler(king.id);
   const float y=46+41.f*i;
   TournamentCard(d,background,red,30,y,568,36,index==focus,current==&king);
   d.Art(UniverseTitlePortrait(king.id,name),67,y+18,48,34);
   if(king.brand<3)d.Art(UniversePresentationImage(UniverseShowLogo(kRosterShows[king.brand],0),false),566,y+18,46,19);
   TournamentText(d,name,104,y+4,.66f,426);
   TournamentText(d,"YEAR "+std::to_string(king.year)+"   /   "+RosterName(king.brand)+
      (current==&king?"   /   CURRENT KING   /   "+std::to_string(king.expires-day)+" DAYS LEFT":""),104,y+20,.53f,465);
  }
  DrawTournamentScroll(d,background,window,609,49,192);
  return;
 }
 if(page==Page::TournamentBracket){
  const auto& bracket=tournament_hub.tournaments[tournament_selected];
  if(tournament_manage){
   TournamentCard(d,background,red,30,63,580,31,true);
   TournamentText(d,tournament_cancel?"CONFIRM CANCELLATION":"CANCEL TOURNAMENT",42,68,.68f,545);
   if(tournament_cancel)TournamentText(d,"RESTORE THE PREVIOUS PPV CONFIGURATION?",31,112,.63f,578);
   if(!tournament_notice.empty())TournamentText(d,tournament_notice,31,152,.61f,578);
   return;
  }
  const auto rounds=uint32_t(std::countr_zero(bracket.rules.size));
  const auto pages=bracket.rules.size==16?2u:1u;
  const auto half=pages==2?focus%2:0u;
  const auto columns=std::min(3u,rounds-tournament_round);
  const float column=575.f/columns,gap=columns==1?0.f:18.f;
  TournamentText(d,bracket.name,31,36,.74f,395);
  if(pages==2)TournamentText(d,"HALF "+std::to_string(half+1)+" / 2",526,39,.53f,75);
  std::array<std::vector<const TournamentMatch*>,3> visible;
  for(uint32_t c=0;c<columns;++c){
   const auto round=tournament_round+c;
   for(const auto& match:bracket.matches)if(match.round==round)visible[c].push_back(&match);
   if(pages==2 && tournament_round==0 && visible[c].size()>1){
    auto& list=visible[c];
    const auto length=list.size()/2;
    list=std::vector<const TournamentMatch*>(list.begin()+half*length,list.begin()+(half+1)*length);
   }
  }
  std::array<std::vector<float>,3> centers;
  for(uint32_t c=0;c<columns;++c){
   const float x=30+column*c,w=column-gap;
   TournamentText(d,TournamentRoundName(bracket,tournament_round+c),x+3,57,.53f,w-4);
   for(size_t i=0;i<visible[c].size();++i){
    const auto& match=*visible[c][i];
    const float center=75+(i+.5f)*(184.f/visible[c].size());
    centers[c].push_back(center);
    if(c){
     for(uint32_t side=0;side<2;++side)if(match.sources[side]){
      const auto* from=&bracket.matches[*match.sources[side]];
      auto at=std::ranges::find(visible[c-1],from);
      if(at==visible[c-1].end())continue;
      const auto y=centers[c-1][at-visible[c-1].begin()],end=center+(side?7.f:-7.f);
      d.ColorRect(background,x-gap+gap*.25f,y,gap*.5f,1,.63f,.53f,.30f);
      d.ColorRect(background,x-gap*.5f,(y+end)*.5f,1,std::max(1.f,std::abs(y-end)),.63f,.53f,.30f);
      d.ColorRect(background,x-gap*.25f,end,gap*.5f,1,.63f,.53f,.30f);
     }
    }
    for(uint32_t side=0;side<2;++side){
     const auto y=center+(side?9.f:-9.f);
     const auto seed=match.entrants[side];
     const bool winner=seed && match.winner==seed;
     d.ColorRect(background,x+w*.5f,y,w,16,winner?.39f:.075f,winner?.24f:.085f,winner?.06f:.116f);
     d.ColorRect(background,x+w*.5f,y+7,w,1,winner?.93f:.25f,winner?.67f:.30f,winner?.21f:.39f);
     if(!seed){TournamentText(d,TournamentEntrantLabel(bracket,match,side),x+6,y-4,.42f,w-10);continue;}
     const auto& entry=bracket.seeds[*seed];
     const auto name=wrestler(entry.id);
     d.Art(UniverseTitlePortrait(entry.id,name),x+14,y,26,16);
     d.Art(UniversePresentationImage(UniverseShowLogo(kRosterShows[entry.brand],0),false),x+w-14,y,23,10);
     TournamentText(d,name,x+29,y-4,.45f,w-55);
    }
   }
  }
  if(bracket.matches.back().winner){
   const auto& king=bracket.seeds[*bracket.matches.back().winner];
   TournamentText(d,"KING OF THE RING  /  "+wrestler(king.id),32,272,.60f,566);
  }else if(pages==2)TournamentText(d,"UP / DOWN  CHANGE HALF",32,272,.48f,566);
  return;
 }
 if(page==Page::TournamentEdition){
  const auto* edition=ViewedTournament(day);
  const bool exists=TournamentHasEdition(tournament_hub.tournaments) && edition;
  if(tournament_delete){
   {std::lock_guard lock(editor_bridge_mutex);tournament_menu_artwork={};}
   TournamentText(d,tournament_delete==1?"DELETE EDITION?":"CONFIRM DELETE EDITION",31,49,.75f,577);
   TournamentText(d,"PLAYED RESULTS AND KINGS HISTORY ARE KEPT.",31,76,.55f,577);
   for(uint32_t i=0;i<2;++i){
    TournamentCard(d,background,red,30,101+39.f*i,580,32,focus==i);
    TournamentText(d,i?"DELETE EDITION":"CANCEL",42,107+39.f*i,.65f,550);
   }
   if(!tournament_notice.empty())TournamentText(d,tournament_notice,31,193,.58f,577);
   return;
  }
  const std::array<const char*,6> labels={"CURRENT EDITION",exists?"EDIT EDITION":"CREATE NEW EDITION",
                                        "DELETE EDITION","EVENT & CALENDAR","KINGS","BACK"};
  const auto current=tournament_hub.kings.CurrentKing(day);
  std::string current_info="NO EDITION SCHEDULED";
  if(edition){
   const auto node=std::ranges::find_if(edition->matches,[](const auto& match){return !TournamentMatchFinished(match);});
   const auto next=NextTournamentDate(*edition);
   current_info=edition->name;
   if(node!=edition->matches.end())current_info+=" / "+EditorTournamentMatchLabel(*edition,*node);
   if(next)current_info+=" / "+TournamentDateLabel(*edition,*next)+" / DAY "+std::to_string(next->day%28+1);
  }
  const std::array<std::string,6> details={current_info,exists?(TournamentConfigurationLocked(*edition,day)?"LOCKED UNTIL THE FINAL":"Edit the edition."):"Set up an 8 or 16 Superstar bracket.",
       exists?"Cancel the edition and stop its annual series.":"NO EDITION TO DELETE",
       "Browse the monthly PPV calendar and annual status.",current?"CURRENT KING / "+wrestler(current->id):"View the history of Kings.",
       "Return to tournament types."};
  UniverseTournamentMenuArtwork menu;
  menu.title=path;menu.edition=true;menu.focus=focus;
  menu.opacity=d.opacity;menu.notice=tournament_notice;
  if(current)menu.king=UniverseTitlePortrait(current->id,wrestler(current->id));
  for(uint32_t i=0;i<6;++i)menu.rows.push_back({labels[i],details[i],(!exists && (i==0 || i==2))});
  std::lock_guard lock(editor_bridge_mutex);
  tournament_menu_artwork=std::move(menu);
  return;
 }
 constexpr const char* types[]={"KING OF THE RING","VACANT CHAMPIONSHIP","#1 CONTENDER","CHAMPIONSHIP FINAL","PRESTIGE CUP"};
 UniverseTournamentMenuArtwork menu;
 menu.title=path;menu.focus=focus;menu.opacity=d.opacity;
 for(uint32_t i=0;i<5;++i)menu.rows.push_back({types[i],i?"COMING SOON":"Create editions, review the calendar and follow the Kings.",i!=0});
 std::lock_guard lock(editor_bridge_mutex);
 tournament_menu_artwork=std::move(menu);
}

void DrawSettingsCards(FormDraw& d,uint32_t background,uint32_t red,int selected=-1){
#if defined(SVR2011_WITHOUT_TOURNAMENTS)
  const char* titles[]={"EDIT CALENDAR","EDIT BRANDS","RESET UNIVERSE"};
  const char* line1[]={"Create, edit or delete shows and PPVs.","Manage brands and their Superstars.","Return Universe to its original settings."};
  const char* line2[]={"Set days, matches and participating brands.","Move Superstars and organize each roster.","Restart at Year 1. Two warnings required."};
  for(int i=0;i<3;++i){
    const float y=43.f+i*59.f;
    d.Rect(background,338,y+26,298,54,.30f,1.f);
    d.Rect(background,338,y+26,294,50,.015f,1.f);
    // Keep the selection bar within the text column, before the thumbnail.
    d.Rect(background,300,y+9,218,15,.10f,1.f);
    if(selected==i)d.PulseBar(red,191,y+1,218.f/164.f,.95f);
    d.Rect(background,411,y+26,2,48,.30f,1.f);
    d.Text(titles[i],196,y+2,.7f,204);
    d.Text(line1[i],196,y+23,.46f,207);
    d.Text(line2[i],196,y+36,.43f,207);
    d.Art(UniverseSettingsThumbnail(uint32_t(i)),450,y+27,72,48);
  }
  d.Text("Universe " SVR2011_UNIVERSE_VERSION " - BryanCisf",196,216,.35f,290);
#else
 const bool ready=UniverseTournamentsReady();
 const char* titles[]={"EDIT CALENDAR","EDIT BRANDS","TOURNAMENTS","RESET UNIVERSE"};
 const char* line1[]={"Create, edit or delete shows and PPVs.","Manage brands and their Superstars.",
                     "Create and follow tournament brackets.","Return Universe to its original settings."};
 const char* line2[]={"Set days, matches and participating brands.","Move Superstars and organize each roster.",
                     "King of the Ring and its yearly Kings.","Restart at Year 1. Two warnings required."};
 const uint32_t first=TournamentSettingsFirst(selected);
 for(uint32_t i=first;i<first+3;++i){
  const float y=43+59.f*(i-first);
  d.Rect(background,338,y+26,298,54,.30f,1.f);
  d.Rect(background,338,y+26,294,50,.015f,1.f);
  d.Rect(background,300,y+9,218,15,.10f,1.f);
  if(selected==int(i))d.PulseBar(red,191,y+1,218.f/164.f,.95f);
  d.Rect(background,411,y+26,2,48,.30f,1.f);
  const auto opacity=d.opacity;
  if(i==2 && !ready)d.opacity*=.5f;
  TournamentText(d,titles[i],196,y+2,.70f,204);
  TournamentText(d,line1[i],196,y+23,.46f,207);
  TournamentText(d,i==2 && !ready?"LOAD A UNIVERSE TO USE TOURNAMENTS":line2[i],196,y+36,.43f,207);
  d.Art(UniverseSettingsThumbnail(i>=2?2:i),450,y+27,72,48);
  d.opacity=opacity;
 }
 DrawTournamentScroll(d,background,{first,3,4},489,48,152);
 d.Text("Universe " SVR2011_UNIVERSE_VERSION " - BryanCisf",196,216,.35f,290);
#endif
}
// WWE 2K14-style EDIT BRAND: options on top; below, a framed panel with the
// large brand logo and roster details on the left and the member list on the
// right. Rows/focus indices are unchanged (RosterShowRows): only drawing moved.
void DrawEditBrand(FormDraw& d,PPCContext&,uint8_t*,uint32_t background,uint32_t red){
  d.fullscreen=true;
  const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-brand_opened).count()/.28f,0.f,1.f);
  const float ease=t*t*(3.f-2.f*t),shift=0.f;
  d.opacity=ease;
  const auto rows=RosterShowRows();const auto count=uint32_t(rows.size());
  const auto& brand=roster_plan.shows[roster_brand];
  const uint32_t first=brand.kind==RosterShowKind::Major?kFirstRosterMember:brand.kind==RosterShowKind::Minor?3u:2u;
  const auto options=std::min(first,count);
  d.Rect(background,320,150,640,300,0.f,.90f);
  d.Rect(background,320,24,600,2,.55f,1.f);
  CenterText(d,"EDIT BRAND",320,7,.85f,300);
  for(uint32_t i=0;i<options;++i){
    const float y=32+shift+17.f*i;const bool focused=focus==i;
    if(focused)d.PulseBar(red,200,y,240.f/164.f,1.f);
    const auto text=rows[i].value.empty()?rows[i].name:rows[i].name+":  "+rows[i].value;
    CenterText(d,text,320,y+1,.62f,236);
  }
  const float top=34+shift+17.f*options,bottom=(roster_notice.empty()?240.f:222.f)+shift; // reserve notice area above ticker
  const float mid=(top+bottom)*.5f,height=bottom-top;
  d.Rect(background,320,mid,604,height,.30f,1.f);
  d.Rect(background,320,mid,600,height-4,.02f,1.f);
  d.Rect(background,320,top+12,596,20,.10f,1.f);
  CenterText(d,event_brand_editor?UniverseEventDisplayName(show,0,appearance):RosterName(roster_brand),320,top+5,.72f,300);
  // Left column: logo, roster details, airing day.
  d.Rect(background,160,top+43,264,40,.12f,1.f);
  d.Rect(background,160,top+43,260,36,.0f,1.f);
  BrandLogo(d,roster_brand,160,top+43,150,34);
  const auto members=RosterRows(true);
  uint32_t women=0;for(auto i:members)women+=roster_people[i].woman?1u:0u;
  float y=top+65;
  d.Rect(background,160,y+6,264,16,.10f,1.f);CenterText(d,"ROSTER DETAILS",160,y,.6f,250);
  y+=13;
  const std::pair<const char*,std::string> details[]={{"SUPERSTARS",std::to_string(members.size()-women)},{"DIVAS",std::to_string(women)},{"TOTAL",std::to_string(members.size())},{"MINIMUM",brand.kind==RosterShowKind::Major?std::to_string(kRosterMinimum):std::string("-")},{"SHOW AIRING",days[brand.day]}};
  for(const auto& [label,value]:details){d.Text(label,58,y,.52f,110);d.Text(value,182,y,.52f,106);y+=9;}
  // A dedicated strip below the roster panel keeps notices clear of the ticker.
  const uint32_t page_rows=roster_notice.empty()?7u:6u;
  const uint32_t list_count=count-options;
  const uint32_t cursor=focus>=options?std::min(focus-options,list_count?list_count-1:0):0;
  const uint32_t start=std::min(cursor/page_rows*page_rows,list_count>page_rows?list_count-page_rows:0u);
  const float lx=470,lw=272;
  if(brand.kind==RosterShowKind::Minor)CenterText(d,"USES "+RosterSources(brand.sources),lx,top+30,.5f,lw);
  else if(brand.kind==RosterShowKind::Off)CenterText(d,"SHOW IS OFF",lx,top+30,.5f,lw);
  for(uint32_t k=start;k<std::min(list_count,start+page_rows);++k){
    const auto index=options+k;const float ry=top+24+(brand.kind==RosterShowKind::Major?0.f:16.f)+16.f*(k-start);
    d.Rect(background,lx,ry+7,lw,15,(k%2)?.06f:.11f,1.f);
    if(focus==index)d.PulseBar(red,lx-lw*.5f,ry,lw/164.f,1.f);
    CenterText(d,rows[index].name,lx,ry+1,.62f,lw-20);
  }
  if(list_count>page_rows)d.Text(std::to_string(cursor/page_rows+1)+" / "+std::to_string((list_count+page_rows-1)/page_rows),lx+lw*.5f-37,top+5,.45f,40);
  if(!roster_notice.empty()){
    // Keep the removal and reduction on separate readable baselines. Compress
    // multiple affected brands onto the final line to fit above the footer.
    auto notice=roster_notice;const auto second=notice.find('\n');
    if(second!=std::string::npos){const auto third=notice.find('\n',second+1);if(third!=std::string::npos)
      for(size_t i=third+1;i<notice.size();++i)if(notice[i]=='\n')notice.replace(i,1," / ");}
    d.Rect(background,320,236,600,28,.08f,1.f);
    d.Text(notice,24,224,.52f,588);
  }
}
uint32_t RosterOverall(uint8_t* b,uint32_t id){
  const auto index=RosterIndex(b,id);
  if(index>=512)return 0;
  const auto record=RosterEntry(0x82E407C0,260,index);
  uint32_t sum=0;for(unsigned i=0;i<7;++i)sum+=b[record+i];
  return (sum+3)/7;
}

void DrawDivisions(FormDraw& d,uint8_t* b,uint32_t background,uint32_t border){
  d.fullscreen=true;
  d.Rect(background,320,180,640,360,0.f,.96f);
  const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-brand_opened).count()/.24f,0.f,1.f);
  const float ease=t*t*(3.f-2.f*t);
  d.opacity=.35f+.65f*ease;d.content_y=(1.f-ease)*8.f;
  d.Rect(background,320,22,600,33,.64f,1.f);
  d.Rect(background,320,22,596,29,.08f,1.f);
  d.Text("EDIT DIVISIONS",35,12,.80f,250);
  CenterText(d,RosterName(roster_brand),360,15,.57f,186);
  BrandLogo(d,roster_brand,575,22,61,22);
  const auto& membership=division_draft.enabled?division_draft:division_preview;
  const auto rows=DivisionRows(page==Page::DivisionPicker);
  const auto panel=[&](float x,float y,float w,float h,float fill){
    d.Rect(background,x,y,w,h,.60f,1.f);
    d.Rect(background,x,y,w-3,h-3,fill,1.f);
  };
  const auto champion_art=[&](uint32_t role,float x,float y,float w,float h){
    const auto id=division_champions[role];
    if(id<512)d.Art(UniverseTitlePortrait(id,division_champion_names[role]),x,y,w,h);
  };

  if(page==Page::DivisionMenu){
    std::array<uint32_t,2> counts{};
    for(auto i:rows){
      const auto role=uint32_t(UniverseDivisionFor(membership,roster_people[i],division_champions));
      if(role<counts.size())++counts[role];
    }
    for(uint32_t role=0;role<2;++role){
      const float x=169.f+302.f*role;
      const bool focused=focus==role;
      panel(x,137,290,174,focused?.13f:.055f);
      d.Rect(background,x,69,286,31,focused?.24f:.12f,1.f);
      const auto& title=division_title_names[role];
      CenterText(d,title,x,60,.76f,278);
      if(division_titles[role]<14){
        d.Art(UniverseTitleRankingPicture(division_titles[role]),x-49,129,161,74);
        champion_art(role,x+92,129,96,83);
        d.Rect(background,x,174,262,1,.36f,1.f);
        CenterText(d,"CHAMPION",x,181,.49f,260);
        CenterText(d,division_champion_names[role],x,194,.68f,266);
        CenterText(d,std::to_string(counts[role])+" SUPERSTARS",x,212,.47f,250);
      }
      if(focused)d.FocusBox(border,x,137,290,174);
    }
    return;
  }

  const auto role=uint32_t(selected_division);
  const auto& title=division_title_names[role];
  CenterText(d,title,320,44,.72f,580);
  d.Text("SUPERSTAR",42,63,.47f,150);
  CenterText(d,"CHAMPIONSHIP",328,63,.47f,86);
  panel(497,147,233,146,.09f);
  d.Rect(background,497,77,229,5,.23f,1.f);
  BrandLogo(d,roster_brand,425,99,61,25);
  d.Art(UniverseTitleRankingPicture(division_titles[role]),444,138,119,63);
  champion_art(role,555,131,99,88);
  d.Rect(background,497,180,208,1,.39f,1.f);
  CenterText(d,"CHAMPION",497,185,.52f,210);
  CenterText(d,division_champion_names[role],497,199,.72f,215);
  const bool save_focused=focus>=rows.size();
  const auto last=rows.empty()?0u:uint32_t(rows.size())-1;
  const auto start=std::min(last,focus)/kDivisionPageSize*kDivisionPageSize;
  for(uint32_t row=start;row<std::min<size_t>(rows.size(),start+kDivisionPageSize);++row){
    const auto& person=roster_people[rows[row]];
    const auto division=UniverseDivisionFor(membership,person,division_champions);
    const bool assigned=division==selected_division;
    const bool focused=focus==row;
    const float cy=87.f+29.f*(row-start);
    panel(197,cy,347,26,focused?.16f:.068f);
    if(assigned)d.Rect(background,35,cy,4,19,.7f,1.f);
    if(const auto image=UniverseTitlePortrait(person.id,person.name))d.Art(image,67,cy,46,25);
    d.Text(person.name,95,cy-10,FitScale(person.name,.62f,203),203);
    const auto overall=RosterOverall(b,person.id);
    d.Text(overall?"OVERALL "+std::to_string(overall):"OVERALL -",95,cy+2,.42f,100);
    if(division!=RosterDivision::Unassigned && division_titles[uint32_t(division)]<14)
      d.Art(UniverseTitleRankingPicture(division_titles[uint32_t(division)]),328,cy,67,22);
    else CenterText(d,"-",328,cy-6,.52f,65);
    if(assigned || focused)d.FocusBox(border,197,cy,347,26);
  }
  if(rows.empty())CenterText(d,"NO ELIGIBLE SUPERSTARS",197,129,.60f,330);
  else d.Text("PAGE "+std::to_string(start/kDivisionPageSize+1)+" / "+
    std::to_string((rows.size()+kDivisionPageSize-1)/kDivisionPageSize),34,234,.48f,110);
  panel(245,239,207,19,save_focused?.20f:.075f);
  CenterText(d,"SAVE CHANGES",245,233,.61f,195);
  if(save_focused)d.FocusBox(border,245,239,207,19);
  if(!division_notice.empty())CenterText(d,division_notice,497,227,.53f,215);
}

// Full-screen ADD SUPERSTAR: select-screen style cards (brand backdrop,
// render, name, overall, brand logo, ADDED). Row 0 saves; START saves too.
void DrawPicker(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,uint32_t red,uint32_t border){
  std::map<uint32_t,std::vector<uint32_t>> held;
  for(uint32_t t=0;t<14;++t)for(auto id:UniverseTitleHolderIds(ctx,b,t))if(id<512)held[id].push_back(t);
  d.fullscreen=true;
  const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-brand_opened).count()/.28f,0.f,1.f);
  const float ease=t*t*(3.f-2.f*t),shift=(1.f-ease)*16.f;d.opacity=ease;
  const auto people=RosterRows(false);const uint32_t total=uint32_t(people.size());
  d.Rect(background,320,150,640,300,0.f,.90f);
  d.Rect(background,320,24,600,2,.55f,1.f);
  CenterText(d,"ADD SUPERSTAR  -  "+RosterName(roster_brand),320,7+shift,.82f,420);
  CenterText(d,"START: SAVE SELECTION      "+std::to_string(roster_pending.size())+" ADDED",320,30+shift,.5f,420);
  const float sy=46+shift;
  if(focus==0)d.PulseBar(red,140,sy,360.f/164.f,1.f);else d.Rect(background,320,sy+8,360,16,.12f,1.f);
  CenterText(d,"SAVE SELECTION",320,sy+1,.62f,340);
  constexpr uint32_t visible=4;
  uint32_t first=focus>1?focus-1:1;if(total>=visible && first>total-visible+1)first=total-visible+1;if(first<1)first=1;
  for(uint32_t i=first;i<=total && i<first+visible;++i){
    const auto& person=roster_people[people[i-1]];
    const float y=66+shift+42.f*(i-first),cy=y+19;const bool focused=focus==i;
    d.Rect(background,320,cy,524,40,focused?.8f:.25f,1.f);
    d.Rect(background,320,cy,520,36,.03f,1.f);
    const auto home=RosterHome(roster_plan,person);
    if(home<3){const float o=d.opacity;d.opacity=o*.25f;BrandLogo(d,home,330,cy,260,40);d.opacity=o;}
    if(const auto image=UniverseTitlePortrait(person.id,person.name))d.Art(image,92,cy,44,38);
    d.Text(person.name,126,y+3,FitScale(person.name,.66f,300),300);
    const auto overall=RosterOverall(b,person.id);
    d.Text(overall?"OVERALL "+std::to_string(overall):std::string("OVERALL -"),126,y+21,.5f,160);
    if(home<3)BrandLogo(d,home,540,cy,70,26);
    else d.Text(home==kRosterLegend?"LEGEND":"FREE AGENT",506,y+13,.48f,96);
    if(auto h=held.find(person.id);h!=held.end()){float bx=400;
      for(auto t:h->second){if(const auto belt=UniverseTitlePicture(t)?UniverseTitlePicture(t):UniverseTitleCloseup(t))d.Art(belt,bx,cy,62,30);bx+=58;}}
    if(roster_pending.contains(person.key)){d.Rect(background,430,cy+9,70,14,.6f,1.f);CenterText(d,"ADDED",430,cy+3,.5f,66);}
    if(focused)d.FocusBox(border,320,cy,524,40);
  }
  if(total>visible)d.Text(std::to_string(focus>0?focus:1)+" / "+std::to_string(total),560,236,.45f,60);
}
void DrawAssignPopup(FormDraw& d,uint32_t background,uint32_t red){
  d.fullscreen=true;
  const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-brand_opened).count()/.22f,0.f,1.f);
  const float ease=t*t*(3.f-2.f*t),shift=(1.f-ease)*12.f;d.opacity=ease;
  const auto& person=roster_people[roster_superstar];const auto brands=MajorRosters();
  const uint32_t rows=uint32_t(brands.size())+2;const float h=78+24.f*rows,top=150-h*.5f+shift;
  d.Rect(background,320,150,640,300,0.f,.85f);
  d.Rect(background,320,top+h*.5f,420,h,.30f,1.f);
  d.Rect(background,320,top+h*.5f,416,h-4,.03f,1.f);
  CenterText(d,"SELECT BRAND",320,top+8,.8f,380);
  CenterText(d,person.name+"  /  NOW: "+RosterName(RosterHome(roster_plan,person)),320,top+32,.52f,380);
  for(uint32_t i=0;i<rows;++i){
    const float y=top+58+24.f*i;
    if(focus==i)d.PulseBar(red,120,y,400.f/164.f,1.f);
    const std::string name=i<brands.size()?RosterName(brands[i]):i==brands.size()?"FREE AGENT":"BACK";
    CenterText(d,name,330,y+3,.65f,260);
    if(i<brands.size())BrandLogo(d,brands[i],168,y+10,64,20);
    else if(i==brands.size())FreeAgentLogo(d,168,y+10,48,20);
  }
  if(!roster_notice.empty())d.Text(roster_notice,120,top+h+4,.45f,400);
}
// Full-screen Edit Show uses the same drawing/input system as Edit Brand.
// Keep every control above the ticker, with separate artwork/title sections.
void DrawEditShow(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,uint32_t border,uint32_t red){
  d.fullscreen=true;
  const auto rows=Rows();
  d.Rect(background,320,150,640,300,0.f,.94f);
  d.Rect(background,320,24,600,2,.55f,1.f);
  CenterText(d,page==Page::Ppv?"EDIT PPV":InlineTitles()?"EDIT MAJOR SHOW":"EDIT MINOR SHOW",320,7,.85f,500);
  const auto line=[&](uint32_t i,float x,float y,float width){
    d.Rect(background,x,y+7,width,18,.25f,1.f);
    d.Rect(background,x,y+7,width-2,16,.08f,1.f);
    if(focus==i)d.PulseBar(red,x-width*.5f,y,width/164.f,1.f);
    const float left=x-width*.5f+10;
    if(rows[i].value.empty())CenterText(d,rows[i].name,x,y+1,.68f,width-20);
    else{
      const auto value=rows[i].value;
      const float split=width*.48f;
      d.Text(rows[i].name,left,y+1,FitScale(rows[i].name,.65f,split-12),split-12);
      d.Text(value,left+split,y+1,FitScale(value,.65f,width-split-20),width-split-20);
    }
  };
  const auto type=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.name=="SHOW TYPE";});
  if(type!=rows.end())line(uint32_t(type-rows.begin()),320,32,600);
  line(0,320,54,600);
  constexpr int logos[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
  constexpr int ppv_arenas[]={9,10,11,12,16,15,14,4,6,18,7,8};
  const int fallback=page==Page::Ppv?ppv_arenas[PpvNativeTemplate(ppv.template_month)]:show==1?1:show==2?0:show==6?17:50;
  auto logo=ExternalLogo(appearance);
  if(logo.arena<0)logo={appearance.logo>=0 && appearance.logo<17?logos[appearance.logo]:fallback,{},"",true};
  const UniverseArenaChoice arena{appearance.arena>=0?appearance.arena:fallback,appearance.arena_mod,"",false};
  for(uint32_t i=1;i<=2;++i){
    const float x=i==1?165.f:475.f;
    d.Rect(background,x,111,290,74,.25f,1.f);
    d.Rect(background,x,111,286,70,.025f,1.f);
    CenterText(d,rows[i].name,x,77,.62f,270);
    d.Art(i==1?UniversePresentationImage(logo,false):UniverseImage(arena),x,112,234,44);
    CenterText(d,rows[i].value,x,136,.48f,270);
    if(focus==i)d.FocusBox(border,x,111,290,74);
  }
  if(InlineTitles()){
    CenterText(d,"CHAMPIONSHIPS",320,151,.6f,580);
    for(uint32_t role=0;role<4;++role){
      const float x=87.5f+155.f*role;
      d.Rect(background,x,181,135,36,.18f,1.f);
      d.Rect(background,x,181,131,32,.025f,1.f);
      d.Art(UniverseTitleCloseup(title_draft[role]),x,179,122,28);
      CenterText(d,kUniverseTitleRoles[role],x,199,.56f,140);
      if(focus==3+role)d.FocusBox(border,x,181,135,36);
    }
    // Show the selected champion in the heading rather than squeezing another row below.
    if(focus>=3 && focus<=6){
      d.Rect(background,320,157,600,15,.025f,1.f);
      CenterText(d,"CHAMPION: "+DraftTitleHolders(ctx,b,title_draft[focus-3]),320,151,.58f,580);
    }
    line(9,110,216,180);line(7,320,216,220);line(8,540,216,160);
    CenterText(d,"EDIT BRAND: ADD OR MOVE SUPERSTARS",320,260,.48f,580);
    line(uint32_t(rows.size()-2),165,239,290);line(uint32_t(rows.size()-1),475,239,290);
  }else{
    uint32_t n=0;
    for(uint32_t i=3;i+2<rows.size();++i)if(rows[i].name!="SHOW TYPE")line(i,320,162+23.f*n++,600);
    line(uint32_t(rows.size()-2),165,239,290);line(uint32_t(rows.size()-1),475,239,290);
  }
}
void DrawFullscreenGallery(FormDraw& d,PPCContext& ctx,uint8_t* b,uint32_t background,uint32_t border,uint32_t red){
  d.fullscreen=true;d.Rect(background,320,150,640,300,0.f,.96f);
  d.Rect(background,320,24,600,2,.55f,1.f);
  if(page==Page::TitleChampion){
    CenterText(d,"ASSIGN CHAMPION",320,7,.85f,580);
    CenterText(d,UniverseTitleName(ctx,b,title_candidate),320,34,.72f,570);
    CenterText(d,UniverseTitleTag(title_candidate)?champion_slot?"CHOOSE SECOND TAG CHAMPION":"CHOOSE FIRST TAG CHAMPION":"CHOOSE A SUPERSTAR",320,54,.60f,570);
    std::vector<UniverseTitlePerson> eligible;for(const auto& p:champion_candidates)if(champion_slot==0 || p.id!=champion_ids[0])eligible.push_back(p);
    const auto start=champion_page*6,count=uint32_t(std::min<size_t>(6,eligible.size()-std::min<size_t>(start,eligible.size())));
    for(uint32_t row=0;row<=count;++row){const float y=76+22.f*row;
      d.Rect(background,320,y+7,560,19,.08f,1.f);if(champion_cursor==row)d.PulseBar(red,40,y,560.f/164.f,1.f);
      CenterText(d,row?eligible[start+row-1].name:"LEAVE VACANT",320,y+1,.68f,540);
    }
    CenterText(d,eligible.empty()?"No eligible Superstars. Add members in EDIT BRAND.":"PAGE "+std::to_string(champion_page+1)+" / "+std::to_string(std::max(1u,uint32_t((eligible.size()+5)/6))),320,239,.58f,580);
    return;
  }
  if(page==Page::TitleGallery){
    CenterText(d,"SELECT CHAMPIONSHIP",320,7,.85f,580);
    for(uint32_t role=0;role<4;++role){const float x=87.5f+155.f*role;
      d.Rect(background,x,53,135,42,.08f,1.f);
      CenterText(d,kUniverseTitleRoles[role],x,33,.58f,128);
      d.Art(UniverseTitleCloseup(title_draft[role]),x,59,124,24);
      if(title_category_focus && role==title_role)d.FocusBox(border,x,53,135,42);
    }
    const auto options=EventTitleOptions(title_role);if(options.empty())return;
    const auto selected=options[title_index];
    CenterText(d,selected==kRosterNoTitle?"UNASSIGNED":UniverseTitleName(ctx,b,selected),320,83,.72f,580);
    CenterText(d,"CHAMPION: "+(selected==kRosterNoTitle?std::string("NONE"):DraftTitleHolders(ctx,b,selected)),320,102,.58f,580);
    const auto start=title_page*6;
    for(uint32_t i=start;i<std::min<uint32_t>(uint32_t(options.size()),start+6);++i){
      const auto local=i-start;const float x=110.f+210.f*(local%3),y=143.f+59.f*(local/3);
      d.Rect(background,x,y,190,48,.20f,1.f);d.Rect(background,x,y,186,44,.025f,1.f);
      auto candidate=title_draft;candidate[title_role]=options[i];UniverseTitleBrands brands{UniverseTitlesFor(1),UniverseTitlesFor(2)};brands[show==2?1:0]=candidate;
      std::string reason;d.opacity=DraftBrandTitles() || UniverseTitleValidate(brands,reason)?1.f:.4f;
      d.Art(UniverseTitlePicture(options[i]),x,y-3,173,33);
      CenterText(d,options[i]==kRosterNoTitle?"UNASSIGNED":UniverseTitleName(ctx,b,options[i]),x,y+17,.49f,180);d.opacity=1.f;
      if(!title_category_focus && title_index==i)d.FocusBox(border,x,y,190,48);
    }
    CenterText(d,title_notice.empty()?"PAGE "+std::to_string(title_page+1)+" / "+std::to_string((options.size()+5)/6):title_notice,320,238,.55f,580);
    return;
  }
  const bool arena=page==Page::ArenaGallery;const auto count=GalleryCount(arena);
  const auto pages=arena?ArenaGalleryPages():LogoGalleryPages();
  CenterText(d,arena?"SELECT ARENA":"SELECT SHOW LOGO",320,7,.85f,580);
  CenterText(d,GalleryCategory(arena),320,32,.6f,580);
  constexpr int native_logos[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
  for(uint32_t i=0;i<count;++i){
    const float x=87.5f+155.f*(i%4),y=76.f+55.f*(i/4);
    d.Rect(background,x,y,140,49,.18f,1.f);d.Rect(background,x,y,136,45,.025f,1.f);
    const auto id=gallery_page*gallery_size+i;
    UniverseArenaChoice choice;
    choice=gallery_visible_arenas[i];
    if(choice.arena>=0 || !choice.mod.empty())d.Art(arena?UniverseImage(choice):UniversePresentationImage(choice,false),x,y,128,39);
    else CenterText(d,"DEFAULT",x,y-5,.6f,128);
    if(gallery_index==i)d.FocusBox(border,x,y,140,49);
  }
  if(count){const auto name=gallery_visible_arenas[gallery_index].name;CenterText(d,name,320,230,.70f,580);}
}
void DrawForm(PPCContext& ctx,uint8_t* b,uint32_t ui,uint32_t font){
  if(!canvas || !pool)return;
  if(FullscreenPage())fullscreen_drawn=true;
  FormDraw d(ctx,b,ui,font);
  const auto background=Element(b,ui,53,0),border=Element(b,ui,59,1),red=Element(b,ui,7,5);
  if(page==Page::ArenaGallery || page==Page::LogoGallery || page==Page::TitleGallery || page==Page::TitleChampion){DrawFullscreenGallery(d,ctx,b,background,border,red);return;}
  if(page==Page::RemoveShow){
    d.fullscreen=true;
    d.Rect(background,320,150,640,300,0.f,.96f);
    const bool is_ppv=show==5;
    const auto day=is_ppv?ppv.day:show==6?ppv.day%7:0;
    CenterText(d,is_ppv?"REMOVE PPV":"REMOVE SHOW",320,17,.85f,580);
    CenterText(d,"Remove "+UniverseEventDisplayName(show,day,GetUniverseAppearance(show,day))+"?",320,60,.75f,580);
    if(is_ppv){
      CenterText(d,"This date and its future annual editions will be removed.",320,98,.57f,580);
      CenterText(d,"Earlier events and their results are kept.",320,122,.57f,580);
    }else{
      CenterText(d,"A major show's roster assignments and championship setup are removed.",320,98,.57f,580);
      CenterText(d,"Its Superstars become Free Agents. Keep at least two major shows.",320,122,.57f,580);
      CenterText(d,"PPVs without a host move to the remaining major brands.",320,146,.57f,580);
    }
    for(uint32_t i=0;i<2;++i){
      const float y=193+27.f*i;d.Rect(background,320,y+7,570,19,.10f,1.f);
      if(focus==i)d.PulseBar(red,35,y,570.f/164.f,1.1f);
      CenterText(d,i?(is_ppv?"REMOVE PPV":"REMOVE SHOW"):"CANCEL",320,y+1,.72f,540);
    }
    return;
  }
  if(page==Page::ConvertConfirm){
    d.fullscreen=true;d.Rect(background,320,150,640,300,0.f,.94f);
    CenterText(d,"CONFIRM SHOW CONVERSION",320,26,.85f,580);
    CenterText(d,WeeklyMinor()?"Change this show to MINOR?":"Change this show to MAJOR?",320,76,.78f,570);
    CenterText(d,"The existing show is replaced on its selected weekday.",320,108,.62f,580);
    CenterText(d,"Other shows and past results are preserved.",320,132,.62f,580);
    CenterText(d,WeeklyMinor()?"Its members become Free Agents; source brands supply the card.":"Assign at least 8 members and a World Championship before saving.",320,157,.57f,580);
    for(uint32_t i=0;i<2;++i){const float y=196+28.f*i;d.Rect(background,320,y+8,560,22,.08f,1.f);if(focus==i)d.PulseBar(red,40,y,560.f/164.f,1.2f);CenterText(d,i?"CONFIRM AND SAVE":"RETURN TO EDIT SHOW",320,y+2,.72f,530);}
    return;
  }
  if(page==Page::Options){
    d.fullscreen=true;d.Rect(background,320,150,640,300,0.f,.94f);
    d.Rect(background,320,24,600,2,.55f,1.f);CenterText(d,"SELECT "+options_title,320,7,.85f,580);
    const auto start=focus/8*8;
    for(uint32_t i=start;i<options_values.size() && i<start+8;++i){
      const float y=40+25.f*(i-start);d.Rect(background,320,y+8,560,22,.08f,1.f);
      if(focus==i)d.PulseBar(red,40,y,560.f/164.f,1.2f);
      const auto bit=options_values[i].second;
      const auto label=options_checkboxes && bit?std::string(options_mask&bit?"[X]  ":"[ ]  ")+options_values[i].first:options_values[i].first;
      CenterText(d,label,320,y+2,.72f,530);
    }
    if(!options_notice.empty())CenterText(d,options_notice,320,236,.60f,580);
    else if(options_values.size()>8)CenterText(d,"PAGE "+std::to_string(start/8+1)+" / "+std::to_string((options_values.size()+7)/8),320,236,.55f,580);
    return;
  }
  if(page==Page::Name){
    d.fullscreen=true;
    const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-name_opened).count()/.22f,0.f,1.f);
    const float ease=t*t*(3.f-2.f*t),shift=(1.f-ease)*12.f;
    d.opacity=ease;
    d.Rect(background,320,150,640,300,0.f,.80f);
    d.Rect(background,320,164+shift,520,106,.055f,.98f);
    d.Rect(background,320,113+shift,520,2,.75f,1.f);
    d.Text("EVENT NAME",75,125+shift,.7f,300);
    d.Text(std::to_string(kUniverseEventNameLimit-name_draft.size())+" CHARACTERS LEFT",397,127+shift,.5f,170);
    d.Rect(background,320,174+shift,490,40,.24f,1.f);
    d.Rect(background,320,174+shift,488,38,.015f,1.f);
    d.Text(name_draft+"|",88,165+shift,.9f,460);
    return;
  }
  if(page==Page::Message){
    d.fullscreen=true;
    d.Rect(background,320,150,640,300,0.f,.83f);
    d.Rect(background,320,166,548,182,.025f,.99f);
    d.Rect(background,320,80,548,2,.8f,1.f);
    d.Text(message_title,62,92,.9f,510);
    const auto body=Wrapped(message);const auto lines=1+std::count(body.begin(),body.end(),'\n');
    d.Text(body,62,119,std::min(.72f,104.f/(16.f*float(lines))),505);
    d.Text("CONTINUE",62,239,.68f,500);
    return;
  }
  if(page==Page::RosterSave){
    d.fullscreen=true;
    d.Rect(background,320,150,640,300,0.f,.83f);
    d.Rect(background,320,150,548,198,.025f,.99f);
    d.Rect(background,320,52,548,2,.8f,1.f);
    d.Text("CONFIRM BRAND CHANGES",62,66,.9f,510);
    const std::string confirmation=roster_capacity_warning.empty()?(roster_apply?
      "Apply these roster transfers? Future cards may be regenerated. A backup is created before applying changes.":
      "Save this brand configuration? New third-major weekly cards use the saved members. Previously started cards are protected."):
      roster_capacity_warning+"\nThe configured target is kept. Started cards are protected. Continue?";
    d.Text(Wrapped(confirmation),62,92,.68f,500);
    for(uint32_t i=0;i<2;++i){
      const float y=205+24.f*i;
      d.Rect(background,320,y,518,20,focus==i?.5f:.08f,1.f);
      d.Text(i?"CANCEL":roster_apply?"APPLY TRANSFERS":"SAVE CHANGES",72,y-6,.7f,490);
    }
    return;
  }
#if !defined(SVR2011_WITHOUT_TOURNAMENTS)
  if(TournamentPage(page)){DrawTournamentPage(d,ctx,b,background,red);return;}
#endif
  if(IsEvent(page)){DrawEditShow(d,ctx,b,background,border,red);return;}
  if(page==Page::DivisionMenu || page==Page::DivisionPicker){DrawDivisions(d,b,background,border);return;}
  if(page==Page::RosterShow){DrawEditBrand(d,ctx,b,background,red);return;}
  if(page==Page::RosterAssign && roster_profile){DrawAssignPopup(d,background,red);return;}
  if(page==Page::RosterPicker){DrawPicker(d,ctx,b,background,red,border);return;}
  // The opened editor and preview use the same full-height panel.
  d.Sprite(background,338,147,1.f,298.f/274.f);d.Sprite(background,338,147,1.f,298.f/274.f);
  d.Sprite(border,338,147,1.f,298.f/256.f);
  if(page==Page::Rosters){
    const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-brand_opened).count()/.24f,0.f,1.f);
    const float ease=t*t*(3.f-2.f*t);
    d.opacity=.35f+.65f*ease;d.content_y=(1.f-ease)*5.f;
  }
  const char* title=page==Page::Home?"CUSTOMIZE UNIVERSE":page==Page::Weekly?(WeeklyMinor()?"EDIT MINOR SHOW":"EDIT MAJOR SHOW"):page==Page::Minor?"EDIT MINOR SHOW":page==Page::CreateEvent?"CREATE EVENT":page==Page::Ppv?"EDIT PPV":(page==Page::ResetWarning || page==Page::ResetConfirm)?"RESET UNIVERSE":page==Page::Message?message_title.c_str():page==Page::Name?"EVENT NAME":page==Page::ArenaGallery?"SELECT ARENA":page==Page::LogoGallery?"SELECT SHOW LOGO":page==Page::TitleGallery?"SELECT CHAMPIONSHIP":page==Page::TitleShared?"TITLE ALREADY IN USE":page==Page::TitleChampion?"ASSIGN CHAMPION":"SAVING CHANGES";
  d.Sprite(red,188,10,298.f/164.f,1.f);d.Text(page==Page::TitleRebook?"UPDATE CHAMPIONSHIPS":title,194,11,.8f);
  if(RosterPage(page)){
    const char* heading=page==Page::Rosters?"BRANDS":page==Page::RosterShow?"EDIT BRAND":page==Page::RosterPicker?"ADD SUPERSTAR":page==Page::RosterSave?"CONFIRM BRAND CHANGES":page==Page::RosterAssign?"SELECT BRAND":"RANKINGS";
    d.Sprite(red,188,10,298.f/164.f,1.f);d.Text(heading,194,11,.8f);
    const auto line=[&](uint32_t index,float y,const std::string& name,const std::string& value=""){
      d.Sprite(border,338,y+7,298.f/316.f,16.f/256.f);
      if(focus==index)d.PulseBar(red,189,y,298.f/164.f,1.f);
      d.Text(name,198,y+1,std::min(.59f,(value.empty()?278.f:130.f)/(9.f*std::max<size_t>(1,name.size()))),value.empty()?278:140);
      if(!value.empty())d.Text(value,336,y+1,std::min(.53f,142.f/(9.f*value.size())),144);
    };
    const auto mark=[&](uint32_t brand,float x,float y,float w,float h){
      const auto id=kRosterShows[brand];const auto look=GetUniverseAppearance(id,0);
      auto choice=ExternalLogo(look);
      if(choice.arena<0){constexpr int arena[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
        choice={look.logo>=0?arena[look.logo]:arena[brand],{},RosterName(brand),true};}
      d.Art(UniversePresentationImage(choice,false),x,y,w,h);
    };
    if(page==Page::RosterSave){
      d.Text(roster_apply?"Apply roster moves to this Universe?":"Save the new show layout as a draft?",198,48,.67f,278);
      d.Text(Wrapped(roster_apply?"Future RAW, SmackDown and PPV cards may be regenerated. Existing results are protected. A backup is created first.":"Third-brand and single-brand layouts require native booking validation. Saving this draft does not change the game calendar."),198,80,.58f,278);
      line(0,170,roster_apply?"APPLY TRANSFERS":"SAVE CHANGES");line(1,192,"CANCEL");
    }else if(page==Page::RosterAssign){
      const auto& person=roster_people[roster_superstar];const auto brands=MajorRosters();
      d.Text(person.name,198,44,.69f,278);
      d.Text("ROSTER: "+RosterName(RosterHome(roster_plan,person)),198,64,.56f,278);
      for(uint32_t i=0;i<brands.size();++i){
        line(i,89+25.f*i,RosterName(brands[i]));
        mark(brands[i],437,96+25.f*i,54,18);
      }
      line(uint32_t(brands.size()),89+25.f*brands.size(),"FREE AGENT");
      line(uint32_t(brands.size()+1),114+25.f*brands.size(),"BACK");
    }else if(page==Page::Rosters){
      // One card per brand: a large logo column, then name/type and details.
      for(uint32_t i=0;i<3;++i){
        const auto& show=roster_plan.shows[i];const float y=34+45.f*i;
        d.Rect(background,338,y+20,296,42,.22f,1.f);
        d.Rect(background,338,y+20,292,38,.02f,1.f);
        d.Rect(background,230,y+20,78,38,.07f,1.f);
        if(focus==i)d.PulseBar(red,271,y+3,214.f/164.f,1.f);
        BrandLogo(d,i,230,y+20,72,34);
        const auto name=RosterName(i);
        d.Text(name,276,y+4,FitScale(name,.6f,104),106);
        d.Text(RosterKindName(show.kind),386,y+5,.47f,98);
        d.Text(std::string(days[show.day])+"   "+(show.kind==RosterShowKind::Minor?RosterSources(show.sources):std::to_string(std::count_if(roster_people.begin(),roster_people.end(),[&](const auto& p){return RosterHome(roster_plan,p)==i;}))+" MEMBERS"),276,y+23,.47f,206);
      }
      line(3,176,"BACK");
    }else if(page==Page::RosterShow || page==Page::RosterPicker){
      const bool picker=page==Page::RosterPicker;
      const auto people=RosterRows(!picker);
      const auto rows=picker?std::vector<Row>{}:RosterShowRows();
      const auto count=uint32_t(picker?people.size()+1:rows.size());
      const auto start=std::min(focus/kRosterPageSize*kRosterPageSize,count>kRosterPageSize?count-kRosterPageSize:0u);
      d.Text(RosterName(roster_brand),198,35,.7f,198);mark(roster_brand,444,42,60,26);
      if(picker){
        // Select-screen style cards: brand backdrop, render, name, overall,
        // brand logo and ADDED marker. Row 0 saves; START saves from any row.
        const float t=std::clamp(std::chrono::duration<float>(std::chrono::steady_clock::now()-brand_opened).count()/.25f,0.f,1.f);
        d.opacity=t*t*(3.f-2.f*t);
        d.Text("START: SAVE SELECTION   "+std::to_string(roster_pending.size())+" ADDED",198,53,.47f,280);
        line(0,66,"SAVE SELECTION",std::to_string(roster_pending.size())+" ADDED");
        const uint32_t total=uint32_t(people.size());constexpr uint32_t visible=4;
        uint32_t first=focus>1?focus-1:1;if(total>=visible && first>total-visible+1)first=total-visible+1;if(first<1)first=1;
        for(uint32_t i=first;i<=total && i<first+visible;++i){
          const auto& person=roster_people[people[i-1]];
          const float y=86+50.f*(i-first),cy=y+23;const bool focused=focus==i;
          d.Rect(background,338,cy,296,48,focused?.75f:.25f,1.f);
          d.Rect(background,338,cy,292,44,.03f,1.f);
          const auto home=RosterHome(roster_plan,person);
          if(home<3){const float o=d.opacity;d.opacity=o*.28f;BrandLogo(d,home,318,cy,170,44);d.opacity=o;}
          d.Art(UniverseTitlePortrait(person.id),220,cy,46,46);
          d.Text(person.name,252,y+5,FitScale(person.name,.62f,170),172);
          uint32_t overall=0;const auto index=RosterIndex(b,person.id);
          if(index<512){const auto record=RosterEntry(0x82E407C0,260,index);uint32_t sum=0;for(unsigned k=0;k<7;++k)sum+=b[record+k];overall=(sum+3)/7;}
          d.Text(overall?"OVERALL "+std::to_string(overall):std::string("OVERALL -"),252,y+26,.5f,120);
          if(home<3)BrandLogo(d,home,452,cy-9,58,22);
          else d.Text(home==kRosterLegend?"LEGEND":"FREE AGENT",412,y+5,.42f,72);
          if(roster_pending.contains(person.key))d.Text("ADDED",420,y+27,.5f,60);
          if(focused)d.FocusBox(border,338,cy,296,48);
        }
        if(total>visible)d.Text(std::to_string(focus>0?focus:1)+" / "+std::to_string(total),430,290,.42f,56);
        d.opacity=1.f;
      }
      if(false){
        d.Text("SUPERSTAR",198,53,.47f,140);
        d.Text("BRAND",352,53,.43f,77);
        d.Text("ADDED",439,53,.43f,43);
      }
      else if(roster_plan.shows[roster_brand].kind==RosterShowKind::Major)
        d.Text(std::to_string(people.size())+" MEMBERS / MINIMUM 7",198,53,.49f,275);
      for(uint32_t i=start;!picker && i<std::min(count,start+kRosterPageSize);++i){
        const float y=67+15.f*(i-start);
        if(picker){
          if(i==0){line(i,y,"SAVE SELECTION",std::to_string(roster_pending.size())+" ADDED");continue;}
          const auto& person=roster_people[people[i-1]];
          line(i,y,person.name);
          d.Text(RosterName(RosterHome(roster_plan,person)),352,y+1,.43f,77);
          if(roster_pending.contains(person.key))d.Text("ADDED",439,y+1,.43f,43);
        }else line(i,y,rows[i].name,rows[i].value);
      }
    }else if(!roster_rank_detail){
      DrawBrandRankings(d,ctx,b,ui,roster_plan,roster_brand,true,roster_role);
    }else{
      const auto& show=roster_plan.shows[roster_brand];
      const auto title=show.titles[roster_role];
      const auto name=title==kRosterNoTitle?"UNASSIGNED":UniverseTitleName(ctx,b,title);
      d.Text(RosterName(roster_brand)+" / "+kUniverseTitleRoles[roster_role],198,38,.67f,205);
      mark(roster_brand,409,30,65,28);
      d.Text(name,198,61,.61f,208);
      if(title<14){
        const auto holders=UniverseTitleHolderIds(ctx,b,title);
        std::string champion;
        for(auto id:holders)if(id<512){if(!champion.empty())champion+=" & ";champion+=UniverseTitlePersonName(ctx,b,id);}
        d.Text("CHAMPION: "+(champion.empty()?"VACANT":champion),198,82,.53f,208);
        d.Art(UniverseTitleRankingPicture(title),414,59,58,38);
      }
      if(roster_contenders.empty())d.Text("No native contenders for this roster and title.",198,111,.54f,273);
      for(uint32_t i=0;i<std::min<size_t>(roster_contenders.size(),8);++i)
        d.Text(std::to_string(i+1)+". "+UniverseTitlePersonName(ctx,b,roster_contenders[i]),198,112+13.f*i,.55f,278);
      d.Text("UP / DOWN: DIVISIONS",198,229,.49f,260);
    }
    if(!roster_notice.empty() && page!=Page::RosterSave && page!=Page::RosterRank)
      d.Text(roster_notice,198,246,.45f,278);
    return;
  }
  if(FeudPage(page)){
    const auto heading=page==Page::RivalryList?"RIVALRIES":page==Page::RivalryEdit?"EDIT RIVALRY":page==Page::RivalryPeople?"SELECT SUPERSTAR":page==Page::RivalryEvents?"FINAL PAY-PER-VIEW":page==Page::RivalryTitles?"RIVALRY CHAMPIONSHIP":"DELETE RIVALRY?";
    d.Sprite(red,188,10,298.f/164.f,1.f);d.Text(heading,194,11,.8f);
    const auto row=[&](uint32_t index,float y,const std::string& name,const std::string& value=""){
      d.Sprite(border,338,y+8,298.f/316.f,16.f/256.f);if(focus==index)d.PulseBar(red,189,y,298.f/164.f,1.f);
      d.Text(name,198,y+1,std::min(.6f,270.f/(9.f*std::max<size_t>(1,name.size()))),278);
      if(!value.empty())d.Text(value,345,y+1,std::min(.52f,136.f/(9.f*value.size())),138);
    };
    if(page==Page::RivalryRemove){d.Text("Only the rivalry record will be removed.",198,70,.6f,278);d.Text("Existing cards and results will stay unchanged.",198,95,.55f,278);row(0,164,"DELETE RIVALRY");row(1,188,"CANCEL");return;}
    if(page==Page::RivalryList){
      const auto stories=UniverseStoryState();const auto count=uint32_t(stories.rivalries.size()+3),start=focus/8*8;
      for(uint32_t i=start;i<std::min(count,start+8);++i){std::string name;
        if(i==0)name="CREATE RIVALRY";else if(i==1)name=std::string("AUTO TITLE RIVALRIES: ")+(stories.auto_titles?"ON":"OFF");else if(i==count-1)name="BACK";
        else {const auto& f=stories.rivalries[i-2];name=std::string(f.brand?"SD: ":"RAW: ")+FeudPerson(ctx,b,f.people[0])+" / "+FeudPerson(ctx,b,f.people[1]);}
        row(i,42+(i-start)*22.f,name);
      }
      if(focus>=2&&focus<count-1){const auto& f=stories.rivalries[focus-2];d.Text(StoryPhaseName(f.phase),198,225,.56f,278);}
    }else if(page==Page::RivalryEdit){
      const std::vector<std::pair<std::string,std::string>> rows={
       {"SHOW",feud_draft.brand?"SMACKDOWN":"RAW"},{"SUPERSTAR 1",FeudPerson(ctx,b,feud_draft.people[0])},{"SUPERSTAR 2",FeudPerson(ctx,b,feud_draft.people[1])},
       {"CHAMPIONSHIP",feud_draft.title<0?"NONE":UniverseTitleName(ctx,b,feud_draft.title)},{"FINAL PPV",FeudEventName(feud_draft.target)},
       {"STAGE",StoryPhaseName(feud_draft.phase)},{"SAVE RIVALRY",""},{"CANCEL",""}};
      for(uint32_t i=0;i<rows.size();++i)row(i,39+i*21.f,rows[i].first,rows[i].second);
      if(feud_draft.id)row(8,207,"DELETE RIVALRY");
      d.Text("Final played: choose COMPLETED or a new PPV.",198,231,.49f,278);
    }else{
      const auto count=uint32_t(page==Page::RivalryPeople?feud_roster.size():page==Page::RivalryEvents?feud_events.size()+1:feud_titles.size()),start=focus/6*6;
      for(uint32_t i=start;i<std::min(count,start+6);++i){std::string name;
        if(page==Page::RivalryPeople)name=feud_roster[i].name;
        else if(page==Page::RivalryEvents)name=i?FeudEventName(feud_events[i-1].day):"AUTO NEXT COMPATIBLE PPV";
        else name=feud_titles[i]<0?"NO CHAMPIONSHIP":UniverseTitleName(ctx,b,feud_titles[i]);
        row(i,43+(i-start)*25.f,name);
      }
      if(!count)d.Text("No eligible choices are available.",198,70,.6f,278);
      d.Text("PAGE "+std::to_string(focus/6+1)+" / "+std::to_string(std::max(1u,(count+5)/6)),198,211,.54f,278);
    }
    const auto note=feud_notice.empty()?(page==Page::RivalryEdit?feud_draft.note:UniverseStoryStatus()):feud_notice;
    if(!note.empty())d.Text(Wrapped(note),198,247,.45f,278);return;
  }
  if(page==Page::TitleRebook){
    d.Text("UPDATE FUTURE MATCH CARDS?",198,38,.7f,280);
    d.Text(std::to_string(title_rebook_count)+" prepared future card(s) will be rebuilt.",198,68,.55f,280);
    d.Text("Any manual edits on those cards will be replaced.",198,91,.53f,280);
    d.Text("Current and past events will stay unchanged.",198,114,.53f,280);
    for(unsigned row=0;row<2;++row){const auto y=166.f+row*20;
      d.Sprite(border,338,y+8,298.f/316.f,16.f/256.f);if(focus==row)d.PulseBar(red,189,y,298.f/164.f,1.f);
      d.Text(row==0?"SAVE AND REBUILD":"BACK TO EDITOR",198,y+1,.65f,280);
    }return;
  }
  if(page==Page::TitleShared){
    d.Text("THIS TITLE IS ASSIGNED TO THE OTHER SHOW.",198,65,.6f,280);
    d.Text("Sharing it also shares its champions and contenders.",198,88,.53f,280);
    d.Text("Eligible wrestlers from the other show may appear.",198,108,.53f,280);
    for(unsigned row=0;row<2;++row){const auto y=166.f+row*20;
      d.Sprite(border,338,y+8,298.f/316.f,16.f/256.f);if(focus==row)d.PulseBar(red,189,y,298.f/164.f,1.f);
      d.Text(row==0?"CONTINUE":"BACK TO TITLES",198,y+1,.65f,280);
    }return;
  }
  if(page==Page::TitleChampion){
    const auto label=[&](const std::string& text,float y,float scale=.6f){d.Text(text,198,y,std::min(scale,280.f/(9.f*std::max<size_t>(1,text.size()))),280);};
    label(UniverseTitleName(ctx,b,title_candidate),36,.67f);
    label(UniverseTitleTag(title_candidate)?champion_slot==0?"CHOOSE FIRST TAG CHAMPION":"CHOOSE SECOND TAG CHAMPION":"CHOOSE A SUPERSTAR",55);
    if(champion_slot==1)label("FIRST: "+UniverseTitlePersonName(ctx,b,champion_ids[0]),73,.5f);
    std::vector<UniverseTitlePerson> eligible;for(auto& p:champion_candidates)if(champion_slot==0||p.id!=champion_ids[0])eligible.push_back(p);
    const auto start=champion_page*6,count=uint32_t(std::min<size_t>(6,eligible.size()-std::min<size_t>(start,eligible.size())));
    for(unsigned row=0;row<=count;++row){const auto y=89.f+row*18;
      d.Sprite(border,338,y+8,298.f/316.f,16.f/256.f);if(champion_cursor==row)d.PulseBar(red,189,y,298.f/164.f,1.f);
      label(row==0?"LEAVE VACANT":eligible[start+row-1].name,y+1,.6f);
    }
    label("PAGE "+std::to_string(champion_page+1)+" / "+std::to_string(std::max(1u,uint32_t((eligible.size()+5)/6))),224,.5f);
    if(eligible.empty())label("No eligible Superstars are available.",244,.52f);
    return;
  }
  if(page==Page::TitleGallery){
    const auto options=EventTitleOptions(title_role);
    const auto selected=options[title_index];
    const auto name=selected==kRosterNoTitle?std::string("UNASSIGNED"):UniverseTitleName(ctx,b,selected),holders=selected==kRosterNoTitle?std::string("NONE"):DraftTitleHolders(ctx,b,selected);
    const auto label=[&](const std::string& text,float x,float y,float width,float scale=.6f){
      d.Text(text,x,y,std::min(scale,width/(9.f*std::max<size_t>(1,text.size()))),width);
    };
    for(unsigned role=0;role<4;++role){const float x=225.f+role*75.f;
      d.Sprite(border,x,54,71.f/316.f,48.f/256.f);if(role==title_role && title_category_focus)d.FocusBox(border,x,54,71,48);
      label(kUniverseTitleRoles[role],x-31,32,64,.48f);d.Art(UniverseTitleCloseup(title_draft[role]),x,58,63,32);
    }
    label(name,198,87,204,.63f);label("CHAMPION: "+holders,198,107,204,.51f);
    auto champion_ids=selected==kRosterNoTitle?std::array<uint32_t,2>{512,512}:UniverseTitleHolderIds(ctx,b,selected);
    if(auto draft=holder_drafts.find(selected);draft!=holder_drafts.end())champion_ids=draft->second;
    const bool pair=UniverseTitleTag(selected) && champion_ids[1]<512;
    if(pair){d.Art(UniverseTitlePortrait(champion_ids[0]),452,102,32,47);d.Art(UniverseTitlePortrait(champion_ids[1]),477,102,32,47);}
    else d.Art(UniverseTitlePortrait(champion_ids[0]),464,102,47,47);
    const auto belt=[&](uint32_t title,float x,float y,float scale){
      d.Art(UniverseTitlePicture(title),x,y,69.f*scale,27.f*scale);
    };
    {
      label(std::string(kUniverseTitleRoles[title_role])+"  /  "+std::to_string(title_page+1)+" OF "+std::to_string((options.size()+5)/6),198,123,285,.5f);
      const auto start=title_page*6;
      for(uint32_t i=start;i<std::min<uint32_t>(uint32_t(options.size()),start+6);++i){
        const auto local=i-start;const float x=239.f+(local%3)*99.f,y=157.f+(local/3)*54.f;
        d.Sprite(border,x,y,94.f/316.f,52.f/256.f);
        if(i==title_index && !title_category_focus)d.FocusBox(border,x,y,94,52);
        auto candidate=title_draft;candidate[title_role]=options[i];
        UniverseTitleBrands brands{UniverseTitlesFor(1),UniverseTitlesFor(2)};brands[show==2?1:0]=candidate;
        std::string reason;const bool available=DraftBrandTitles() || UniverseTitleValidate(brands,reason);
        d.opacity=available?1.f:.4f;
        belt(options[i],x,y-5,1.33f);
        label(options[i]==kRosterNoTitle?"UNASSIGNED":UniverseTitleName(ctx,b,options[i]),x-42,y+15,86,.43f);d.opacity=1.f;
      }
    }
    if(!title_notice.empty())label(title_notice,198,246,285,.49f);
    return;
  }
  if(page==Page::Message){
    d.Text(message_title=="CHANGES SAVED"?"YOUR UNIVERSE HAS BEEN UPDATED":"UNIVERSE CALENDAR",194,61,.65f,282);
    d.Sprite(border,338,127,298.f/316.f,102.f/256.f);
    d.Text(Wrapped(message),199,88,.65f,278);
  }else if(page==Page::WaitWeekly || page==Page::WaitPpv){
    d.Text("Saving your Universe settings...",194,92,.65f,282);
    d.Text("Please wait.",194,120,.65f,282);
  }else if(page==Page::ResetWarning || page==Page::ResetConfirm){
    d.Text(page==Page::ResetWarning?"RESET UNIVERSE - WARNING 1 OF 2":"FINAL WARNING - 2 OF 2",194,57,.72f,282);
    d.Text("Return Universe to Year 1 and reset its progress.",194,90,.55f,282);
    d.Text("Shows, rosters, rankings and teams will reset.",194,112,.50f,282);
    d.Text("Created Superstars, mods and other game data stay.",194,134,.50f,282);
    d.Text("A backup is created before any change.",194,155,.53f,282);
    if(page==Page::ResetConfirm)d.Text("Choose RESET UNIVERSE NOW only to confirm.",194,176,.53f,282);
  }else if(page==Page::Home){
    DrawSettingsCards(d,background,red,int(focus));
    d.Rect(background,338,234,298,16,.25f,1.f);
    if(focus==4)d.PulseBar(red,189,226,298.f/164.f,1.f);
    CenterText(d,"BACK",338,227,.62f,280);
    return;
  }else if(page==Page::ArenaGallery || page==Page::LogoGallery){
    const bool arena=page==Page::ArenaGallery;
    const auto count=GalleryCount(arena);
    const bool mods=arena?(count && !gallery_visible_arenas.front().mod.empty()):gallery_page>=LogoGamePages();
    const auto pages=arena?ArenaGalleryPages():LogoGalleryPages();
    const std::string category=mods?(!arena && count && gallery_visible_arenas.front().mod.starts_with("paint-")?"PAINT TOOL LOGOS":"INSTALLED MODS"):arena?"GAME ARENAS":"GAME LOGOS";
    d.Sprite(border,338,42,294.f/316.f,20.f/256.f);
    d.Text(category+"   "+std::to_string(gallery_page+1)+" / "+std::to_string(pages),240,37,.59f,193);
    for(uint32_t i=0;i<count;++i){
      const float x=225.f+(i%gallery_columns)*75.f,y=78.f+(i/gallery_columns)*52.f;
      d.Sprite(border,x,y,71.f/316.f,47.f/256.f);
      if(i==gallery_index)d.FocusBox(border,x,y,71,47);
      const auto id=gallery_page*gallery_size+i;
      if(arena){if(gallery_visible_arenas[i].arena<0)d.Text("DEFAULT",x-25,y-4,.53f,55);}
      else if(!mods){
        if(id==0)d.Text("DEFAULT",x-25,y-4,.53f,55);
        else if(id<=3){constexpr uint32_t index[]={1,9,5};d.Sprite(Element(b,ui,54,index[id-1]),x,y,1.03f,1.03f);}
        else if(id<16){
          if(const auto image=UniverseCalendarLogo(id-4))d.Art(image,x,y,68,43);
          else if(const auto texture=GalleryLogo(ctx,b,id-4))
            d.Sprite(Element(b,ui,57,13),x,y,1.03f,1.03f,texture);
        }
      }
    }
    if(count){
      d.Sprite(border,338,220,298.f/316.f,30.f/256.f);
      d.Text(arena || mods?gallery_visible_arenas[gallery_index].name:LogoName(int(gallery_page*gallery_size+gallery_index)-1),198,214,.66f,286);
    }
    return;
  }else if(IsEvent(page)){
    const auto rows=Rows();
    const auto line=[&](uint32_t i,float y){
      d.Sprite(border,338,y+8,298.f/316.f,15.f/256.f);
      if(i==focus)d.PulseBar(red,189,y,298.f/164.f,.85f);
      d.Text(rows[i].name,196,y+1,.62f,155);
      if(!rows[i].value.empty()){
        const auto value=rows[i].value;
        d.Text(value,365,y+1,std::min(.58f,114.f/(9.f*float(value.size()))),119);
      }
    };
    if(page==Page::Minor || page==Page::Weekly){
      const auto type=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.name=="SHOW TYPE";});
      if(type!=rows.end())line(uint32_t(type-rows.begin()),30);
    }
    if(page==Page::Minor){
      line(0,46);
      UniverseArenaChoice arena{appearance.arena>=0?appearance.arena:17,appearance.arena_mod,"",false};
      // The current draft can differ from saved appearance until SAVE CHANGES.
      auto draft=ExternalLogo(appearance);
      if(draft.arena<0){constexpr int arenas[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};draft={appearance.logo>=0?arenas[appearance.logo]:17,{},"",true};}
      for(uint32_t i=1;i<=2;++i){const float x=i==1?262.f:413.f;
       d.Sprite(border,x,108,144.f/316.f,112.f/256.f);if(i==focus)d.FocusBox(border,x,108,144,112);
       d.Text(rows[i].name,x-63,66,.60f,133);
       d.Art(i==1?UniversePresentationImage(draft,false):UniverseImage(arena),x,105,120,52);
       d.Text(rows[i].value,x-63,146,.43f,133);
      }
      for(uint32_t i=3;i<rows.size();++i)if(rows[i].name!="SHOW TYPE")line(i,174+(i-3)*13.f);
      return;
    }
    if(InlineTitles()){
      const auto label=[&](const std::string& text,float x,float y,float width,float scale=.55f){
        d.Text(text,x,y,std::min(scale,width/(9.f*std::max<size_t>(1,text.size()))),width);
      };
      line(0,46);
      constexpr int logos[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
      UniverseArenaChoice logo=ExternalLogo(appearance);
      if(logo.arena<0)logo={appearance.logo>=0 && appearance.logo<17?logos[appearance.logo]:show==1?1:show==2?0:50,{},"",true};
      UniverseArenaChoice arena{appearance.arena>=0?appearance.arena:show==1?1:show==2?0:50,appearance.arena_mod,"",false};
      for(uint32_t i=1;i<=2;++i){
        const float x=i==1?262.f:413.f;
        d.Sprite(border,x,94,144.f/316.f,64.f/256.f);
        if(i==focus)d.FocusBox(border,x,94,144,64);
        label(rows[i].name,x-63,63,135,.58f);
        d.Art(i==1?UniversePresentationImage(logo,false):UniverseImage(arena),x,96,126,38);
        label(rows[i].value,x-63,119,133,.43f);
      }
      label("CHAMPIONSHIPS",198,132,285,.54f);
      for(uint32_t role=0;role<4;++role){
        const float x=225.f+role*75.f;
        d.Sprite(border,x,159,71.f/316.f,42.f/256.f);
        d.Art(UniverseTitleCloseup(title_draft[role]),x,154,63,26);
        if(focus==role+3)d.FocusBox(border,x,159,71,42);
        label(kUniverseTitleRoles[role],x-31,174,64,.49f);
      }
      if(focus>=3 && focus<=6)label("CHAMPION: "+DraftTitleHolders(ctx,b,title_draft[focus-3]),198,187,285,.45f);
      line(9,198);line(7,211);line(8,224);line(11,239);line(12,252);
      return;
    }
    line(0,page==Page::Weekly?46.f:35.f);
    for(uint32_t i=1;i<=2;++i){
      const float x=i==1?262.f:413.f;
      d.Sprite(border,x,105,144.f/316.f,94.f/256.f);
      if(i==focus)d.FocusBox(border,x,105,144,94);
      d.Text(rows[i].name,x-63,59,.62f,135);
      d.Text(rows[i].value,x-63,134,.46f,133);
    }
    // Render ECW, Superstars and installed logos using the selected artwork.
    const auto selected_logo=ExternalLogo(appearance);
    if(selected_logo.arena>=0)d.Art(UniversePresentationImage(selected_logo,false),262,105,126,54);
    else if((appearance.logo>=3 && appearance.logo<15) || (page==Page::Ppv && appearance.logo<0)){
      const auto month=appearance.logo>=3?uint32_t(appearance.logo-3):PpvNativeTemplate(ppv.template_month);
      ResolvePreview(ctx,b,month);if(preview_month==month)d.Sprite(Element(b,ui,57,13),262,105,1.36f,1.36f,preview);
    }else{
      const auto logo=appearance.logo>=0 && appearance.logo<3?appearance.logo:show==1?0:show==2?1:2;
      constexpr uint32_t index[]={1,9,5};d.Sprite(Element(b,ui,54,index[logo]),262,105,1.36f,1.36f);
    }
    for(uint32_t i=3;i<rows.size();++i)if(rows[i].name!="SHOW TYPE")line(i,153+(i-3)*15.f);
    if(page==Page::Ppv && PpvNativeRoadDate(ppv.day))d.Text("Native booking, Royal Rumble winner and WrestleMania challenge preserved.",194,214,.46f,290);
    else if(page==Page::Ppv && PpvProtectedDate(ppv.day))d.Text("Edit logo, arena, matches and participating shows.",194,190,.5f,290);
    if(page==Page::Weekly)d.Text("Weekly schedule changes start next week.",194,238,.48f,290);
    return;
  }

  const auto rows=Rows();const float start=(page==Page::ResetWarning || page==Page::ResetConfirm)?207.f:page==Page::Home?166.f:page==Page::Message?190.f:161.f;
  for(uint32_t i=0;i<rows.size();++i){
    const float y=start+i*14;
    d.Sprite(border,338,y+8,298.f/316.f,16.f/256.f);
    if(i==focus)d.PulseBar(red,189,y,298.f/164.f,1.1f);
    d.Text(rows[i].name,196,y+1,rows[i].name.size()>17?.55f:.65f,190);
    if(!rows[i].value.empty()){
      const auto value=rows[i].value;
      d.Text(value,373,y+1,std::min(.65f,112.f/(9.f*float(value.size()))),114);
    }
  }

}
}
void InstallUniverseNativeEditor(rex::memory::Memory* m){
  king_caption_guest=m->SystemHeapAlloc(64);
  pool=m->SystemHeapAlloc(kFormDrawSlots*256);canvas=m->SystemHeapAlloc(kFormDrawSlots*256);cursor=m->SystemHeapAlloc(256);
  help_strings_guest=m->SystemHeapAlloc(sizeof(help_strings)/sizeof(help_strings[0])*help_stride);
  if(help_strings_guest){
    auto* dest=m->TranslateVirtual<char*>(help_strings_guest);
    for(const auto* text:help_strings){
      const auto label=UniverseUiText(text);
      std::memcpy(dest,label.c_str(),std::min<size_t>(label.size()+1,help_stride));
      dest+=help_stride;
    }
  }
  preview=m->SystemHeapAlloc(320);scratch=m->SystemHeapAlloc(32);gallery_textures=m->SystemHeapAlloc(12*320);
  rank_records=m->SystemHeapAlloc(64+kUniverseRankLimit*36);
}
void UniverseNativeEditorReset(){
  match_card_seen=0;
  ClearPreviewWarmup();
  match_order_requested=false;
  match_edit_requested=false;
  match_edit_focus_screen=0;
  // The native menu is rebuilt during a custom match's frontend transition.
  // Keep the card edit until it returns to the match list or is saved.
  direct_match_preview.reset();
  direct_preview_frontend=direct_preview_preloaded_screen=0;
  full_edit_saved_screen=0;
  match_order_grab=false;
  {
   std::lock_guard lock(editor_bridge_mutex);
   match_order_popup={};
   simulation_popup={};
  }
rank_available=false;rank_requested=false;rank_painted=rank_active_screen=0;editing=false;Publish(Page::Idle);owner=schedule=universe_root=roster_profile=0;profile_art_ui=0;profile_art_id=512;profile_art_seen=false;paused_screen=0;
 std::lock_guard lock(editor_bridge_mutex);
 editor_artwork_completed={};ranking_preview_art=ranking_preview_pending=false;settings_preview_pending.clear();settings_preview_artwork.clear();
 editor_artwork.clear();editor_outlines.clear();profile_logo_artwork.clear();calendar_card_artwork.clear();
 profile_logo_pending.clear();calendar_card_pending.clear();profile_outlines.clear();profile_outlines_pending.clear();
}
bool UniverseNativeEditorActive(){return editing;}
UniverseEditorFooter UniverseNativeEditorFooter(){
 const auto current=editor_footer.load();
 if(current==UniverseEditorFooter::None && UniverseMatchStakesAvailable())return UniverseEditorFooter::MatchStakes;
 if(current==UniverseEditorFooter::None && UniverseNativeEditorCardAvailable())return UniverseEditorFooter::MatchCard;
 return current==UniverseEditorFooter::None && rank_available.load()?UniverseEditorFooter::RankAvailable:current;
}
bool UniverseNativeEditorNameOpen(){return name_open.load();}
void UniverseNativeEditorType(uint32_t character){
  if(!name_open.load() || (character!=8 && (character<32 || character>126)))return;
  std::lock_guard lock(editor_bridge_mutex);if(typed.size()<128)typed+=char(character);
}
std::vector<UniverseArenaChoice> UniverseNativeEditorArenaGallery(){
  std::lock_guard lock(editor_bridge_mutex);return {}; // Galleries now submit artwork in full-screen FormDraw.
}
bool UniverseNativeEditorLogoPreview(UniverseArenaChoice& choice){
  std::lock_guard lock(editor_bridge_mutex);choice=preview_logo;return choice.arena>=0;
}
bool UniverseNativeEditorArenaPreview(int& arena,std::string& mod){
  std::lock_guard lock(editor_bridge_mutex);arena=preview_arena;mod=preview_mod;return arena>=0;
}
bool UniverseNativeEditorFormOpen(){return form_open.load();}
bool UniverseNativeEditorTournamentOpen(){return tournament_page_open.load();}
bool UniverseNativeEditorTournamentEditionOpen(){return tournament_edition_open.load();}
bool UniverseNativeEditorRankAvailable(){return rank_available.load();}
void UniverseNativeEditorRequestRank(){if(rank_available.load())rank_requested=true;}
void UniverseNativeEditorRankPaint(uint8_t* b,uint32_t screen){
 if(Read(b,screen+940)==1 && Read(b,screen+2944)<14 && !UniverseTitleThirdEmpty())rank_painted=screen;
}
UniverseRankingPopup UniverseNativeEditorRankingPopup(){
 std::lock_guard lock(editor_bridge_mutex);return rank_popup;
}
std::vector<UniverseEditorOutline> UniverseNativeEditorOutlines(){std::lock_guard lock(editor_bridge_mutex);if(!EditorArtworkLive())return {};return form_open.load()?editor_outlines:profile_outlines;}
std::vector<UniverseEditorArtwork> UniverseNativeEditorArtwork(){
 std::lock_guard lock(editor_bridge_mutex);
 if(!EditorArtworkLive())return {};
 const bool open=form_open.load();
 auto result=(open || ranking_preview_art)?editor_artwork:std::vector<UniverseEditorArtwork>{};
 if(!open && !settings_preview_artwork.empty())result=settings_preview_artwork;
 if(!open){result.insert(result.end(),profile_logo_artwork.begin(),profile_logo_artwork.end());result.insert(result.end(),calendar_card_artwork.begin(),calendar_card_artwork.end());}return result;
}
UniverseSimulationPopup UniverseNativeEditorSimulationPopup(){
  std::lock_guard lock(editor_bridge_mutex);
  return simulation_popup;
}
// The match builder consumes the controller mode byte and the three low
// port bits from committed participant slots. The preview records alone can
// lose their assignments when the native transition rebuilds a tag lineup.
void UniverseCommitPlayAs(PPCContext& ctx,uint8_t* b){
  if(!play_as_launch.armed)return;
  if(std::chrono::steady_clock::now()>play_as_launch.expires){play_as_launch={};return;}
  const auto match=ctx.r3.u32;
  if(!match || match!=Read(b,0x82EDEB48))return;
  auto mode=ctx;
  sub_825A6CD0(mode,b);
  if(!mode.r3.u32){play_as_launch={};return;}
  const auto launch=std::exchange(play_as_launch,{});
  std::array<uint8_t*,6> slots{};
  std::array<int,6> ports{};
  size_t count=0;
  unsigned seen=0;
  for(unsigned i=0;i<slots.size();++i){
    auto* slot=b+match+432+i*2116;
    const auto id=Read(b,match+432+i*2116+8)/100;
    if(id>=512)continue;
    const auto it=std::find_if(launch.controllers.begin(),launch.controllers.end(),
                               [id](const auto& controller){return controller.first==id;});
    if(it==launch.controllers.end())return;
    const auto bit=1u<<unsigned(it-launch.controllers.begin());
    if(seen&bit)return;
    seen|=bit;
    slots[count]=slot;
    ports[count++]=it->second;
  }
  if(count!=launch.controllers.size())return;
  for(size_t i=0;i<count;++i){
    const auto port=ports[i];
    slots[i][-8]=port<0?1:0;
    slots[i][-4]=uint8_t((slots[i][-4]&~7)|(port<0?6:port));
  }
  UNIVERSE_LOG_INFO("Universe PLAY AS: committed {} controller assignments to the match",count);
}
UniversePlayAsPopup UniverseNativeEditorPlayAsPopup(){
  std::lock_guard lock(editor_bridge_mutex);
  return play_as_popup;
}
UniverseMatchOrderPopup UniverseNativeEditorMatchOrder(){
 std::lock_guard lock(editor_bridge_mutex);
 return match_order_popup;
}
bool UniverseNativeEditorCardAvailable(){
 const auto last=match_card_seen.load();
 return last && MatchCardTicks()-last<110;
}
void UniverseNativeEditorRestoreMatchFocus(uint8_t* b,uint32_t screen){
 if(match_edit_focus_screen!=screen)return;
 match_edit_focus_screen=0;
 if(match_edit_focus<Read(b,screen+60)){
  Write(b,screen+56,match_edit_focus);
  Write(b,screen+816,match_edit_focus);
 }
}
void UniverseNativeEditorRequestCardEdit(){if(UniverseNativeEditorCardAvailable())match_edit_requested=true;}
bool UniverseNativeEditorCardEditOpen(){return form_open.load() && editor_footer.load()==UniverseEditorFooter::MatchEdit;}
void UniverseNativeEditorRequestCardOrder(){if(UniverseNativeEditorCardAvailable())match_order_requested=true;}

bool UniverseNativeEditorHoldsInput(){return editing.load() || form_open.load() || release_guard.load() || UniverseMatchStakesHoldsInput();}
std::string UniverseEditorChampionshipLabel(std::string name){return RankDisplayText(std::move(name),true);}
void UniverseNativeEditorInput(uint32_t actions){if(editing.load() || form_open.load())input_actions.fetch_or(actions);}
void UniverseNativeEditorInputReleased(){release_guard=false;}
uint32_t UniverseNativeEditorString(uint32_t id){
  if(!help_strings_guest || id<help_text_id || id>=help_text_id+std::size(help_strings))return 0;
  return help_strings_guest+(id-help_text_id)*help_stride;
}
// Stable string IDs from the native help table, shared by all locales.
constexpr uint16_t kEntranceOnCaption=0xAFE5, kEntranceOffCaption=0xAFE6;
unsigned EntranceHelpSlot(const uint8_t* slots,unsigned count){
  for(unsigned i=0;i<count;++i){
    const auto* entry=slots+i*4;
    const auto caption=(uint16_t(entry[2])<<8)|entry[3];
    if(caption==kEntranceOnCaption || caption==kEntranceOffCaption)return i;
  }
  return count;
}
bool UniverseNativeEditorHelpSlots(uint8_t* slots,unsigned count){
  if(!help_strings_guest || (building_help==UniverseEditorFooter::None && !editing.load()))return false;
  const auto put=[&](unsigned slot,HelpText icon,HelpText label){
    if(slot>=count)return;
    const uint16_t button=help_text_id+icon,caption=help_text_id+label;
    auto* entry=slots+slot*4;
    entry[0]=button>>8;entry[1]=uint8_t(button);
    entry[2]=caption>>8;entry[3]=uint8_t(caption);
  };
  if(building_help==UniverseEditorFooter::MatchEdit || building_help==UniverseEditorFooter::MatchCard){
    if(NativePreMatchHelp(building_help_id) || count<3)return false;
    std::memset(slots,0xFF,count*4);
    put(0,SelectIcon,SelectText);
    if(building_help==UniverseEditorFooter::MatchEdit)put(1,BackIcon,CancelText);
    else if(count==3){
      put(1,ModeIcon,CardActionsText);
      put(2,RemoveIcon,SimulateText);
    }else{
      put(1,ModeIcon,ReorderText);
      put(2,EditMatchIcon,EditMatchText);
      put(3,RemoveIcon,SimulateText);
    }
    return true;
  }
  if(building_help==UniverseEditorFooter::MatchStakes){
    if(!NativePreMatchHelp(building_help_id))return false;
    auto entrance=EntranceHelpSlot(slots,count);
    if(entrance==count && count==3){
      // In the compact VS bar, Select and Back precede the entrance toggle.
      if(slots[8]==0xFF && slots[9]==0xFF)return false;
      entrance=2;
    }
    if(count==3){
      auto* caption=slots+entrance*4+2;
      const bool on=building_help_id==kVsEntranceOnHelp;
      const uint16_t combined=help_text_id+(on?EntranceOnAndStakesText:EntranceOffAndStakesText);
      caption[0]=combined>>8;caption[1]=uint8_t(combined);
      // Native compact records are 20 bytes. The signed field after the
      // slots controls the gap used when measuring the three actions.
      if(static_cast<int8_t>(slots[15])>5)slots[15]=5;
      return true;
    }
    if(entrance<count){
      auto* caption=slots+entrance*4+2;
      const auto label=building_help_id==kVsEntranceOnHelp?kEntranceOnCaption:kEntranceOffCaption;
      caption[0]=label>>8;caption[1]=uint8_t(label);
    }
  }
  if(building_help==UniverseEditorFooter::RankAvailable || building_help==UniverseEditorFooter::MatchStakes){
    for(unsigned i=0;i<count;++i){
      const auto* entry=slots+i*4;
      if(entry[0]==0xFF && entry[1]==0xFF && entry[2]==0xFF && entry[3]==0xFF){
        if(building_help==UniverseEditorFooter::MatchStakes)put(i,ModeIcon,MatchStakesText);
        else put(i,RemoveIcon,EditRanksText);
        return true;
      }
    }
    return false;
  }
  std::memset(slots,0xFF,count*4);
  if(building_help==UniverseEditorFooter::RankEdit || building_help==UniverseEditorFooter::RankMove ||
     building_help==UniverseEditorFooter::RankSwap){
    const bool picked=building_help!=UniverseEditorFooter::RankEdit;
    const bool swap=building_help==UniverseEditorFooter::RankSwap;
    put(0,SelectIcon,swap?SwapText:picked?PlaceText:PickText);
    put(1,BackIcon,picked?CancelText:DiscardText);
    put(2,StartIcon,SaveText);
    if(picked)put(3,ModeIcon,swap?MoveModeText:SwapModeText);
    return true;
  }
  using Footer=UniverseEditorFooter;
  if(building_help>=Footer::TournamentHub && building_help<=Footer::TournamentSave){
    put(0,BackIcon,BackText);
    switch(building_help){
    case Footer::TournamentHub:put(1,SelectIcon,TournamentOpenText);break;
    case Footer::TournamentCalendar:put(1,SelectIcon,ReviewText);break;
    case Footer::TournamentHistory:break;
    case Footer::TournamentBracket:put(1,SelectIcon,SelectText);put(2,ChangeIcons,RoundText);break;
    case Footer::TournamentToggle:put(1,SelectIcon,ToggleText);break;
    case Footer::TournamentToggleContinue:put(1,SelectIcon,ToggleText);put(2,StartIcon,ContinueText);break;
    case Footer::TournamentPick:put(1,SelectIcon,PickText);put(2,StartIcon,ContinueText);break;
    case Footer::TournamentSeeds:
    case Footer::TournamentMixedSeeds:put(1,SelectIcon,ContinueText);put(2,StartIcon,ReplaceSeedText);break;
    case Footer::TournamentEventReview:put(1,SelectIcon,ReviewText);put(2,StartIcon,ContinueText);break;
    case Footer::TournamentReplace:put(1,SelectIcon,ReplaceSeedText);put(2,PageIcons,PageText);break;
    case Footer::TournamentChooseEvent:put(1,SelectIcon,ContinueText);put(2,PageIcons,PlacementText);put(3,ChangeIcons,MonthText);break;
    case Footer::TournamentRules:put(1,SelectIcon,SelectText);break;
    case Footer::TournamentName:put(1,StartIcon,ReviewText);put(2,SelectIcon,ContinueText);break;
    case Footer::TournamentSave:put(1,SelectIcon,ReviewText);put(2,StartIcon,SaveText);break;
    default:put(1,SelectIcon,ContinueText);break;
    }
    return true;
  }
  if(building_help==UniverseEditorFooter::Waiting)return true;
  if(building_help==UniverseEditorFooter::Name){
    put(0,StartIcon,SaveNameText);
    put(1,BackIcon,CancelText);
    return true;
  }
  put(0,SelectIcon,(building_help==UniverseEditorFooter::Remove || building_help==UniverseEditorFooter::RosterBrandRemove)?RemoveText:SelectText);
  put(1,BackIcon,BackText);

  if(editing.load() && page==Page::Idle)put(2,RemoveIcon,RemoveText);
  else if(page==Page::Options && options_checkboxes)put(2,StartIcon,SaveText);
  else if(building_help==UniverseEditorFooter::RosterBrand || building_help==UniverseEditorFooter::RosterBrandRemove || page==Page::RosterPicker){
    put(2,StartIcon,SaveText);
    if(page==Page::RosterPicker)put(3,PageIcons,PageText);
  }
  else if(building_help==UniverseEditorFooter::DivisionPicker){
    put(2,StartIcon,SaveText);
    put(3,PageIcons,PageText);
  }
  else if(building_help==UniverseEditorFooter::Gallery)put(2,PageIcons,PageText);
  return true;
}
void UniverseNativeEditorOpen(PPCContext&,uint8_t* b,uint32_t root){owner=root;brand_event=false;form_anchor=false;Pause(b);Publish(Page::Home);}
static bool OpenUniverseRosterFromProfile(PPCContext& ctx,uint8_t* b,uint32_t screen){
  if(screen<0x10000 || screen>0xffff0000)return false;
  // 824A47A0 builds the native Team editor (FDC8). Only the Superstar
  // details object's brand row can launch our editor.
  if(form_open || Read(b,screen)!=0x8201FEE8 || Read(b,screen-28)!=0x8201FF70)return false;
  const auto state=UniverseCalendarReadSnapshot();
  if(!state.ready || !state.editing){UNIVERSE_LOG_INFO("Universe profile brand: calendar not ready ({} {})",state.ready,state.editing);return false;}
  const auto id=Read(b,screen-28+284);
  if(!universe_root)universe_root=Read(b,0x82EDE628);
  if(!universe_root)return false;
  editing=false;owner=universe_root;
  OpenRosters(ctx,b,Page::RosterAssign);
  const auto person=std::find_if(roster_people.begin(),roster_people.end(),[id](const auto& p){return p.id==id;});
  if(person==roster_people.end()){UNIVERSE_LOG_INFO("Universe profile brand: superstar {} not in roster list",id);Publish(Page::Idle);return false;}
  UNIVERSE_LOG_INFO("Universe profile brand: SELECT BRAND opened for {}",id);
  roster_superstar=uint32_t(person-roster_people.begin());roster_profile=screen;
  paused_screen=screen;paused_input=Read(b,screen+224);Write(b,screen+224,0);
  return true;
}
bool OpenUniverseThirdRank(PPCContext& ctx,uint8_t* b,uint32_t root){
  if(form_open || editing || !UniverseThirdBrandVisible())return false;
  const auto state=UniverseCalendarReadSnapshot();
  if(!state.ready || !state.editing)return false;
  owner=root;form_anchor=false;Pause(b);
  OpenRosters(ctx,b,Page::RosterRank);
  roster_brand=2;roster_role=0;roster_rank_detail=false;
  roster_contenders=UniverseRosterContenders(ctx,b,roster_plan.shows[2].titles[0],2,roster_plan,roster_people);
  return true;
}
bool RankEditorScreen(uint8_t* b,uint32_t root,uint32_t screen){
 if(!root || !screen)return false;
 const auto mode=Read(b,root+56);
 return (mode==3 || mode==4) && Read(b,screen+940)==1 &&
        Read(b,screen+2944)<14 && !UniverseTitleThirdEmpty();
}
void OpenRankEditor(PPCContext& ctx,uint8_t* b,uint32_t root){
 if(!rank_records || form_open || editing || !RankEditorScreen(b,root,rank_active_screen))return;
 const auto title=Read(b,rank_active_screen+2944);
 if(!UniverseTitleOwningBrands(title))return;
 rank_draft={};rank_labels.clear();rank_notice.clear();rank_replace_earned={512,512};
 rank_edit_title=title;
 const auto tag=UniverseTitleTag(title);
 const auto holders=UniverseTitleHolderIds(ctx,b,title);
 for(const auto& key:ReadEditorRanking(ctx,b,title)){
  const auto [first,second]=key;
  if(first>=512 || first==holders[0] || first==holders[1] || (tag && (second>=512 || second==first || second==holders[0] || second==holders[1])))continue;
  auto name=UniverseTitlePersonName(ctx,b,first);if(name.empty())continue;
  if(tag){
   auto partner=UniverseTitlePersonName(ctx,b,second);if(partner.empty())continue;
   name+=" & "+partner;
  }
  if(rank_labels.emplace(key,std::move(name)).second)rank_draft.rows.push_back(key);
 }
 owner=root;form_anchor=false;Pause(b);Publish(Page::RankEdit);rank_available=false;
 {
  std::lock_guard lock(editor_bridge_mutex);
  rank_popup.title=RankDisplayText(UniverseTitleName(ctx,b,title),true);
  if(rank_popup.title.empty())rank_popup.title="CHAMPIONSHIP";
  rank_popup.belt=UniverseTitleRankingPicture(title);
  rank_popup.champion=holders[0]>=512?"VACANT":RankDisplayText(UniverseTitleHolders(ctx,b,title));
  if(holders[0]<512)rank_popup.champion_first=UniverseTitlePortrait(holders[0],UniverseTitlePersonName(ctx,b,holders[0]));
  if(holders[1]<512)rank_popup.champion_partner=UniverseTitlePortrait(holders[1],UniverseTitlePersonName(ctx,b,holders[1]));
  const auto brand=UniverseTitleRankingBrand(b,rank_active_screen);
  if(brand<kRosterShows.size()){
   rank_popup.brand=RankDisplayText(RosterName(brand));
   rank_popup.brand_logo=UniversePresentationImage(UniverseShowLogo(kRosterShows[brand],0),false);
  }
 }
 PublishRankEditor();PlayEditorSound(ctx,b,0);
}
void UniverseNativeEditorTick(PPCContext& ctx,uint8_t* b,uint32_t root){
  if(preview_warmup_selection.screen &&
     (Read(b,root+288)!=preview_warmup_selection.screen || page!=Page::Idle) &&
     !direct_match_preview)
    ClearPreviewWarmup();
  if(rollback_refresh_pending){rollback_refresh_pending=false;if(editing && schedule){auto refresh=ctx;refresh.r3.u64=schedule;sub_824A12A0(refresh,b);}}
  UniverseTitlesFlushManual(ctx,b);
  UniverseMatchStakesRetryAwards(ctx,b);
  UniverseRosterRepairChampions(ctx,b);
  UniversePpvRecoverPending(ctx,b,root);
  universe_root=root;fullscreen_drawn=false;
  if(!profile_art_seen){profile_art_ui=0;profile_art_id=512;}
  profile_art_seen=false;
  if(rank_requested.exchange(false))OpenRankEditor(ctx,b,root);
  if(root!=owner || page==Page::Simulate || page==Page::MatchEdit || page==Page::MatchOrder)return;
  if(page==Page::ReturnHome){if(Read(b,owner+296)==0)UniverseNativeEditorOpen(ctx,b,owner);return;}
  if(save_appearance_after_booking && (page==Page::WaitWeekly || page==Page::WaitPpv)){
    const bool weekly=page==Page::WaitWeekly;
    const auto w=UniverseCalendarGetReply();const auto p=UniversePpvGetReply();
    if(weekly?w.pending:p.pending)return;
    save_appearance_after_booking=false;
    if(!(weekly?w.ok:p.ok)){Message(b,weekly?w.message:p.message,appearance_parent,"SAVE FAILED");return;}
    std::string error;if(!CommitEventDraft(ctx,b,error)){
      Message(b,"Schedule saved. "+error,appearance_parent,"PARTIALLY SAVED");return;
    }
    if(editing && schedule){auto c=ctx;c.r3.u64=schedule;sub_824A12A0(c,b);}
    if(weekly)FinishBrandEvent();
    Message(b,weekly?"Appearance saved. Match count starts next week.":"Event appearance and match count saved.",EventDone(),"CHANGES SAVED");return;
  }
  if(page==Page::WaitWeekly){
    const auto r=UniverseCalendarGetReply();if(!r.pending){if(r.ok){FinishBrandEvent();if(editing && schedule){auto c=ctx;c.r3.u64=schedule;sub_824A12A0(c,b);}}Message(b,r.ok?(std::string(show==1?"RAW":show==2?"SMACKDOWN":"NXT")+"\n"+days[weekday]+" / "+std::to_string(matches)+" MATCHES\nEffective from next week.\nOther shows keep their current days."):r.message,r.ok?EventDone():Page::Weekly,r.ok?"CHANGES SAVED":"SAVE FAILED");}return;
  }
  if(page==Page::WaitPpv){
    const auto r=UniversePpvGetReply();if(!r.pending){if(r.ok){auto c=ctx;c.r3.u64=schedule;sub_824A12A0(c,b);}Message(b,r.ok?(std::string(PpvTemplateName(ppv.template_month))+"\n"+std::to_string(ppv.matches)+" MATCHES / "+RosterSources(ppv.hosts)+"\nSaved for this date and following years."):r.message,r.ok?Page::Idle:Page::Ppv,r.ok?"CHANGES SAVED":"SAVE FAILED");}return;
  }
  const auto actions=input_actions.exchange(0);
  if(actions)UNIVERSE_LOG_INFO("Universe editor v0.13.5: action {}, page {}, cell {}",actions,int(page),cell);
  if(form_open.load()){
    const auto before=std::tuple{page,focus,weekday,matches,title_role,title_index,title_page,title_category_focus,champion_cursor,champion_page,champion_slot,gallery_index,gallery_page,name_draft,ppv.template_month,ppv.matches,ppv.hosts,feud_draft.brand,feud_draft.title,feud_draft.target,feud_draft.phase,feud_notice};
    const auto look=appearance;const auto previous_notice=title_notice;
    Handle(ctx,b,actions);
    const auto after=std::tuple{page,focus,weekday,matches,title_role,title_index,title_page,title_category_focus,champion_cursor,champion_page,champion_slot,gallery_index,gallery_page,name_draft,ppv.template_month,ppv.matches,ppv.hosts,feud_draft.brand,feud_draft.title,feud_draft.target,feud_draft.phase,feud_notice};
    if(actions && !TournamentPage(std::get<0>(before)) && (before!=after || look!=appearance || previous_notice!=title_notice)){
      const auto sound=(page==Page::Message && message_title.find("FAILED")!=std::string::npos)||(!title_notice.empty() && previous_notice!=title_notice)?3u:
       actions&EditorBack?1u:actions&(EditorConfirm|EditorAcceptName)?0u:2u;
      PlayEditorSound(ctx,b,sound);
    }
    if(page==Page::Weekly || page==Page::Ppv)UpdateArenaPreview();
  }
  else if(editing.load() && page==Page::Idle){
    // Stock Schedule can suppress A for unplayable dates; edit every cell directly.
    const auto previous_cell=cell;
    cell=NativeCalendarMove(cell,actions);
    const auto play=[&](uint32_t id){auto effect=ctx;effect.r3.u64=id;effect.r4.u64=0;sub_823D76E8(effect,b);};
    if(cell!=previous_cell)play(2);
    if(actions&EditorRemove){
      const auto selected=CalendarMonth(snapshot,Read(b,schedule+288)*12+Read(b,schedule+284))[cell];
      if(const auto minor=UniverseMinorAt(selected.day)){
        ppv=*minor;show=6;
      }else if(selected.show==5){
        const auto event=PpvAt(snapshot.ppvs,selected.day);
        if(!PpvCustomDate(selected.day)){
          play(3);Message(b,"The base calendar PPVs cannot be removed.",Page::Idle,"REMOVE PPV");return;
        }
        if(!event || selected.day<=snapshot.current_day){
          play(3);Message(b,"Select a future custom PPV to remove.",Page::Idle,"REMOVE PPV");return;
        }
        ppv=*event;show=5;
      }else{
        if(CalendarShowIndex(selected.show)<0){
          play(3);Message(b,"Select a weekly show or a future custom PPV.",Page::Idle,"REMOVE SHOW");return;
        }
        show=selected.show;
      }
      Pause(b);Publish(Page::RemoveShow,0);play(0);return;
    }
    if(actions&EditorBack){
      play(1);UniverseNativeEditorBack();auto c=ctx;c.r3.u64=schedule+28;__imp__sub_824A1E88(c,b);
    }else if(actions&EditorConfirm){UniverseNativeEditorConfirm(ctx,b,schedule+28);play(page==Page::Message?3:0);}
    else if(actions&(EditorPrevMonth|EditorNextMonth)){
      const auto previous_month=Read(b,schedule+288)*12+Read(b,schedule+284);
      auto c=ctx;c.r3.u64=schedule+28;
      if(actions&EditorPrevMonth)sub_824A1960(c,b);else sub_824A1A80(c,b);
      if(previous_month!=Read(b,schedule+288)*12+Read(b,schedule+284))play(2);
    }
  }
}
bool UniverseNativeEditorConfirm(PPCContext& context,uint8_t* b,uint32_t screen){
  if(!editing || screen!=schedule+28)return false;
  if(page!=Page::Idle)return true;
  brand_event=false;
  snapshot=UniverseCalendarReadSnapshot();const auto month=Read(b,schedule+288)*12+Read(b,schedule+284);
  if(month>=3500){Message(b,"This date is outside the supported calendar.");return true;}
  const auto selected=CalendarMonth(snapshot,month)[cell];
  arena_choices=UniverseArenaChoices();logo_choices=UniverseLogoChoices();
  if(!selected.show && cell%7>=5){
    ppv={selected.day,kMinorShowTemplate,3,7};Pause(b);Publish(Page::CreateEvent);
  }else if(const auto minor=UniverseMinorAt(selected.day)){
    ppv=*minor;show=6;OpenEvent(b,Page::Minor);
  }else if(cell%7==6 || (cell%7==5 && CalendarShowIndex(selected.show)<0)){
    creating_ppv=selected.show!=5;
    if(PpvProtectedDate(selected.day)){const auto saved=PpvAt(snapshot.ppvs,selected.day);ppv=saved?*saved:UniversePpvSetting{selected.day,month%12,6,UniverseMajorBrandMask()};Ppv(b);}
    else if(selected.day<=snapshot.current_day)Message(b,"Select a future Saturday or Sunday to create or edit a PPV.");
    else {const auto saved=PpvAt(snapshot.ppvs,selected.day);ppv=saved?*saved:UniversePpvSetting{selected.day,selected.show==5?month%12:kPpvDefaultTemplate,6,3};Ppv(b);}
  }else if(CalendarShowIndex(selected.show)>=0){
    show=selected.show;const auto config=CalendarConfigAt(snapshot.history,(snapshot.current_day/7+1)*7);const auto i=CalendarShowIndex(show);weekday=config.days[i];matches=config.matches[i];Weekly(b);
  }else {
    ppv={selected.day,kMinorShowTemplate,3,7};
    if(const auto minor=UniverseMinorAt(selected.day))ppv=*minor;
    show=6;OpenEvent(b,Page::Minor);

  }
  return true;
}
bool UniverseNativeEditorNavigate(uint8_t* b,uint32_t screen){if(!editing || screen!=schedule+28)return false;if(page==Page::Idle)cell=NativeCalendarMove(cell,Read(b,screen+88));return true;}
bool UniverseNativeEditorBack(){if(!editing)return false;if(page!=Page::Idle)return true;editing=false;release_guard=true;Publish(Page::ReturnHome);return false;}
void UniverseNativeEditorFrameBegin(){rank_painted=0;fullscreen_drawn=false;ranking_preview_pending=false;std::lock_guard lock(editor_bridge_mutex);settings_preview_pending.clear();profile_logo_pending.clear();calendar_card_pending.clear();profile_outlines_pending.clear();native_simulation_modal=false;}
void UniverseNativeEditorFrameEnd(uint8_t* b,uint32_t root){
 if(page!=Page::RankEdit)rank_active_screen=RankEditorScreen(b,root,rank_painted)?rank_painted:0;
 rank_available=rank_active_screen && !form_open.load() && !editing.load();
 std::lock_guard lock(editor_bridge_mutex);
 // Refresh only for artwork actually produced by this pass; owner is not
 // necessarily the global Universe controller (preview and open forms differ).
 if(!settings_preview_pending.empty() || !profile_logo_pending.empty() || !calendar_card_pending.empty() || !profile_outlines_pending.empty())
  editor_artwork_completed=std::chrono::steady_clock::now();
 const auto dialog=Read(b,0x82EDE624);const auto dialog_state=dialog?Read(b,dialog+16):0;
 const bool profile_popup=dialog_state>=1 && dialog_state<=4;

 if(native_simulation_modal || profile_popup){profile_logo_pending.clear();calendar_card_pending.clear();profile_outlines_pending.clear();}
 // The host draws independently of this guest pass. Keep the prior
 // completed preview visible until the next pass is ready to replace it.
 if(native_simulation_modal || profile_popup || editing.load() || form_open.load())
   settings_preview_pending.clear();
 ranking_preview_art=ranking_preview_pending;
 settings_preview_artwork.swap(settings_preview_pending);
 (void)b;(void)root;
 profile_logo_artwork.swap(profile_logo_pending);calendar_card_artwork.swap(calendar_card_pending);profile_outlines.swap(profile_outlines_pending);
}
UniverseTournamentMenuArtwork UniverseNativeEditorTournamentArtwork(){
 std::lock_guard lock(editor_bridge_mutex);
 const bool visible=tournament_menu_artwork.edition?tournament_edition_open.load():tournament_hub_open.load();
 return visible?tournament_menu_artwork:UniverseTournamentMenuArtwork{};
}
bool UniverseNativeEditorFullscreen(){return FullscreenPage() && fullscreen_drawn;}
bool UniverseNativeEditorSkip(uint8_t* b,uint32_t ui,uint32_t element){
  // A full-screen form covers the native left menu: do not let rows drawn
  // after the form anchor (CUSTOMIZE UNIVERSE, NEWS "!") appear on top.
  if(FullscreenPage() && fullscreen_drawn){const auto root=Read(b,0x82EDE628);if(root && Read(b,root+128)==ui)return true;}
  if(roster_profile && form_open && profile_art_ui && ui==profile_art_ui &&
     ui!=Read(b,Read(b,0x82EDE628)+128))return true;
  if(!editing && !roster_profile)return false;
  const auto root=Read(b,0x82EDE628);if(!root || Read(b,root+128)!=ui)return false;
  const auto table=Read(b,ui+12);if(!table)return false;
  if(roster_profile && form_open){
    const auto count=Read(b,table+68*12),elements=Read(b,table+68*12+4);
    if(elements && count<=128 && element>=elements && (element-elements)/256<count)return true;
  }
  if(!editing)return false;
  if(form_open.load()){
    const auto elements=Read(b,table+53*12+4);
    if(elements && element>=elements+57*256 && element<elements+64*256)return true;
  }
  for(uint32_t week=0;week<4;++week){const auto elements=Read(b,table+(54+week)*12+4);if(elements && element>=elements && element<elements+16*256 && (element-elements)%1024==3*256)return true;}return false;
}
// MY WWE lists print the native affiliation ("FREE AGENT") for custom-brand
// members. Replace that text with the saved brand's name, row by row (the
// name drawn on the same row identifies the Superstar).
namespace {
std::string GuestText(const uint8_t* b,uint32_t p,bool wide){std::string s;if(!p)return s;
  for(unsigned i=0;i<48;++i){const uint32_t c=wide?(uint32_t(b[p+i*2])<<8|b[p+i*2+1]):b[p+i];if(!c)break;s+=char(c<128?c:'?');}return s;}
}
bool DrawUniverseBrandText(PPCContext& context,uint8_t* b,uint32_t ui,uint32_t element,bool painting){
  if((!painting && ui!=superstar_list_ui) || !pool || form_open || !Read(b,element+192))return false;
  const auto root=Read(b,0x82EDE628);
  const auto text=Read(b,element+216);
  if(text<0x30000000 || text>=0xE0000000 || Read(b,element+236)>1)return false;
  const bool wide=b[text]==0 && b[text+1]!=0;const auto value=GuestText(b,text,wide);
  if(value.empty())return false;
  std::string modal_text=value;for(auto& ch:modal_text)ch=char(std::toupper(uint8_t(ch)));
  if(modal_text.find("SIMULATING")!=std::string::npos || modal_text.find("ATTENTION")!=std::string::npos || modal_text.find("CONTINUE?")!=std::string::npos || modal_text.find("PLEASE WAIT")!=std::string::npos || modal_text.find("SIMULANDO")!=std::string::npos || modal_text.find("CONTINUAR")!=std::string::npos || modal_text.find("ESPERA")!=std::string::npos || modal_text.find("ATENCI")!=std::string::npos){native_simulation_modal=true;return false;}
  if(!root || ui!=superstar_list_ui)return false;
  // Native list refresh writes brands 11 widgets after the names (69..79).
  const auto flat=Read(b,ui+8);
  if(!flat || element<flat+80*256 || element>=flat+91*256)return false;
  const auto id=superstar_list_rows[(element-flat)/256-80];
  if(id>=512)return false;
  uint32_t fallback=512;
  if(value=="RAW")fallback=0;
  else if(value=="SMACKDOWN")fallback=1;
  else if(value=="FREE AGENT" || value=="AGENTE LIBRE")fallback=kRosterNone;
  const auto home=UniverseRosterSavedHome(id,fallback);
  if(home>kRosterLegend)return false;
  auto name=RosterName(home);for(auto& c:name)c=char(std::toupper(uint8_t(c)));
  name=UniverseUiText(name);
  const auto label=pool+63*256;std::memcpy(b+label,name.c_str(),std::min<size_t>(name.size(),200)+1);
  const auto old_text=Read(b,element+216),old_wide=Read(b,element+236);
  Write(b,element+216,label);Write(b,element+236,0);
  auto draw=context;__imp__sub_823D4008(draw,b);
  Write(b,element+216,old_text);Write(b,element+236,old_wide);
  return true;
}
namespace {
struct SelectionBrandArt {uint32_t ui=0,id=512,native=7,texture=0;const UniverseNativeImage* background=nullptr;std::chrono::steady_clock::time_point seen;};
thread_local std::map<uint32_t,SelectionBrandArt> selection_brand_art;
void SelectionBrandNode(uint8_t* b,uint32_t ui,uint32_t node,uint32_t id,uint32_t native){
 if(!ui || !node || id>=512)return;
 if(selection_brand_art.size()>256)selection_brand_art.clear();
 selection_brand_art[node]={ui,id,native,Read(b,node+220),nullptr,std::chrono::steady_clock::now()};
}
void SelectionBrandFlat(uint8_t* b,uint32_t ui,uint32_t table,unsigned count,uint32_t id,uint32_t native){
 const auto flat=ui?Read(b,ui+8):0;if(!flat || !table)return;
 for(unsigned i=0;i<count;++i){const auto index=Read(b,table+i*4);if(index<4096)SelectionBrandNode(b,ui,flat+index*256,id,native);}
}
void SelectionBrandGroup(uint8_t* b,uint32_t ui,uint32_t offset,uint32_t id,uint32_t native){
 const auto groups=ui?Read(b,ui+12):0;if(!groups || offset%12 || offset>=66*12)return;
 const auto entry=groups+offset,nodes=Read(b,entry+4),count=Read(b,entry);
 if(nodes && count>=9)for(unsigned i=3;i<=8;++i)SelectionBrandNode(b,ui,nodes+i*256,id,native);
}
}
void UniverseSelectionBrandQuery(const PPCContext& c,uint8_t* b,uint32_t id,uint32_t native,uint32_t caller){
 // These are native presentation queries, never roster/booking substitutions.
 // Each slot keeps its own widgets: selected, ready and six-person layouts.
 if(caller==0x82652140)SelectionBrandGroup(b,Read(b,c.r31.u32),c.r30.u32,id,native);
 else if(caller==0x82698570)SelectionBrandFlat(b,Read(b,c.r31.u32+40),c.r31.u32+84,6,id,native);
 else if(caller==0x82683208)SelectionBrandGroup(b,Read(b,c.r31.u32),c.r30.u32,id,native);
 else if(caller==0x82699854)SelectionBrandGroup(b,Read(b,c.r30.u32),Read(b,c.r31.u32)*12,id,native);
 else if(caller==0x826950D0)SelectionBrandFlat(b,Read(b,c.r31.u32),c.r30.u32+12,7,id,native);
 else if(caller==0x826820A8)SelectionBrandFlat(b,Read(b,c.r31.u32),c.r25.u32+1256,7,id,native);
 else if(caller==0x82690E54)SelectionBrandFlat(b,Read(b,c.r31.u32),c.r30.u32,7,id,native);
}
bool DrawUniverseSelectionBrand(PPCContext& c,uint8_t* b,uint32_t ui,uint32_t element){
 const auto it=selection_brand_art.find(element);if(it==selection_brand_art.end())return false;
 const auto& item=it->second;
 if(item.ui!=ui || item.texture!=Read(b,element+220) || std::chrono::steady_clock::now()-item.seen>std::chrono::seconds(2)){selection_brand_art.erase(it);return false;}
 const auto home=UniverseRosterEffectiveHome(item.id,item.native);
 const auto logo=home==kRosterNone?UniverseFreeAgentLogo():home<3?UniversePresentationImage(UniverseShowLogo(kRosterShows[home],0),false):nullptr;
 if(!logo)return false;
 UniverseImageScope replace(item.background?item.background:logo);__imp__sub_823D4008(c,b);return true;
}
namespace {
uint32_t MainSelectionPerson(uint8_t* b,uint32_t cursor,bool ready=false){
 const auto manager=Read(b,0x82EDE630),slot=Read(b,cursor+284);if(!manager || slot>=6)return 512;
 const auto page=Read(b,manager+13520);if(page>16)return 512;
 const auto person=manager+120+page*1352+slot*204;
 // Reserved tiles, CAWs and unavailable entries keep the original UI.
 const auto id=Read(b,person);
 const bool confirmed=ready && Read(b,person+4);
 return Read(b,person+28)!=1 && (confirmed || Read(b,person+200)) && id!=322 && id<512?id:512;
}
const UniverseNativeImage* MainSelectionLogo(PPCContext& c,uint8_t* b,uint32_t id){
 if(id>=512)return nullptr;auto query=c;query.r3.u64=id;query.r4.u64=1;sub_828B8038(query,b);
 const auto home=UniverseRosterEffectiveHome(id,query.r3.u32);
 return home==kRosterNone?UniverseFreeAgentLogo():home<3?UniversePresentationImage(UniverseShowLogo(kRosterShows[home],0),false):nullptr;
}
void MainSelectionBadge(PPCContext& c,uint8_t* b,uint32_t cursor){
 const auto id=MainSelectionPerson(b,cursor);
 const auto slot=Read(b,cursor+284),ui=Read(b,cursor+276),manager=Read(b,0x82EDE630);if(slot>=6 || !ui || !manager)return;
 const auto person=manager+120+Read(b,manager+13520)*1352+slot*204;
 const auto group=Read(b,0x8201BB68+slot*8+(Read(b,cursor+300)?0:48)+4);
 const auto child=Read(b,cursor+(Read(b,person+4)?28864:28868));
 const auto node=Element(b,ui,group,child),definition=node?Read(b,node+192):0,nodes=definition?Read(b,definition+112):0;if(!nodes)return;
 // Drop the previous hover before deciding whether this wrestler needs art.
 // Legends, reserved tiles and unavailable entries retain their native logo.
 for(unsigned i=4;i<=10;++i)selection_brand_art.erase(nodes+i*256);
 const auto logo=MainSelectionLogo(c,b,id);if(!logo)return;
 auto query=c;query.r3.u64=id;query.r4.u64=1;sub_828B8038(query,b);
 for(unsigned i=4;i<=10;++i){SelectionBrandNode(b,ui,nodes+i*256,id,query.r3.u32);Write(b,nodes+i*256+196,i==4?0:1);}
 static std::set<uint32_t> reported;if(reported.size()<64 && reported.insert(id).second)UNIVERSE_LOG_INFO("Universe main selection: wrestler {} brand badge attached to slot {}",id,slot);
}
void MainSelectionTrackReadyBadge(PPCContext& c,uint8_t* b,uint32_t cursor,uint32_t group){
 const auto slot=Read(b,cursor+284),ui=Read(b,cursor+276),manager=Read(b,0x82EDE630);
 if(slot>=6 || !ui || !manager || Read(b,manager+13520)>16)return;
 const auto person=manager+120+Read(b,manager+13520)*1352+slot*204;
 const auto child=Read(b,cursor+(Read(b,person+4)?28864:28868));
 const auto node=Element(b,ui,group,child),definition=node?Read(b,node+192):0;
 const auto nodes=definition?Read(b,definition+112):0;
 if(!nodes)return;
 for(unsigned i=4;i<=10;++i)selection_brand_art.erase(nodes+i*256);
 const auto id=MainSelectionPerson(b,cursor,true);
 if(id>=512)return;
 auto query=c;query.r3.u64=id;query.r4.u64=1;sub_828B8038(query,b);
 for(unsigned i=4;i<=10;++i){
  const auto badge=nodes+i*256;
  if(!Read(b,badge+196))SelectionBrandNode(b,ui,badge,id,query.r3.u32);
 }
}
void MainSelectionBackground(PPCContext& c,uint8_t* b,uint32_t cursor){
 const auto ui=Read(b,cursor+276),first=Read(b,cursor+316),slot=Read(b,cursor+284);
 if(!ui || slot>=6 || first>=4094)return;
 const auto flat=Read(b,ui+8);if(!flat)return;
 // Each player owns two adjacent model nodes. Their material filter swaps
 // only SSBG01 surfaces; chrome, the center WWE and other textures stay native.
 for(unsigned i=0;i<2;++i)selection_brand_art.erase(flat+(first+i)*256);
 const auto id=MainSelectionPerson(b,cursor);if(id>=512)return;
 auto query=c;query.r3.u64=id;query.r4.u64=1;sub_828B8038(query,b);
 const auto home=UniverseRosterEffectiveHome(id,query.r3.u32);
 if(home>=3)return;
 const auto choice=UniverseShowLogo(kRosterShows[home],0);
 // Preserve the native animated RAW/SD plates for their default artwork.
 if(home<2 && choice.mod.empty() && choice.arena==(home==0?1:0))return;
 const auto image=UniverseSelectionPanelImage(choice);if(!image)return;
 for(unsigned i=0;i<2;++i){const auto node=flat+(first+i)*256;
  SelectionBrandNode(b,ui,node,id,query.r3.u32);selection_brand_art[node].background=image;
 }
 static std::set<uint32_t> reported;if(reported.size()<64 && reported.insert(id).second){
  const auto definition=Read(b,flat+first*256+192);
  UNIVERSE_LOG_INFO("Universe animated selection: wrestler {} brand {} panel {} kind {} at {:08X}",id,home,first,definition?Read(b,definition+4):0,ui);
 }
}
}
void UniverseMainSelectionBadge(PPCContext& c,uint8_t* b,uint32_t cursor){MainSelectionBadge(c,b,cursor);}
const UniverseNativeImage* UniverseMainSelectionReadyLogo(PPCContext& c,uint8_t* b,uint32_t cursor){return UniverseSelectionBadgeImage(MainSelectionLogo(c,b,MainSelectionPerson(b,cursor,true)));}
void UniverseMainSelectionBackground(PPCContext& c,uint8_t* b,uint32_t cursor){MainSelectionBackground(c,b,cursor);}
bool DrawUniverseProfileBrand(PPCContext& context,uint8_t* b,uint32_t ui,uint32_t element){
  if(ui==info_panel_ui && info_panel_id<512){const auto flat=Read(b,ui+8);if(flat && element>=flat+81*256 && element<=flat+86*256){
   const auto native=profile_native_home.find(info_panel_id);const auto home=UniverseRosterEffectiveHome(info_panel_id,native==profile_native_home.end()?512:native->second);if(home<3){if(element!=flat+81*256)return true;const auto logo=UniversePresentationImage(UniverseShowLogo(kRosterShows[home],0),false);if(logo){UniverseImageScope replace(logo);__imp__sub_823D4008(context,b);return true;}}
  }}
  if(profile_art_id<512 && UniverseRosterSavedHome(profile_art_id,512)==2){
    static std::vector<uint32_t> seen;
    if(seen.size()<6 && std::find(seen.begin(),seen.end(),ui)==seen.end()){seen.push_back(ui);
      const auto t=Read(b,ui+12);UNIVERSE_LOG_INFO("Universe profile brand diag: ui {:08X} art_ui {:08X} id {} g3 count {} form {}",ui,profile_art_ui,profile_art_id,t?Read(b,t+3*12):0,form_open.load());}
    if(ui==profile_art_ui && Read(b,element+192) && !Read(b,element+196)){
      static std::vector<uint32_t> logged;const auto t=Read(b,ui+12);
      for(uint32_t g=0;t && g<8;++g){const auto e=Read(b,t+g*12+4),c=Read(b,t+g*12);if(e && element>=e && element<e+c*256){
        const auto i=(element-e)/256;const auto key=g*1000+i;
        if(logged.size()<80 && std::find(logged.begin(),logged.end(),key)==logged.end()){logged.push_back(key);
          uint32_t xb=Read(b,element+4),yb=Read(b,element+8);float x,y;std::memcpy(&x,&xb,4);std::memcpy(&y,&yb,4);
          UNIVERSE_LOG_INFO("Universe profile brand diag: group {} node {} at {} {} image {:08X}",g,i,x,y,Read(b,element+220));}}}
    }
  }
  const bool list=superstar_list_ui && ui==superstar_list_ui;
  if(form_open || (!list && (!profile_details || ui!=profile_art_ui)))return false;
  const auto person=list?superstar_list_selected:profile_art_id;
  if(person>=512)return false;
  const auto table=Read(b,ui+12);if(!table)return false;
  const auto nodes=Read(b,table+3*12+4),count=Read(b,table+3*12);
  if(!nodes || count<16 || element<nodes+6*256 || element>nodes+15*256 || Read(b,element+196))return false;
  uint32_t x=0,y=0;float fx=57.f,fy=77.f;
  std::memcpy(&x,&fx,4);std::memcpy(&y,&fy,4);
  if(Read(b,element+4)!=x || Read(b,element+8)!=y)return false;
  const auto native=profile_native_home.find(person);
  const auto home=native==profile_native_home.end()?512:native->second;
  const auto brand=UniverseRosterEffectiveHome(person,home);
  const UniverseNativeImage* logo=nullptr;
  if(brand==kRosterNone)logo=UniverseFreeAgentLogo();
  else if(brand<3)logo=UniversePresentationImage(UniverseShowLogo(kRosterShows[brand],0),false);
  const auto image=list?logo:UniverseProfileBrandCard(logo);
  if(!image)return false;
  // A clean image quad avoids inheriting the native selector's sliced UVs,
  // tint and focus animation. It shares the same screen-space artwork layer
  // as the editor's images, with no native logo drawn underneath.
  const auto value=[&](uint32_t at){const auto bits=Read(b,ui+at);float f;std::memcpy(&f,&bits,4);return f;};
  const float sx=value(160),sy=value(164),px=value(144),py=value(148);
  if(sx>0.f && sy>0.f){
   std::lock_guard lock(editor_bridge_mutex);
   if(profile_logo_pending.empty()){profile_logo_pending.push_back({image,px+(57.f-44.f)*sx,py+(77.f-19.f)*sy,88.f*sx,38.f*sy,1.f});
    if(!list && profile_brand_focused)profile_outlines_pending.push_back({px+13.f*sx,py+58.f*sy,88.f*sx,38.f*sy,1.f});}
  }
  return true;
}
void UniverseNativeCalendarCard(uint8_t* b,uint32_t ui,const UniverseNativeImage* image,float x,float y,bool selected,float alpha,float size){
 if(!image)return;
 const auto value=[&](uint32_t at){const auto bits=Read(b,ui+at);float f;std::memcpy(&f,&bits,4);return f;};
 const float sx=value(160),sy=value(164);if(sx<=0.f || sy<=0.f)return;
 std::lock_guard lock(editor_bridge_mutex);
 calendar_card_pending.push_back({image,value(144)+(x-size*.5f)*sx,value(148)+(y-size*.5f)*sy,size*sx,size*sy,alpha});
 if(selected){
  static const auto frame=[](){UniverseNativeImage out;out.image={128,128,std::vector<uint8_t>(128*128*4)};
   for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){auto* px=out.image.rgba.data()+(y*128+x)*4;
    const bool edge=x<3 || x>=125 || y<3 || y>=125;px[0]=px[1]=px[2]=255;px[3]=edge?240:uint8_t(60*(127-y)/127);
   }return out;}();
  calendar_card_pending.push_back({&frame,value(144)+(x-22.f)*sx,value(148)+(y-22.f)*sy,44.f*sx,44.f*sy,1.f});
 }

}
void UniverseNativeEditorRankPreview(PPCContext& ctx,uint8_t* b,uint32_t ui,uint32_t font,bool selected){
  const bool visible=selected && !form_open && !editing;
  if(!visible)return;
  ranking_preview_pending=true;
  const auto state=UniverseCalendarReadSnapshot();
  const auto days=CalendarConfigAt(state.history,(state.current_day/7+1)*7).days;
  const auto plan=UniverseRosterDraft(days);
  FormDraw d(ctx,b,ui,font);
  DrawBrandRankings(d,ctx,b,ui,plan,2,false,0);
}
void UniverseNativeEditorPreview(PPCContext& ctx,uint8_t* b,uint32_t ui,uint32_t font){
  if(editing.load() || form_open.load() || !canvas || !pool)return;
  FormDraw d(ctx,b,ui,font);
  d.settings_preview=true;
  const auto background=Element(b,ui,53,0),border=Element(b,ui,59,1),red=Element(b,ui,7,5);
  d.Sprite(background,338,147,1.f,298.f/274.f);d.Sprite(background,338,147,1.f,298.f/274.f);
  d.Sprite(border,338,147,1.f,298.f/256.f);
  d.Sprite(red,188,10,298.f/164.f,1.f);d.Text("CUSTOMIZE UNIVERSE",194,11,.8f);
  DrawSettingsCards(d,background,red);
  d.Text("SELECT TO OPEN UNIVERSE SETTINGS",198,233,.53f,280);
}
void UniverseNativeEditorDraw(PPCContext& context,uint8_t* b,uint32_t ui,uint32_t element){
  if(page==Page::Simulate || page==Page::RankEdit || (!editing && !form_open.load()))return;
  const auto root=Read(b,0x82EDE628);if(!root || Read(b,root+128)!=ui)return;
  const auto table=Read(b,ui+12);if(!table)return;
  // MY WWE profile: the CUSTOMIZE anchor row may be hidden, so the brand
  // popup is drawn after the first root element of this paint.
  if(!editing && roster_profile && FullscreenPage() && !fullscreen_drawn){
    uint32_t font=form_font;
    for(uint32_t g=6;g<=10 && !font;++g){const auto t=Element(b,ui,g,g==7 || g==9?10:15);if(t && Read(b,t+192))font=t;}
    if(font){form_ui=ui;form_font=font;std::memcpy(form_parent.data(),b+ui+144,form_parent.size());DrawForm(context,b,ui,font);}
  }
  // Render only inside the native layout pass, while its blend, depth,
  // sampler and text state are active. Returning from the root draw restores
  // those states, so drawing there is too late even with a saved transform.
  for(uint32_t group=6;group<=10;++group){
    const auto text=Element(b,ui,group,group==7 || group==9?10:15);
    if(text && element==text && !Read(b,text+196)){
      form_ui=ui;form_font=text;std::memcpy(form_parent.data(),b+ui+144,form_parent.size());form_anchor=true;
      if(!editing && form_open.load() && !(FullscreenPage() && fullscreen_drawn))DrawForm(context,b,ui,text);
      break;
    }
  }
  if(!editing)return;
  const auto last=Read(b,table+57*12+4);
  if(!last || element!=last+15*256)return;
  if(form_open.load()){
    // Last Sunday element: all four calendar rows have now been submitted,
    // but the native layout has not restored its graphics state yet.
    if(form_anchor && form_ui==ui){
      std::array<uint8_t,76> saved;std::memcpy(saved.data(),b+ui+144,saved.size());
      std::memcpy(b+ui+144,form_parent.data(),form_parent.size());
      DrawForm(context,b,ui,form_font);
      std::memcpy(b+ui+144,saved.data(),saved.size());
    }
    return;
  }
  if(!cursor || !Read(b,element+192))return;
  std::memcpy(b+cursor,b+element,256);Float(b,cursor+4,33.f+44.f*(cell%7));Float(b,cursor+8,114.f+44.f*(cell/7));Write(b,cursor+196,0);
  std::array<uint8_t,76> parent;std::memcpy(parent.data(),b+ui+144,parent.size());auto c=context;c.r3.u64=ui;c.r4.u64=cursor;__imp__sub_823D4008(c,b);std::memcpy(b+ui+144,parent.data(),parent.size());
}
}
// Draw the actual My W list with the selected ID and its native row IDs.
REX_HOOK_RAW(sub_824A3E08){
  const auto screen=ctx.r3.u32;
  auto c=ctx;
  sub_8248AC48(c,base);
  svr2011::superstar_list_ui=c.r3.u32;
  c=ctx;sub_8243AF30(c,base);
  svr2011::superstar_list_selected=c.r3.u32;
  svr2011::CacheProfileHome(ctx,base,c.r3.u32);
  auto& rows=svr2011::superstar_list_rows;
  rows.fill(512);
  const auto range=screen+1584;
  c=ctx;c.r3.u64=range;sub_8286E4B8(c,base);const auto first=c.r3.u32;
  c=ctx;c.r3.u64=range;sub_8286E4C8(c,base);const auto count=c.r3.u32;
  c=ctx;c.r3.u64=range;sub_8286E4D8(c,base);const auto total=c.r3.u32;
  for(uint32_t i=0;i<rows.size() && i<count && first<total && i<total-first;++i)
    rows[i]=svr2011::Read(base,screen+(71+first+i)*4);
  __imp__sub_824A3E08(ctx,base);
  if(svr2011::king_caption_nodes){
    const auto nodes=svr2011::king_caption_nodes;
    for(size_t i=0;i<svr2011::king_caption_fields.size();++i)
      svr2011::Write(base,nodes+svr2011::king_caption_fields[i],svr2011::king_caption_original[i]);
    svr2011::Write(base,nodes+22*256+164,svr2011::king_caption_name_baseline);
    svr2011::king_caption_nodes=0;
  }
  svr2011::superstar_list_ui=0;
}
// My W uses nodes 23 and 24 for the native Rumble/MITB captions.
REX_EXTERN(__imp__sub_824A3A40);
REX_HOOK_RAW(sub_824A3A40){
  using namespace svr2011;
  const auto screen=ctx.r3.u32;
  auto lookup=ctx;
  __imp__sub_824A3A40(ctx,base);
  if(!superstar_list_ui || form_open || !king_caption_guest || Read(base,screen+1608) ||
     !IsKingOfTheRing(superstar_list_selected,CurrentMatchDay(base)))return;
  sub_8248AC48(lookup,base);
  if(lookup.r3.u32!=superstar_list_ui)return;
  const auto nodes=Read(base,superstar_list_ui+8);
  if(!nodes)return;
  const auto hidden=[&](uint32_t node){return Read(base,nodes+node*256+196)!=0;};
  if(!hidden(23) || !hidden(24))return;
  const auto caption=UniverseUiText("KING OF THE RING WINNER");
  const auto length=std::min<size_t>(caption.size(),63);
  std::memcpy(base+king_caption_guest,caption.data(),length);
  base[king_caption_guest+length]=0;
  king_caption_nodes=nodes;
  for(size_t i=0;i<king_caption_fields.size();++i)
    king_caption_original[i]=Read(base,nodes+king_caption_fields[i]);
  king_caption_name_baseline=Read(base,nodes+22*256+164);
  Write(base,nodes+23*256+216,king_caption_guest);
  Write(base,nodes+23*256+236,0);
  Write(base,nodes+23*256+196,0);
  Write(base,nodes+6*256+196,0);
  Write(base,nodes+5*256+196,1);
  // Same name baseline used when either native winner flag is active.
  Write(base,nodes+22*256+164,Read(base,0x820478D4));
}
// The confirmed SIMULATE command funnels through this single-bout action.
REX_HOOK_RAW(sub_824965B8){
  if(ctx.r4.u32 && svr2011::OpenSimulation(ctx,base,ctx.r3.u32))return;
  if(svr2011::UniverseWideCardsEnabled(base))svr2011::UniverseWideSimulateAction(ctx,base);else __imp__sub_824965B8(ctx,base);
}
// The Select validator can enter 82496A88 and return false, bypassing
// 824984CC entirely. Edit Participants calls 82496A88 directly from our code.
REX_EXTERN(__imp__sub_82496A88);
REX_EXTERN(__imp__sub_825A63E8);
REX_EXTERN(__imp__sub_825A55B0);
REX_EXTERN(__imp__sub_8245B948);
REX_EXTERN(__imp__sub_8245C2B0);
REX_EXTERN(__imp__sub_82451EF8);
REX_EXTERN(__imp__sub_82474C68);
REX_EXTERN(__imp__sub_82478578);
REX_EXTERN(sub_82474868);
REX_EXTERN(sub_82732938);
REX_EXTERN(sub_82732FD0);
REX_EXTERN(__imp__sub_8247A678);
REX_EXTERN(__imp__sub_8248BF28);
REX_EXTERN(__imp__sub_823C8D48);
REX_EXTERN(__imp__sub_8273EAE0);
REX_EXTERN(__imp__sub_824752E0);
REX_EXTERN(sub_82478168);
REX_EXTERN(sub_824769F8);
REX_EXTERN(sub_8271D560);
REX_EXTERN(__imp__sub_8271F050);
REX_EXTERN(sub_8273EA00);
REX_EXTERN(sub_8269A178);
REX_EXTERN(sub_827323D8);
REX_EXTERN(sub_827323B8);
REX_EXTERN(sub_827335D8);
REX_EXTERN(sub_824393E0);
REX_EXTERN(sub_82440A10);
REX_EXTERN(sub_824401B0);
REX_EXTERN(sub_82440980);
REX_EXTERN(sub_82438868);
REX_EXTERN(sub_825B3A40);
namespace svr2011 {
namespace {
void WarmBookedPreviewResources(const PPCContext& ctx,uint8_t* base){
  // The Universe card closes before VS takes over. Its destructor releases
  // groups 19–21; group 12 and the shared model loader belong to the next screen.
  const auto resource_manager=Read(base,0x82EDE628);
  if(!resource_manager)return;
  auto preload=ctx;
  preload.r3.u64=resource_manager;
  preload.r4.u64=12;
  sub_8271D560(preload,base);
  if(!preload.r3.u32){
    preload=ctx;
    preload.r3.u64=resource_manager;
    __imp__sub_8271F050(preload,base);
  }
  if(!Read(base,0x82EDE63C)){
    preload=ctx;
    sub_8269A178(preload,base);
    const auto heap=preload.r3.u32;
    preload=ctx;
    preload.r3.u64=3;
    preload.r4.u64=heap;
    preload.r5.u64=0;
    sub_8273EA00(preload,base);
  }
}

bool ArmBookedMatchPreview(PPCContext& ctx,uint8_t* base,uint32_t screen,uint32_t row){
  if(row>=kUniversePpvMax || row>=Read(base,screen+60))return false;
  const auto slot=Read(base,UniverseMenuRowMap(screen)+row*4);
  SimulationMatch match;
  if(!ReadSimulationMatch(ctx,base,slot,match,false) || match.rumble)return false;
  full_match_edit_target.reset();
  UniverseCancelCardParticipantEdit();
  direct_match_preview=std::pair{match.day,slot};
  direct_preview_selected_at=std::chrono::steady_clock::now();
  UNIVERSE_LOG_INFO("Universe match preview: Select accepted at {:08X} day {} row {} slot {}",
                    uint32_t(ctx.lr),match.day,row,slot);
  WarmBookedPreviewResources(ctx,base);
  return true;
}
}
}
REX_HOOK_RAW(sub_82496A88){
  const auto caller=uint32_t(ctx.lr);
  if(caller==0x82497540 || caller==0x82497EEC){
    const auto screen=ctx.r3.u32;
    svr2011::ArmBookedMatchPreview(ctx,base,screen,svr2011::Read(base,screen+56));
  }
  __imp__sub_82496A88(ctx,base);
}
namespace svr2011 {
namespace {
constexpr uint32_t kVsArenaOption=4;
bool FullEditActive(uint8_t* b){
 return full_match_edit_target && full_match_edit_target->first==CurrentMatchDay(b);
}

std::array<int,6> CustomEditPicks(const std::array<uint8_t,88>& original,std::span<const uint32_t> sides,
                                  std::span<const unsigned> order){
 std::array<int,6> picks;
 picks.fill(-1);
 std::array<int,256> reserved_sides;
 reserved_sides.fill(-1);
 std::array<bool,6> used_source{};
 std::array<bool,256> used_side{};
 // Put one original opponent on each available side before filling partners.
 const auto count=std::min<unsigned>(original[2],6);
 const auto usable=[&](unsigned i){
  const auto* member=original.data()+16+i*12;
  return !member[2] && (uint32_t(member[0])*256+member[1])<512;
 };
 // order: original members by priority (a defending champion first).
 for(const auto i:order){
  if(i>=count || !usable(i))continue;
  const auto side=original[19+i*12];
  if(reserved_sides[side]>=0)continue;
  for(unsigned j=0;j<sides.size();++j){
   if(sides[j]>=used_side.size() || used_side[sides[j]])continue;
   picks[j]=int(i);
   reserved_sides[side]=int(sides[j]);
   used_side[sides[j]]=true;
   used_source[i]=true;
   break;
  }
 }
 for(const bool preserve_team:{true,false})for(const auto i:order){
  if(i>=count || used_source[i] || !usable(i))continue;
  const auto team=reserved_sides[original[19+i*12]];
  for(unsigned j=0;j<sides.size();++j){
   if(picks[j]>=0 || (preserve_team && team!=int(sides[j])))continue;
   picks[j]=int(i);
   used_source[i]=true;
   break;
  }
 }
 return picks;
}
}
}

namespace svr2011 {
namespace {
// Customize Freely: manager positions seeded with an original competitor.
// Each one is taken to READY once its select cursor is placed (see
// UniverseSelectAutoReady), the way the player's two A presses do.
uint32_t auto_ready_pending=0,auto_ready_attire_only=0;
std::array<uint32_t,6> auto_ready_ids{};
void SeedFullMatchEdit(PPCContext& ctx,uint8_t* base,uint32_t manager){
 full_edit_entered_selector=true;
 auto_ready_pending=0;
 auto_ready_attire_only=0;
 auto call=ctx;
 call.r3.u64=manager;
 sub_827323D8(call,base);
 const auto pane=call.r3.u32;
 if(!pane){UNIVERSE_LOG_INFO("Universe match edit: seeding skipped, no selector pane");return;}
 call=ctx;
 call.r3.u64=svr2011::Read(base,pane);
 sub_828B3E88(call,base);
 if(call.r3.u32==1){UNIVERSE_LOG_INFO("Universe match edit: seeding skipped for rule {}",svr2011::Read(base,pane));return;}
 const auto count=svr2011::Read(base,pane+88);
 if(count<2 || count>6){UNIVERSE_LOG_INFO("Universe match edit: seeding skipped, {} selector positions",count);return;}
 std::array<uint32_t,6> sides{};
 for(unsigned i=0;i<count;++i)sides[i]=svr2011::Read(base,pane+132+i*204);
 const auto& original=svr2011::full_match_edit_original;
 // A defending champion keeps a place when the new match is smaller.
 std::array<unsigned,6> order{};
 unsigned ordered=0;
 const auto members=std::min<unsigned>(original[2],6);
 std::array<uint32_t,2> holders{512,512};
 if((original[4]&1) && original[1]<14)holders=UniverseTitleHolderIds(ctx,base,original[1]);
 for(const bool champions:{true,false})for(unsigned i=0;i<members;++i){
  const auto* member=original.data()+16+i*12;
  const auto id=uint32_t(member[0])*256+member[1];
  if(member[2] || id>=512)continue;
  if((id==holders[0] || id==holders[1])!=champions)continue;
  order[ordered++]=i;
 }
 const unsigned usable=ordered;
 const auto picks=svr2011::CustomEditPicks(original,std::span(sides).first(count),std::span(order).first(ordered));
 unsigned filled=0;
 for(unsigned i=0;i<count;++i){
  if(picks[i]<0)continue;
  const auto* member=original.data()+16+picks[i]*12;
  const auto id=uint32_t(member[0])*256+member[1];
  if(id==322 || svr2011::RosterIndex(base,id)>=512)continue;
  call=ctx;
  call.r3.u64=manager;call.r4.u64=i;call.r5.u64=id;
  sub_82732938(call,base);
  if(member[4]!=255){
   call=ctx;call.r3.u64=manager;call.r4.u64=i;call.r5.u64=member[4];
   sub_82732FD0(call,base);
  }
  call=ctx;
  call.r3.u64=manager;call.r4.u64=i;call.r5.u64=1;
  sub_827335D8(call,base);
  auto_ready_pending|=1u<<i;
  auto_ready_ids[i]=id;
  ++filled;
 }
 // Fewer places than competitors: preloaded, the player confirms or changes
 // each. Same number: all READY except the last position, left in its attire
 // menu so the selector waits for A. More places: originals READY, the new
 // places are free.
 const char* mode="more places";
 if(usable>count){auto_ready_pending=0;mode="fewer places, no READY";}
 else if(filled==count && auto_ready_pending){
  for(unsigned i=count;i-->0;)if(auto_ready_pending&(1u<<i)){auto_ready_attire_only=1u<<i;break;}
  mode="same places, last waits for A";
 }
 UNIVERSE_LOG_INFO("Universe match edit: seeded {} of {} original competitors in {} native positions ({})",
                   filled,usable,count,mode);
}

}
}
REX_EXTERN(sub_82463FD0);
namespace svr2011 {
// Select cursor (sub_82465038's object): +4948 state (4 on the grid, placed
// on its slot's character; 6 attire), +284 its manager position, +272 the
// screen (+92 fade, 255 when it takes input). sub_82463FD0(cursor+44) is the
// cursor's A handler: on 4 it picks the character under the cursor and opens
// the attire menu (6); on 6 it confirms and the native chain decides (13 ->
// READY, or the TITLE MATCH? question). Same route as mystery_opponent.cpp.
void UniverseSelectAutoReady(PPCContext& ctx,uint8_t* base,uint32_t cursor){
 if(!auto_ready_pending || !cursor || !FullEditActive(base))return;
 const auto player=Read(base,cursor+284);
 if(player>=6 || !(auto_ready_pending&(1u<<player)) || Read(base,cursor+4948)!=4)return;
 const auto screen=Read(base,cursor+272);
 if(!screen)return;
 const auto fade_bits=Read(base,screen+92);
 float fade;std::memcpy(&fade,&fade_bits,4);
 if(!(fade>=255.f))return;
 auto_ready_pending&=~(1u<<player);
 const auto manager=Read(base,0x82EDE630);
 const auto page=manager?Read(base,manager+13520):10u;
 const auto id=page<10?Read(base,manager+page*1352+120+player*204):512u;
 if(id!=auto_ready_ids[player]){
  UNIVERSE_LOG_INFO("Universe match edit: READY skipped for position {} (picked {} instead of {})",player,id,auto_ready_ids[player]);
  return;
 }
 auto call=ctx;
 call.r3.u64=cursor+44;
 sub_82463FD0(call,base);
 if(auto_ready_attire_only&(1u<<player)){
  UNIVERSE_LOG_INFO("Universe match edit: position {} ({}) waits in attire select, cursor state {}",
                    player,id,Read(base,cursor+4948));
  return;
 }
 if(Read(base,cursor+4948)==6){
  call=ctx;
  call.r3.u64=cursor+44;
  sub_82463FD0(call,base);
 }
 UNIVERSE_LOG_INFO("Universe match edit: position {} ({}) set READY automatically, cursor state {}",
                   player,id,Read(base,cursor+4948));
}
}
REX_HOOK_RAW(sub_82451EF8){
 const auto manager=svr2011::Read(base,0x82EDE630);
 if(manager && svr2011::FullEditActive(base) && uint32_t(ctx.lr)==0x8245BBB4)
  svr2011::SeedFullMatchEdit(ctx,base,manager);
 __imp__sub_82451EF8(ctx,base);
}

REX_HOOK_RAW(sub_82474C68){
 auto mode=ctx;
 sub_825A6CD0(mode,base);
 if(mode.r3.u32){
  if(svr2011::FullEditActive(base) || svr2011::UniverseHasPendingPreviewStakes())
   ctx.r4.u64|=svr2011::kVsArenaOption;
  else ctx.r4.u64&=~uint64_t(svr2011::kVsArenaOption);
 }
 __imp__sub_82474C68(ctx,base);
}

namespace svr2011 {
namespace {
bool PreviewSaveAvailable(uint8_t* b){
 return FullEditActive(b) || UniverseHasPendingPreviewStakes();
}
void SetPreviewSaveLabel(uint8_t* base,uint32_t screen){
 const auto frontend=svr2011::Read(base,0x82EDE628);
 const auto ui=frontend?svr2011::Read(base,frontend+104):0;
 const auto table=ui?svr2011::Read(base,ui+12):0;
 if(!table)return;
 const auto group=table+svr2011::Read(base,screen+344)*12;
 const auto elements=svr2011::Read(base,group+4);
 const auto count=std::min(svr2011::Read(base,screen+276),5u);
 for(unsigned option=0;elements && option<count;++option){
  if(svr2011::Read(base,screen+280+option*4)!=svr2011::kVsArenaOption)continue;
  const auto index=svr2011::Read(base,screen+364)+option;
  if(index<svr2011::Read(base,group) && svr2011::help_strings_guest){
   const auto widget=elements+index*256+216;
   const auto label=svr2011::help_strings_guest+svr2011::SaveText*svr2011::help_stride;
   if(svr2011::Read(base,widget)!=label){
    svr2011::Write(base,widget,label);
    UNIVERSE_LOG_INFO("Universe match edit: SAVE button ready at native VS option {}",option);
   }
  }
  svr2011::Write(base,screen+320+option*4,1);
  return;
 }
}
}
}
namespace svr2011 {
namespace {
void RefreshPreviewSaveButton(PPCContext& ctx,uint8_t* b,uint32_t screen){
 if(!UniverseHasPendingPreviewStakes() || Read(b,screen+5044)<8)return;
 const auto count=Read(b,screen+276);
 if(!count || count>5)return;
 uint32_t insert_at=0;
 while(insert_at<count && Read(b,screen+280+insert_at*4)<kVsArenaOption)++insert_at;
 if(insert_at==count || Read(b,screen+280+insert_at*4)!=kVsArenaOption){
   if(count==5)return;
   // The native initializer also resets controller registration and the input
   // mask. Update only the horizontal button row on this already active screen.
   for(uint32_t i=count;i>insert_at;--i){
     for(const auto offset:{280u,300u,320u})
       Write(b,screen+offset+i*4,Read(b,screen+offset+(i-1)*4));
   }
   Write(b,screen+280+insert_at*4,kVsArenaOption);
   Write(b,screen+300+insert_at*4,2); // Native label index for SELECT ARENA.
   Write(b,screen+320+insert_at*4,1);
   Write(b,screen+276,count+1);
   const auto cursor=Read(b,screen+72);
   if(cursor>=insert_at && cursor<count)Write(b,screen+72,cursor+1);
   Write(b,screen+76,count+1);
   // Native sub_82474C68 selects a five-word widget layout by button count.
   constexpr uint32_t kVsOptionLayouts=0x8201CCE8;
   constexpr uint32_t layout_fields[]={340,344,356,360,364};
   for(uint32_t i=0;i<5;++i)
     Write(b,screen+layout_fields[i],Read(b,kVsOptionLayouts+(count+1)*20+i*4));
   auto layout=ctx;
   layout.r3.u64=screen;
   layout.r4.u64=0;
   __imp__sub_82478578(layout,b);
   UNIVERSE_LOG_INFO("Universe match stakes: inserted SAVE at VS option {} on {:08X}",insert_at,screen);
 }
 SetPreviewSaveLabel(b,screen);
}
}
}
REX_HOOK_RAW(sub_82478578){
 const auto screen=ctx.r3.u32;
 __imp__sub_82478578(ctx,base);
 if(screen && svr2011::PreviewSaveAvailable(base))svr2011::SetPreviewSaveLabel(base,screen);
}

REX_HOOK_RAW(sub_825A55B0){
  const auto object=ctx.r3.u32;
  const auto caller=uint32_t(ctx.lr);
  const auto& target=svr2011::full_match_edit_target;
  // Native Custom Match uses the first unfinished bout. Only the selector,
  // VS text, Play setup and deferred Simulate of an RB edit use its pinned slot.
  if(target && (caller==0x8244F0B4 || caller==0x82443370 || caller==0x8245BDFC ||
                caller==0x825A93D0 || caller==0x825AB094 || caller==0x8245C5C4) &&
     object && object==svr2011::Read(base,0x82EC4B50) &&
     target->first==svr2011::CurrentMatchDay(base)){
    svr2011::Write(base,object+24,target->second);
    ctx.r3.u64=target->second;
    return;
  }
  __imp__sub_825A55B0(ctx,base);
}
REX_HOOK_RAW(sub_825A63E8){
  const auto caller=uint32_t(ctx.lr);
  if(caller==0x824984CC && svr2011::universe_root &&
     ctx.r31.u32==svr2011::Read(base,svr2011::universe_root+260))
    svr2011::ArmBookedMatchPreview(ctx,base,ctx.r31.u32,ctx.r4.u32);
  if((caller==0x82496ACC || caller==0x824984CC) && svr2011::direct_match_preview)
    ctx.r4.u64=svr2011::direct_match_preview->second;
  __imp__sub_825A63E8(ctx,base);
}
REX_HOOK_RAW(sub_8248BF28){
  const auto transition=ctx.r3.u32;
  if(uint32_t(ctx.lr)==0x8246E234 && transition && svr2011::direct_match_preview &&
     svr2011::Read(base,transition+20)==2){
    const auto phase=svr2011::Read(base,transition+104);
    if(phase==4){
      // These are purely visual card-close counters. Leave the native
      // callbacks to finish the fade and dispose of the old screen.
      if(svr2011::Read(base,transition+52)==3 && svr2011::Read(base,transition+44)>1)
        svr2011::Write(base,transition+44,1);
      if(svr2011::Read(base,transition+80)==3 && svr2011::Read(base,transition+60)>1)
        svr2011::Write(base,transition+60,1);
    }
    if(phase==5 && svr2011::Read(base,transition+88)>1)
      svr2011::Write(base,transition+88,1);
  }
  __imp__sub_8248BF28(ctx,base);
}
REX_HOOK_RAW(sub_8245B948){
  const auto frontend=ctx.r3.u32;
  auto& pending=svr2011::direct_match_preview;
  const auto entry_phase=svr2011::Read(base,frontend+72);
  if(pending && (entry_phase==0 || entry_phase==1)){
    // Run the selector's native exit setup and its countdown together.
    // The character grid allocation belongs to phase 3 below.
    if(entry_phase==0){
      __imp__sub_8245B948(ctx,base);
      if(svr2011::Read(base,frontend+72)!=1)return;
      ctx.r3.u64=frontend;
    }
    svr2011::Write(base,frontend+12,0);
    __imp__sub_8245B948(ctx,base);
    if(svr2011::Read(base,frontend+72)!=3)return;
    ctx.r3.u64=frontend;
  }
  // Case 3 normally prepares the bout and constructs the character grid.
  if(pending && svr2011::Read(base,frontend+72)==3){
    const auto [day,slot]=*pending;
    pending.reset();
    const auto mode=svr2011::Read(base,0x82EC4B50);
    const auto universe=svr2011::Read(base,0x82EC4B54);
    svr2011::SimulationMatch match;
    const auto menu=svr2011::Read(base,0x82E3DB68);
    if(mode && universe && menu && !svr2011::Read(base,frontend) &&
       svr2011::ReadSimulationMatch(ctx,base,slot,match,false) && match.day==day){
      auto setup=ctx;
      if(!svr2011::Read(base,0x82EDE630))sub_82438868(setup,base);
      const auto manager=svr2011::Read(base,0x82EDE630);
      if(manager){
        setup=ctx;
        setup.r3.u64=universe;
        setup.r4.u64=manager;
        setup.r5.u64=slot;
        setup.r6.u64=0;
        sub_825B3A40(setup,base);
        // The card setup copies IDs, but 82733260 clears the confirmation
        // flag. The native VS model loader skips unconfirmed participant slots.
        setup=ctx;
        setup.r3.u64=manager;
        sub_827323D8(setup,base);
        const auto native_match=setup.r3.u32;
        const auto slots=native_match?std::min(
            svr2011::Read(base,native_match+88)+svr2011::Read(base,native_match+92),6u):0;
        unsigned confirmed=0;
        for(uint32_t i=0;i<slots;++i){
          setup=ctx;
          setup.r3.u64=manager;
          setup.r4.u64=i;
          sub_827323B8(setup,base);
          const auto participant=setup.r3.u32;
          if(!participant)continue;
          const auto id=svr2011::Read(base,participant);
          if(id>=512 || id==322)continue;
          // Initialize only IDs present in the current card record.
          const auto booked=std::span(match.record).subspan(16);
          bool present=false;
          for(unsigned k=0;k<std::min<unsigned>(match.record[2],6);++k)
            present|=(uint32_t(booked[k*12])*256+booked[k*12+1])==id &&
                (booked[k*12+2]!=0)==(i>=svr2011::Read(base,native_match+88));
          if(!present)continue;
          setup=ctx;
          setup.r3.u64=manager;
          setup.r4.u64=i;
          setup.r5.u64=1;
          sub_827335D8(setup,base);
          ++confirmed;
        }
        setup=ctx;
        setup.r3.u64=menu;
        sub_82440980(setup,base);
        svr2011::Write(base,mode+24,slot);
        svr2011::Write(base,mode+28,0);
        // The dispatcher subtracts one from the stored mode. Mode 2 is
        // case 1 (VS); mode 1 is case 0 and reopens the character grid.
        constexpr uint32_t kNativeVsMode=2;
        svr2011::Write(base,frontend+144,slot);
        svr2011::Write(base,frontend+76,0);
        svr2011::Write(base,frontend+80,0);
        svr2011::Write(base,frontend+8,1);
        svr2011::Write(base,frontend+64,kNativeVsMode);
        svr2011::direct_preview_frontend=frontend;
        svr2011::direct_preview_preloaded_screen=0;
        UNIVERSE_LOG_INFO("Universe match preview: direct Select day {} slot {} confirmed {} model slots",
                          day,slot,confirmed);
        auto preview=ctx;
        preview.r3.u64=frontend;
        __imp__sub_8245C2B0(preview,base);
        return;
      }
    }
    UNIVERSE_LOG_INFO("Universe match preview: native selector fallback day {} slot {}",day,slot);
  }
  __imp__sub_8245B948(ctx,base);
}

REX_HOOK_RAW(sub_8245C2B0){
  const auto frontend=ctx.r3.u32;
  const bool direct=frontend && svr2011::direct_preview_frontend==frontend;
  const auto preview=frontend?svr2011::Read(base,frontend):0;
  const bool saved=preview && svr2011::full_edit_saved_screen==preview;
  const bool had_preview=preview && svr2011::Read(base,frontend+76)==2;
  if(had_preview)svr2011::RefreshPreviewSaveButton(ctx,base,preview);
  __imp__sub_8245C2B0(ctx,base);
  if(had_preview && !svr2011::Read(base,frontend))
    svr2011::UniverseDiscardPendingPreviewStakes();
  if(!direct && !saved)return;

  const auto mode=svr2011::Read(base,frontend+64);
  const auto phase=svr2011::Read(base,frontend+76);
  if(had_preview && !svr2011::Read(base,frontend) && phase==5 && (mode==1 || saved)){
    // The native preview has already closed. Follow the native Universe
    // selector cancellation route, which reopens the card at frontend+144.
    const auto menu=svr2011::Read(base,0x82E3DB68);
    if(menu){
      auto close=ctx;
      svr2011::UniverseMatchStakesLeavePreview(false);
      svr2011::Write(base,menu+1960,0);
      if(svr2011::Read(base,0x82EDE630))sub_824393E0(close,base);
      close=ctx;
      close.r3.u64=menu;
      sub_82440A10(close,base);
      close=ctx;
      close.r3.u64=menu;
      close.r4.u64=0;
      sub_824401B0(close,base);
      svr2011::Write(base,frontend+84,0);
      svr2011::Write(base,frontend+140,2);
      if(saved && svr2011::full_match_edit_target)
        svr2011::Write(base,frontend+144,svr2011::full_match_edit_target->second);
      svr2011::Write(base,frontend+64,16);
      if(saved){
        svr2011::full_edit_saved_screen=0;
        svr2011::full_match_edit_target.reset();
      }
      UNIVERSE_LOG_INFO("Universe match preview: Back to card slot {}",
                        svr2011::Read(base,frontend+144));
    }
  }
  // Phase 5 with the preview closed is terminal (Back, Play or completed Simulate).
  if(phase==5 && !svr2011::Read(base,frontend))
    svr2011::direct_preview_frontend=svr2011::direct_preview_preloaded_screen=0;
}

REX_HOOK_RAW(sub_8271F050){
  // VS phase 1 sees a warm group that may still be loading. Keep its buffers,
  // then let the native phase 2 poll the existing completion flag.
  if(uint32_t(ctx.lr)==0x8247A6F4 && svr2011::direct_preview_frontend){
    auto check=ctx;
    check.r4.u64=12;
    sub_8271D560(check,base);
    if(check.r3.u32)return;
  }
  __imp__sub_8271F050(ctx,base);
}
REX_HOOK_RAW(sub_8273EAE0){
  const auto frontend=svr2011::direct_preview_frontend;
  const auto screen=frontend?svr2011::Read(base,frontend):0;
  const auto manager=ctx.r3.u32;
  const auto index=ctx.r4.u32;
  const bool booked=uint32_t(ctx.lr)==0x82475098 && screen && manager && index<6 &&
                    svr2011::Read(base,screen+5044)==3;
  __imp__sub_8273EAE0(ctx,base);
  if(booked && ctx.r3.u32==1){
    const auto panel=manager+index*116;
    // State 1 debounces changing selections for two frames. This match
    // already has its lineup, so the loader can start on its next tick.
    if(svr2011::Read(base,panel+16)==1 && svr2011::Read(base,panel+36)==2)
      svr2011::Write(base,panel+36,0);
  }
}
REX_HOOK_RAW(sub_823C8D48){
  const auto caller=uint32_t(ctx.lr);
  const auto fade=ctx.r3.u32;
  const auto frontend=svr2011::direct_preview_frontend;
  const auto screen=frontend?svr2011::Read(base,frontend):0;
  const bool opening=screen && ((caller==0x82477B74 && fade==screen+780) ||
                                (caller==0x82477B7C && fade==screen+828));
  __imp__sub_823C8D48(ctx,base);
  if(opening && svr2011::Read(base,screen+5044)==8 &&
     svr2011::Read(base,fade+44)==1)
    svr2011::Float(base,fade+28,1.f);
}
REX_HOOK_RAW(sub_824752E0){
  // The VS init state machine normally queues the belt art again in phase 6.
  // Only skip that caller, and only for the preview we already queued.
  if(uint32_t(ctx.lr)==0x8247A904 && svr2011::direct_preview_preloaded_screen &&
     ctx.r3.u32==svr2011::direct_preview_preloaded_screen){
    svr2011::direct_preview_preloaded_screen=0;
    return;
  }
  __imp__sub_824752E0(ctx,base);
}
REX_HOOK_RAW(sub_8247A678){
  const auto screen=ctx.r3.u32;
  const auto frontend=svr2011::direct_preview_frontend;
  if(!frontend || !screen || screen!=svr2011::Read(base,frontend)){
    __imp__sub_8247A678(ctx,base);
    return;
  }

  const auto native_ctx=ctx;
  auto phase=svr2011::Read(base,screen+5044);
  if(svr2011::Read(base,screen+760)==2 || phase>=8){
    __imp__sub_8247A678(ctx,base);
    return;
  }

  if(phase==5){
    // Advance the same arena audio request the native preview checks in
    // phase 7. Its own state gates each step and completion.
    auto audio=ctx;
    sub_824769F8(audio,base);
  }
  // Several stages only queue work or publish the next stage. Advance as
  // long as native code makes progress, yielding at the first readiness wait.
  for(unsigned steps=0;steps<8;++steps){
    ctx=native_ctx;
    __imp__sub_8247A678(ctx,base);
    const auto next=svr2011::Read(base,screen+5044);
    if(next==phase)break;
    phase=next;
    if(phase==5 && !svr2011::direct_preview_preloaded_screen){
      auto preload=native_ctx;
      __imp__sub_824752E0(preload,base);
      preload=native_ctx;
      sub_82478168(preload,base);
      svr2011::direct_preview_preloaded_screen=screen;
      UNIVERSE_LOG_INFO("Universe match preview: loading models and presentation in parallel");
    }
    if(phase>=8){
      const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now()-svr2011::direct_preview_selected_at);
      UNIVERSE_LOG_INFO("Universe match preview: ready in {} ms",elapsed.count());
      break;
    }
  }
}

namespace svr2011 {
namespace {
void WarmHighlightedMatch(const PPCContext& context,uint8_t* base,uint32_t screen){
  const auto row=Read(base,screen+56);
  if(row>=kUniversePpvMax || row>=Read(base,screen+60)){ClearPreviewWarmup();return;}
  const auto slot=Read(base,UniverseMenuRowMap(screen)+row*4);
  if(slot>=kUniversePpvMax){ClearPreviewWarmup();return;}
  const auto record=UniverseMenuRecordCache(screen)+slot*88;
  const auto count=base[record+2];
  if(base[record+3]!=1 || count<2 || count>6){ClearPreviewWarmup();return;}

  auto& selection=preview_warmup_selection;
  const auto now=std::chrono::steady_clock::now();
  if(selection.screen!=screen || selection.slot!=slot ||
     std::memcmp(selection.record.data(),base+record,selection.record.size())!=0){
    ClearPreviewWarmup();
    selection.screen=screen;
    selection.slot=slot;
    std::memcpy(selection.record.data(),base+record,selection.record.size());
    selection.changed_at=now;
    return;
  }
  if(selection.requested || now-selection.changed_at<std::chrono::milliseconds(100))return;
  selection.requested=true;

  std::vector<std::filesystem::path> files;
  auto work=context;
  work.r1.u64=context.r1.u32-128;
  const auto participant=work.r1.u32+80;
  std::set<uint32_t> picked;
  for(uint32_t i=0;i<count;++i){
    work.r3.u64=record;
    work.r4.u64=participant;
    work.r5.u64=i;
    sub_825B6798(work,base);
    if(!work.r3.u32)continue;
    const auto id=(uint32_t(base[participant])<<8)|base[participant+1];
    if(id>=512 || id==322 || !picked.insert(id).second)continue;
    auto models=SuperstarPreviewModelFiles(id);
    for(auto& path:models)files.push_back(std::move(path));
  }
  const auto game=rex::filesystem::GetExecutableFolder();
  files.push_back(game/"pac"/"menu"/"MatchHD.pac");
  files.push_back(game/"Mods"/"SuperstarOverlay"/"vsstyles.pac");
  if(!preview_file_warmup)preview_file_warmup.emplace();
  preview_file_warmup->Request(std::move(files));
}
}
}

// Matches has its own per-frame update even when the root menu is idle.
REX_HOOK_RAW(sub_82498408){
  if(svr2011::page==svr2011::Page::Simulate && ctx.r3.u32==svr2011::simulation_screen){
    const auto action=svr2011::input_actions.exchange(0);
    svr2011::HandleSimulation(ctx,base,action);
    return;
  }
  const auto screen=ctx.r3.u32;
  const auto root=svr2011::universe_root;
  if(root && screen==svr2011::Read(base,root+260) && svr2011::Read(base,screen+60) &&
     svr2011::Read(base,root+288)==screen){
    svr2011::match_card_seen=svr2011::MatchCardTicks();
    if(svr2011::full_match_edit_target &&
       (svr2011::full_edit_entered_selector || svr2011::full_match_edit_target->first!=svr2011::CurrentMatchDay(base))){
      svr2011::full_match_edit_target.reset();
      svr2011::full_edit_entered_selector=false;
      svr2011::UniverseCancelCardParticipantEdit();
    }
    svr2011::UniverseRefreshMatchStakesCardMenu(ctx,base,screen);
    if(svr2011::page==svr2011::Page::MatchEdit){
      svr2011::HandleMatchEdit(ctx,base,root,screen,svr2011::input_actions.exchange(0));
      return;
    }
    if(svr2011::match_edit_requested.exchange(false) && !svr2011::form_open){
      svr2011::OpenMatchEdit(ctx,base,screen);
      return;
    }
    if(svr2011::page==svr2011::Page::MatchOrder){
      svr2011::HandleMatchOrder(ctx,base,svr2011::input_actions.exchange(0));
      return;
    }
    if(svr2011::match_order_requested.exchange(false) && !svr2011::form_open &&
       svr2011::OpenMatchOrder(ctx,base,screen))return;
  }
  const bool match_list=root && screen==svr2011::Read(base,root+260) &&
                        screen==svr2011::Read(base,root+288);
  const auto opening=match_list?svr2011::Read(base,screen+796):0;
  if(match_list && !opening && svr2011::page==svr2011::Page::Idle)
    svr2011::WarmHighlightedMatch(ctx,base,screen);
  else if(!svr2011::direct_match_preview)
    svr2011::ClearPreviewWarmup();
  __imp__sub_82498408(ctx,base);
  if(match_list && !opening && svr2011::Read(base,screen+796)==1 &&
     !svr2011::direct_match_preview && !svr2011::full_match_edit_target)
    svr2011::ArmBookedMatchPreview(ctx,base,screen,svr2011::Read(base,screen+56));
}
REX_HOOK_RAW(sub_825B11D8){
  if(svr2011::UniverseWideCardsEnabled(base)){
    svr2011::SimulationMatch match;
    if(!svr2011::ReadSimulationMatch(ctx,base,ctx.r3.u32,match,false)){ctx.r3.u64=0;return;}
  }
  if(uint32_t(ctx.lr)==0x825B5660 && svr2011::CommitSimulationWinner(ctx,base))return;
  __imp__sub_825B11D8(ctx,base);
}
// The custom preview completion copies the setup, simulates it and writes
// its attire into the destination. Keep the surrounding UI transition, but
// block all three writes when the explicit preview picker already committed.
namespace svr2011 {
namespace {
bool PreviewSimulationAlreadyCommitted(PPCContext& ctx,uint8_t* base,
                                      uint32_t caller,bool final_step){
  if(uint32_t(ctx.lr)!=caller)return false;
  auto completed=finished_preview_simulation.load();
  if(!completed)return false;
  if(uint32_t(completed>>32)!=CurrentMatchDay(base)+1){
    finished_preview_simulation.compare_exchange_strong(completed,0);
    return false;
  }
  if(final_step && !finished_preview_simulation.compare_exchange_strong(completed,0))return false;
  UNIVERSE_LOG_INFO("Universe simulation: blocked duplicate preview step {:08X} day {} saved slot {} native slot {}",
                    caller,uint32_t(completed>>32)-1,uint32_t(completed),ctx.r4.u32);
  return true;
}
}
}
REX_EXTERN(__imp__sub_825B0B30);
REX_EXTERN(__imp__sub_825B5600);
REX_EXTERN(__imp__sub_825B1488);
REX_HOOK_RAW(sub_825B0B30){
  if(!svr2011::PreviewSimulationAlreadyCommitted(ctx,base,0x8245C5E8,false))
    __imp__sub_825B0B30(ctx,base);
}
REX_HOOK_RAW(sub_825B5600){
  if(!svr2011::PreviewSimulationAlreadyCommitted(ctx,base,0x8245C5F8,false))
    __imp__sub_825B5600(ctx,base);
}
REX_HOOK_RAW(sub_825B1488){
  if(svr2011::PreviewSimulationAlreadyCommitted(ctx,base,0x8245C608,true)){
    ctx.r3.u64=0;
    return;
  }
  __imp__sub_825B1488(ctx,base);
}
REX_HOOK_RAW(sub_825B5700){
  if(!svr2011::PreviewSimulationAlreadyCommitted(ctx,base,0x8245B21C,true))
    __imp__sub_825B5700(ctx,base);
}
// VS uses its own accept/update widgets and defers simulation until it exits.
REX_HOOK_RAW(sub_8247AFC8){
  const auto input=ctx.r3.u32;
  if(input>=0x10000){
    const auto screen=input-28;
    const auto cursor=svr2011::Read(base,screen+72);
    const auto option=cursor<5?svr2011::Read(base,screen+280+cursor*4):0;
    // PLAY: choose who each controller plays first (Universe only).
    if(option==1 && !svr2011::play_as_confirmed){
      auto mode=ctx;
      sub_825A6CD0(mode,base);
      if(mode.r3.u32 && svr2011::OpenPlayAs(ctx,base,input))return;
    }
    const bool full_edit=svr2011::FullEditActive(base);
    const bool save_stakes=svr2011::UniverseHasPendingPreviewStakes();
    if((full_edit && (option==svr2011::kVsArenaOption || option==1 || option==16)) ||
       (save_stakes && (option==svr2011::kVsArenaOption || option==1))){
      const auto slot=svr2011::PreviewSimulationSlot(base);
      if(slot>=svr2011::kUniversePpvMax ||
         (full_edit?!svr2011::UniverseSaveCustomCardPreview(ctx,base,slot):
                    !svr2011::UniverseSavePendingPreviewStakes(ctx,base,slot))){
        svr2011::PlayEditorSound(ctx,base,3);
        return;
      }
      if(option==svr2011::kVsArenaOption){
        svr2011::PlayEditorSound(ctx,base,0);
        svr2011::full_edit_saved_screen=screen;
        svr2011::UniverseMatchStakesLeavePreview(false);
        auto close=ctx;
        close.r3.u64=screen;
        sub_82474868(close,base);
        UNIVERSE_LOG_INFO("Universe match edit: SAVE returned to card slot {}",slot);
        return;
      }
    }
    if(option==16){
      auto mode=ctx;
      sub_825A6CD0(mode,base);
      if(mode.r3.u32 && svr2011::OpenSimulation(ctx,base,input,true))return;
    }
  }
  if(svr2011::play_as_confirmed && !svr2011::play_as_launch.controllers.empty()){
    svr2011::play_as_launch.armed=true;
    svr2011::play_as_launch.expires=std::chrono::steady_clock::now()+std::chrono::minutes(2);
  }
  __imp__sub_8247AFC8(ctx,base);
}
REX_HOOK_RAW(sub_824796C0){
  const auto screen=ctx.r3.u32;
  if(svr2011::Read(base,screen+820)==1 && svr2011::Read(base,screen+868)==1){
    const auto cursor=svr2011::Read(base,screen+72);
    if(cursor<5){
      const auto option=svr2011::Read(base,screen+280+cursor*4);
      if(option==1 || option==16)svr2011::UniverseMatchStakesLeavePreview(option==1);
    }
  }
  __imp__sub_824796C0(ctx,base);
}
REX_HOOK_RAW(sub_8247A3D8){
  if(svr2011::page==svr2011::Page::Simulate && svr2011::simulation_from_preview &&
     ctx.r3.u32+28==svr2011::simulation_screen){
    svr2011::HandleSimulation(ctx,base,svr2011::input_actions.exchange(0));
    return;
  }
  if(svr2011::page==svr2011::Page::PlayAs && ctx.r3.u32+28==svr2011::play_as_screen){
    svr2011::HandlePlayAs(ctx,base,svr2011::input_actions.exchange(0));
    return;
  }
  __imp__sub_8247A3D8(ctx,base);
}
REX_EXTERN(__imp__sub_824A5768);
REX_HOOK_RAW(sub_824A5768){
  if(ctx.r3.u32>=0x10000 && svr2011::Read(base,ctx.r3.u32)==0x8201FEE8)svr2011::native_profile_popup=ctx.r3.u32;
  if(ctx.r3.u32>=0x10000)UNIVERSE_LOG_INFO("Universe profile brand: 824A5768 obj {:08X} vt {:08X} row {:08X}",ctx.r3.u32,svr2011::Read(base,ctx.r3.u32),svr2011::Read(base,ctx.r3.u32+28));
  if(ctx.r3.u32>=0x10000 && svr2011::Read(base,ctx.r3.u32+28)==0 &&
     svr2011::OpenUniverseRosterFromProfile(ctx,base,ctx.r3.u32)){
    // Native row 0 returns 0 after it handles the press and clears flag 0x10;
    // 1 means "not handled" and lets the fixed six-logo selector open.
    svr2011::Write(base,ctx.r3.u32+60,svr2011::Read(base,ctx.r3.u32+60)&~0x10u);ctx.r3.u64=0;return;
  }
  __imp__sub_824A5768(ctx,base);
}
REX_EXTERN(__imp__sub_824A6938);
REX_EXTERN(sub_8248AC48);
REX_HOOK_RAW(sub_824A6938){
  const auto parent=ctx.r3.u32;
  if(parent>=0x10000 && svr2011::Read(base,parent)==0x8201FF70 &&
     svr2011::Read(base,parent+28)==0x8201FEE8){
    auto layout=ctx;sub_8248AC48(layout,base);
    svr2011::profile_details=true;svr2011::profile_art_ui=layout.r3.u32;svr2011::profile_art_seen=true;svr2011::profile_brand_focused=svr2011::Read(base,parent+56)==0;
    // The details screen holds the Superstar at parent+284 (the list sets it
    // in 824A4AC0; opening details directly left it unset -> native logo).
    if(const auto id=svr2011::Read(base,parent+284);id<512){svr2011::profile_art_id=id;svr2011::CacheProfileHome(ctx,base,id);}
  }
  __imp__sub_824A6938(ctx,base);
}
REX_EXTERN(__imp__sub_824A4AC0);
REX_EXTERN(sub_8248AC58);
REX_HOOK_RAW(sub_824A4AC0){
  const auto screen=ctx.r3.u32;
  if(screen>=0x10000 && svr2011::Read(base,screen)==0x8201FE50){
    auto lookup=ctx;sub_8248AC58(lookup,base);
    svr2011::profile_details=false;svr2011::profile_art_ui=lookup.r3.u32;
    svr2011::profile_art_id=svr2011::Read(base,screen+284);svr2011::CacheProfileHome(ctx,base,svr2011::profile_art_id);
    svr2011::profile_art_seen=true;
  }
  __imp__sub_824A4AC0(ctx,base);

}
REX_EXTERN(__imp__sub_82493B98);
REX_HOOK_RAW(sub_82493B98){
  const auto root=ctx.r3.u32;
  svr2011::UniverseNativeEditorTick(ctx,base,root);
  __imp__sub_82493B98(ctx,base);
}

REX_EXTERN(__imp__sub_8274A458);
REX_EXTERN(__imp__sub_8274A190);
REX_EXTERN(__imp__sub_82749990);
REX_EXTERN(__imp__sub_82748978);
REX_EXTERN(__imp__sub_82746450);

namespace svr2011 {
namespace {
using HelpBuild=void (*)(PPCContext&,uint8_t*);
struct NativeHelpState {
  uint32_t object=0,id=0;
  UniverseEditorFooter footer=UniverseEditorFooter::None;
};
thread_local NativeHelpState compact_help, wide_help;

void BuildNativeHelp(PPCContext& ctx,uint8_t* base,NativeHelpState& state,HelpBuild build){
  const auto object=ctx.r3.u32;
  const auto id=Read(base,object+524);
  const auto previous=building_help;
  const auto previous_id=building_help_id;
  building_help=UniverseNativeEditorFooter();
  building_help_id=id;
  const auto footer=building_help;
  build(ctx,base);
  building_help=previous;
  building_help_id=previous_id;
  state={object,id,footer};
}

void RefreshNativeHelpBeforeDraw(PPCContext& ctx,uint8_t* base,NativeHelpState& state,HelpBuild build){
  // Both native renderers use the secondary interface, 16 bytes into the bar.
  const auto object=ctx.r3.u32-16;
  const auto id=Read(base,object+524);
  if(NativePreMatchHelp(id)){
    if(full_match_edit_target)PreviewSimulationSlot(base);
    UniverseMatchStakesPreviewFrame(ctx,base,object);
  }else UniverseMatchStakesPreviewClosed(object);
  if(id<=1)return;
  const auto footer=UniverseNativeEditorFooter();
  if(state.object!=object && footer==UniverseEditorFooter::None)return;
  if(state.object==object && state.id==id && state.footer==footer)return;
  auto call=ctx;
  call.r3.u64=object;
  BuildNativeHelp(call,base,state,build);
}
}
}

REX_HOOK_RAW(sub_8274A458){
  svr2011::BuildNativeHelp(ctx,base,svr2011::compact_help,__imp__sub_8274A458);
}
REX_HOOK_RAW(sub_8274A190){
  svr2011::BuildNativeHelp(ctx,base,svr2011::wide_help,__imp__sub_8274A190);
}
REX_HOOK_RAW(sub_82749990){
  svr2011::RefreshNativeHelpBeforeDraw(ctx,base,svr2011::compact_help,__imp__sub_8274A458);
  __imp__sub_82749990(ctx,base);
}
REX_HOOK_RAW(sub_82748978){
  svr2011::RefreshNativeHelpBeforeDraw(ctx,base,svr2011::wide_help,__imp__sub_8274A190);
  __imp__sub_82748978(ctx,base);
}
REX_HOOK_RAW(sub_82746450){
  const auto out=ctx.r5.u32;
  __imp__sub_82746450(ctx,base);
  if(ctx.r3.u32)svr2011::UniverseNativeEditorHelpSlots(base+out,8);
}

REX_EXTERN(__imp__sub_8251DA60);
REX_HOOK_RAW(sub_8251DA60){
 const auto item=ctx.r3.u32,ui=ctx.r4.u32;__imp__sub_8251DA60(ctx,base);
 const auto root=svr2011::Read(base,0x82EDE628);
 if(!root || svr2011::Read(base,root+56)!=6 || !item || !ui){svr2011::info_panel_ui=0;svr2011::info_panel_id=512;return;}
 const auto id=svr2011::Read(base,item+8);if(id>=512)return;
 auto native=ctx;native.r3.u64=id;native.r4.u64=1;sub_828B8038(native,base);
 const auto home=svr2011::UniverseRosterEffectiveHome(id,native.r3.u32);if(home>=3)return;
 svr2011::profile_native_home[id]=native.r3.u32;svr2011::info_panel_ui=ui;svr2011::info_panel_id=id;
 const auto flat=svr2011::Read(base,ui+8);if(flat)for(unsigned i=81;i<=86;++i)svr2011::Write(base,flat+i*256+196,i==81?0:1);
}

// The shared selection-brand accessor also drives ready-player badges and
// the large preview panels. Preserve its native result for game logic.
REX_EXTERN(__imp__sub_8263BCB0);
REX_HOOK_RAW(sub_8263BCB0){
 const auto saved=ctx;const auto id=ctx.r3.u32,caller=uint32_t(ctx.lr);
 __imp__sub_8263BCB0(ctx,base);
 svr2011::UniverseSelectionBrandQuery(saved,base,id,ctx.r3.u32,caller);
}

// Resolve the native READY badge before it enters the animated group.
REX_HOOK_RAW(sub_82733EF8){
 const auto id=ctx.r4.u32;
 const bool ready=uint32_t(ctx.lr)==0x82465C38;
 __imp__sub_82733EF8(ctx,base);
 if(ready && id<512){
  const auto home=svr2011::UniverseRosterEffectiveHome(id,ctx.r3.u32);
  if(home<2)ctx.r3.u64=home;
  else if(home==2 || home==svr2011::kRosterNone)ctx.r3.u64=2;
 }
}
REX_HOOK_RAW(sub_82735A20){
 const auto id=ctx.r4.u32;
 const bool ready=uint32_t(ctx.lr)==0x82465C30;
 __imp__sub_82735A20(ctx,base);
 if(ready && id<50){
  const auto home=svr2011::UniverseRosterEffectiveHome(id,ctx.r3.u32);
  if(home<2)ctx.r3.u64=home;
  else if(home==2 || home==svr2011::kRosterNone)ctx.r3.u64=2;
 }
}

REX_HOOK_RAW(sub_82465728){
 auto before=ctx;
 __imp__sub_82465728(ctx,base);
 svr2011::MainSelectionTrackReadyBadge(before,base,before.r3.u32,before.r4.u32);
}
