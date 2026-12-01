#include "universe_logging.h"
#include "universe_locale.h"
#include "universe_appearance.h"
// Native Schedule uses its own show nodes, independently of the engine date resolver.
// Correct dates before comparisons/confirmation, and move all four artwork states.
#include "svr2011_pch.h"
#include "universe_calendar_page.h"
#include "universe_schedule_native.h"
#include "universe_rosters.h"
#include "universe_shows.h"
#include "universe_native_editor.h"
#include <rex/system/xmemory.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include <map>

namespace {
thread_local uint8_t* memory=nullptr;
constexpr uint32_t nodes=0x8201F510;
uint32_t minor_nodes=0;
uint32_t named_cards=0,named_text=0,named_bank=0;
uint32_t extra_nodes=0,resources=0,scratch=0,saturday_widgets=0,minor_widgets=0,ticker_text=0,ticker_word=0,ticker_notice=0;
thread_local uint32_t drawing_node=0;
thread_local bool extra_cards_drawn=false;
thread_local uint32_t schedule_paint_owner=0;
uint32_t Read(uint32_t a) {return (uint32_t(memory[a])<<24)|(uint32_t(memory[a+1])<<16)|(uint32_t(memory[a+2])<<8)|memory[a+3];}
void Write(uint32_t a,uint32_t v) {memory[a]=v>>24;memory[a+1]=v>>16;memory[a+2]=v>>8;memory[a+3]=v;}
float Float(uint32_t a) {auto v=Read(a);float f;std::memcpy(&f,&v,4);return f;}
void Float(uint32_t a,float f) {uint32_t v;std::memcpy(&v,&f,4);Write(a,v);}
bool MinorNode(uint32_t n){return minor_nodes && n>=minor_nodes && n<minor_nodes+28*32 && (n-minor_nodes)%32==0;}
uint32_t MinorCell(uint32_t n){return (n-minor_nodes)/32;}
uint32_t Minor(uint32_t cell){return minor_nodes?minor_nodes+cell*32:0;}
bool Node(uint32_t n) {return MinorNode(n) || (n>=nodes && n<nodes+13*32 && (n-nodes)%32==0) ||
  (extra_nodes && n>=extra_nodes && n<extra_nodes+7*32 && (n-extra_nodes)%32==0);}
uint32_t PpvNode(uint32_t week){return week==3?nodes+12*32:extra_nodes?extra_nodes+week*32:0;}
bool SaturdayNode(uint32_t n){return extra_nodes && n>=extra_nodes+3*32 && n<extra_nodes+7*32 && (n-extra_nodes)%32==0;}
uint32_t Saturday(uint32_t week){return extra_nodes?extra_nodes+(3+week)*32:0;}
uint32_t MonthBase(uint32_t owner){return (Read(owner+288)*12+Read(owner+284))*28;}
bool PpvPresent(const svr2011::UniverseCalendarSnapshot& s,uint32_t base,uint32_t week){
  return week==3 || svr2011::PpvAt(s.ppvs,base+week*7+6);
}
uint32_t Elements(uint32_t week){
  const auto root=Read(0x82EDE628);if(!root)return 0;
  const auto ui=Read(root+128);if(!ui)return 0;
  const auto groups=Read(ui+12);return groups?Read(groups+(54+week)*12+4):0;
}
void Copy(uint32_t to,uint32_t from,uint32_t size){std::memcpy(memory+to,memory+from,size);}
// The first three weeks already contain four unused Sunday elements. Reuse
// them with the native PPV element types, geometry and cursor artwork.
void PpvWidgets(uint32_t week,uint32_t resource){
  const auto to=Elements(week),from=Elements(3);if(!to || !from)return;
  for(uint32_t state=0;state<4;++state){
    const auto dst=to+(12+state)*256,src=from+(12+state)*256;
    if(week!=3)Copy(dst,src,256);
    Float(dst+4,297.f);Float(dst+8,114.f+44.f*week);
    if(state<2)Write(dst+220,resource);
    Write(dst+196,1);
  }
}
struct Scope {uint8_t* previous;Scope(uint8_t* b):previous(memory){memory=b;}~Scope(){memory=previous;}};
uint32_t Offset(uint32_t n,uint32_t month_base,uint32_t fallback) {
  if(!memory || !Node(n) || month_base>=100000)return fallback;
  if(MinorNode(n))return MinorCell(n);
  const auto index=svr2011::CalendarShowIndex(Read(n+4));
  const auto week=Read(n)*7;
  if(SaturdayNode(n))return week+5;
  if(index<0)return fallback;
  const auto s=svr2011::UniverseCalendarReadSnapshot();
  if(!s.ready || !s.editing)return fallback;
  // Schedule is a view of the active weekly template, including past months.
  // Engine booking keeps its dated history; display never rewrites results.
  return week+svr2011::CalendarConfigAt(s.history,s.current_day).days[index];
}
void Selected(PPCRegister& owner,PPCRegister& month,PPCRegister& offset) {
  if(!memory)return;
  const auto n=Read(owner.u32+2036);
  if(!Node(n) || month.u32>=100000)return;
  if(MinorNode(n)){offset.u64=MinorCell(n);return;}
  if(SaturdayNode(n)){offset.u64=Read(n)*7+5;return;}
  const int index=svr2011::CalendarShowIndex(Read(n+4));
  const auto s=svr2011::UniverseCalendarReadSnapshot();
  if(index<0 || !s.ready || !s.editing)return;
  const auto week=Read(n)*7;
  // Confirm/simulate must target the actual booked date, even while a change for
  // next week is pending. Moving the historical artwork never replays results.
  offset.u64=week+svr2011::CalendarConfigAt(s.history,month.u32+week).days[index];
}
void Position(uint32_t owner,uint32_t n) {
  if(!Node(n))return;
  const auto root=Read(0x82EDE628);if(!root)return;
  const auto ui=Read(root+128);if(!ui)return;
  const auto groups=Read(ui+12);if(!groups)return;
  const auto group=Read(n+24),start=Read(n+28);
  if(group<54 || group>57 || start>12)return;
  const auto elements=Read(groups+group*12+4);if(!elements)return;
  const auto show=Read(n+4);const int index=svr2011::CalendarShowIndex(show);
  if(index<0)return;
  const auto base=(Read(owner+288)*12+Read(owner+284))*28;
  const uint32_t native=index==0?0:index==1?4:3;
  const auto day=Offset(n,base,Read(n)*7+native)%7;
  // MENU/USML has fixed logical coordinates: Monday x=33, column width=44.
  // Its elements outlive Schedule's constructor. Recapturing an already shifted
  // element as an original baseline accumulated a new displacement on each visit.
  // Write an absolute coordinate, independent of previous visits and selections.
  const float x=33.f+44.f*day;
  for(uint32_t k=start;k<start+4;++k)Float(elements+k*256+4,x);
}
}

