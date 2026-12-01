from pathlib import Path

PORT = Path(__file__).resolve().parents[2]
from tempfile import TemporaryDirectory
import subprocess
s=(PORT / 'src/universe_native_editor.cpp').read_text()
a=s.index('// The Select validator can enter 82496A88')
warm=s.index('void WarmHighlightedMatch(',a)
hook=s[a:s.rindex('namespace svr2011 {',a,warm)]
warm_hook=s[warm:s.index('\n}\n}\n}',warm)+2]
save_hook=s[s.index('REX_HOOK_RAW(sub_8247AFC8){'):s.index('REX_HOOK_RAW(sub_824796C0){')]
play_as_lineup=s[s.index('uint32_t PlayAsRecord('):s.index('bool OpenPlayAs(')]
play_as_action=s[s.index('void HandlePlayAs('):s.index('bool SameSimulation(')]
play_as_commit=s[s.index('void UniverseCommitPlayAs('):s.index('UniversePlayAsPopup UniverseNativeEditorPlayAsPopup()')]
play_as_types=s[s.index('struct PlayAsParticipant {'):s.index('std::atomic<uint64_t> finished_preview_simulation')]
popup_header=(PORT / 'src/universe_native_editor.h').read_text()
popup_type=popup_header[popup_header.index('struct UniversePlayAsPopup {'):popup_header.index('UniversePlayAsPopup UniverseNativeEditorPlayAsPopup()')]
native_root=(PORT / 'generated/default')
dispatch=(native_root/'svr2011_recomp.16.cpp').read_text()
assert 'loc_8245D11C:' in dispatch and 'sub_8245B948(ctx, base);' in dispatch
dispatcher=dispatch[dispatch.index('DEFINE_REX_FUNC(sub_8245D0A0)'):dispatch.index('DEFINE_REX_FUNC(sub_8246A6B0)')]
assert 'ctx.r11.s64 = ctx.r11.s64 + -1;' in dispatcher
import re
cases=dict(re.findall(r'case (\d+):\s+goto (loc_[0-9A-F]+);',dispatcher))
destinations=dict(re.findall(r'(loc_[0-9A-F]+):.*?ctx.lr = 0x[0-9A-F]+;\s+sub_([0-9A-F]+)\(ctx, base\);',dispatcher,re.S))
mode=int(re.search(r'kNativeVsMode=(\d+)',hook).group(1))
assert destinations[cases[str(mode-1)]]=='8245C2B0'
assert destinations[cases['0']]=='8245B948'
assert destinations[cases['15']]=='8245AF28'
preview=(native_root/'svr2011_recomp.109.cpp').read_text()
def native_call(file,address,name):
 assert f'ctx.lr = 0x{address};\n\tsub_{name}(ctx, base);' in (native_root/file).read_text()
