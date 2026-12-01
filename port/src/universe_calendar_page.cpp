#include "universe_card_limits.h"
#include "universe_card_engine.h"
#include "universe_logging.h"
#include "universe_locale.h"
#include "universe_calendar_page.h"
#include "universe_ppv.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <imgui.h>
#include <rex/cvar.h>
#include <rex/input/input_system.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/logging.h>

namespace svr2011 {
namespace {
using namespace rex::input;
using Clock=std::chrono::steady_clock;
std::atomic<bool> opened{false}, release_hold{false};
std::atomic<bool> open_requested{false};
rex::input::InputSystem* input=nullptr;
std::string KeyName(const char* setting) {
  auto name=rex::cvar::Query<std::string>(setting);
  if(name.empty())return "UNASSIGNED";
  if(name=="Return")return "ENTER";
  if(name=="Up")return "UP ARROW";
  if(name=="Down")return "DOWN ARROW";
  if(name=="Left")return "LEFT ARROW";
  if(name=="Right")return "RIGHT ARROW";
  return name;
}
std::string Hint(const char* button,const char* setting,const char* action) {
  return std::string(button)+" = "+KeyName(setting)+"  "+action;
}
const char* ShowName(uint32_t id) {
  switch(id) {case 1:return "RAW";case 2:return "SMACKDOWN";
    case 4:return rex::cvar::Query<bool>("universe_nxt")?"NXT":"SUPERSTARS";
    case 5:return "PAY-PER-VIEW";default:return "EMPTY";}
}
uint16_t Buttons() {
  X_INPUT_STATE s{};
  if(!input || !input->HeldState(0,&s))return 0;
  uint16_t b=s.gamepad.buttons;
  if(s.gamepad.thumb_lx>16000)b|=X_INPUT_GAMEPAD_DPAD_RIGHT;
  if(s.gamepad.thumb_lx<-16000)b|=X_INPUT_GAMEPAD_DPAD_LEFT;
  if(s.gamepad.thumb_ly>16000)b|=X_INPUT_GAMEPAD_DPAD_UP;
  if(s.gamepad.thumb_ly<-16000)b|=X_INPUT_GAMEPAD_DPAD_DOWN;
  return b;
}
class CalendarPage final:public rex::ui::ImGuiDialog {
 public:explicit CalendarPage(rex::ui::ImGuiDrawer* d):ImGuiDialog(d){}
 protected:void OnDraw(ImGuiIO& io)override;
 private:
  int page=0,selected=0;
  uint32_t month=0;
  uint16_t previous=0;
  bool arming=false;
  Clock::time_point next_repeat{};
  UniverseCalendarSnapshot snapshot;
  std::string notice;
  uint32_t edit_show=0,edit_day=0,edit_matches=5;
  int edit_field=0;
  UniversePpvSetting edit_ppv;
};
void CalendarPage::OnDraw(ImGuiIO& io) {
  const auto buttons=Buttons();
  uint16_t pressed=buttons&~previous;
  previous=buttons;
  if(release_hold && !buttons)release_hold=false;
  auto* dl=ImGui::GetForegroundDrawList();
  const float scale=std::min(io.DisplaySize.x/1280.f,io.DisplaySize.y/720.f);
  if(scale<=0)return;
  const float ox=(io.DisplaySize.x-1280*scale)/2,oy=(io.DisplaySize.y-720*scale)/2;
  auto p=[&](float x,float y){return ImVec2(ox+x*scale,oy+y*scale);};
  auto text=[&](float x,float y,float size,ImU32 color,const char* value) {
    const auto label=UniverseUiText(value);dl->AddText(ImGui::GetFont(),size*scale,p(x,y),color,label.c_str());
  };
  constexpr auto white=IM_COL32(240,240,245,255),grey=IM_COL32(175,175,185,255),gold=IM_COL32(255,205,60,255);
  if(!opened) {
    if(open_requested.load()) {
        snapshot=UniverseCalendarReadSnapshot();
        month=snapshot.current_day/28;selected=snapshot.current_day%28;
        page=0;notice.clear();opened=true;open_requested=false;arming=true;
        UNIVERSE_LOG_INFO("Universe calendar: opened from Universe menu, snapshot ready {}",snapshot.ready);
    }
    if(!opened)return;
  }
  if(arming) {pressed=0;if(!buttons)arming=false;}
  uint16_t action=pressed;
  constexpr auto arrows=X_INPUT_GAMEPAD_DPAD_UP|X_INPUT_GAMEPAD_DPAD_DOWN|X_INPUT_GAMEPAD_DPAD_LEFT|X_INPUT_GAMEPAD_DPAD_RIGHT;
  const auto now=Clock::now();
  if(pressed&arrows)next_repeat=now+std::chrono::milliseconds(350);
  else if(!arming && (buttons&arrows) && now>=next_repeat) {
    action|=buttons&arrows;next_repeat=now+std::chrono::milliseconds(140);
  }
  const bool back=pressed&(X_INPUT_GAMEPAD_B|X_INPUT_GAMEPAD_BACK) || ImGui::IsKeyPressed(ImGuiKey_Escape,false);
  const bool confirm=pressed&X_INPUT_GAMEPAD_A;
  if(back) {
    if(page==4 || page==6) {notice="Waiting for settings commit...";}
    else if(page==2 || page==3 || page==5)page=1;
    else if(page==1)page=0;
    else {release_hold=true;opened=false;return;}
    if(page!=4 && page!=6)notice.clear();
  }
  // Snapshot is copied once on open: no inconsistent render-thread reads of guest structures.
  if(page==0 && confirm) {
    if(snapshot.ready)page=1;
    else notice="Universe data is not ready. Return to Universe and try again.";
  } else if(page==1) {
    if(action&X_INPUT_GAMEPAD_DPAD_LEFT)selected=(selected+27)%28;
    if(action&X_INPUT_GAMEPAD_DPAD_RIGHT)selected=(selected+1)%28;
    if(action&X_INPUT_GAMEPAD_DPAD_UP)selected=(selected+21)%28;
    if(action&X_INPUT_GAMEPAD_DPAD_DOWN)selected=(selected+7)%28;
    if(pressed&X_INPUT_GAMEPAD_LEFT_SHOULDER) {if(month) --month;notice.clear();}
    if(pressed&X_INPUT_GAMEPAD_RIGHT_SHOULDER) {if(month<3500) ++month;notice.clear();}
    if(confirm) {
      const auto c=CalendarMonth(snapshot,month)[selected];
      if(selected%7==6 || (selected%7==5 && CalendarShowIndex(c.show)<0)) {
        if(c.day<=snapshot.current_day)notice="Select a future Saturday or Sunday. Current and past events cannot be changed.";
        else if(snapshot.editing) {
          const auto existing=PpvAt(snapshot.ppvs,c.day);
          edit_ppv=existing?*existing:UniversePpvSetting{c.day,c.show==5?(c.day/28)%12:kPpvDefaultTemplate,6,3};
          edit_field=PpvProtectedDate(c.day)?1:0;page=5;notice.clear();
        } else notice="PPV editor is not ready.";
      } else if(!c.show && CalendarWeeklyCount(CalendarMonth(snapshot,month),selected/7)>=3)
        notice="Maximum 3 weekly shows. Empty days do not provide additional show slots.";
      else if(CalendarShowIndex(c.show)>=0 && snapshot.editing) {
        const auto config=CalendarConfigAt(snapshot.history,(snapshot.current_day/7+1)*7);
        const int index=CalendarShowIndex(c.show);
        edit_show=c.show;edit_day=config.days[index];edit_matches=config.matches[index];
        edit_field=0;page=3;notice.clear();
      } else { page=2;notice.clear(); }
    }
  } else if(page==3) {
    if(action&X_INPUT_GAMEPAD_DPAD_UP)edit_field=(edit_field+2)%3;
    if(action&X_INPUT_GAMEPAD_DPAD_DOWN)edit_field=(edit_field+1)%3;
    const int delta=(action&X_INPUT_GAMEPAD_DPAD_RIGHT)?1:(action&X_INPUT_GAMEPAD_DPAD_LEFT)?-1:0;
    if(delta && edit_field==0)edit_day=(edit_day+6+delta)%6;
    if(delta && edit_field==1)edit_matches=(edit_matches-(edit_show==4?3u:4u)+(edit_show==4?5:4)+delta)%(edit_show==4?5:4)+(edit_show==4?3u:4u);
    if(confirm) {
      if(edit_field<2)++edit_field;
      else if((notice="Use the in-game Edit Calendar menu to validate the roster before saving.",false)) {
        page=4;notice="Saving calendar settings...";
      } else notice=UniverseCalendarGetReply().message;
    }
  } else if(page==5) {
    if(action&X_INPUT_GAMEPAD_DPAD_UP)edit_field=(edit_field+3)%4;
    if(action&X_INPUT_GAMEPAD_DPAD_DOWN)edit_field=(edit_field+1)%4;
    const int delta=(action&X_INPUT_GAMEPAD_DPAD_RIGHT)?1:(action&X_INPUT_GAMEPAD_DPAD_LEFT)?-1:0;
    if(delta && edit_field==0) {
      constexpr uint32_t templates[]={kPpvDefaultTemplate,3,4,5,6,8,9,11};int index=0;
      constexpr int count=sizeof(templates)/sizeof(templates[0]);
      for(int i=0;i<count;++i)if(templates[i]==edit_ppv.template_month)index=i;
      if(!PpvProtectedDate(edit_ppv.day))edit_ppv.template_month=templates[(index+count+delta)%count];
    }
    if(delta && edit_field==1 && !PpvNativeRoadDate(edit_ppv.day))edit_ppv.matches=3+(edit_ppv.matches-3+10+delta)%10;
    if(delta && edit_field==2 && !PpvNativeRoadDate(edit_ppv.day))edit_ppv.hosts=1+(edit_ppv.hosts-1+7+delta)%7;
    if(confirm) {
      if(edit_field<3)++edit_field;
      else if(UniversePpvSubmit(snapshot.current_day,edit_ppv,notice))page=6;
    }
  }
  if(page==4) {
    const auto reply=UniverseCalendarGetReply();
    if(!reply.pending) {
      notice=reply.message;
      if(reply.ok) {
        snapshot=UniverseCalendarReadSnapshot();
        month=reply.effective_day/28;selected=int((reply.effective_day+edit_day)%28);page=1;
      } else page=3;
    }
  }
  if(page==6) {
    const auto reply=UniversePpvGetReply();
    if(!reply.pending) {
      notice=reply.message;
      if(reply.ok){snapshot=UniverseCalendarReadSnapshot();page=1;}else page=5;
    }
  }
  if(page!=0){
    dl->AddRectFilled(ImVec2(0,0),io.DisplaySize,IM_COL32(0,0,0,210));
    dl->AddRectFilled(p(55,35),p(1225,690),IM_COL32(12,12,17,255),8*scale);
    dl->AddRect(p(55,35),p(1225,690),white,8*scale,0,2*scale);
    dl->AddRectFilled(p(57,37),p(1223,99),IM_COL32(100,12,18,255));
    text(80,49,29,white,"CUSTOMIZE UNIVERSE");
    text(790,56,19,gold,"WEEKLY SHOWS / PPV EDITOR");
  }
  if(page==0) {
    dl->AddRectFilled(p(450,90),p(1225,590),IM_COL32(8,8,12,245));
    dl->AddRect(p(450,90),p(1225,590),grey,0,0,2*scale);
    text(475,110,28,white,"MODIFICAR UNIVERSO");
    dl->AddRectFilled(p(470,170),p(1205,215),IM_COL32(135,12,18,255));
    dl->AddRect(p(470,170),p(1205,290),IM_COL32(160,25,25,255),0,0,2*scale);
    text(485,178,25,white,"EDITAR CALENDARIO");
    text(485,230,20,white,"Modifica los dias de los shows y sus combates.");
    text(485,258,20,grey,"Anade o edita PPV futuros.");
    text(475,330,19,grey,"Los cambios semanales se activan la semana siguiente.");
    text(475,378,19,gold,snapshot.ready?"Calendario disponible.":"Esperando datos de Universo...");
    if(!notice.empty())text(475,435,18,gold,notice.c_str());
    const auto controls=Hint("A","keybind_a","SELECCIONAR")+"    "+Hint("B","keybind_b","ATRAS");
    text(475,548,18,white,controls.c_str());
    return;
  } else {
    char label[160];
    std::snprintf(label,sizeof(label),UniverseUiText("CYCLE %u  /  MONTH %u     Current Universe day: %u").c_str(),month/12+1,month%12+1,snapshot.current_day);
    text(88,112,23,white,label);
    const char* days[]={"MON","TUE","WED","THU","FRI","SAT","SUN"};
    const auto visible=CalendarMonth(snapshot,month);
    for(int d=0;d<7;++d)text(113+d*158,155,21,grey,days[d]);
    for(int i=0;i<28;++i) {
      const auto c=visible[i];
      const float x=86+(i%7)*158,y=190+(i/7)*89;
      const auto color=c.show==1?IM_COL32(90,17,23,255):c.show==2?IM_COL32(18,40,90,255):c.show==4?IM_COL32(90,75,12,255):IM_COL32(28,28,36,255);
      dl->AddRectFilled(p(x,y),p(x+150,y+81),color,3*scale);
      dl->AddRect(p(x,y),p(x+150,y+81),selected==i?gold:grey,3*scale,0,(selected==i?3:1)*scale);
      const auto ppv=c.show==5?PpvAt(snapshot.ppvs,c.day):nullptr;
      const char* name=c.show==5?PpvTemplateName(ppv?ppv->template_month:month%12):ShowName(c.show);
      // Long PPV names must fit within a single calendar cell.
      const float size=c.show==5?std::min(17.f,134.f/(float(std::char_traits<char>::length(name))*0.62f)):17.f;
      text(x+8,y+9,size,white,name);
      if(c.matches) {
        std::snprintf(label,sizeof(label),UniverseUiText("%u %s").c_str(),c.matches,c.planned?"planned":"stored");
        text(x+8,y+35,17,grey,label);
      }
      if(c.current)text(x+8,y+58,15,gold,"TODAY");
    }
    if(page==2) {
      dl->AddRectFilled(p(175,220),p(1105,500),IM_COL32(9,9,14,250),7*scale);
      dl->AddRect(p(175,220),p(1105,500),gold,7*scale,0,2*scale);
      const auto c=visible[selected];
      text(205,245,28,gold,ShowName(c.show));
      text(205,293,20,white,c.show==5?"PPV editing remains locked, including the Big 4.":"No editable weekly show is available in this cell.");
      if(c.show==5) {
        std::snprintf(label,sizeof(label),UniverseUiText("Native monthly PPV value: %u").c_str(),snapshot.ppv_slots[month%12]);
        text(205,333,20,grey,label);
      }
      text(205,379,20,grey,"No calendar or save data has been changed.");
      const auto hint=Hint("B","keybind_b","BACK");
      text(205,439,20,white,hint.c_str());
    }
    if(page==3 || page==4) {
      dl->AddRectFilled(p(175,210),p(1105,540),IM_COL32(9,9,14,250),7*scale);
      dl->AddRect(p(175,210),p(1105,540),gold,7*scale,0,2*scale);
      text(205,230,28,gold,ShowName(edit_show));
      std::snprintf(label,sizeof(label),UniverseUiText("%s DAY:       < %s >").c_str(),edit_field==0?">":" ",days[edit_day]);
      text(205,286,24,edit_field==0?gold:white,label);
      std::snprintf(label,sizeof(label),UniverseUiText("%s MATCHES:   < %u >").c_str(),edit_field==1?">":" ",edit_matches);
      text(205,330,24,edit_field==1?gold:white,label);
      text(205,374,24,edit_field==2?gold:white,edit_field==2?"> ACCEPT":"  ACCEPT");
      std::snprintf(label,sizeof(label),UniverseUiText("Applies to the weekly series from day %u (next week).").c_str(),(snapshot.current_day/7+1)*7);
      text(205,423,18,grey,label);
      text(205,457,18,grey,"LEFT / RIGHT: change value. UP / DOWN: select field. B: cancel.");
      text(205,493,18,white,page==4?"Saving...":Hint("A","keybind_a","CONFIRM FIELD / ACCEPT").c_str());
    }
    if(page==5 || page==6) {
      const char* hosts[]={"","RAW","SMACKDOWN","RAW + SMACKDOWN","NXT (SHARED RAW/SD)","RAW + NXT (SHARED)","SMACKDOWN + NXT (SHARED)","RAW + SMACKDOWN + NXT"};
      dl->AddRectFilled(p(145,175),p(1135,553),IM_COL32(9,9,14,250),7*scale);
      dl->AddRect(p(145,175),p(1135,553),gold,7*scale,0,2*scale);
      std::snprintf(label,sizeof(label),UniverseUiText("PPV - UNIVERSE DAY %u").c_str(),edit_ppv.day);
      text(175,194,26,gold,label);
      std::snprintf(label,sizeof(label),UniverseUiText("%s TEMPLATE: < %s >").c_str(),edit_field==0?">":" ",PpvTemplateName(edit_ppv.template_month));
      text(175,244,23,edit_field==0?gold:white,label);
      std::snprintf(label,sizeof(label),UniverseUiText("%s MATCHES:  < %u >").c_str(),edit_field==1?">":" ",edit_ppv.matches);
      text(175,286,23,edit_field==1?gold:white,label);
      std::snprintf(label,sizeof(label),UniverseUiText("%s HOSTS:    < %s >").c_str(),edit_field==2?">":" ",hosts[edit_ppv.hosts]);
      text(175,328,23,edit_field==2?gold:white,label);
      text(175,374,23,edit_field==3?gold:white,edit_field==3?"> ACCEPT":"  ACCEPT");
      text(175,423,17,grey,"Each PPV date keeps its own card. Big 4 / special Chamber dates stay protected.");
      text(175,454,17,grey,"NXT still shares RAW/SD wrestlers. It is not an independent native brand yet.");
      text(175,494,18,white,page==6?"Saving...":Hint("A","keybind_a","CONFIRM / ACCEPT").c_str());
    }
  }
  if(!notice.empty())text(88,566,17,gold,notice.c_str());
  text(88,592,16,grey,"Native four-week calendar. Month labels remain numeric until their mapping is verified.");
  const auto actions=Hint("A","keybind_a","SELECT")+"    "+Hint("B","keybind_b","BACK")+
      "    "+Hint("LB","keybind_left_shoulder","PREV MONTH")+"    "+Hint("RB","keybind_right_shoulder","NEXT MONTH");
  text(88,622,18,white,actions.c_str());
  const auto movement=std::string("MOVE: LEFT STICK = ")+KeyName("keybind_lstick_up")+" / "+KeyName("keybind_lstick_down")+
      " / "+KeyName("keybind_lstick_left")+" / "+KeyName("keybind_lstick_right")+"    D-PAD = "+
      KeyName("keybind_dpad_up")+" / "+KeyName("keybind_dpad_down")+" / "+KeyName("keybind_dpad_left")+" / "+KeyName("keybind_dpad_right");
  text(88,652,17,grey,movement.c_str());
}
}
void InstallUniverseCalendarPage(rex::ui::ImGuiDrawer* drawer,rex::input::InputSystem* system) {
  input=system;new CalendarPage(drawer);
}
void UniverseCalendarRequestOpen(){open_requested=true;}
bool UniverseCalendarHoldsInput() {return opened.load()||open_requested.load()||release_hold.load();}
}