void Schedule_824A03EC(PPCRegister& o,PPCRegister& m,PPCRegister& d){Selected(o,m,d);}
void Schedule_824A0514(PPCRegister& o,PPCRegister& m,PPCRegister& d){Selected(o,m,d);}
void Schedule_824A0E74(PPCRegister& o,PPCRegister& m,PPCRegister& d){Selected(o,m,d);}
void Schedule_824A10FC(PPCRegister& n,PPCRegister& m,PPCRegister& d){d.u64=Offset(n.u32,m.u32,d.u32);}

// Preserve native month-boundary and vertical-navigation handling; order horizontal
// destinations by their configured dates rather than RAW/NXT/SD's fixed old order.
void Schedule_824A17F4(PPCRegister& screen,PPCRegister& destination) {
  if(!memory)return;
  const auto snapshot=svr2011::UniverseCalendarReadSnapshot();
  if(!snapshot.ready || !snapshot.editing)return;
  const auto flags=Read(screen.u32+88),selected=Read(screen.u32+2008);
  if(!(flags&15) || !Node(selected))return;
  const uint32_t owner=screen.u32-28;
  const auto base=(Read(owner+288)*12+Read(owner+284))*28;
  std::vector<uint32_t> order;
  for(uint32_t k=0;k<13;++k){
    const auto n=nodes+k*32;
    const auto index=svr2011::CalendarShowIndex(Read(n+4));
    if(index<0 || (snapshot.weekly_mask&(1u<<index)))order.push_back(n);
  }
  for(uint32_t week=0;week<3;++week)
    if(PpvNode(week) && PpvPresent(snapshot,base,week))order.push_back(PpvNode(week));
  for(uint32_t week=0;week<4;++week)if(const auto event=svr2011::PpvAt(snapshot.ppvs,base+week*7+5);Saturday(week) && event && event->template_month!=svr2011::kMinorShowTemplate)order.push_back(Saturday(week));
  for(uint32_t i=0;i<28;++i)if(const auto event=svr2011::PpvAt(snapshot.ppvs,base+i);event && event->template_month==svr2011::kMinorShowTemplate && i%7<6 && Minor(i))order.push_back(Minor(i));
  auto date=[&](uint32_t n){auto id=Read(n+4);return Offset(n,base,Read(n)*7+(id==1?0:id==2?4:id==4?3:6));};
  std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){return date(a)<date(b);});
  auto at=std::find(order.begin(),order.end(),selected)-order.begin();
  if(at==order.size())return;
  if(flags&12)destination.u64=order[(at+((flags&8)?1:order.size()-1))%order.size()];
  else {
    const auto target=(Read(selected)+((flags&2)?1:3))%4;
    uint32_t best=0,distance=100;
    for(auto n:order)if(Read(n)==target){
      const auto a=date(n)%7,b=date(selected)%7,d=a>b?a-b:b-a;
      if(d<distance){best=n;distance=d;}
    }
    if(best)destination.u64=best;
  }
}