native_call('svr2011_recomp.173.cpp','8246E234','8248BF28')
native_call('svr2011_recomp.50.cpp','8245BBB4','82451EF8')
native_call('svr2011_recomp.43.cpp','82475098','8273EAE0')
native_call('svr2011_recomp.100.cpp','82477B74','823C8D48')
native_call('svr2011_recomp.100.cpp','82477B7C','823C8D48')
assets=(native_root/'svr2011_recomp.85.cpp').read_text()
assert 'ctx.lr = 0x8247A6F4;\n\tsub_8271F050(ctx, base);' in assets
assert 'ctx.lr = 0x8247A904;\n\tsub_824752E0(ctx, base);' in assets
assert 'ctx.lr = 0x8247A90C;\n\tsub_82478168(ctx, base);' in assets
assert 'loc_8245C4F0:' in preview and 'loc_8245C52C:' in preview
selector=(native_root/'svr2011_recomp.50.cpp').read_text()
assert 'ctx.lr = 0x8245BA94;\n\tsub_825B3A40(ctx, base);' in selector
assert 'ctx.lr = 0x8245BBB4;\n\tsub_82451EF8(ctx, base);' in selector
native_accept=(native_root/'svr2011_recomp.78.cpp').read_text()
accept=native_accept.index('ctx.lr = 0x82497540;')
assert 'sub_82496A88(ctx, base);' in native_accept[accept:accept+90]
assert 'ctx.r3.s64 = 0' in native_accept[accept:accept+200]
prefix=r"""
#include <algorithm>
#include <chrono>
#include <bit>
#include <array>
#include <cstring>
#include <filesystem>
#include <set>
#include <vector>
#include <utility>
#include <optional>
#include <mutex>
#include <string>
#include <span>
#include <utility>
#include <map>
#include <cstdint>
#include <cassert>
#define REX_HOOK_RAW(name) void name(PPCContext& ctx,uint8_t* base)
#define REX_EXTERN(name)
#define UNIVERSE_LOG_INFO(...)
struct Reg{union{uint64_t u64;uint32_t u32;};Reg():u64(0){}};
struct PPCContext{uint32_t lr=0;Reg r1,r3,r4,r5,r6,r31;};
namespace svr2011{
std::map<uint32_t,uint32_t> memory;
uint32_t universe_root=0x1000, direct_preview_frontend=0, direct_preview_preloaded_screen=0;
uint32_t full_edit_saved_screen=0;
bool full_edit_entered_selector=false;
std::array<uint8_t,88> full_match_edit_original{};
enum {SaveText=11,help_stride=64};
uint32_t help_strings_guest=0xFC00;
uint32_t RosterIndex(uint8_t*,uint32_t id){return id;}
std::array<uint32_t,2> UniverseTitleHolderIds(PPCContext&,uint8_t*,uint32_t){return {512,512};}
std::chrono::steady_clock::time_point direct_preview_selected_at;
unsigned stakes_closed=0;
void UniverseMatchStakesLeavePreview(bool play){assert(!play);++stakes_closed;}
constexpr uint32_t kUniversePpvMax=12;
std::optional<std::pair<uint32_t,uint32_t>> direct_match_preview, full_match_edit_target;
uint32_t CurrentMatchDay(uint8_t*){return 5151;}
uint32_t PreviewSimulationSlot(uint8_t*){return full_match_edit_target?full_match_edit_target->second:6;}
int custom_save_slot=-1,sound=-1;
bool custom_save_ok=false;
bool pending_stakes=false;
int saved_stakes_slot=-1;
bool UniverseHasPendingPreviewStakes(){return pending_stakes;}
bool UniverseSavePendingPreviewStakes(PPCContext&,uint8_t*,uint32_t slot){
 saved_stakes_slot=int(slot);
 if(!custom_save_ok)return false;
 pending_stakes=false;
 return true;
}
void UniverseDiscardPendingPreviewStakes(){pending_stakes=false;}
bool UniverseSaveCustomCardPreview(PPCContext&,uint8_t*,uint32_t slot){custom_save_slot=int(slot);return custom_save_ok;}
void PlayEditorSound(PPCContext&,uint8_t*,int event){sound=event;}
bool OpenSimulation(PPCContext&,uint8_t*,uint32_t,bool){return false;}
void UniverseCancelCardParticipantEdit(){}
uint32_t Read(uint8_t*,uint32_t addr){return memory[addr];}
void Write(uint8_t*,uint32_t addr,uint32_t value){memory[addr]=value;}
void Float(uint8_t* b,uint32_t addr,float value){Write(b,addr,std::bit_cast<uint32_t>(value));}
uint32_t UniverseMenuRowMap(uint32_t screen){return screen+5000;}
struct SimulationMatch{uint32_t day=5151;bool rumble=false;std::array<uint8_t,88> record{};};
PLAY_AS_TYPES
std::array<uint8_t,88> booked_bout{};
bool booked_rumble=false;
bool play_as_confirmed=false;
uint32_t play_as_screen=0xD000+28;
std::mutex editor_bridge_mutex;
PLAY_AS_POPUP
UniversePlayAsPopup play_as_popup;
enum {EditorBack=1,EditorAcceptName=2,EditorUp=4,EditorDown=8,EditorConfirm=16,EditorRight=32,EditorLeft=64};
uint32_t NativeFormMove(uint32_t focus,uint32_t count,uint32_t action){
 if(action&EditorDown)return (focus+1)%count;
 if(action&EditorUp)return (focus+count-1)%count;
 return focus;
}
void Close(uint8_t*){play_as_popup={};}
void UniverseCommitPlayAs(PPCContext&,uint8_t*);
bool OpenPlayAs(PPCContext&,uint8_t*,uint32_t){return false;}
bool ReadSimulationMatch(PPCContext&,uint8_t*,uint32_t slot,SimulationMatch& match,bool){
 match.record=booked_bout;match.rumble=booked_rumble;
 return slot==6;
}
}
unsigned native_slot_reads=0,stock=0,setup=0,snapshot=0,selector_accept=0,confirmed=0,cleanup=0;
unsigned belt_loads=0,theme_loads=0,group_loads=0,model_loads=0,audio_ticks=0,vs_ticks=0;
void sub_8271D560(PPCContext& c,uint8_t*){
 assert(c.r3.u32==0xF000 && c.r4.u32==12);
 c.r3.u64=svr2011::memory[0xF000+100]!=0;
}
void __imp__sub_8271F050(PPCContext& c,uint8_t*){
 assert(c.r3.u32==0xF000);
 ++group_loads;
 svr2011::memory[0xF000+100]=1;
}
void sub_8269A178(PPCContext& c,uint8_t*){c.r3.u64=53;}
void sub_8273EA00(PPCContext& c,uint8_t*){
 assert(c.r3.u32==3 && c.r4.u32==53 && c.r5.u32==0);
 ++model_loads;
 svr2011::memory[0x82EDE63C]=0xF400;
}
void sub_824769F8(PPCContext&,uint8_t*){++audio_ticks;}
uint32_t next_phase=0;
void __imp__sub_8247A678(PPCContext& c,uint8_t*){
 ++vs_ticks;
 svr2011::memory[c.r3.u32+5044]=next_phase;
}
void __imp__sub_824752E0(PPCContext&,uint8_t*){++belt_loads;}
void sub_82478168(PPCContext&,uint8_t*){++theme_loads;}
void __imp__sub_8248BF28(PPCContext&,uint8_t*){}
void __imp__sub_823C8D48(PPCContext& c,uint8_t* b){
 svr2011::Write(b,c.r3.u32+44,1);
 svr2011::Float(b,c.r3.u32+28,10.f);
}
void __imp__sub_8273EAE0(PPCContext& c,uint8_t* b){
 const auto panel=c.r3.u32+c.r4.u32*116;
 svr2011::Write(b,panel+16,1);
 svr2011::Write(b,panel+36,2);
 c.r3.u64=1;
}
enum class PreviewExit{None,Back,Play,Simulate};
PreviewExit preview_exit=PreviewExit::None;
void __imp__sub_8245C2B0(PPCContext& c,uint8_t*){
 auto& m=svr2011::memory;
 const auto f=c.r3.u32;
 if(preview_exit==PreviewExit::None){
   if(m[f+76]==0){m[f]=0xD000;m[f+76]=1;}
   return;
 }
 m[f]=0;
 m[f+76]=5;
 if(preview_exit==PreviewExit::Back)m[f+64]=1;
 if(preview_exit==PreviewExit::Simulate)m[f+64]=16;
}
void sub_824393E0(PPCContext&,uint8_t*){svr2011::memory[0x82EDE630]=0;++cleanup;}
void sub_82440A10(PPCContext& c,uint8_t*){assert(c.r3.u32==0xA000);++cleanup;}
void sub_824401B0(PPCContext& c,uint8_t*){assert(c.r3.u32==0xA000 && c.r4.u32==0);++cleanup;}
void sub_827323D8(PPCContext& c,uint8_t*){assert(c.r3.u32==0x9000 || c.r3.u32==0xB000);c.r3.u64=0xB000;}
void sub_827323B8(PPCContext& c,uint8_t*){assert(c.r3.u32==0x9000);c.r3.u64=0xC000+204*c.r4.u32;}
void sub_827335D8(PPCContext& c,uint8_t*){
 assert(c.r3.u32==0x9000 && c.r5.u32==1);
 confirmed|=1u<<c.r4.u32;
}
std::vector<std::pair<uint32_t,uint32_t>> seeded_picks;
unsigned configured_vs_mask=0;
void __imp__sub_82451EF8(PPCContext&,uint8_t*){}
void sub_82463FD0(PPCContext&,uint8_t*){}
void sub_82732938(PPCContext& c,uint8_t*){seeded_picks.emplace_back(c.r4.u32,c.r5.u32);}
void sub_82732FD0(PPCContext&,uint8_t*){}
void sub_828B3E88(PPCContext& c,uint8_t*){c.r3.u64=c.r3.u32==99;}
void __imp__sub_82474C68(PPCContext& c,uint8_t*){
 configured_vs_mask=c.r4.u32;
 if(c.r3.u32!=0xD000)return;
 unsigned count=0;
 for(auto option:{1u,2u,4u,8u,16u})
  if(configured_vs_mask&option)svr2011::memory[0xD000+280+4*count++]=option;
 svr2011::memory[0xD000+276]=count;
}
void __imp__sub_82478578(PPCContext&,uint8_t*){}
unsigned arena_opened=0, preview_closed=0;
void __imp__sub_8247AFC8(PPCContext&,uint8_t*){++arena_opened;}
void sub_82474868(PPCContext& c,uint8_t*){assert(c.r3.u32==0x1D000);++preview_closed;}
void sub_825A6CD0(PPCContext& c,uint8_t*){c.r3.u64=1;}
void __imp__sub_82496A88(PPCContext&,uint8_t*){++selector_accept;}
void sub_82440980(PPCContext& c,uint8_t*){assert(c.r3.u32==0xA000);++snapshot;}
void __imp__sub_825A55B0(PPCContext& c,uint8_t*){++native_slot_reads;c.r3.u64=3;}
void __imp__sub_825A63E8(PPCContext& c,uint8_t*){svr2011::memory[c.r3.u32+3024]=c.r4.u32;}
void __imp__sub_8245B948(PPCContext& c,uint8_t*){
 ++stock;
 auto& m=svr2011::memory;
 if(m[c.r3.u32+72]==0){m[c.r3.u32+72]=1;m[c.r3.u32+12]=2;return;}
 if(m[c.r3.u32+72]==1){
   assert(m[c.r3.u32+12]==0);
   m[c.r3.u32+72]=3;
 }
}
void sub_82438868(PPCContext&,uint8_t*){svr2011::memory[0x82EDE630]=0x9000;}
void sub_825B3A40(PPCContext& c,uint8_t*){assert(c.r3.u32==0x8000&&c.r4.u32==0x9000&&c.r5.u32==6);++setup;}
"""
main=r"""
int main(){
 using namespace svr2011;
 memory[0x1000+260]=0x2000;memory[0x2000+60]=10;memory[0x2000+5000+8]=6;
 memory[0x82EC4B50]=0x7000;memory[0x82EC4B54]=0x8000;memory[0x3000+72]=3;memory[0x82E3DB68]=0xA000;
 {
  PPCContext choice;
  for(const auto slot:{0u,6u,11u}){
   full_match_edit_target=std::pair{5151u,slot};
   for(const auto caller:{0x8244F0B4u,0x82443370u,0x8245BDFCu,0x825A93D0u,0x825AB094u,0x8245C5C4u}){
    choice.r3.u64=0x7000;choice.lr=caller;
    sub_825A55B0(choice,nullptr);
    assert(choice.r3.u32==slot && memory[0x7000+24]==slot);
   }
  }
  full_match_edit_target=std::pair{5150u,0u};
  choice.r3.u64=0x7000;choice.lr=0x825AB094;
  sub_825A55B0(choice,nullptr);assert(choice.r3.u32==3 && native_slot_reads==1);
  full_match_edit_target=std::pair{5151u,0u};
  choice.r3.u64=0x7000;choice.lr=0x825AB000;
  sub_825A55B0(choice,nullptr);assert(choice.r3.u32==3 && native_slot_reads==2);
  memory[0x7000+28]=1;
  memory[0xB000+88]=4;
  for(unsigned i=0;i<4;++i)memory[0xB000+132+i*204]=i/2;
  full_match_edit_original[2]=2;
  full_match_edit_original[17]=20;full_match_edit_original[29]=21;
  full_match_edit_original[19]=0;full_match_edit_original[31]=1;
  memory[0x82EDE630]=0x9000;
  memory[0x7000+28]=0; // The native mode can switch during initialization.
  choice.r3.u64=0x9000;choice.lr=0x8245BBB4;
  sub_82451EF8(choice,nullptr);
  assert(full_edit_entered_selector && confirmed==5);
  confirmed=0;
  assert((seeded_picks==std::vector<std::pair<uint32_t,uint32_t>>{{0,20},{2,21}}));
  for(unsigned i=0;i<4;++i)memory[0xB000+132+i*204]=i;
  seeded_picks.clear();
  sub_82451EF8(choice,nullptr);
  assert(confirmed==3);
  confirmed=0;
  memory[0x82EDE630]=0;
  assert((seeded_picks==std::vector<std::pair<uint32_t,uint32_t>>{{0,20},{1,21}}));
  choice.r4.u64=19;sub_82474C68(choice,nullptr);assert(configured_vs_mask==23);
  memory[0x82EDE628]=0xF000;
  memory[0xF000+104]=0xF300;memory[0xF300+12]=0xF500;
  memory[0xF500]=4;memory[0xF500+4]=0x10000;
  memory[0xD000+276]=4;memory[0xD000+288]=4;memory[0xD000+364]=0;
  choice.r3.u64=0xD000;sub_82478578(choice,nullptr);
  assert(memory[0x10000+2*256+216]==help_strings_guest+SaveText*help_stride);
  full_match_edit_target.reset();
  memory[0x7000+28]=0;
  choice.r4.u64=23;sub_82474C68(choice,nullptr);assert(configured_vs_mask==19);
  pending_stakes=true;
  choice.r4.u64=19;sub_82474C68(choice,nullptr);assert(configured_vs_mask==23);
  choice.r3.u64=0xD000;sub_82478578(choice,nullptr);
  assert(memory[0x10000+2*256+216]==help_strings_guest+SaveText*help_stride);
  memory[0xD000+5044]=8;
  memory[0xD000+772]=0x55000; // Native overlay can persist after choosing stakes.
  memory[0x10000+2*256+216]=0;
  memory[0xD000+276]=3;
  memory[0xD000+280]=1;memory[0xD000+284]=2;memory[0xD000+288]=16;
  memory[0xD000+308]=4;memory[0xD000+328]=1;
  memory[0xD000+72]=2;memory[0xD000+76]=3;
  for(unsigned i=0;i<4;++i)memory[0xD000+56+i*4]=101+i;
  memory[0xD000+88]=0x1234;
  configured_vs_mask=0;
  memory[0x3000]=0xD000;memory[0x3000+76]=2;
  choice.r3.u64=0x3000;
  sub_8245C2B0(choice,nullptr);
  assert(!configured_vs_mask);  // Adding SAVE must not reinitialize live input.
  assert(memory[0xD000+276]==4 && memory[0xD000+288]==4 && memory[0xD000+292]==16);
  assert(memory[0xD000+308]==2 && memory[0xD000+312]==4 && memory[0xD000+332]==1);
  assert(memory[0xD000+72]==3 && memory[0xD000+76]==4 && memory[0xD000+88]==0x1234);
  for(unsigned i=0;i<4;++i)assert(memory[0xD000+56+i*4]==101+i);
  assert(memory[0x10000+2*256+216]==help_strings_guest+SaveText*help_stride);
  sub_8245C2B0(choice,nullptr);
  assert(memory[0xD000+276]==4 && memory[0xD000+72]==3);
  memory[0x3000]=0;
  choice.r3.u64=0xD000;
  pending_stakes=false;
  memory[0xD000+5044]=0;
  memory[0x10000+2*256+216]=0;
  sub_82478578(choice,nullptr);assert(!memory[0x10000+2*256+216]);
 }
 memory[0x2000+56]=2;memory[0x82EDE628]=0xF000;
 booked_bout[2]=3;
 booked_bout[17]=145;booked_bout[29]=234;booked_bout[41]=62;
 memory[0xB000+88]=4;memory[0xB000+92]=2;
 memory[0xC000]=145;memory[0xC000+204]=234;memory[0xC000+408]=62;
 memory[0xC000+612]=322;memory[0xC000+816]=512;memory[0xC000+1020]=176;
 PPCContext accept;accept.r3.u64=0x2000;
 accept.lr=0x82496ACC;sub_82496A88(accept,nullptr);assert(!direct_match_preview && group_loads==0 && model_loads==0);
 accept.lr=0x82497540;sub_82496A88(accept,nullptr);assert(direct_match_preview && selector_accept==2 && group_loads==1 && model_loads==1);
 accept.r3.u64=0x7000;accept.r4.u64=2;accept.lr=0x82496ACC;
 sub_825A63E8(accept,nullptr);assert(memory[0x7000+3024]==6);
 PPCContext frontend; frontend.r3.u64=0x3000;
 PPCContext transition;transition.r3.u64=0x11000;transition.lr=0x8246E234;
 memory[0x11000+20]=2;
 memory[0x11000+104]=4;
 memory[0x11000+52]=3;memory[0x11000+44]=10;
 memory[0x11000+80]=3;memory[0x11000+60]=10;
 sub_8248BF28(transition,nullptr);
 assert(memory[0x11000+44]==1 && memory[0x11000+60]==1);
 memory[0x11000+104]=5;memory[0x11000+88]=2;
 sub_8248BF28(transition,nullptr);
 assert(memory[0x11000+88]==1);
 memory[0x3000+72]=0;
 sub_8245B948(frontend,nullptr);
 assert(setup==1 && snapshot==1 && stock==2 && confirmed==0x07 && memory[0x7000+24]==6 && memory[0x3000+64]==2 && memory[0x3000+76]==1 && memory[0x3000]==0xD000);
 assert(!direct_match_preview);
 assert(direct_preview_frontend==0x3000);
 const auto pane=0xB000u;
 memory[pane+88]=2;memory[pane+92]=2;
 for(unsigned i=0;i<6;++i){
  memory[pane+120+i*204]=20+i;
  memory[pane+124+i*204]=1;
 }
 booked_bout[2]=3;booked_bout[17]=21;booked_bout[29]=20;
 booked_bout[41]=22;booked_bout[42]=1; // A manager in the card.
 assert((ReadPlayAsLineup(frontend,nullptr,0xD000+28)==std::vector<PlayAsParticipant>{{1,21,0},{0,20,0}}));
 memory[pane]=99;
 assert(ReadPlayAsLineup(frontend,nullptr,0xD000+28).empty());
 memory[pane]=0;
 booked_bout[29]=50;
 assert(ReadPlayAsLineup(frontend,nullptr,0xD000+28).empty());
 booked_bout[29]=20;
 for(unsigned count:{3u,4u,6u}){
  memory[pane+88]=count;
  booked_bout[2]=uint8_t(count);
  for(unsigned i=0;i<count;++i){
   booked_bout[17+i*12]=uint8_t(20+i);
   booked_bout[18+i*12]=0;
  }
  assert(ReadPlayAsLineup(frontend,nullptr,0xD000+28).size()==count);
 }
 memory[pane+124+5*204]=0;
 assert(PlayAsLineup(nullptr,pane).size()==5);
 memory[0x82EDE630]=pane;
 memory[0xD000+280]=1;
 memory[pane+88]=2;
 booked_bout[2]=2;
 play_as_participants=ReadPlayAsLineup(frontend,nullptr,play_as_screen);
 play_as_popup.rows={{"A",0},{"B",1}};
 play_as_popup.focus=2;
 HandlePlayAs(frontend,nullptr,EditorConfirm);
 for(unsigned i=0;i<6;++i){
  assert(memory[pane+120+i*204+44]==UINT32_MAX);
  assert(memory[pane+120+i*204+56]==UINT32_MAX);
 }
 assert(play_as_popup.rows.empty() && !play_as_confirmed);
 play_as_popup.rows={{"A",-1},{"B",-1}};
 HandlePlayAs(frontend,nullptr,EditorAcceptName);
 assert(play_as_popup.rows.empty());
 play_as_popup.rows={{"A",-1},{"B",2}};
 HandlePlayAs(frontend,nullptr,EditorAcceptName);
 assert(memory[pane+120+44]==UINT32_MAX && memory[pane+324+44]==2);
 assert(memory[pane+324+56]==2);
 memory[pane+88]=4;
 booked_bout[2]=4;
 play_as_participants=ReadPlayAsLineup(frontend,nullptr,play_as_screen);
 assert(play_as_participants.size()==4);
 play_as_popup.rows={{"A",-1},{"B",1},{"C",2},{"D",3}};
 play_as_popup.pads={{0},{1},{2},{3}};
 HandlePlayAs(frontend,nullptr,EditorConfirm);
 for(unsigned i=0;i<4;++i)assert(play_as_popup.rows[i].port==int(i));
 play_as_popup.focus=3;
 HandlePlayAs(frontend,nullptr,EditorRight);
 HandlePlayAs(frontend,nullptr,EditorRight);
 assert(play_as_popup.rows[0].port==-1 && play_as_popup.rows[3].port==0);
 play_as_popup.rows[0].port=3;
 HandlePlayAs(frontend,nullptr,EditorAcceptName);
 for(unsigned i=0;i<4;++i){
  constexpr unsigned expected[]={3,1,2,0};
  assert(memory[pane+120+204*i+44]==expected[i]);
  assert(memory[pane+120+204*i+56]==expected[i]);
 }
 // Native match slots are rebuilt in a different order. The same actual
 // IDs must still get the selected human ports, including the CPU mode byte.
 constexpr uint32_t match=0x20000;
 std::vector<uint8_t> match_ram(match+432+6*2116);
 memory[0x82EDEB48]=match;
 for(unsigned i=0;i<6;++i) memory[match+432+i*2116+8]=51200;
 for(const auto sizes:{std::array{1,1,0,0,0,0},std::array{1,1,1,0,0,0},std::array{1,2,0,0,0,0},
                        std::array{1,1,1,1,0,0},std::array{1,1,1,1,1,1},std::array{1,3,0,0,0,0},
                        std::array{2,2,0,0,0,0},std::array{2,3,0,0,0,0},std::array{3,3,0,0,0,0},
                        std::array{2,2,2,0,0,0}}){
  UniversePlayAsPopup settings;
  uint32_t id=20;
  for(unsigned side=0;side<sizes.size();++side)
   for(int member=0;member<sizes[side];++member)
    settings.rows.push_back({"",member==0 && side<4?int(side):-1,side});
  settings.control_partners=true;
  const auto count=settings.rows.size();
  play_as_launch={};
  for(const auto& row:settings.rows){
   const auto port=settings.EffectivePort(row);
   assert(port==(row.side<4?int(row.side):-1));
   play_as_launch.controllers.emplace_back(id++,port);
  }
  for(unsigned i=0;i<6;++i){
   memory[match+432+i*2116+8]=i<count?(20+unsigned(count)-1-i)*100+2:51200;
   auto* slot=match_ram.data()+match+432+i*2116;
   slot[-8]=9;slot[-4]=0xA8;
  }
  play_as_launch.armed=true;
  play_as_launch.expires=std::chrono::steady_clock::now()+std::chrono::minutes(1);
  auto game=frontend;game.r3.u64=match;
  const auto assignments=play_as_launch.controllers;
  UniverseCommitPlayAs(game,match_ram.data());
  assert(!play_as_launch.armed);
  for(unsigned i=0;i<6;++i){
   const auto* slot=match_ram.data()+match+432+i*2116;
   if(i<count){
    const int port=assignments[count-1-i].second;
    assert(slot[-8]==(port<0?1:0));
    assert(slot[-4]==(0xA8|(port<0?6:port)));
   }else assert(slot[-8]==9 && slot[-4]==0xA8);
  }
 }
 UniversePlayAsPopup partners;
 partners.has_partners=true;
 partners.rows={{"A",0,0},{"B",-1,0},{"C",1,1},{"D",-1,1}};
 assert(partners.EffectivePort(partners.rows[1])==-1);
 play_as_popup=partners;
 play_as_popup.focus=4;
 HandlePlayAs(frontend,nullptr,EditorConfirm);
 assert(play_as_popup.control_partners);
 assert(play_as_popup.EffectivePort(play_as_popup.rows[1])==0);
 assert(play_as_popup.EffectivePort(play_as_popup.rows[3])==1);
 play_as_popup.rows[2].side=0;
 assert(play_as_popup.EffectivePort(play_as_popup.rows[1])==-1);

 // A different lineup must leave the native assignments untouched.
 auto game=frontend;game.r3.u64=match;
 play_as_launch.controllers={{40,0},{41,-1}};
 play_as_launch.armed=true;
 play_as_launch.expires=std::chrono::steady_clock::now()+std::chrono::minutes(1);
 match_ram[match+432-8]=7;
 UniverseCommitPlayAs(game,match_ram.data());
 assert(!play_as_launch.armed && match_ram[match+432-8]==7);

 // CPU vs CPU uses the native no-controller port while preserving high bits.
 for(unsigned i=0;i<6;++i)memory[match+432+i*2116+8]=i<2?(40+i)*100+2:51200;
 play_as_launch.controllers={{40,-1},{41,-1}};
 play_as_launch.armed=true;
 play_as_launch.expires=std::chrono::steady_clock::now()+std::chrono::minutes(1);
 UniverseCommitPlayAs(game,match_ram.data());
 assert(match_ram[match+432-8]==1 && (match_ram[match+432-4]&7)==6);
 memory[0x82EDE630]=0x9000;
 PPCContext resources;resources.r3.u64=0xF000;resources.lr=0x8247A6F4;
 sub_8271F050(resources,nullptr);assert(group_loads==1);
 resources.lr=0x8245BBA0;
 sub_8271F050(resources,nullptr);assert(group_loads==2);
 sub_8245B948(frontend,nullptr);assert(setup==1&&stock==3);
 memory[0x11000+88]=2;
 sub_8248BF28(transition,nullptr);
 assert(memory[0x11000+88]==2);  // Non-booked route retains the full animation.
 memory[0x3000]=0xD000;memory[0x3000+76]=2;
 sub_8245C2B0(frontend,nullptr);
 assert(direct_preview_frontend==0x3000 && cleanup==0);
 PPCContext vs;vs.r3.u64=0xD000;
 memory[0xD000+5044]=3;
 PPCContext model;model.r3.u64=0x12000;model.r4.u64=1;model.lr=0x82475098;
 sub_8273EAE0(model,nullptr);assert(memory[0x12000+116+36]==0);
 model.r3.u64=0x12000;model.lr=0x8245DB24;
 sub_8273EAE0(model,nullptr);assert(memory[0x12000+116+36]==2);
 next_phase=5;
 sub_8247A678(vs,nullptr);assert(belt_loads==1 && theme_loads==1 && vs_ticks==2 && audio_ticks==0);
 sub_8247A678(vs,nullptr);assert(belt_loads==1 && theme_loads==1 && vs_ticks==3 && audio_ticks==1);
 vs.lr=0x8247A904;
 PPCContext other_vs;other_vs.r3.u64=0xE000;other_vs.lr=vs.lr;
 sub_824752E0(other_vs,nullptr);assert(belt_loads==2);
 sub_824752E0(vs,nullptr);assert(belt_loads==2 && !direct_preview_preloaded_screen);
 sub_824752E0(vs,nullptr);assert(belt_loads==3);
 next_phase=8;
 sub_8247A678(vs,nullptr);assert(theme_loads==1 && memory[0xD000+5044]==8);
 PPCContext fade;fade.r3.u64=0xD000+780;fade.lr=0x82477B74;
 sub_823C8D48(fade,nullptr);assert(memory[0xD000+780+28]==std::bit_cast<uint32_t>(1.f));
 fade.lr=0x82479928;
 sub_823C8D48(fade,nullptr);assert(memory[0xD000+780+28]==std::bit_cast<uint32_t>(10.f));
 preview_exit=PreviewExit::Back;
 sub_8245C2B0(frontend,nullptr);
 assert(!direct_preview_frontend && cleanup==3 && stakes_closed==1);
 assert(memory[0x3000+64]==16 && memory[0x3000+140]==2 && memory[0x3000+144]==6);
 memory[0x3000]=0xD000;memory[0x3000+76]=2;memory[0x3000+64]=2;
 sub_8245C2B0(frontend,nullptr);
 assert(memory[0x3000+64]==1 && cleanup==3);  // Selector-based edit keeps native Back.
 memory[0x3000]=0xD000;memory[0xD000+5044]=3;next_phase=5;
 sub_8247A678(vs,nullptr);assert(theme_loads==1 && belt_loads==3);
 for(auto exit:{PreviewExit::Play,PreviewExit::Simulate}){
  direct_preview_frontend=0x3000;
  memory[0x3000]=0xD000;memory[0x3000+76]=2;memory[0x3000+64]=2;
  preview_exit=exit;
  sub_8245C2B0(frontend,nullptr);
  assert(!direct_preview_frontend && cleanup==3);
  assert(memory[0x3000+64]==(exit==PreviewExit::Play?2:16));
 }
 memory[0x1D000+72]=2;memory[0x1D000+288]=4;
 PPCContext input;input.r3.u64=0x1D000+28;
 sub_8247AFC8(input,nullptr);
 assert(arena_opened==5 && custom_save_slot==-1 && !preview_closed);
 full_match_edit_target=std::pair{5151u,11u};
 memory[0x7000+28]=0;
 sub_8247AFC8(input,nullptr);
 assert(custom_save_slot==11 && sound==3 && !preview_closed && arena_opened==5);
 custom_save_ok=true;
 sub_8247AFC8(input,nullptr);
 assert(full_edit_saved_screen==0x1D000 && preview_closed==1 && sound==0 && arena_opened==5);
 memory[0x3000]=0x1D000;memory[0x3000+76]=2;memory[0x3000+64]=2;
 preview_exit=PreviewExit::Back;
 sub_8245C2B0(frontend,nullptr);
 assert(!full_match_edit_target && !full_edit_saved_screen);
 assert(memory[0x3000+64]==16 && memory[0x3000+144]==11);
 pending_stakes=true;
 sub_8247AFC8(input,nullptr);
 assert(!pending_stakes && saved_stakes_slot==6 && full_edit_saved_screen==0x1D000);
 memory[0x3000]=0x1D000;memory[0x3000+76]=2;memory[0x3000+64]=2;
 sub_8245C2B0(frontend,nullptr);
 assert(!full_edit_saved_screen);
 pending_stakes=true;
 memory[0x3000]=0xD000;memory[0x3000+76]=2;memory[0x3000+64]=2;
 sub_8245C2B0(frontend,nullptr);
 assert(!pending_stakes);

}
"""
warm_stub=r"""
namespace rex::filesystem{
std::filesystem::path GetExecutableFolder(){return "game";}
}
namespace svr2011{
struct PreviewFileWarmup {
 unsigned requests=0;
 std::vector<std::filesystem::path> files;
 void Request(std::vector<std::filesystem::path> paths){++requests;files=std::move(paths);}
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
uint32_t UniverseMenuRecordCache(uint32_t screen){return screen+6000;}
std::vector<std::filesystem::path> SuperstarPreviewModelFiles(uint32_t id){
 return {std::filesystem::path(std::to_string(id)+".pac")};
}
void sub_825B6798(PPCContext& work,uint8_t* base){
 base[work.r4.u32]=base[work.r3.u32+8+2*work.r5.u32];
 base[work.r4.u32+1]=base[work.r3.u32+9+2*work.r5.u32];
 work.r3.u64=1;
}
"""
warm_main=r"""
void CheckWarmup(){
 using namespace svr2011;
 std::array<uint8_t,0x10000> base{};
 constexpr uint32_t screen=0x2000,slot=6,record=screen+6000+slot*88;
 memory[screen+56]=2;memory[screen+60]=10;memory[screen+5000+8]=slot;
 base[record+2]=3;base[record+3]=1;
 base[record+9]=122;base[record+11]=176;base[record+13]=122;
 PPCContext context;context.r1.u64=0xF000;
 WarmHighlightedMatch(context,base.data(),screen);
 assert(!preview_file_warmup);
 preview_warmup_selection.changed_at-=std::chrono::milliseconds(200);
 WarmHighlightedMatch(context,base.data(),screen);
 assert(preview_file_warmup->requests==1);
 const auto& files=preview_file_warmup->files;
 assert(files.size()==4 && files[0]=="122.pac" && files[1]=="176.pac");
 assert(files[2].filename()=="MatchHD.pac" && files[3].filename()=="vsstyles.pac");
 WarmHighlightedMatch(context,base.data(),screen);
 assert(preview_file_warmup->requests==1);
 base[record+9]=137;
 WarmHighlightedMatch(context,base.data(),screen);
 assert(preview_file_warmup->requests==2 && files.empty());
 preview_warmup_selection.changed_at-=std::chrono::milliseconds(200);
 WarmHighlightedMatch(context,base.data(),screen);
 assert(preview_file_warmup->requests==3 && files[0]=="137.pac");
 base[record+3]=2;
 WarmHighlightedMatch(context,base.data(),screen);
 assert(preview_file_warmup->requests==4 && files.empty());
}
"""
main=main.replace('int main(){','int main(){\n CheckWarmup();')
with TemporaryDirectory() as t:
 p=Path(t); source=p/'direct.cpp'
 source.write_text(prefix.replace('PLAY_AS_TYPES',play_as_types).replace('PLAY_AS_POPUP',popup_type)+hook+save_hook+warm_stub+warm_hook+'\n'+play_as_lineup+play_as_action+play_as_commit+'\n}\n'+warm_main+main)
 subprocess.run(['cl','/nologo','/std:c++20','/EHsc',str(source),f'/Fo:{p / "direct.obj"}',f'/Fe:{p / "direct.exe"}'],check=True)
 subprocess.run([str(p/'direct.exe')],check=True)
