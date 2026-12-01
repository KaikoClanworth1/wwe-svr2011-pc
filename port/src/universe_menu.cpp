#include "universe_logging.h"
#include "universe_locale.h"
#include "universe_titles.h"
#include "universe_rosters.h"
#include "universe_appearance.h"
#include <algorithm>
#include <cstring>
#include "universe_menu.h"
#include "universe_match_stakes.h"
#include "menu_touch.h"
#include "menu_hooks.h"
#include "universe_menu_model.h"
#include "universe_calendar_page.h"
#include "universe_native_editor.h"
#include "universe_schedule_native.h"
#include "svr2011_pch.h"
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <array>
#include <atomic>
#include <cstring>
#include <cmath>
#include <vector>
#include <string_view>

namespace {
std::atomic<bool> selected{false};
bool ready=false,third_rank=false,sd_idle=false,raw_snapshot=false;
uint32_t raw_index=20;int third_refresh=0;
float matches_rows_shift=-18.f; // expanded MATCHES layout: rows below SELECT MATCH
rex::memory::Memory* menu_memory=nullptr;
uint32_t buffers=0,label=0,rank_label=0,brand_labels=0,stakes_banner=0;
constexpr uint32_t kMaxVsNodes=12, kVsNodeBytes=256;
thread_local bool painting=false;
thread_local uint32_t painting_owner=0;
uint32_t Read(uint8_t* b,uint32_t a){return uint32_t(b[a])<<24|uint32_t(b[a+1])<<16|uint32_t(b[a+2])<<8|b[a+3];}
void Write(uint8_t* b,uint32_t a,uint32_t v){b[a]=v>>24;b[a+1]=v>>16;b[a+2]=v>>8;b[a+3]=v;}
void Float(uint8_t* b,uint32_t a,float f){uint32_t v;std::memcpy(&v,&f,4);Write(b,a,v);}

// Draw a separate row in the existing parent transform, after the native
// My WWE label has finished drawing. Never replace group descriptors, cached
// resource pointers, flat-element arrays, or the layout's preprocessing flags.
int MyWweGroup(uint8_t* b,uint32_t ui,uint32_t element){
  const auto table=Read(b,ui+12);if(!table)return -1;
  for(uint32_t group=6;group<=10;++group){
    const auto descriptor=table+group*12;
    const auto count=Read(b,descriptor),elements=Read(b,descriptor+4);
    if(count!=(group==7 || group==9?13u:20u) || !elements)continue;
    const auto index=group==7 || group==9?10u:15u;
    if(element==elements+index*256 && !Read(b,element+196))return int(group);
  }
  return -1;
}
bool PrepareRow(uint8_t* b,uint32_t ui,uint32_t original_label,uint32_t group){
  if(!buffers || !label || group<6 || group>10)return false;
  const auto table=Read(b,ui+12);if(!table)return false;
  const auto standard=Read(b,table+7*12+4);if(!standard)return false;
  const uint32_t sources[]={standard+4*256,standard+5*256,original_label};
  for(uint32_t k=0;k<3;++k){
    if(!Read(b,sources[k]+192))return false; // resource must already be resolved
  }
  for(uint32_t k=0;k<3;++k){
    const auto at=buffers+k*256;
    std::memcpy(b+at,b+sources[k],256);
    Float(b,at+4,k==2?6.f:0.f);
    const int offset=group==6?int(matches_rows_shift):group==8 && svr2011::UniverseThirdBrandVisible()?18:0;
    Float(b,at+8,float(int(svr2011::UniverseMenuExtraY(group))+offset));
    Write(b,at+196,k==1 && !selected.load()?1:0);
  }
  Write(b,buffers+2*256+216,label);Write(b,buffers+2*256+236,0);
  if(!ready)UNIVERSE_LOG_INFO("Universe menu: isolated CUSTOMIZE UNIVERSE row ready");
  ready=true;return true;
}
float GetF(uint8_t* b,uint32_t a){const auto v=Read(b,a);float f;std::memcpy(&f,&v,4);return f;}
// RAW's row frame: same column as SD's frame (index 10), the nearest row above
// it. Found at runtime so no fixed index is assumed. Idle unless RAW is selected.
uint32_t RawFrame(uint8_t* b,uint32_t ranks){
  const auto sd=ranks+10*256;const float sx=GetF(b,sd+4),sy=GetF(b,sd+8);
  uint32_t best=0;float by=-1e9f;
  for(uint32_t i=0;i<20;++i){if(i==10)continue;const auto e=ranks+i*256;if(!Read(b,e+192))continue;
    const float x=GetF(b,e+4),y=GetF(b,e+8);
    if(std::fabs(x-sx)<.5f && y<sy-1.f && y>by){best=e;by=y;}}
  if(best)raw_index=(best-ranks)/256;
  static bool told=false;if(best && !told){told=true;UNIVERSE_LOG_INFO("Universe menu: RAW ranking frame is element {}",raw_index);}
  return best;
}
uint32_t IdleRow(uint8_t* b,uint32_t ranks){
  const auto state=painting_owner?Read(b,painting_owner+56):0;
  // Snapshot of RAW's frame taken while SmackDown was selected: a frame that
  // is never in the selected (red) state, whatever row is current now.
  if(raw_snapshot)return buffers+8*256;
  const auto raw=RawFrame(b,ranks);
  return raw && state!=3?raw:ranks+10*256;
}
bool PrepareThirdRank(uint8_t* b,uint32_t ui,uint32_t group){
  if(!rank_label || group!=8 || !svr2011::UniverseThirdBrandVisible())return false;
  const auto table=Read(b,ui+12);
  const auto standard=Read(b,table+7*12+4),ranks=Read(b,table+8*12+4);
  if(!standard || !ranks)return false;
  // The third row frame copies SmackDown's row. That element carries its own
  // selected/blinking look, so use a snapshot taken while SD was NOT selected.
  const uint32_t row=IdleRow(b,ranks);
  const uint32_t sources[]={row,ranks+8*256,ranks+17*256};
  for(auto source:sources)if(!Read(b,source+192))return false;
  const auto name=svr2011::UniverseEventDisplayName(4,0,svr2011::GetUniverseAppearance(4,0));
  const auto size=std::min<size_t>(name.size(),63);
  std::memcpy(b+rank_label,name.data(),size);b[rank_label+size]=0;
  for(uint32_t k=0;k<3;++k){
    const auto node=buffers+(4+k)*256;
    std::memcpy(b+node,b+sources[k],256);
    Float(b,node+4,k==2?18.f:164.f);Float(b,node+8,89.f);
    Write(b,node+196,k==1 && !third_rank?1:0);
  }
  const auto text=buffers+6*256;
  Write(b,text+216,rank_label);Write(b,text+236,0);
  return true;
}
// Drawing an element temporarily changes its parent colour/transform. Restore
// exactly that small state block between primitives and on scope exit.
struct ParentState {
  uint8_t* b;uint32_t ui;std::array<uint8_t,76> saved{};
  ParentState(uint8_t* base,uint32_t layout):b(base),ui(layout){std::memcpy(saved.data(),b+ui+144,saved.size());}
  void Restore(){std::memcpy(b+ui+144,saved.data(),saved.size());}
  ~ParentState(){Restore();}
};
}

