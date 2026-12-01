#pragma once
#include "universe_calendar_model.h"
namespace rex::ui { class ImGuiDrawer; }
namespace rex::input { class InputSystem; }
namespace svr2011 {
void InstallUniverseCalendarPage(rex::ui::ImGuiDrawer*,rex::input::InputSystem*);
bool UniverseCalendarHoldsInput();
void UniverseCalendarRequestOpen();
UniverseCalendarSnapshot UniverseCalendarReadSnapshot();
bool UniverseCalendarSubmit(uint32_t revision,uint32_t current_day,uint32_t show,uint32_t weekday,uint32_t matches,int replacing_minor_day=-1);
struct UniverseCalendarReply { bool pending=false,ok=false;uint32_t serial=0,effective_day=0;std::string message; };
UniverseCalendarReply UniverseCalendarGetReply();
}