print('PASS: highlighted participants schedule one cancellable read-ahead; direct VS confirms booked model slots and Back reopens the same card slot; fast fades and model start apply only to the booked preview, native readiness waits are honored, and Edit, Play and Simulate keep their native routes')


worker_start=s.index('class PreviewFileWarmup {')
worker=s[worker_start:s.index('struct PreviewWarmupSelection',worker_start)]
worker_prefix=r"""
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>
#include <cassert>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
std::atomic<unsigned> files_read=0;
#define UNIVERSE_LOG_INFO(format, count, size) files_read.store(count)
"""
worker_main=r"""
int main(int argc,char** argv){
 assert(argc==2);
 const std::filesystem::path file=argv[1];
 {
  PreviewFileWarmup warm;
  warm.Request({file,file,file.parent_path()/"missing.pac"});
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
  while(!files_read && std::chrono::steady_clock::now()<deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  assert(files_read==1);
  warm.Request({});
 }
 assert(std::filesystem::file_size(file)==256*1024);
}
"""
with TemporaryDirectory() as t:
 p=Path(t)
 (p/'model.pac').write_bytes(bytes(256*1024))
 source=p/'worker.cpp'
 source.write_text(worker_prefix+worker+worker_main)
 subprocess.run(['cl','/nologo','/std:c++20','/EHsc',str(source),f'/Fo:{p / "worker.obj"}',f'/Fe:{p / "worker.exe"}'],check=True)
 subprocess.run([str(p/'worker.exe'),str(p/'model.pac')],timeout=8,check=True)
print('PASS: the actual read-ahead worker completes reads, deduplicates and shuts down cleanly')