namespace svr2011 {
void RefreshUniverseMenuAfterReset(PPCContext& ctx,uint8_t* b){
  third_rank=false;
  third_refresh=0;
  sd_idle=false;
  raw_snapshot=false;
  UniverseTitleThirdRankSelect(ctx,b,false);
}
void InstallUniverseMenu(rex::memory::Memory* m){
  menu_memory=m;
  InstallUniverseNativeEditor(m);
  brand_labels=m->SystemHeapAlloc(2*256);
  stakes_banner=m->SystemHeapAlloc((kMaxVsNodes+4)*kVsNodeBytes);
  buffers=m->SystemHeapAlloc(10*256);label=m->SystemHeapAlloc(64);rank_label=m->SystemHeapAlloc(64);
  if(buffers && label){const auto title=UniverseUiText("CUSTOMIZE UNIVERSE");std::memcpy(m->virtual_membase()+label,title.c_str(),title.size()+1);}
  else REXLOG_ERROR("Universe menu: allocation failed; native menu kept unchanged");
}
}
REX_EXTERN(__imp__sub_824936C0);
REX_HOOK_RAW(sub_824936C0){
  auto custom=selected.load();uint32_t result=0;const bool previous_third=third_rank;
  if(ready && svr2011::UniverseThirdRankRoute(ctx.r4.u32,ctx.r5.u32,ctx.r6.u32!=0,
       svr2011::UniverseThirdBrandVisible() && !custom,third_rank,result)){
    if(previous_third!=third_rank){svr2011::UniverseTitleThirdRankSelect(ctx,base,third_rank);if(third_rank)third_refresh=30;}
    ctx.r3.u64=result;return;
  }
  if(previous_third!=third_rank)svr2011::UniverseTitleThirdRankSelect(ctx,base,third_rank);
  if(ready && svr2011::UniverseMenuRoute(ctx.r4.u32,ctx.r5.u32,ctx.r6.u32!=0,custom,result)){
    selected=custom;ctx.r3.u64=result;return;
  }
  const auto from=ctx.r4.u32,direction=ctx.r5.u32;
  __imp__sub_824936C0(ctx,base);
  if(ctx.r3.u32==1 && direction<=1){
    auto next=ctx;
    next.r3.u64=0;
    next.r4.u64=1;
    next.r5.u64=direction;
    next.r6.u64=0;
    __imp__sub_824936C0(next,base);
    if(next.r3.u32!=1 && next.r3.u32!=from)ctx.r3.u64=next.r3.u32;
    else ctx.r3.u64=direction?2:0;
  }
  // Moving up into SD from a row below it (NEWS may be disabled, so it can
  // come from MY WWE too): with a third brand, land on the third row.
  if(ready && !custom && direction==0 && from>4 && from<=7 && ctx.r3.u32==4 && !third_rank &&
     svr2011::UniverseThirdBrandVisible()){
    third_rank=true;svr2011::UniverseTitleThirdRankSelect(ctx,base,true);third_refresh=30;
  }
}
REX_EXTERN(__imp__sub_82493F88);
bool svr2011::UniverseOpenNativeCardCustomization(PPCContext& context,uint8_t* b,uint32_t root,uint32_t screen){
 if(!root || Read(b,root+260)!=screen)return false;
 const auto previous=Read(b,root+56);
 const auto state=Read(b,root+296);
 const auto refusal=Read(b,root+300);
 // 82493F88 ignores the request only while flag 0x4000 is set. Otherwise
 // row 1 opens the native Custom Match route through either branch: +296=4
 // or the root transition +300=5 (seen in svr2011_228.log, which then
 // showed the match type menu and selector).
 if(Read(b,root+28+64)&0x4000)return false;
 Write(b,root+56,1);
 auto call=context;
 call.r3.u64=root+28;
 __imp__sub_82493F88(call,b);
 Write(b,root+56,previous);
 const auto now=Read(b,root+296),refused=Read(b,root+300);
 const bool opened=now==4 || refused==5;
 UNIVERSE_LOG_INFO("Universe match edit: native custom route state {} -> {}, refusal {} -> {}, opened {}",
                   state,now,refusal,refused,opened);
 return opened;
}
REX_HOOK_RAW(sub_82493F88){
  if(ready && selected.load() && !(Read(base,ctx.r3.u32+64)&0x4000)){
    svr2011::UniverseNativeEditorOpen(ctx,base,ctx.r3.u32-28);
    UNIVERSE_LOG_INFO("Universe menu: CUSTOMIZE UNIVERSE selected");return;
  }
  __imp__sub_82493F88(ctx,base);
}
REX_EXTERN(__imp__sub_82495180);
REX_HOOK_RAW(sub_82495180){selected=false;ready=false;third_rank=false;svr2011::UniverseTitleThirdRankSelect(ctx,base,false);svr2011::UniverseNativeEditorReset();__imp__sub_82495180(ctx,base);}
REX_EXTERN(__imp__sub_824954B0);
REX_HOOK_RAW(sub_824954B0){
  const auto owner=ctx.r3.u32,state=Read(base,owner+56);
  const auto previous=painting;const auto previous_owner=painting_owner;painting=true;painting_owner=owner;
  if(selected.load())Write(base,owner+56,2);
  svr2011::UniverseNativeEditorFrameBegin();
  svr2011::UniverseScheduleFrameBegin(owner);
  if(third_refresh>0){--third_refresh;if(third_rank && third_refresh%10==0)svr2011::UniverseTitleThirdRankRebuild(ctx,base);}
  __imp__sub_824954B0(ctx,base);
  svr2011::UniverseNativeEditorFrameEnd(base,owner);
  Write(base,owner+56,state);painting=previous;painting_owner=previous_owner;
}
REX_EXTERN(__imp__sub_823D4008);
namespace {
float ReadFloat(uint8_t* base,uint32_t address){
 const auto bits=Read(base,address);
 float value;
 std::memcpy(&value,&bits,sizeof(value));
 return value;
}

std::string VsStipulation(PPCContext& ctx,uint8_t* b,uint32_t node,uint8_t rule){
 switch(rule){
  case 0x00:return "ONE ON ONE";
  case 0x0D:return "TRIPLE THREAT";
  case 0x0E:return "FATAL 4-WAY";
 }
 const auto source=Read(b,node+216);
 std::string name;
 if(source)for(unsigned i=0;i<96 && b[source+i];++i)name+=char(b[source+i]);
 if(name.empty())name=svr2011::GameString(ctx,b,27400+rule);
 return name;
}

void SetVsCaption(uint8_t* b,uint32_t node,uint32_t caption,std::string_view text,float y,float scale){
 const auto length=std::min<size_t>(text.size(),kVsNodeBytes-1);
 std::memcpy(b+caption,text.data(),length);b[caption+length]=0;
 Write(b,node+196,0);b[node+145]=0;
 Write(b,node+216,caption);Write(b,node+236,0);
 Float(b,node+8,y);
 Float(b,node+16,ReadFloat(b,node+16)*scale);
 Float(b,node+20,ReadFloat(b,node+20)*scale);
}

struct VsCaptionDraw {
 uint32_t final_node=0;
 uint64_t revision=0;
};
thread_local VsCaptionDraw pending_vs_caption;

bool PrepareVsStakesGroup(PPCContext& ctx,uint8_t* b,uint32_t group){
 const auto nodes=Read(b,group+112),count=Read(b,group+76);
 if(!nodes || !count || count>kMaxVsNodes || Read(b,group+116) || ReadFloat(b,group+132)<=0.f)return false;
 uint32_t format=0,title=0;
 std::array<uint32_t,3> names{};
 for(unsigned i=0;i<count;++i){
  const auto node=nodes+i*kVsNodeBytes;
  const auto* data=reinterpret_cast<const char*>(b+node+96);
  const auto* end=std::find(data,data+48,'\0');
  const std::string_view name(data,end-data);
  if(!name.starts_with("font"))continue;
  if(name.ends_with("_sub"))format=node;
  else if(name.ends_with("_champ"))title=node;
  else if(name.ends_with("_lname"))names[0]=node;
  else if(name.ends_with("_rname"))names[1]=node;
  else if(name.ends_with("_vs"))names[2]=node;
 }
 if(!format)return false;
 const auto definition=Read(b,format+192);
 if(!definition || Read(b,definition+4)!=1)return false;
 const auto x=ReadFloat(b,format+4),format_y=ReadFloat(b,format+8);
 if(x<220.f || x>420.f || format_y<190.f || format_y>270.f)return false;
 const auto banner=svr2011::UniverseMatchStakesPreviewBanner();
 if(!banner.edited)return false;
 const bool ordinary=banner.championship.empty() && banner.suffix.empty();

 // The game freezes these widget values when opening the VS layout. Copy
 // the actual group for this draw only, with captions from the committed card.
 const auto group_copy=stakes_banner+(kMaxVsNodes+1)*kVsNodeBytes;
 const auto caption=group_copy+kVsNodeBytes;
 std::memcpy(b+group_copy,b+group,144);
 std::memcpy(b+stakes_banner,b+nodes,count*kVsNodeBytes);
 Write(b,group_copy+112,stakes_banner);
 const auto widget=[&](uint32_t node){return stakes_banner+node-nodes;};
 if(title)Write(b,widget(title)+196,1);
 const float center=names[0]?(format_y+ReadFloat(b,names[0]+8))*.5f:
                    title?(format_y+ReadFloat(b,title+8))*.5f:format_y;
 auto final_node=widget(format);
 if(ordinary && banner.rule==0 && names[0]){
  Write(b,widget(format)+196,1);
  final_node=widget(names[0]);
  const auto shift=center-ReadFloat(b,names[0]+8);
  for(const auto name:names)if(name)Float(b,widget(name)+8,ReadFloat(b,name+8)+shift);
 }else{
  const auto rule=VsStipulation(ctx,b,format,banner.rule);
  if(rule.empty())return false;
  for(const auto name:names)if(name)Write(b,widget(name)+196,1);
  const auto match=banner.MatchLabel(rule)==rule+banner.suffix?
                   rule+svr2011::UniverseUiText(banner.suffix):
                   svr2011::UniverseUiText(banner.MatchLabel(banner.stipulation));
  const auto top=banner.championship.empty()?match:svr2011::UniverseUiText(banner.championship);
  const auto bottom=banner.championship.empty()?svr2011::UniverseUiText(banner.contender_title):match;
  if(bottom.empty()){
   SetVsCaption(b,widget(format),caption,top,center,top.size()>34?.68f:.93f);
  }else{
   auto title_widget=title?widget(title):stakes_banner+count*kVsNodeBytes;
   if(!title){
    std::memcpy(b+title_widget,b+format,kVsNodeBytes);
    Write(b,group_copy+76,count+1);
   }
   SetVsCaption(b,title_widget,caption,top,center-10.f,top.size()>34?.68f:.93f);
   SetVsCaption(b,widget(format),caption+kVsNodeBytes,bottom,center+12.f,bottom.size()>38?.64f:.74f);
  }
 }
 pending_vs_caption={final_node,banner.revision};
 ctx.r4.u64=group_copy;
 return true;
}
}