#define SCHEDULE_WRAP(a) \
REX_EXTERN(__imp__sub_##a); \
REX_HOOK_RAW(sub_##a){Scope scope(base);__imp__sub_##a(ctx,base);}
SCHEDULE_WRAP(824A0480)
REX_EXTERN(__imp__sub_824A0350);
REX_HOOK_RAW(sub_824A0350){
  if(svr2011::UniverseNativeEditorActive()){ctx.r3.u64=0;return;}
  Scope scope(base);__imp__sub_824A0350(ctx,base);
}
REX_EXTERN(__imp__sub_824A0DD8);
REX_HOOK_RAW(sub_824A0DD8){
  if(svr2011::UniverseNativeEditorConfirm(ctx,base,ctx.r3.u32))return;
  Scope scope(base);__imp__sub_824A0DD8(ctx,base);
}
REX_EXTERN(__imp__sub_824A1740);
REX_HOOK_RAW(sub_824A1740){
  if(svr2011::UniverseNativeEditorNavigate(base,ctx.r3.u32))return;
  Scope scope(base);__imp__sub_824A1740(ctx,base);
}
REX_EXTERN(__imp__sub_824A1E88);
REX_HOOK_RAW(sub_824A1E88){
  if(svr2011::UniverseNativeEditorBack())return;
  __imp__sub_824A1E88(ctx,base);
}
REX_EXTERN(sub_824A0900);
REX_EXTERN(__imp__sub_824A1050);
REX_HOOK_RAW(sub_824A1050){
  if(!ctx.r4.u32)return; // The native renderer unconditionally dereferences the node.
  Scope scope(base);const auto previous=drawing_node;drawing_node=ctx.r4.u32;
  if(SaturdayNode(drawing_node) || MinorNode(drawing_node)){
    // Extra nodes use their own resources; loading the shared monthly PPV here
    // mutates the native resource also used by unrelated weekly widgets.
    drawing_node=previous;return;
  }
  Position(ctx.r3.u32,ctx.r4.u32);__imp__sub_824A1050(ctx,base);drawing_node=previous;
}
REX_EXTERN(__imp__sub_825B7740);
REX_HOOK_RAW(sub_825B7740){
  const auto id=ctx.r3.u32;__imp__sub_825B7740(ctx,base);
  const auto s=svr2011::UniverseCalendarReadSnapshot();
  const int index=svr2011::CalendarShowIndex(id);
  if(s.ready && s.editing && index>=0 && !s.history.empty())ctx.r3.u64=svr2011::CalendarConfigAt(s.history,s.current_day).days[index];
}

namespace svr2011 {
void InstallUniverseScheduleNative(rex::memory::Memory* m){
  named_cards=m->SystemHeapAlloc(16*320);named_text=m->SystemHeapAlloc(64);
  ticker_text=m->SystemHeapAlloc(256);ticker_word=m->SystemHeapAlloc(16);ticker_notice=m->SystemHeapAlloc(64);
  if(ticker_word)std::memcpy(m->virtual_membase()+ticker_word,"\xEE\x85\x87 TONIGHT",12);
  minor_nodes=m->SystemHeapAlloc(28*32);
  extra_nodes=m->SystemHeapAlloc(7*32);
  resources=m->SystemHeapAlloc(11*320);
  scratch=m->SystemHeapAlloc(32);
  saturday_widgets=m->SystemHeapAlloc(9*256);minor_widgets=m->SystemHeapAlloc(56*256);
  if(!extra_nodes || !resources || !scratch || !saturday_widgets){
    extra_nodes=resources=scratch=saturday_widgets=0;
    REXLOG_ERROR("Universe Schedule: could not allocate PPV UI nodes/resources");
  }
}
}

REX_EXTERN(sub_823CBCB8);
REX_EXTERN(sub_827023A0);
namespace {
constexpr uint32_t calendar_names[]={0x8201FA6C,0x8201FA5C,0x8201FA50,0x8201FA40,
  0x8201FA34,0x8201FA24,0x8201FA14,0x8201F9F4,0x8201F9E4,0x8201F9D4,0x8201F9C4,0x8201FA04};
std::array<bool,4> saturday_visible{};
uint32_t saturday_owner=0;
std::array<bool,16> named_loaded{};
uint32_t CalendarResource(PPCContext& context,uint32_t owner,uint32_t index){
 if(index>=16 || !named_cards || !named_text)return 0;
 const auto root=Read(0x82EDE628),bank=root?Read(root+228):0;if(!bank)return 0;
 if(bank!=named_bank){named_loaded.fill(false);named_bank=bank;}
 const auto resource=named_cards+index*320;
 if(named_loaded[index])return resource;
 constexpr const char* names[]={"calender_rr","calender_cham","calender_WM","calender_back","calender_ex","calender_bash",
 "calender_Noc","calender_summer","calender_hell","calender_brag_","calender_sur","calender_TLC","calender_RAW","calender_SD","calender_super","calender_ECW"};
 // PPV identifiers are already resolved by the native calendar. Use those exact
 // guest strings; only the four weekly names need our own storage.
 uint32_t name=index<12?calendar_names[index]:named_text;
 if(index>=12)std::memcpy(memory+named_text,names[index],std::strlen(names[index])+1);
 auto c=context;c.r3.u64=scratch;c.r4.u64=bank;c.r5.u64=name;sub_823CBCB8(c,memory);
 const auto result=c.r3.u32;if(!result || !(Read(result)|Read(result+4)))return 0;
 Copy(resource,owner+624,320);c=context;c.r3.u64=resource;c.r4.u64=(uint64_t(Read(result))<<32)|Read(result+4);sub_827023A0(c,memory);
 named_loaded[index]=true;return resource;
}
uint32_t EventResource(PPCContext& context,uint32_t owner,uint32_t day){
 const auto look=svr2011::GetUniverseAppearance(5,day);if(!look.logo_mod.empty())return 0;
 const auto snapshot=svr2011::UniverseCalendarReadSnapshot();const auto event=svr2011::PpvAt(snapshot.ppvs,day);
 if(look.logo>=3 && look.logo<15)return CalendarResource(context,owner,look.logo-3);
 if(look.logo==16 || (look.logo<0 && (event && event->template_month==svr2011::kMinorShowTemplate)))return CalendarResource(context,owner,14);
 if(look.logo==0 || look.logo==1 || look.logo==15)return CalendarResource(context,owner,look.logo==0?12:look.logo==1?13:15);
 if(look.logo>=0)return 0;
 return CalendarResource(context,owner,event?svr2011::PpvNativeTemplate(event->template_month):(day/28)%12);
}
std::array<const svr2011::UniverseNativeImage*,28> native_schedule_images{};
std::array<const svr2011::UniverseNativeImage*,3> weekly_external{};
void PrepareScheduleLogos(const svr2011::UniverseCalendarSnapshot& snapshot,uint32_t month){
  native_schedule_images.fill(nullptr);weekly_external.fill(nullptr);
  const auto cells=svr2011::CalendarMonth(snapshot,month);
  for(uint32_t i=0;i<cells.size();++i){
    const auto& cell=cells[i];if(!cell.show)continue;
    const auto image=svr2011::UniverseCalendarCard(cell.show,cell.day);
    native_schedule_images[i]=image;
    const auto show=svr2011::CalendarShowIndex(cell.show);if(show>=0)weekly_external[show]=image;
  }
}
std::array<uint32_t,3> weekly_logo_resources{};
uint32_t LogoResource(PPCContext& context,uint32_t owner,int logo,uint32_t month,uint32_t resource){
  if(logo>=0 && logo<3){
    const auto source=Elements(0);constexpr uint32_t index[]={1,9,5};
    return source?Read(source+index[logo]*256+220):0;
  }
  if(logo>=3 && logo<15)month=uint32_t(logo-3);
  const auto root=Read(0x82EDE628);if(!root || month>=12)return 0;
  Copy(resource,owner+624,320);
  auto c=context;c.r3.u64=scratch;c.r4.u64=Read(root+228);c.r5.u64=calendar_names[month];
  sub_823CBCB8(c,memory);const auto result=c.r3.u32;if(!result)return 0;
  c=context;c.r3.u64=resource;c.r4.u64=(uint64_t(Read(result))<<32)|Read(result+4);sub_827023A0(c,memory);
  return resource;
}
void PrepareNodes(){
  if(!extra_nodes)return;
  if(minor_nodes)for(uint32_t i=0;i<28;++i){const auto n=Minor(i);Copy(n,nodes+12*32,32);Write(n,i/7);Write(n+4,5);Write(n+24,54+i/7);Write(n+28,12);}

  for(uint32_t w=0;w<7;++w){
    const auto week=w%4;
    auto n=w<3?PpvNode(w):Saturday(w-3);
    const auto row=w<3?week:w-3;Copy(n,nodes+12*32,32);Write(n,row);Write(n+24,54+row);
    Write(n+8,nodes+(((row+3)%4)*3+2)*32);
    Write(n+12,nodes+(((row+1)%4)*3+2)*32);
    Write(n+16,nodes+(row*3+2)*32);
    Write(n+20,nodes+((row+1)%4)*3*32);
  }
}
uint32_t ScheduleFallbackNode(const svr2011::UniverseCalendarSnapshot& snapshot,uint32_t month_base){
  // A reset or a removed event can leave the saved day on an empty cell.
  // Move only the cursor, and stay in the month the calendar is displaying.
  if(!snapshot.ready || month_base>=100000)return nodes;
  const auto cells=svr2011::CalendarMonth(snapshot,month_base/28);
  uint32_t previous=0;
  for(uint32_t cell=0;cell<cells.size();++cell){
    const auto day=month_base+cell, week=cell/7, column=cell%7;
    uint32_t node=0;
    const auto event=svr2011::PpvAt(snapshot.ppvs,day);
    if(event){
      if(event->template_month==svr2011::kMinorShowTemplate && column!=6)node=Minor(cell);
      else if(column==6)node=PpvNode(week);
      else if(column==5)node=Saturday(week);
    }else{
      const auto show=cells[cell].show;
      if(svr2011::CalendarShowIndex(show)>=0){
        // Native node order is RAW, third weekly, SmackDown.
        const uint32_t slot=show==1?0:show==4?1:2;
        node=nodes+(week*3+slot)*32;
      }else if(cell==27)node=PpvNode(week);
    }
    if(!node)continue;
    if(day>=snapshot.current_day)return node;
    previous=node;
  }
  return previous?previous:nodes;
}
void PreparePpv(PPCContext& context,uint32_t owner){
  if(!extra_nodes || !resources || !scratch)return;
  const auto s=svr2011::UniverseCalendarReadSnapshot();
  if(!s.ready || !s.editing)return;
  const auto base=MonthBase(owner);
  constexpr uint32_t native_slots[]={0,8,4};
  for(uint32_t week=0;week<4;++week)if(const auto elements=Elements(week))
    for(uint32_t show=0;show<3;++show)if(!(s.weekly_mask&(1u<<show)))
      for(uint32_t k=0;k<4;++k)Write(elements+(native_slots[show]+k)*256+196,1);
  const auto root=Read(0x82EDE628);if(!root || base>=100000)return;
  PrepareScheduleLogos(s,base/28);
  saturday_visible.fill(false);saturday_owner=owner;weekly_logo_resources.fill(0);
  constexpr uint32_t shows[]={1,2,4};
  for(uint32_t i=0;i<3;++i){
    const auto appearance=svr2011::GetUniverseAppearance(shows[i],0);
    if(appearance.logo>=0 && appearance.logo<15 && appearance.logo_mod.empty())weekly_logo_resources[i]=LogoResource(context,owner,appearance.logo,0,resources+(8+i)*320);
  }
  for(uint32_t w=0;w<4;++w){
    const auto custom=svr2011::PpvAt(s.ppvs,base+w*7+5);
    const auto source=Elements(3);if(!custom || !source)continue;
    const auto appearance=svr2011::GetUniverseAppearance(5,base+w*7+5);
    const auto resource=LogoResource(context,owner,appearance.logo,svr2011::PpvNativeTemplate(custom->template_month),resources+(4+w)*320);
    if(!resource)continue;
    for(uint32_t k=0;k<2;++k){
      const auto widget=saturday_widgets+(w*2+k)*256;
      Copy(widget,source+(k?15:(base+w*7+5<s.current_day?12:13))*256,256);Float(widget+4,253.f);Float(widget+8,114.f+w*44.f);
      if(!k)Write(widget+220,resource);
      memory[widget+145]=0;Write(widget+196,0);
    }
    saturday_visible[w]=true;
  }
  for(uint32_t w=0;w<4;++w){
    const auto elements=Elements(w);if(!elements)continue;
    if(!PpvPresent(s,base,w)){
      for(uint32_t k=12;k<16;++k)Write(elements+k*256+196,1);
      continue;
    }
    const auto custom=svr2011::PpvAt(s.ppvs,base+w*7+6);
    const auto month=custom?svr2011::PpvNativeTemplate(custom->template_month):(base/28)%12;
    const auto appearance=svr2011::GetUniverseAppearance(5,base+w*7+6);
    const auto resource=LogoResource(context,owner,appearance.logo,month,resources+w*320);
    if(!resource)continue;
    auto c=context;
    PpvWidgets(w,resource);
    c=context;c.r3.u64=owner;c.r4.u64=PpvNode(w);c.r5.u64=Read(owner+2036)==PpvNode(w)?1:0;
    // Call the wrapper so its drawing-node scope also selects this PPV's banner.
    sub_824A1050(c,memory);
  }
}
}
REX_EXTERN(__imp__sub_824A12A0);
REX_HOOK_RAW(sub_824A12A0){
  Scope scope(base);const auto owner=ctx.r3.u32;PrepareNodes();
  const auto s=svr2011::UniverseCalendarReadSnapshot();
  const auto selected=Read(owner+2036);
  if(Node(selected) && !MinorNode(selected) && Read(selected+4)==5 &&
     (SaturdayNode(selected)? !svr2011::PpvAt(s.ppvs,MonthBase(owner)+Read(selected)*7+5) : !PpvPresent(s,MonthBase(owner),Read(selected))))
    Write(owner+2036,nodes+(Read(selected)*3+2)*32);
  if(MinorNode(selected)){const auto event=svr2011::PpvAt(s.ppvs,MonthBase(owner)+MinorCell(selected));if(!event || event->template_month!=svr2011::kMinorShowTemplate)Write(owner+2036,nodes+Read(selected)*3*32);}
  const auto cursor_node=Read(owner+2036);
  const auto cursor_show=Node(cursor_node)?svr2011::CalendarShowIndex(Read(cursor_node+4)):-1;
  if(!Node(cursor_node) || (cursor_show>=0 && !(s.weekly_mask&(1u<<cursor_show))))
    Write(owner+2036,ScheduleFallbackNode(s,MonthBase(owner)));
  __imp__sub_824A12A0(ctx,base);PreparePpv(ctx,owner);
  // Independent Saturday/minor resources must not mutate the shared PPV banner here.
}
REX_EXTERN(__imp__sub_8249FFE0);
REX_HOOK_RAW(sub_8249FFE0){
  Scope scope(base);const auto owner=ctx.r3.u32;PrepareNodes();
  __imp__sub_8249FFE0(ctx,base);
  const auto s=svr2011::UniverseCalendarReadSnapshot();
  if(s.ready && s.editing && s.current_day%7<6)if(const auto event=svr2011::PpvAt(s.ppvs,s.current_day);event && event->template_month==svr2011::kMinorShowTemplate && Minor(s.current_day%28))Write(owner+2036,Minor(s.current_day%28));
  if(s.ready && s.editing && s.current_day%7>=5 && svr2011::PpvAt(s.ppvs,s.current_day) && svr2011::PpvAt(s.ppvs,s.current_day)->template_month!=svr2011::kMinorShowTemplate)
    if(auto n=s.current_day%7==5?Saturday((s.current_day/7)%4):PpvNode((s.current_day/7)%4))Write(owner+2036,n);
  const auto cursor_node=Read(owner+2036);
  const auto cursor_show=Node(cursor_node)?svr2011::CalendarShowIndex(Read(cursor_node+4)):-1;
  if(!Node(cursor_node) || (cursor_show>=0 && !(s.weekly_mask&(1u<<cursor_show))))
    Write(owner+2036,ScheduleFallbackNode(s,MonthBase(owner)));
}
REX_EXTERN(__imp__sub_824A0900);
REX_HOOK_RAW(sub_824A0900){
  // Keep the real calendar month for header/date text. Event artwork is
  // supplied separately; borrowing a template month changes cached labels.
  Scope scope(base);__imp__sub_824A0900(ctx,base);
}

REX_EXTERN(__imp__sub_823D4008);
void svr2011::UniverseScheduleFrameBegin(uint32_t owner){extra_cards_drawn=false;schedule_paint_owner=owner;}
void svr2011::DrawUniverseSaturdayPpvs(PPCContext& ctx,uint8_t* b,uint32_t ui,uint32_t element){
  if(!saturday_widgets || !saturday_owner)return;
  Scope scope(b);const auto manager=Read(0x82EDE628),root=schedule_paint_owner;
  if(!root || !manager || Read(root+56)!=2 || Read(root+280)!=saturday_owner || Read(manager+128)!=ui)return;
  const auto first=Elements(0);
  if(extra_cards_drawn || !first || element<first || element>=first+16*256)return;
  extra_cards_drawn=true;
  const auto snapshot=UniverseCalendarReadSnapshot();
  if(!snapshot.ready || !snapshot.editing || UniverseNativeEditorFormOpen())return;
  const auto month_base=MonthBase(saturday_owner);
  const auto selected=UniverseNativeEditorActive()?0u:Read(saturday_owner+2036);
  std::array<uint8_t,76> parent;std::memcpy(parent.data(),b+ui+144,parent.size());
  for(uint32_t cell=0;cell<28;++cell){
    const auto day=month_base+cell;
    const auto event=PpvAt(snapshot.ppvs,day);
    const auto appearance=GetUniverseAppearance(5,day);
    if(!event && (cell!=27 || (appearance.logo<0 && appearance.logo_mod.empty())))continue;
    const auto image=UniverseCalendarCard(5,day);
    const auto column=cell%7;
    const auto node=column==6?PpvNode(cell/7):column==5 && event->template_month!=kMinorShowTemplate?Saturday(cell/7):Minor(cell);
    const auto source=Elements(cell/7);if(!source || !minor_widgets)continue;
    const auto resource=EventResource(ctx,saturday_owner,day);
    static std::set<uint32_t> logged;
    if(logged.size()<32 && logged.insert(day).second)UNIVERSE_LOG_INFO("Universe calendar tile: day {} cell {} minor {} image {} resource {:08X} prototype {:08X}",day,cell,event && event->template_month==kMinorShowTemplate,image!=nullptr,resource,Read(source+256+192));
    if(!image && !resource)continue;
    for(unsigned cursor=0;cursor<(selected==node?2u:1u);++cursor){
      const auto widget=minor_widgets+(cell*2+cursor)*256;
      Copy(widget,source+(cursor?3:(day<snapshot.current_day?0:1))*256,256);
      Float(widget+4,33.f+44.f*column);Float(widget+8,114.f+44.f*(cell/7));
      memory[widget+145]=0;Write(widget+196,0);
      for(auto offset:{176,180,184,200,204,208,212})Float(widget+offset,1.f);
      const float shade=!cursor && day<snapshot.current_day?.25f:1.f;
      for(auto offset:{40,44,48})Float(widget+offset,shade);Float(widget+52,1.f);
      if(!cursor && resource && !image)Write(widget+220,resource);
      std::memcpy(b+ui+144,parent.data(),parent.size());
      auto draw=ctx;draw.r3.u64=ui;draw.r4.u64=widget;
      // Native commands retain their order relative to simulation/confirmation
      // windows and disappear with Schedule, without a foreground overlay.
      UniverseImageScope replacement(!cursor?image:nullptr);
      __imp__sub_823D4008(draw,b);
      std::memcpy(b+ui+144,parent.data(),parent.size());
    }
  }
}

REX_EXTERN(sub_825B7788);
REX_EXTERN(__imp__sub_824A0740);
REX_HOOK_RAW(sub_824A0740){
  const auto owner=ctx.r3.u32;auto query=ctx;
  __imp__sub_824A0740(ctx,base);
  const auto state=svr2011::UniverseCalendarReadSnapshot();if(!state.ready || !state.editing)return;
  query.r3.u64=state.current_day;sub_825B7788(query,base);
  auto name=svr2011::GetUniverseAppearance(query.r3.u32,state.current_day).name;
  {Scope scope(base);const auto selected=Read(owner+2036);
   if(Node(selected) && !MinorNode(selected) && Read(selected+4)==5){
    const auto day=MonthBase(owner)+Read(selected)*7+(SaturdayNode(selected)?5:6);
    const auto look=svr2011::GetUniverseAppearance(5,day);const auto event=svr2011::PpvAt(state.ppvs,day);
    name=svr2011::UniverseEventDisplayName(5,day,look);
    if(look.name.empty() && look.logo<0 && look.logo_mod.empty())name=svr2011::PpvTemplateName(event?event->template_month:(day/28)%12);
   }
  }
  if(!name.empty()){const auto length=std::min<size_t>(name.size(),30);std::memcpy(base+owner+1969,name.data(),length);base[owner+1969+length]=0;}
}

bool svr2011::DrawUniverseWeeklyLogo(PPCContext& ctx,uint8_t* b,uint32_t ui,uint32_t element){
  if(!saturday_widgets || !saturday_owner)return false;
  Scope scope(b);const auto manager=Read(0x82EDE628),root=schedule_paint_owner;
  if(!root || !manager || Read(root+56)!=2 || Read(root+280)!=saturday_owner || Read(manager+128)!=ui || UniverseNativeEditorFormOpen())return false;
  const auto groups=Read(ui+12);
  const auto header=groups?Read(groups+53*12+4):0;
  if(header && element==header+5*256){
    // The top banner belongs to a PPV, never to a weekly/minor show.
    const auto selected=Read(saturday_owner+2036);
    if(!Node(selected) || MinorNode(selected) || Read(selected+4)!=5 || Read(selected)>=4)return false;
    const auto day=MonthBase(saturday_owner)+Read(selected)*7+(SaturdayNode(selected)?5:6);
    const auto look=GetUniverseAppearance(5,day);
    auto choice=UniverseShowLogo(5,day);
    if(look.logo<0 && look.logo_mod.empty()){
      const auto snapshot=UniverseCalendarReadSnapshot();const auto event=PpvAt(snapshot.ppvs,day);
      constexpr int arenas[]={9,10,11,12,16,15,14,4,6,18,7,8};
      choice={arenas[event?PpvNativeTemplate(event->template_month):(day/28)%12],{},"",true};
    }
    if(const auto image=UniversePresentationImage(choice,false)){UniverseImageScope replace(image);__imp__sub_823D4008(ctx,b);return true;}
    const auto resource=EventResource(ctx,saturday_owner,day);if(!resource)return false;
    const auto widget=saturday_widgets+8*256;Copy(widget,element,256);Write(widget+220,resource);
    auto draw=ctx;draw.r4.u64=widget;__imp__sub_823D4008(draw,b);return true;
  }
  for(uint32_t row=0;row<4;++row){
    const auto first=Elements(row);if(!first || element<first || element>=first+16*256)continue;
    const auto index=(element-first)/256;
    if(index>=12){
      const auto day=MonthBase(saturday_owner)+row*7+6;
      const auto appearance=GetUniverseAppearance(5,day);
      const auto snapshot=UniverseCalendarReadSnapshot();
      if(!UniverseNativeEditorFormOpen() && (PpvAt(snapshot.ppvs,day) || (row==3 && (appearance.logo>=0 || !appearance.logo_mod.empty()))) &&
         UniverseCalendarCard(5,day))return true;
      return false;
    }
    constexpr uint32_t logo_index[]={0,2,1};
    if(!(UniverseWeeklyShowMask()&(1u<<logo_index[index/4])))return true;
    if(index%4==3)return false;
    const auto image=weekly_external[logo_index[index/4]];
    if(image){
      UniverseImageScope replacement(image);
      __imp__sub_823D4008(ctx,b);return true;
    }
    const auto resource=weekly_logo_resources[logo_index[index/4]];if(!resource)return false;
    const auto widget=saturday_widgets+8*256;
    Copy(widget,element,256);Write(widget+220,resource);
    auto c=ctx;c.r4.u64=widget;__imp__sub_823D4008(c,b);return true;
  }
  return false;
}

namespace {
using BrandStripColor=std::array<uint8_t,3>;

BrandStripColor DominantBrandStripColor(const svr2011::UniverseNativeImage& logo){
 struct Shade {unsigned weight=0;};
 std::array<Shade,24> hues{};
 const auto& pixels=logo.image.rgba;
 const auto step=std::max<size_t>(1,pixels.size()/4/4096);
 for(size_t at=0;at+3<pixels.size();at+=4*step){
  const int red=pixels[at],green=pixels[at+1],blue=pixels[at+2];
  const int light=std::max({red,green,blue});
  const int chroma=light-std::min({red,green,blue});
  if(pixels[at+3]<96 || light<80 || chroma<38)continue;
  const float hue=(light==red?float(green-blue):light==green?2.f*chroma+blue-red:4.f*chroma+red-green)/chroma;
  const auto bucket=(int(std::lround(hue*4))+24)%24;
  hues[bucket].weight+=unsigned(chroma)*pixels[at+3];
 }
 const auto best=std::max_element(hues.begin(),hues.end(),[](auto a,auto z){return a.weight<z.weight;});
 if(!best->weight)return {};
 const float hue=float(best-hues.begin())*.25f;
 BrandStripColor color;
 for(size_t channel=0;channel<color.size();++channel){
  constexpr float offset[]={5.f,3.f,1.f};
  const float phase=std::fmod(hue+offset[channel],6.f);
  color[channel]=uint8_t(255.f-235.f*std::clamp(std::min(phase,4.f-phase),0.f,1.f));
 }
 return color;
}

const svr2011::UniverseNativeImage* MatchHeaderStrip(const svr2011::UniverseArenaChoice& choice){
 static std::map<std::pair<int,std::string>,BrandStripColor> colors;
 static std::map<BrandStripColor,svr2011::UniverseNativeImage> strips;
 const auto key=std::pair{choice.arena,choice.mod};
 auto color=colors.find(key);
 if(color==colors.end()){
  const auto* logo=svr2011::UniversePresentationImage(choice,false);
  if(!logo)return nullptr;
  color=colors.emplace(key,DominantBrandStripColor(*logo)).first;
 }
 const auto& rgb=color->second;
 if(rgb==BrandStripColor{})return nullptr;
 auto [it,created]=strips.try_emplace(rgb);
 if(created){
  auto& image=it->second.image;
  image.width=128;image.height=16;image.rgba.resize(image.width*image.height*4);
  for(unsigned y=0;y<image.height;++y)for(unsigned x=0;x<image.width;++x){
   const float edge=std::min({1.f,x/13.f,(image.width-1-x)/13.f});
   const float height=1.f-std::abs(2.f*y/(image.height-1)-1.f);
   const float strength=std::pow(height,.9f);
   const auto at=(y*image.width+x)*4;
   for(unsigned ch=0;ch<rgb.size();++ch)image.rgba[at+ch]=uint8_t(rgb[ch]*(.12f+.34f*strength));
   image.rgba[at+3]=uint8_t(255.f*strength*edge);
  }
 }
 return &it->second;
}
}

bool svr2011::DrawUniverseMatchAppearance(PPCContext& ctx,uint8_t* b,uint32_t ui,uint32_t element,uint32_t owner){
  Scope scope(b);
  const auto root=Read(0x82EDE628);if(!root)return false;
  const auto matches=owner?Read(owner+260):0;
  if(!matches || Read(matches+272)!=ui)return false;
  const auto flat=Read(ui+8);if(!flat)return false;
  const bool logo=element==flat+117*256;
  const bool background=element==flat+102*256;
  const auto group=Read(matches+3748);
  const auto header=group<64?Read(matches+(967+group)*4):0;
  // Native 82496F20 enables one of four strips directly before the row label.
  const bool weekly_strip=header>=4 && header<4095 &&
    element>=flat+(header-4)*256 && element<=flat+(header-2)*256;
  if(!logo && !background && !weekly_strip)return false;
  const auto snapshot=UniverseCalendarReadSnapshot();
  if(!snapshot.ready || !snapshot.editing)return false;
  const auto day=snapshot.current_day;
  const auto ppv=PpvAt(snapshot.ppvs,day);
  const auto show=ppv || day%7==6?5u:CalendarResolveShow(snapshot.history,day,snapshot.weekdays[day%7]);
  if(!show)return false;
  const auto look=GetUniverseAppearance(show,day);
  if(weekly_strip){
    if(show!=1 && show!=2 && show!=4)return false;
    const auto choice=UniverseShowLogo(show,day);
    // Keep the authored red and blue strips for the original RAW/SmackDown logos.
    if(choice.mod.empty() && ((show==1 && choice.arena==1) || (show==2 && choice.arena==0)))return false;
    const auto* image=MatchHeaderStrip(choice);
    if(!image)return false;
    UniverseImageScope replacement(image);
    __imp__sub_823D4008(ctx,b);
    return true;
  }
  constexpr int ppv_arenas[]={9,10,11,12,16,15,14,4,6,18,7,8};
  int fallback=show==1?1:show==2?0:show==4?50:ppv_arenas[ppv?PpvNativeTemplate(ppv->template_month):(day/28)%12];
  UniverseArenaChoice choice{fallback,{},"",logo};
  const auto mods=logo?UniverseLogoChoices():UniverseArenaChoices();
  const auto& mod=logo?look.logo_mod:look.arena_mod;
  if(!mod.empty()){
    for(const auto& candidate:mods)if(candidate.mod==mod){choice=candidate;break;}
  }else if(logo){
    constexpr int logo_arenas[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
    if(look.logo>=17)return false;
    if(look.logo>=0)choice.arena=logo_arenas[look.logo];
    else if(show!=5 && show!=4)return false; // The third brand also has an authored fallback.
  }else{
    if(look.arena<0 && show!=4)return false;
    if(look.arena>=0)choice.arena=look.arena;
  }
  choice.logo_image=logo;
  if(logo && (look.logo>=0 || !look.logo_mod.empty()))choice=UniverseShowLogo(show,day);
  const auto image=UniversePresentationImage(choice,!logo);
  if(!image)return false;
  UniverseImageScope replacement(image);
  __imp__sub_823D4008(ctx,b);
  return true;
}


bool svr2011::DrawUniverseTickerText(PPCContext& ctx,uint8_t* b,uint32_t ui,uint32_t element){
  if(!ticker_text || !ticker_word)return false;
  Scope scope(b);
  const auto manager=Read(0x82EDE628);
  if(!manager || Read(manager+52)!=ui || !Read(ui+44))return false;
  const auto flat=Read(ui+8);
  if(!flat || element!=flat+634*256)return false;
  if(UniverseNativeEditorNameOpen())return true;
  if(UniverseNativeEditorTournamentOpen()){
    if(!UniverseNativeEditorTournamentEditionOpen() || !ticker_notice)return true;
    const auto caption=UniverseUiText("KING OF THE RING");
    if(caption.size()>=64)return true;
    std::memcpy(b+ticker_notice,caption.c_str(),caption.size()+1);
    std::array<uint8_t,76> parent;std::memcpy(parent.data(),b+ui+144,parent.size());
    Copy(ticker_text,element,256);Write(ticker_text+216,ticker_notice);Write(ticker_text+236,0);
    auto draw=ctx;draw.r4.u64=ticker_text;__imp__sub_823D4008(draw,b);
    std::memcpy(b+ui+144,parent.data(),parent.size());
    return true;
  }
  const auto text=Read(element+216);if(!text)return false;
  std::string label;
  for(uint32_t i=0;i<128 && b[text+i];++i)label+=char(b[text+i]);
  const bool tonight=label.find("TONIGHT")!=std::string::npos;
  if(!tonight && label.find("ESTA NOCHE")==std::string::npos)return false;
  const auto snapshot=UniverseCalendarReadSnapshot();if(!snapshot.ready)return false;
  const auto day=snapshot.current_day;const auto ppv=PpvAt(snapshot.ppvs,day);
  const auto show=ppv || day%7==6?5u:CalendarResolveShow(snapshot.history,day,snapshot.weekdays[day%7]);
  if(!show)return false;
  if(ticker_notice){
    const auto notice=UniverseWeeklyBookingNotice(day,show);
    if(!notice.empty() && notice.size()<64){
      std::memcpy(b+ticker_notice,notice.c_str(),notice.size()+1);
      std::array<uint8_t,76> parent;std::memcpy(parent.data(),b+ui+144,parent.size());
      Copy(ticker_text,element,256);Write(ticker_text+216,ticker_notice);Write(ticker_text+236,0);
      auto draw=ctx;draw.r4.u64=ticker_text;__imp__sub_823D4008(draw,b);
      std::memcpy(b+ui+144,parent.data(),parent.size());
      return true;
    }
  }
  if(!tonight || !snapshot.editing)return false;
  const auto look=GetUniverseAppearance(show,day);
  constexpr int arenas[]={1,0,50,9,10,11,12,16,15,14,4,6,18,7,8,2,17};
  constexpr int ppv_arenas[]={9,10,11,12,16,15,14,4,6,18,7,8};
  int arena=show==1?1:show==2?0:show==4?50:ppv_arenas[ppv?PpvNativeTemplate(ppv->template_month):(day/28)%12];
  if(look.logo>=0 && look.logo<17)arena=arenas[look.logo];
  UniverseArenaChoice choice{arena,{},"",true};
  if(!look.logo_mod.empty())for(const auto& candidate:UniverseLogoChoices())if(candidate.mod==look.logo_mod){choice=candidate;break;}
  const auto image=UniverseTickerImage(choice);if(!image)return false;
  std::array<uint8_t,76> parent;std::memcpy(parent.data(),b+ui+144,parent.size());
  // Keep the footer's own font, metrics, transforms and animation. Only its
  // E147 atlas rectangle changes; no resource from another layout is borrowed.
  Copy(ticker_text,element,256);Write(ticker_text+216,ticker_word);Write(ticker_text+236,0);
  auto draw=ctx;draw.r3.u64=ui;draw.r4.u64=ticker_text;
  {UniverseImageScope replacement(image);__imp__sub_823D4008(draw,b);}
  std::memcpy(b+ui+144,parent.data(),parent.size());
  return true;
}
