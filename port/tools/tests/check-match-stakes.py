"""Exercise match-card rules and result settlement without launching SVR2011."""
from pathlib import Path

PORT = Path(__file__).resolve().parents[2]
import subprocess
from tempfile import TemporaryDirectory

source_dir = (PORT / "src")
source = (source_dir / "universe_shows.cpp").read_text(encoding="utf8")
editor = (source_dir / "universe_native_editor.cpp").read_text(encoding="utf8")
editor_header = (source_dir / "universe_native_editor.h").read_text(encoding="utf8")
versus = (source_dir / "universe_menu.cpp").read_text(encoding="utf8")
stakes_header = (source_dir / "universe_match_stakes.h").read_text(encoding="utf8")


def extract(first, last):
    return source[source.index(first):source.index(last)]


fixture = r"""
#include "universe_rankings.h"
#include "universe_result_model.h"
#include "universe_card_limits.h"
#include "universe_title_booking_model.h"
#include <cassert>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <span>
#include <string_view>
#include <map>
#include <optional>
#include <tuple>
namespace svr2011 {
struct UniverseMatchStakesPopup {
 std::vector<std::string> rows;
 uint32_t focus=0;
 std::string notice;
};
struct PPCContext {
 union Register {uint64_t u64; uint32_t u32;};
 Register r1{},r3{},r4{};
};
constexpr uint32_t kRecord=88;
std::vector<uint32_t> settled;
uint32_t Universe(uint8_t*){return 1024;}
void sub_825B7EB0(PPCContext& ctx,uint8_t* b){settled.push_back(b[ctx.r3.u32+1]);}
"""

menu_fixture = r"""
std::array<UniverseRankEntry,14> holders{};
ManualResultLease CaptureManualResult(PPCContext&,uint8_t*,uint32_t slot){return {true,150,1,0,slot,1024};}
bool UniversePpvNativeRoadEvent(uint8_t*){return false;}
uint32_t StakesHosts(const ManualResultLease&){return 3;}
uint32_t fixture_brand=0;
uint32_t locked_brand=3;
UniverseRankEntry UniverseManualTopChallenger(PPCContext&,uint8_t*,uint32_t,uint32_t){return {512,512};}
bool UniverseBrandHasEarnedShot(PPCContext&,uint8_t*,uint32_t title,uint32_t brand){return title==5 && locked_brand==brand;}
uint32_t UniverseTitleRosterHome(PPCContext&,uint8_t*,uint32_t){return fixture_brand;}
uint32_t UniverseTitleOwningBrands(uint32_t title){return title==0 || title==5 || title==2?3:0;}
UniverseRankEntry UniverseTitleHolderIds(PPCContext&,uint8_t*,uint32_t title){return holders[title];}
bool UniverseTitleRosterAllows(PPCContext&,uint8_t*,uint32_t,uint32_t){return true;}
bool UniverseTitlePairAllows(PPCContext&,uint8_t*,uint32_t a,uint32_t b,uint32_t){return a!=b;}
bool teams_registrable=true;
bool UniverseCanRegisterChampionshipTeam(uint8_t*,uint32_t,uint32_t){return teams_registrable;}
bool UniverseRegisterChampionshipTeam(PPCContext&,uint8_t*,uint32_t,uint32_t){return teams_registrable;}
bool UniverseAwardPlayedContender(PPCContext&,uint8_t*,uint32_t,UniverseRankEntry){return true;}
UniverseRankOrder registered_teams{{50,52},{51,53}};
UniverseRankOrder UniverseRosterEligibleTagPairs(PPCContext&,uint8_t*,uint32_t){return registered_teams;}
bool UniverseTitleVacant(PPCContext&,uint8_t*,uint32_t title){return holders[title][0]>=512;}
std::string UniverseTitleName(PPCContext&,uint8_t*,uint32_t title){return std::to_string(title);}
std::string UniverseTitlePersonName(PPCContext&,uint8_t*,uint32_t id){return id==50?"WADE BARRETT":"STONE COLD";}
std::string UniverseEditorChampionshipLabel(std::string name){return name;}
"""

route_fixture = r"""
uint32_t Read(const uint8_t* b,uint32_t a){
 if(a==0x82EDE630)return 4096;
 if(a==0x82EDE628)return 128;
 return uint32_t(b[a])<<24 | uint32_t(b[a+1])<<16 | uint32_t(b[a+2])<<8 | b[a+3];
}
void Write(uint8_t* b,uint32_t a,uint32_t value){
 for(unsigned i=0;i<4;++i)b[a+i]=uint8_t(value>>(24-i*8));
}
unsigned native_preview_count=4;
void sub_828B3E88(PPCContext& ctx,uint8_t*){ctx.r3.u64=ctx.r3.u32==118?1:0;}
void sub_825B66C0(PPCContext& ctx,uint8_t* b){
 std::memset(b+ctx.r3.u32,0,kRecord);
}
void sub_825B8618(PPCContext& ctx,uint8_t* b){
 assert(ctx.r4.u32==4096);
 auto* record=b+ctx.r3.u32;
 record[17]=23; record[19]=2; record[20]=9;
 ctx.r3.u64=native_preview_count;
}

"""