REX_EXTERN(__imp__sub_823CE528);
REX_HOOK_RAW(sub_823CE528){
 const auto previous=pending_vs_caption;
 pending_vs_caption={};
 if(stakes_banner && svr2011::UniverseMatchStakesAvailable())
  PrepareVsStakesGroup(ctx,base,ctx.r4.u32);
 __imp__sub_823CE528(ctx,base);
 pending_vs_caption=previous;
}

REX_HOOK_RAW(sub_823D4008){
  svr2011::MenuTouchDrawElement(ctx,base);
  const auto ui=ctx.r3.u32,element=ctx.r4.u32;
  if(element && element==pending_vs_caption.final_node && !Read(base,element+196))
    svr2011::UniverseMatchStakesNativeBannerDrawn(pending_vs_caption.revision);
  int group=-1;
  bool shift_rank_menu=false,third_row=false;
  float match_shift=0;
  uint32_t match_source=0,match_text=0;
  float match_y=0;
  bool match_move_y=false,match_row=false;
  if(painting){
    const auto root=Read(base,0x82EDE628);
    if(root && Read(base,root+128)==ui){
      const auto table=Read(base,ui+12);
      // The neutral collapsed layout has a red Schedule bar. Suppress only
      // that draw while the new row is selected, without modifying its data.
      if(selected.load() && table && element==Read(base,table+7*12+4)+5*256)return;
      const auto matches=table?Read(base,table+6*12+4):0;
      const auto text_is=[&](uint32_t node,std::string_view label){
        const auto text=Read(base,node+216);
        if(!menu_memory || !text || text>=0xfffffff0)return false;
        const auto heap=menu_memory->LookupHeap(text);
        if(!heap || heap->QueryRangeAccess(text,text+15)==rex::memory::PageAccess::kNoAccess)return false;
        if(base[text+label.size()]!=0)return false;
        for(unsigned c=0;c<label.size();++c){
          auto value=base[text+c];
          if(value>='a' && value<='z')value=uint8_t(value-'a'+'A');
          if(value!=label[c])return false;
        }
        return true;
      };
      const auto named=[&](uint32_t node,std::string_view name){
        return std::memcmp(base+node+96,name.data(),name.size())==0 && base[node+96+name.size()]==0;
      };
      // The "SELECT MATCH" string of the expanded MATCHES group, reused as
      // the label of the single row in every layout.
      uint32_t select_text=0;
      if(matches && Read(base,table+6*12)==20)
        for(unsigned i=0;i<20 && !select_text;++i)
          if(text_is(matches+i*256,"SELECT MATCH"))select_text=Read(base,matches+i*256+216);
      const bool in_matches=matches && Read(base,table+6*12)==20 && element>=matches && element<matches+20*256;
      // Collapsed layouts: the MATCHES row reads SELECT MATCH, same font/size.
      if(!in_matches && select_text && text_is(element,"MATCHES"))match_text=select_text;
      if(in_matches){
        // Expanded MATCHES group (svr2011_228.log): match01/02/03 panel
        // (y 0/8/50), font002_match "MATCHES" header (x6 y1), sub-rows
        // tex03_01/02 frames, tex04_01/02 highlight, font000_01/02 text
        // (y 17/35), then the top-level rows: tex01_cale bar + font002_cale
        // text (y 60), 18 apart. Show SELECT MATCH as one top-level row.
        float select_y=0,custom_y=0,schedule_y=0,rank_y=0,top_y=0;
        for(unsigned i=0;i<20;++i){
          const auto node=matches+i*256;
          const float y=GetF(base,node+8);
          if(text_is(node,"SELECT MATCH"))select_y=y;
          else if(text_is(node,"CUSTOM MATCH") || text_is(node,"CUSTOMIZE MATCH"))custom_y=y;
          else if(text_is(node,"SCHEDULE"))schedule_y=y;
          else if(text_is(node,"RANKINGS"))rank_y=y;
          if(named(node,"UNIVmenytex02_match01"))top_y=y;
        }
        if(custom_y>select_y && custom_y-select_y<40.f && schedule_y>custom_y){
          const float y=GetF(base,element+8),row=custom_y-select_y;
          const float spacing=rank_y>schedule_y?rank_y-schedule_y:row;
          if(named(element,"UNIVmenytex02_match02") || named(element,"UNIVmenytex02_match03") ||
             named(element,"UNIVmenytex03_01") || named(element,"UNIVmenytex03_02") ||
             named(element,"UNIVmenytex04_01") || named(element,"UNIVmenytex04_02") ||
             std::fabs(y-custom_y)<row*.4f ||
             (text_is(element,"SELECT MATCH")))return;
          matches_rows_shift=(top_y+spacing)-schedule_y;
          if(named(element,"UNIVmenytex02_match01")){
            // The native top-level row (standard layout nodes 4 frame and
            // 5 red selected glow, as the CUSTOMIZE UNIVERSE row) in place
            // of the panel's top cap. SELECT MATCH is the current row here.
            match_row=true;match_y=top_y;
          }else if(named(element,"font002_match")){
            match_text=select_text;
          }else if(y>=schedule_y-row*.45f){
            match_shift=(top_y+spacing)-schedule_y;
          }
        }
      }
      group=MyWweGroup(base,ui,element);
      if(table && buffers && rank_label && svr2011::UniverseThirdBrandVisible()){
        const auto ranks=Read(base,table+8*12+4);
        if(ranks && element>=ranks && element<ranks+20*256){
          const auto index=(element-ranks)/256;
          if(third_rank && index==8)return;
          // Native SD row while the third row is selected: draw the live
          // (selected, blinking) element at the third row, not at SD.
          third_row=third_rank && index==10;
          if(!third_rank && index==raw_index && painting_owner && Read(base,painting_owner+56)==4 && Read(base,element+192)){
            std::memcpy(base+buffers+8*256,base+element,256);raw_snapshot=true;
          }
          shift_rank_menu=index==3 || index==4 || index==5 || index==6 || index==14 || index==15 || index==19;
        }
      }
    }
  }
  // Refresh native ranking menu names from the same saved appearance used
  // by EDIT SHOW. Keep the original widget, animation and placement.
  if(painting && brand_labels){
    const auto root=Read(base,0x82EDE628);
    const auto table=root && Read(base,root+128)==ui?Read(base,ui+12):0;
    const auto ranks=table?Read(base,table+8*12+4):0;
    if(ranks)for(unsigned brand=0;brand<2;++brand){
      if(element!=ranks+(16+brand)*256)continue;
      const auto show=brand+1;
      const auto name=svr2011::UniverseEventDisplayName(show,0,svr2011::GetUniverseAppearance(show,0));
      const auto dest=brand_labels+brand*256;const auto size=std::min<size_t>(name.size(),255);
      std::memcpy(base+dest,name.data(),size);base[dest+size]=0;
      Write(base,element+216,dest);
    }
  }
  auto saved=ctx;
  if(!svr2011::UniverseNativeEditorSkip(base,ui,element) && !svr2011::DrawUniverseSelectionBrand(ctx,base,ui,element) && !svr2011::DrawUniverseProfileBrand(ctx,base,ui,element) && !svr2011::DrawUniverseBrandText(ctx,base,ui,element,painting) && !svr2011::DrawUniverseTitleRankArt(ctx,base,ui,element) && !svr2011::DrawUniverseTickerText(ctx,base,ui,element) && !(painting && (svr2011::DrawUniverseMatchTitleArt(ctx,base,ui,element,painting_owner) || svr2011::DrawUniverseWeeklyLogo(ctx,base,ui,element) || svr2011::DrawUniverseMatchAppearance(ctx,base,ui,element,painting_owner)))){
    if(third_row){
      // Temporarily place the original element so its own animation runs.
      std::array<uint8_t,8> position;std::memcpy(position.data(),base+element+4,8);
      if(raw_snapshot){
        // Fixed white frame under the blinking selection.
        const auto frame=buffers+7*256;std::memcpy(base+frame,base+buffers+8*256,256);
        Float(base,frame+4,164.f);Float(base,frame+8,89.f);Write(base,frame+196,0);
        auto draw=ctx;draw.r4.u64=frame;__imp__sub_823D4008(draw,base);
      }
      Float(base,element+4,164.f);Float(base,element+8,89.f);
      __imp__sub_823D4008(ctx,base);
      std::memcpy(base+element+4,position.data(),8);
      std::memcpy(base+buffers+9*256+4,position.data(),8); // SD row position for its idle frame
    }else if(buffers && match_row){
      const auto standard=Read(base,Read(base,ui+12)+7*12+4);
      if(standard && Read(base,standard+4*256+192) && Read(base,standard+5*256+192)){
        for(uint32_t k=4;k<=5;++k){
          const auto copy=buffers+3*256;
          std::memcpy(base+copy,base+standard+k*256,256);
          Float(base,copy+4,0.f);Float(base,copy+8,match_y);Write(base,copy+196,0);
          auto draw=ctx;draw.r4.u64=copy;__imp__sub_823D4008(draw,base);
        }
      }
    }else if(buffers && (match_source || match_text) && !shift_rank_menu){
      const auto copy=buffers+3*256;
      std::memcpy(base+copy,base+(match_source?match_source:element),256);
      if(match_move_y)Float(base,copy+8,match_y);
      if(match_text)Write(base,copy+216,match_text);
      auto draw=ctx;draw.r4.u64=copy;__imp__sub_823D4008(draw,base);
    }else if(shift_rank_menu || match_shift){
      const auto copy=buffers+3*256;
      std::memcpy(base+copy,base+element,256);
      const auto ranks=Read(base,Read(base,ui+12)+8*12+4);
      if(shift_rank_menu && element==ranks+3*256){
        Float(base,copy+16,GetF(base,copy+16)*(60.f/42.f));
      }else{
        Float(base,copy+8,GetF(base,copy+8)+(shift_rank_menu?18.f:match_shift));
      }
      auto draw=ctx;draw.r4.u64=copy;__imp__sub_823D4008(draw,base);
    }else __imp__sub_823D4008(ctx,base);
  }
  if(painting)svr2011::DrawUniverseSaturdayPpvs(saved,base,ui,element);
  svr2011::UniverseNativeEditorDraw(saved,base,ui,element);
  if(group>=0 && !svr2011::UniverseNativeEditorFullscreen() && PrepareRow(base,ui,element,uint32_t(group))){
    if(selected.load())svr2011::UniverseNativeEditorPreview(saved,base,ui,element);

    ParentState parent(base,ui);
    if(PrepareThirdRank(base,ui,uint32_t(group))){
      for(uint32_t k=4;k<7;++k){
        if(k==5 || (k==4 && third_rank))continue; // selected third row: live SD element above
        parent.Restore();auto draw=saved;draw.r4.u64=buffers+k*256;
        __imp__sub_823D4008(draw,base);
      }
    }
    if(third_rank && raw_snapshot && GetF(base,buffers+9*256+4)>1.f){
      // SmackDown's idle frame at its own row while the third row is selected.
      const auto node=buffers+9*256;std::array<uint8_t,8> at;std::memcpy(at.data(),base+node+4,8);
      std::memcpy(base+node,base+buffers+8*256,256);std::memcpy(base+node+4,at.data(),8);Write(base,node+196,0);
      parent.Restore();auto draw=saved;draw.r4.u64=node;__imp__sub_823D4008(draw,base);
    }
    for(uint32_t k=0;k<3;++k){
      parent.Restore();auto draw=saved;draw.r4.u64=buffers+k*256;
      __imp__sub_823D4008(draw,base);
    }
  }
}