persistence_fixture = r"""
#define REXLOG_WARN(...)
#define REXLOG_ERROR(...)
#define REXLOG_INFO(...)
#define UNIVERSE_LOG_INFO(...)
struct SavedCardOrder;
std::recursive_mutex g_mutex;
std::filesystem::path g_file,g_save;
uint64_t fixture_save_hash=123;
uint64_t UniverseCachedSaveHash(const std::filesystem::path&){return fixture_save_hash;}
int Show(uint32_t id){return id==1?0:-1;}
struct UniverseProtectedCard {
 std::array<uint8_t,kUniversePpvMax*kRecord> data{};
 unsigned count=1,extra_address=0,address=100,native_count=3,expanded=0;
 int weekly_slot=0;
 std::array<uint8_t,4*88> extras{};
 bool preserve_prepared=false;
};
UniverseProtectedCard native_card;
std::map<std::pair<uint32_t,uint32_t>,UniverseProtectedCard> completed_cards;
UniverseProtectedCard ReadResultCard(uint8_t*,uint32_t,uint32_t,uint32_t){return native_card;}
void RestorePlayedCard(uint8_t*,const UniverseProtectedCard& card){native_card=card;}
UniverseProtectedCard ReadJournalCard(uint8_t*,const SavedCardOrder&);
void ResizeJournalWeeklyCard(UniverseProtectedCard& card,uint32_t count){card.count=count;}
bool UniversePpvJournalCard(uint8_t*,uint32_t day,uint32_t requested,uint32_t& address,uint32_t& count){
 assert(day==150 && requested==3);
 address=220;
 count=requested;
 return true;
}
uint32_t SideIndex(uint32_t i,uint32_t n,uint32_t count){return i+1==n?count-1:i;}
bool fixture_tournament=false;
std::string UniverseTournamentCardLabel(uint32_t,uint32_t,const uint8_t*){
 return fixture_tournament?"KING OF THE RING":"";
}
"""

footer_fixture = (
    editor_header[editor_header.index("enum class UniverseEditorFooter"):editor_header.index("};", editor_header.index("enum class UniverseEditorFooter"))+2]
    + "\nenum class Page {Idle,Options,RosterPicker};\nPage page=Page::Idle;\nbool editing_dummy=false;"
    + "\nstruct {bool load() const { return editing_dummy; }} editing;\nbool options_checkboxes=false;\n"
    + editor[editor.index("constexpr uint16_t help_text_id="):editor.index("bool save_appearance_after_booking=")]
    + editor[editor.index("constexpr uint16_t kEntranceOnCaption="):editor.index("void UniverseNativeEditorOpen(")]
)

versus_fixture = r"""
#define REX_EXTERN(name) void name(PPCContext&,uint8_t*)
#define REX_HOOK_RAW(name) void name(PPCContext& ctx,uint8_t* base)
void Float(uint8_t* b,uint32_t address,float value){
 uint32_t bits;
 std::memcpy(&bits,&value,4);
 Write(b,address,bits);
}
std::string UniverseUiText(const std::string& text){return text;}
std::string GameString(PPCContext&,uint8_t*,uint32_t){return {};}
uint32_t stakes_banner=12000;
constexpr uint32_t kMaxVsNodes=12, kVsNodeBytes=256;
std::vector<std::string> drawn_captions;
"""
versus_fixture += versus[versus.index("namespace {\nfloat ReadFloat("):versus.index("REX_HOOK_RAW(sub_823D4008){")]
versus_fixture += r"""
void __imp__sub_823CE528(PPCContext& c,uint8_t* b){
 const auto group=c.r4.u32;
 auto element=Read(b,group+112);
 for(unsigned i=0;i<Read(b,group+76);++i,element+=256){
  if(Read(b,element+196))continue;
  const auto text=Read(b,element+216);
  if(text)drawn_captions.emplace_back(reinterpret_cast<char*>(b+text));
 }
}
"""

played_result_fixture = r"""
unsigned native_result_calls=0, post_result_calls=0, new_title_calls=0, vacant_title_calls=0;
bool finish_native_result=true;
void __imp__sub_825B2710(PPCContext& ctx,uint8_t* b){
 ++native_result_calls;
 if(finish_native_result)b[1024+3]=2;
 ctx.r3.u64=finish_native_result;
}
void SettlePlayedNewTitle(PPCContext&,uint8_t*,uint32_t){++new_title_calls;}
void UniverseTitleSettleManualResult(PPCContext&,uint8_t*,uint32_t){++vacant_title_calls;}
void UniverseResultWritten(uint8_t*,uint32_t,uint32_t,uint32_t,bool,uint32_t){++post_result_calls;}
void AwardStakesResult(PPCContext&,uint8_t*,const StakesResult&){}
"""
tests = r"""
}
using namespace svr2011;
int main(int argc,char** argv){
 assert(argc==2);
 help_strings_guest=1;
 building_help=UniverseEditorFooter::MatchStakes;
 const std::array<uint8_t,20> native_footer{0xAF,0xDB,0,4,0xAF,0xDA,0,5,0xAF,0xD9,0xAF,0xE5,0,0,0,16};
 auto footer=native_footer;
 building_help_id=2100;
 assert(!UniverseNativeEditorHelpSlots(footer.data(),3) && footer==native_footer);
 building_help_id=82;
 footer[11]=0xE6;
 assert(UniverseNativeEditorHelpSlots(footer.data(),3));
 assert(std::equal(footer.begin(),footer.begin()+10,native_footer.begin()) && footer[15]==5);
 assert((uint16_t(footer[10])<<8|footer[11])==help_text_id+EntranceOnAndStakesText);
 footer=native_footer;
 building_help_id=85;
 assert(UniverseNativeEditorHelpSlots(footer.data(),3));
 assert((uint16_t(footer[10])<<8|footer[11])==help_text_id+EntranceOffAndStakesText);
 std::array<uint8_t,32> wide_footer;
 wide_footer.fill(0xFF);
 std::copy_n(native_footer.begin(),12,wide_footer.begin());
 wide_footer[11]=0xE6;
 building_help_id=82;
 assert(UniverseNativeEditorHelpSlots(wide_footer.data(),8));
 assert(wide_footer[11]==0xE5);
 assert((uint16_t(wide_footer[14])<<8|wide_footer[15])==help_text_id+MatchStakesText);
 assert(!UniverseMatchStakesAvailable());
 UniverseMatchStakesRequest();
 assert(!UniverseMatchStakesHoldsInput());
 stakes_screen=1;stakes_last_frame=std::chrono::steady_clock::now();
 assert(UniverseMatchStakesAvailable());
 stakes_tournament_locked=true;
 UniverseMatchStakesRequest();
 assert(!UniverseMatchStakesAvailable() && !UniverseMatchStakesHoldsInput());
 stakes_tournament_locked=false;
 UniverseMatchStakesRequest();
 assert(stakes_request && UniverseMatchStakesHoldsInput());
 stakes_request=false;
 stakes_draft.options={{},{StakesKind::Contender,5}};
 stakes_draft.card.active=true;
 stakes_draft.popup.rows={"KEEP CURRENT STAKES","#1 CONTENDER"};

 UniverseMatchStakesInput(1,false,false);
 assert(UniverseMatchStakesMenu().focus==1);
 UniverseMatchStakesInput(0,true,false);
 assert(UniverseMatchStakesMenu().rows.empty() && UniverseMatchStakesHoldsInput());
 assert(stakes_pending && stakes_pending->title==5);
 stakes_pending.reset();
 stakes_draft={};
 UniverseMatchStakesInputReleased();
 assert(!UniverseMatchStakesHoldsInput());
 stakes_draft.options={{},{StakesKind::Contender,5}};
 UniverseMatchStakesInput(1,false,true);
 assert(!stakes_pending && stakes_draft.options.empty());
 stakes_last_frame-=std::chrono::seconds(1);
 assert(!UniverseMatchStakesAvailable() && !UniverseMatchStakesHoldsInput());
 assert(SinglesStakesRule(0,2) && SinglesStakesRule(0x0D,3) && SinglesStakesRule(0x0E,4));
 assert(!SinglesStakesRule(3,4));
 const std::array<uint32_t,4> fatal{0,1,2,3};
 const std::array<uint32_t,6> six{0,1,2,3,4,5},trios{0,0,0,1,1,1};
 assert(StakesMatchFormat(0x50,fatal) && StakesMatchFormat(0x27,six) && StakesMatchFormat(0x35,six));
 assert(!StakesMatchFormat(0x08,trios) && !StakesMatchFormat(0x18,six));
 assert(TagStakesRule(3,4) && !TagStakesRule(0x0E,4));
 const std::array<uint32_t,4> people{50,51,52,53};
 const std::array<uint32_t,4> team_ids{1,2,1,2},wrong_teams{1,2,3,4};
 std::array<UniverseRankEntry,2> pairs;
 assert(StakesMatchFormat(0x50,team_ids));
 assert(TagStakesPairs(people,team_ids,pairs));
 assert(pairs[0]==UniverseRankKey(50,52) && pairs[1]==UniverseRankKey(51,53));
 assert(!TagStakesPairs(people,wrong_teams,pairs));
 uint8_t booked[88]{};
 booked[0]=3;booked[2]=4;
 for(unsigned i=0;i<4;++i){booked[17+i*12]=uint8_t(people[i]);booked[19+i*12]=uint8_t(team_ids[i]);}
 std::array<uint32_t,6> preview{},side{};
 unsigned visible=0;
 assert(ReadBookedStakesLineup(booked,visible,preview,side) && visible==4);
 assert(preview[2]==52 && side[2]==1);
 booked[29]=50;
 assert(!ReadBookedStakesLineup(booked,visible,preview,side));
 PPCContext ctx;ctx.r1.u64=1024;
 {
  uint8_t page[17000]{};
  constexpr uint32_t ui=512,group=7100,nodes=8192,native_font=9900;
  constexpr uint32_t title=nodes+256,format=nodes+512,left=nodes+768,right=nodes+1024,vs=nodes+1280;
  Write(page,128+104,ui);
  Write(page,group+76,6);Write(page,group+112,nodes);Float(page,group+132,1.f);
  const auto native_node=[&](uint32_t node,const char* name,uint32_t caption,const char* text,float y){
   std::memcpy(page+node+96,name,std::strlen(name)+1);
   std::memcpy(page+caption,text,std::strlen(text)+1);
   Write(page,node+216,caption);
   Write(page,node+192,native_font);Write(page,native_font+4,1);
   Float(page,node+4,330.f);Float(page,node+8,y);Float(page,node+16,1.f);Float(page,node+20,1.f);
  };
  native_node(title,"font000_champ",10100,"MILLION DOLLAR CHAMPIONSHIP",213.f);
  native_node(format,"font000_sub",10200,"ONE ON ONE",230.f);
  native_node(left,"font000_lname",10300,"WADE BARRETT",252.f);
  native_node(right,"font000_rname",10400,"STONE COLD",252.f);
  native_node(vs,"font000_vs",10500,"VS.",252.f);
  Write(page,format+196,1);
  stakes_screen=1;stakes_last_frame=std::chrono::steady_clock::now();
  const auto render=[&]{
   drawn_captions.clear();
   auto draw=ctx;draw.r3.u64=ui;draw.r4.u64=group;
   sub_823CE528(draw,page);
  };
  stakes_banner_revision=6;
  std::array<uint8_t,kRecord> entry{};
  entry[2]=2;
  entry[17]=50;entry[29]=51;entry[31]=1;
  PublishStakesBanner(ctx,page,{StakesKind::Contender,9},entry.data());
  assert(UniverseMatchStakesFallbackBanner().suffix==" #1 CONTENDER");
  UniverseMatchStakesNativeBannerDrawn(6);
  assert(UniverseMatchStakesFallbackBanner().edited);
  UniverseMatchStakesNativeBannerDrawn(7);
  assert(!UniverseMatchStakesFallbackBanner().edited);
  stakes_native_banner_at-=std::chrono::milliseconds(200);
  assert(UniverseMatchStakesFallbackBanner().stipulation=="ONE ON ONE");
  render();
  assert((drawn_captions==std::vector<std::string>{"WADE BARRETT VS. STONE COLD #1 CONTENDER","9"}));
  stakes_preview_banner={"MILLION DOLLAR CHAMPIONSHIP",{},0,true};
  render();
  assert((drawn_captions==std::vector<std::string>{"MILLION DOLLAR CHAMPIONSHIP","ONE ON ONE"}));
  stakes_preview_banner={{},{},0,true};
  render();
  assert((drawn_captions==std::vector<std::string>{"WADE BARRETT","STONE COLD","VS."}));
  assert(!Read(page,title+196) && Read(page,format+196)==1 && Read(page,left+216)==10300);
  std::memset(page+title+96,0,48); // theme with no pre-existing championship slot
  Write(page,title+196,1);
  stakes_preview_banner={"MILLION DOLLAR CHAMPIONSHIP",{},0,true};
  render();
  assert((drawn_captions==std::vector<std::string>{"ONE ON ONE","MILLION DOLLAR CHAMPIONSHIP"}));
  stakes_preview_banner={{},{},13,true};
  assert(!UniverseMatchStakesFallbackBanner().edited);
  render();
  assert((drawn_captions==std::vector<std::string>{"TRIPLE THREAT"}));
  PublishStakesBanner(ctx,page,{StakesKind::Contender,9},entry.data(),BookedStakesKey{24,4,6});
  UniverseMatchStakesLeavePreview(true);
  assert((launching_stakes==BookedStakesKey{24,4,6}));
  assert(!UniverseMatchStakesPreviewBanner().edited && !UniverseMatchStakesFallbackBanner().edited);
  UniverseMatchStakesPreviewClosed(1);
  assert((launching_stakes==BookedStakesKey{24,4,6}));
 }
 uint8_t selector[20000]{};
std::array<uint8_t,kRecord> original{}, full_preview{};
 original[0]=5; original[1]=7; original[3]=1; original[6]=9;
 Write(selector,4096,12);
 assert(FullCardPreviewRecord(ctx,selector,original,full_preview));
 assert(full_preview[0]==12 && full_preview[1]==7 && full_preview[2]==4);
 assert(full_preview[3]==1 && full_preview[6]==9);
 assert(full_preview[17]==23 && full_preview[19]==2 && full_preview[20]==9);
 const auto previous_preview=full_preview;
 native_preview_count=1;
 assert(!FullCardPreviewRecord(ctx,selector,original,full_preview));
 native_preview_count=4;
 Write(selector,4096,118);
 assert(!FullCardPreviewRecord(ctx,selector,original,full_preview));
 assert(full_preview==previous_preview);
 Write(selector,4096,0);
 constexpr uint32_t selector_manager=4096;
 selector[1024+3]=1;
 const auto lineup=[&](uint32_t rule,unsigned count){
  auto* record=selector+1024;
  record[0]=uint8_t(rule);record[2]=uint8_t(count);
  Write(selector,selector_manager,rule);
  for(unsigned i=0;i<6;++i){
   const auto member=selector_manager+120+i*204;
   Write(selector,member,i<count?people[i]:512);
   Write(selector,member+4,i<count?1:0);
   Write(selector,member+12,i<count?team_ids[i]:0);
  }
  for(unsigned i=0;i<count;++i){
   record[17+12*i]=uint8_t(people[i]);record[19+12*i]=uint8_t(team_ids[i]);
  }
 };
 const auto lists=[&](StakesKind kind,uint32_t title){
  StakesSelection draft;
  PopulateMatchStakes(ctx,selector,0,draft);
  return std::find(draft.options.begin(),draft.options.end(),StakesChoice{kind,title})!=draft.options.end();
 };
 holders.fill({512,512});
 holders[0]={50,512};holders[5]={61,512};
 fixture_tournament=true;
 StakesSelection tournament;
 assert(!PopulateMatchStakes(ctx,selector,0,tournament) && tournament.options.empty());
 fixture_tournament=false;
 lineup(0,2);
 assert(lists(StakesKind::Championship,0));
 Write(selector,selector_manager+120,61);
 assert(!lists(StakesKind::Championship,0) && lists(StakesKind::Championship,5));
 lineup(0,2);
 assert(lists(StakesKind::Contender,5) && !lists(StakesKind::Contender,0));
 const BookedStakesKey duplicate{150,1,1};
 auto saved_card=native_card;
 auto other=selector+1024;
 native_card.count=2;
 booked_stakes[duplicate].choice={StakesKind::Contender,5};
 std::memcpy(booked_stakes[duplicate].record.data(),other,kRecord);
 std::memcpy(native_card.data.data()+kRecord,other,kRecord);
 assert(!lists(StakesKind::Contender,5));
 native_card.data[kRecord+3]=2;
 assert(lists(StakesKind::Contender,5));
 booked_stakes.erase(duplicate);
 native_card=saved_card;
 locked_brand=0;
 assert(!lists(StakesKind::Contender,5));
 StakesSelection locked;
 PopulateMatchStakes(ctx,selector,0,locked);
 assert(locked.popup.notice=="5: EARNED TITLE SHOT PENDING FOR THIS BRAND.");
 fixture_brand=1;
 assert(lists(StakesKind::Contender,5));
 fixture_brand=0;locked_brand=3;
 const auto has_match_label=[&](const char* label){
  StakesSelection draft;
  PopulateMatchStakes(ctx,selector,0,draft);
  return std::find(draft.popup.rows.begin(),draft.popup.rows.end(),label)!=draft.popup.rows.end();
 };
 selector[1024+5]=kNativeContenderChallenge;
 assert(has_match_label("NORMAL MATCH") && !has_match_label("NON-TITLE MATCH"));
 selector[1024+4]=1;
 assert(has_match_label("NON-TITLE MATCH") && !has_match_label("NORMAL MATCH"));
 const auto card_edit=CaptureManualResult(ctx,selector,0);
 StakesSelection staged_edit;
 staged_edit.card=card_edit;
 preview_stakes_edit=PreviewStakesEdit{staged_edit,{StakesKind::NonTitle}};
 assert(has_match_label("NON-TITLE MATCH")); // Removing a saved title stays valid at SAVE.
 selector[1024+4]=0;
 assert(has_match_label("NORMAL MATCH"));    // Removing a saved contender match also stays valid.
 preview_stakes_edit.reset();
 selector[1024+4]=0;
 selector[1024+5]=4;
 holders[5]={512,512};
 assert(lists(StakesKind::Championship,5));
 lineup(3,4);
 holders[2]={50,52};
 assert(lists(StakesKind::Championship,2) && !lists(StakesKind::Contender,2));
 holders[2]={50,51};
 assert(!lists(StakesKind::Championship,2) && !lists(StakesKind::Contender,2));
 holders[2]={61,62};
 assert(lists(StakesKind::Contender,2));
 ActiveStakes eligible;
 eligible.card={true,150,1,0,0,1024};
 eligible.choice={StakesKind::Contender,2};
 eligible.participants={50,52,51,53,512,512};
 eligible.teams={UniverseRankKey(50,52),UniverseRankKey(51,53)};
 assert(ActiveStakesEligible(ctx,selector,eligible,4));
 registered_teams.clear();
 assert(lists(StakesKind::Contender,2) && ActiveStakesEligible(ctx,selector,eligible,4));
 fixture_brand=1;
 assert(lists(StakesKind::Contender,2) && ActiveStakesEligible(ctx,selector,eligible,4));
 fixture_brand=0;
 assert(AwardBookedContender(ctx,selector,2,UniverseRankKey(51,53)));
 teams_registrable=false;
 assert(!lists(StakesKind::Contender,2) && !ActiveStakesEligible(ctx,selector,eligible,4));
 assert(!AwardBookedContender(ctx,selector,2,UniverseRankKey(51,53)));
 teams_registrable=true;
 eligible.choice={StakesKind::Championship,2};
 assert(!ActiveStakesEligible(ctx,selector,eligible,4));
 holders[2]={50,52};
 assert(ActiveStakesEligible(ctx,selector,eligible,4));
 fixture_brand=2;
 assert(!ActiveStakesEligible(ctx,selector,eligible,4));
 fixture_brand=0;
 holders[2]={512,512};
 assert(lists(StakesKind::Championship,2));
 WriteBookedStakes(selector+1024,{StakesKind::Contender,2},15);
 auto* pending=selector+1024;
 assert(pending[1]==2 && !(pending[4]&1) && pending[5]==kNativeContenderChallenge);
 WriteBookedStakes(pending,{StakesKind::Championship,2},15);
 assert(pending[1]==2 && (pending[4]&1) && pending[5]==15);
 WriteBookedStakes(pending,{StakesKind::NonTitle},15);
 assert(pending[1]==255 && !(pending[4]&1) && pending[5]==4 && pending[2]==4 && pending[3]==1);
 uint8_t memory[1024]{};
 auto* record=memory+128;
 ManualResultLease card{true,150,5,0,11,128};
 assert(!SameCard(card,ManualResultLease{true,150,5,0,10,128}));
 assert(!SameCard(card,ManualResultLease{true,151,5,0,11,128}));
 for(auto winner:{50,51,-1,-2}){
  record[1]=4;record[2]=2;record[3]=1;record[4]=1;record[5]=8;
  record[17]=50;record[29]=51;
  record[21]=winner<0?5:winner==50?1:2;
  record[33]=winner<0?5:winner==51?1:2;
  active_stakes={card,{StakesKind::WinnerTakesAll,0,5},{50,51,512,512,512,512}};
  const auto prepared=PrepareStakesResult(ctx,memory,card);
  assert(record[1]==0 && (record[4]&1));
  record[3]=winner==-2?1:2;
  settled.clear();
  assert(FinishStakesResult(ctx,memory,card,prepared)==(winner!=-2));
  if(winner>=0)assert(settled==std::vector<uint32_t>({0,5}));
  else assert(settled.empty());
  if(winner==-2)assert(record[1]==4 && record[4]==1 && record[5]==8);
 }
 auto contender=ActiveStakes{card,{StakesKind::Contender,5},{50,51,512,512,512,512}};
 active_stakes=contender;
 record[3]=1;
 const auto prepared=PrepareStakesResult(ctx,memory,card);
 record[3]=2;record[29]=52;
 assert(!FinishStakesResult(ctx,memory,card,prepared) && record[1]==4);
 record[29]=51;record[3]=1;
 active_stakes=contender;
 const auto replay=PrepareStakesResult(ctx,memory,card);
 record[3]=2;
 assert(FinishStakesResult(ctx,memory,card,replay));
 assert(record[1]==255 && !(record[4]&1) && record[5]==4);
 BookedStakes visual_stakes{{StakesKind::Contender,5}};
 std::memcpy(visual_stakes.record.data(),record,88);
 visual_stakes.record[1]=5;
 visual_stakes.record[3]=1;
 visual_stakes.record[5]=kNativeContenderChallenge;
 assert(CompletedContenderMatches(visual_stakes,record));
 record[29]=52;
 assert(!CompletedContenderMatches(visual_stakes,record));
 g_file=std::filesystem::path(argv[1])/"test-save"/"shows.bin";
 const BookedStakesKey key{150,1,0};
 BookedStakes stored{{StakesKind::Contender,5}};
 record[29]=51;record[3]=1;
 std::memcpy(stored.baseline.data(),record,88);
 stored.record=stored.baseline;
 stored.record[29]=52;
 WriteBookedStakes(stored.record.data(),stored.choice,4);
 booked_stakes[key]=stored;
 const BookedStakesKey earned{149,1,0};
 pending_contender_awards[earned]={5,UniverseRankKey(60)};
 pending_contender_awards[key]={5,UniverseRankKey(50)};
 assert(SaveBookedStakes(150));
 booked_stakes.clear();
 std::memcpy(native_card.data.data(),stored.baseline.data(),88);
 LoadBookedStakes(memory,150);
 assert(booked_stakes.contains(key) && native_card.preserve_prepared && native_card.data[29]==52);
 assert(pending_contender_awards.contains(earned) && pending_contender_awards[earned].winner==UniverseRankKey(60));
 assert(!pending_contender_awards.contains(key));
 assert(SaveBookedStakes(151));
 pending_contender_awards.clear();
 LoadBookedStakes(selector,151);
 assert(pending_contender_awards.contains(earned));
 settled_stakes={128,5};
 assert(!UniverseMatchStakesSuppressSecondSettlement(128,5,0x100));
 assert(!UniverseMatchStakesSuppressSecondSettlement(130,5,0x825AAD20));
 assert(UniverseMatchStakesSuppressSecondSettlement(128,5,0x825AAD20));
 assert(!UniverseMatchStakesSuppressSecondSettlement(128,5,0x825AAD20));
 assert(native_card.data[1]==5 && native_card.data[5]==kNativeContenderChallenge);
 assert(SaveBookedStakes(150)); // replace the previous journal atomically
 booked_stakes.clear();
 native_card.data[29]=72;
 LoadBookedStakes(memory,150);
 assert(booked_stakes.empty() && native_card.data[29]==72);
 booked_stakes.clear();
 pending_contender_awards.clear();
 native_card={};
 native_card.count=3;
 for(uint8_t i=0;i<3;++i){
  auto* record=native_card.data.data()+i*88;
  record[1]=255;
  record[2]=2;
  record[3]=1;
  record[17]=uint8_t(10+i);
  record[29]=uint8_t(20+i);
 }
 const auto initial=native_card.data;
 auto ordered=initial;
 std::memcpy(ordered.data()+88,initial.data()+176,88);
 std::memcpy(ordered.data()+176,initial.data()+88,88);
 saved_card_order=SavedCardOrder{150,1,3,3,initial,ordered};
 assert(SaveBookedStakes(150));
 saved_card_order.reset();
 LoadBookedStakes(memory,150);
 assert(saved_card_order && native_card.data==ordered);
 // Restart from a save made before booking the expanded show and its edits.
 native_card.data={};
 native_card.count=2;
 native_card.native_count=2;
 ordered[17]=78;
 BookedStakes edited{{StakesKind::Championship,4}};
 std::memcpy(edited.record.data(),ordered.data(),88);
 std::memcpy(edited.baseline.data(),initial.data(),88);
 WriteBookedStakes(edited.record.data(),edited.choice,4);
 std::memcpy(ordered.data(),edited.record.data(),88);
 booked_stakes[key]=edited;
 saved_card_order=SavedCardOrder{150,1,3,2,initial,ordered};
 assert(SaveBookedStakes(150));
 saved_card_order.reset();
 fixture_save_hash=124;
 LoadBookedStakes(memory,150);
 assert(!saved_card_order && native_card.data[3]==0);
 fixture_save_hash=123;
 LoadBookedStakes(memory,150);
 assert(saved_card_order && native_card.count==3 && native_card.data==ordered && booked_stakes.at(key).choice.title==4);
 // Replay a journal written before the whole-card snapshot and the
 // revalidation entry were updated together.
 booked_stakes[key].choice={StakesKind::NonTitle};
 WriteBookedStakes(booked_stakes[key].record.data(),booked_stakes[key].choice,4);
 assert(SaveBookedStakes(150));
 booked_stakes.clear();
 saved_card_order.reset();
 native_card.data={};
 LoadBookedStakes(memory,150);
 assert(saved_card_order && saved_card_order->ordered[1]==255);
 assert(native_card.data[1]==255 && booked_stakes.at(key).choice.kind==StakesKind::NonTitle);
 booked_stakes[key]=edited;
 saved_card_order->ordered=ordered;
 assert(SaveBookedStakes(150));
 LoadBookedStakes(memory,150);
 // Preserve a native finish when the corresponding match is still in place.
 native_card.expanded=3;
 native_card.data[3]=2;
 LoadBookedStakes(memory,150);
 assert(saved_card_order && native_card.data[3]==2 && native_card.data[17]==78);
 native_card.data=initial;
 native_card.data[3]=2;
 saved_card_order.reset();
 LoadBookedStakes(memory,150);
 assert(!saved_card_order && native_card.data[3]==2 && native_card.data[105]==11);
 // A regenerated PPV can be a different size, including from a changed roster.
 native_card.data={};
 native_card.address=101;
 native_card.count=6;
 native_card.weekly_slot=-1;
 native_card.native_count=6;
 booked_stakes.clear();
 saved_card_order=SavedCardOrder{150,5,3,6,initial,ordered};
 assert(SaveBookedStakes(150));
 saved_card_order.reset();
 LoadBookedStakes(memory,150);
 assert(saved_card_order && native_card.count==3 && native_card.address==220 && native_card.data==ordered);
 // A second dispatcher call cannot reach native result writing or
 // side effects after the first call completes the compact card.
 uint8_t result_memory[26000]{};
 auto* live=result_memory+1024;
 std::memset(live,0,kRecord);
 Write(result_memory,1024+23696,150);
 live[3]=1;
 PPCContext result_ctx;
 result_ctx.r3.u64=5;manual_result_dispatcher=0x8232A064;
 sub_825B2710(result_ctx,result_memory);
 assert(live[3]==2 && native_result_calls==1 && post_result_calls==1 && vacant_title_calls==1);
 assert(!UniverseAlreadySettledPlayedTitle(result_memory,1024,13,0x825AAD20));
 assert(UniverseAlreadySettledPlayedTitle(result_memory,1024,13,0x825AAD20));
 result_ctx.r3.u64=5;manual_result_dispatcher=0x825AAD00;
 sub_825B2710(result_ctx,result_memory);
 assert(result_ctx.r3.u32==1 && native_result_calls==1 && post_result_calls==1 && new_title_calls==1);
 assert(UniverseSuppressPlayedRankingReplay(5,0x825B5C64));
 assert(!UniverseSuppressPlayedRankingReplay(4,0x825B5C64));
 assert(!UniverseSuppressPlayedRankingReplay(5,0x100));
 replayed_manual_slot.reset();
 assert(UniverseAlreadySettledPlayedTitle(result_memory,1024,13,0x825AAD20));
 assert(!UniverseAlreadySettledPlayedTitle(result_memory,1024,12,0x825AAD20)); // A distinct belt still settles.
 live[3]=1;finish_native_result=false;
 result_ctx.r3.u64=5;sub_825B2710(result_ctx,result_memory);
 assert(live[3]==1 && native_result_calls==2);
 finish_native_result=true;
 result_ctx.r3.u64=5;sub_825B2710(result_ctx,result_memory);
 assert(native_result_calls==3 && !UniverseAlreadySettledPlayedTitle(result_memory,1024,13,0x825AAD20));
 assert(UniverseAlreadySettledPlayedTitle(result_memory,1024,13,0x825AAD20));
 Write(result_memory,1024+23696,151);
 assert(!UniverseAlreadySettledPlayedTitle(result_memory,1024,13,0x825AAD20));

 std::array<uint8_t,kRecord> edited_lineup{};
 edited_lineup[2]=2;edited_lineup[17]=50;edited_lineup[29]=51;edited_lineup[31]=1;
 holders[5]={52,512};
 assert(FullEditStakesRemovalNotice(result_ctx,memory,edited_lineup.data(),{StakesKind::Championship,5})==
        "TITLE REMOVED: THE DEFENDING CHAMPION IS NOT IN THE MATCH.");
 edited_lineup[0]=0x18;
 assert(FullEditStakesRemovalNotice(result_ctx,memory,edited_lineup.data(),{StakesKind::Contender,5})==
        "#1 CONTENDER REMOVED: THIS MATCH TYPE IS INELIGIBLE.");
 assert(FullEditStakesRemovalNotice(result_ctx,memory,edited_lineup.data(),{StakesKind::Championship,5})==
        "TITLE REMOVED: THIS MATCH TYPE IS INELIGIBLE.");

 std::cout<<"PASS: played result and belt replay guard, Full Edit removal notices, match-card restart replay, save-hash isolation, native result preservation, VS banner fallback and native draw handshake, live VS title, title removal and contender captions, compact native footer, VS lineup eligibility, autosave reload and stale-card protection, selector shortcut, completed contender label, confirm, back, input release, 1v1, triple threat, fatal four-way, tag sides, both double-title winners, draw, incomplete and mismatched results\n";
}
"""

with TemporaryDirectory(prefix="match-stakes-check-") as scratch:
    scratch = Path(scratch).resolve()
    cpp = scratch / "check.cpp"
    cpp.write_text(
        fixture
        + stakes_header[stakes_header.index("struct UniverseMatchStakesBanner {"):
                        stakes_header.index("void UniverseMatchStakesPreviewFrame(")]
        + extract("struct ManualResultLease", "void ResetMatchStakes();")
        + extract("struct StakesSelection", "struct SavedCardOrder")
        + menu_fixture
        + route_fixture
        + persistence_fixture
        + extract("struct SavedCardOrder", "UniverseProtectedCard ReadJournalCard(")
        + "UniverseProtectedCard ReadJournalCard(uint8_t*,const SavedCardOrder&){return native_card;}\n"
        + extract("struct CardPreviewEdit", "std::optional<StakesChoice> FindBookedStakes(")
        + extract("bool CompletedContenderMatches(", "void ResetMatchStakes(){")
        + extract("bool TagStakesRule(", "void PublishStakesBanner(")
        + extract("bool ActiveStakesEligible(", "ActiveStakes ReadActiveStakes(PPCContext& ctx")
        + extract("StakesResult PrepareStakesRecord(", "void AwardStakesResult(PPCContext& ctx")
        + extract("bool AwardBookedContender(", "void AwardStakesResult(PPCContext&,")
        + extract("UniverseMatchStakesPopup UniverseMatchStakesMenu(){", "bool UniverseReadEditableCard(")
        + extract("bool UniverseMatchStakesAvailable(){", "void UniverseSimulateMatchStakes(PPCContext& ctx")
        + extract("void UniverseMatchStakesLeavePreview(bool play){",
                  "UniverseMatchStakesPopup UniverseMatchStakesMenu(){")
        + footer_fixture
        + versus_fixture
        + extract("void PublishStakesBanner(", "void LoadStakesBanner(")
        + played_result_fixture
        + extract("REX_EXTERN(__imp__sub_825B2710);", "namespace svr2011 {\nnamespace {\n// The selector")
        + extract("static std::string FullEditStakesRemovalNotice(", "static bool CommitCardParticipantPreview(")
        + tests,
        encoding="utf8",
    )
    executable = scratch / "check.exe"
    subprocess.run(
        ["cl", "/nologo", "/std:c++20", "/EHsc", f"/I{source_dir.resolve()}", str(cpp),
         f"/Fo:{scratch / 'check.obj'}", f"/Fe:{executable}"],
        check=True,
    )
    subprocess.run([str(executable), str(scratch)], check=True)
