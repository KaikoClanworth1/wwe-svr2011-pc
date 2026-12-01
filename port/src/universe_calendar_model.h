#include "universe_card_limits.h"
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <string>
#include "universe_ppv_model.h"
namespace svr2011 {
struct UniverseCalendarConfig {
  uint32_t from_day=0;
  std::array<uint32_t,3> days{0,4,3}; // RAW, SD, NXT
  std::array<uint32_t,3> matches{5,5,5};
};
inline int CalendarShowIndex(uint32_t id) {return id==1?0:id==2?1:id==4?2:-1;}
inline bool CalendarConfigValid(const UniverseCalendarConfig& c) {
  if(c.from_day%7)return false;
  for(int s=0;s<3;++s) {
    if(c.days[s]>=6 || (c.matches[s]<(s==2?3u:4u) || c.matches[s]>kUniverseWeeklyMax))return false;
    for(int t=0;t<s;++t)if(c.days[s]==c.days[t])return false;
  }
  return true;
}
inline UniverseCalendarConfig CalendarConfigAt(const std::vector<UniverseCalendarConfig>& history,uint32_t day) {
  UniverseCalendarConfig result;
  for(const auto& c:history) {if(c.from_day>day)break;result=c;}
  return result;
}
inline uint32_t CalendarTemplateIndex(uint32_t index,uint32_t native_count,uint32_t target_count) {
  return index+1==target_count?native_count-1:index%(native_count-1);
}
inline uint32_t CalendarResolveShow(const std::vector<UniverseCalendarConfig>& history,uint32_t day,uint32_t native_result) {
  if(day>=100000 || day%7==6 || history.empty())return native_result;
  const auto config=CalendarConfigAt(history,day);
  constexpr uint32_t ids[]={1,2,4};
  for(uint32_t s=0;s<3;++s)if(config.days[s]==day%7)return ids[s];
  return 0;
}
struct UniverseCalendarCell {
  uint32_t day=0, show=0, matches=0;
  uint32_t stored_matches=0;
  bool current=false,planned=false;
};
struct UniverseCalendarSnapshot {
  bool ready=false;
  uint32_t current_day=0;
  uint32_t revision=0;
  bool editing=false;
  std::vector<UniverseCalendarConfig> history;
  std::vector<UniversePpvSetting> ppvs;
  std::vector<uint32_t> ppv_ready_days;
  uint32_t weekly_mask=7;
  std::array<uint32_t,7> weekdays{};
  std::array<uint32_t,12> ppv_slots{};
  std::array<uint32_t,12> card_counts{}; // RAW4 weeks, SD4 weeks, NXT4 weeks
};
inline std::array<UniverseCalendarCell,28> CalendarMonth(const UniverseCalendarSnapshot& s,uint32_t month) {
  std::array<UniverseCalendarCell,28> cells{};
  const auto active=CalendarConfigAt(s.history,s.current_day);
  for(uint32_t i=0;i<28;++i) {
    auto& c=cells[i]; c.day=month*28+i; c.current=c.day==s.current_day;
    c.show=i%7==6 ? (i==27?5:0) : s.weekdays[i%7];
    const auto config=CalendarConfigAt(s.history,c.day);
    // All months show the active weekly layout; dated booking history and stored
    // match results remain untouched. Pending changes activate next week.
    if(i%7!=6 && !s.history.empty()) {
      c.show=0;
      constexpr uint32_t ids[]={1,2,4};
      for(uint32_t show=0;show<3;++show)if((s.weekly_mask&(1u<<show)) && active.days[show]==i%7)c.show=ids[show];
    }
    const int show=c.show==1?0:c.show==2?1:c.show==4?2:-1;
    c.stored_matches=show>=0?s.card_counts[show*4+i/7]:c.show==5?6:0;
    c.planned=show>=0 && !s.history.empty() && c.day>s.current_day;
    c.matches=c.planned ? config.matches[show] : c.stored_matches;
    if(auto ppv=PpvAt(s.ppvs,c.day)) {
      c.show=5;c.matches=ppv->matches;c.planned=c.day>s.current_day;
      bool generated=false;for(auto d:s.ppv_ready_days)generated|=d==c.day;
      if(!generated)c.planned=true;
    }
  }
  return cells;
}
inline uint32_t CalendarWeeklyCount(const std::array<UniverseCalendarCell,28>& cells,uint32_t week) {
  uint32_t count=0;
  if(week>=4)return 0;
  for(uint32_t i=week*7;i<week*7+6;++i) if(CalendarShowIndex(cells[i].show)>=0) ++count;
  return count;
}
inline bool CalendarPrepareChange(const UniverseCalendarSnapshot& s,uint32_t id,uint32_t day,uint32_t matches,
                                 UniverseCalendarConfig& result,std::string& error,int replacing_minor_day=-1) {
  error.clear();
  if(!s.ready || !s.editing) {error="Calendar editing is not ready.";return false;}
  const int index=CalendarShowIndex(id);
  if(index<0) {error="Only RAW, SmackDown and NXT can be edited in this stage.";return false;}
  const uint32_t from=(s.current_day/7+1)*7;
  result=CalendarConfigAt(s.history,from);
  constexpr const char* names[]={"RAW","SMACKDOWN","NXT"};
  constexpr const char* days[]={"MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY"};
  if(day>=6){error="Weekly shows must use Monday through Saturday.";return false;}
  if(matches<(index==2?3u:4u) || matches>kUniverseWeeklyMax){error="Unsupported match count for this show.";return false;}
  for(int other=0;other<3;++other)if(other!=index && (s.weekly_mask&(1u<<other)) && result.days[other]==day){
    error=std::string(days[day])+" is already occupied by "+names[other]+". Choose a free day. No shows were moved.";return false;
  }
  for(const auto& event:s.ppvs)if(event.template_month==kMinorShowTemplate && event.day>=from && event.day%7==day && int(day)!=replacing_minor_day){error="This weekday is occupied by a minor show.";return false;}
  if(day==5)for(const auto& ppv:s.ppvs)if(ppv.day>=from && ppv.day%7==5){
    error="A future Saturday already has a PPV. Choose another day.";return false;
  }
  if(result.days[index]==day && result.matches[index]==matches){
    error=std::string(names[index])+" is already scheduled for "+days[day]+" with "+std::to_string(matches)+" matches. No changes are needed.";return false;
  }
  result.from_day=from;result.days[index]=day;result.matches[index]=matches;
  if(!CalendarConfigValid(result)) {error="Choose a free Monday-Saturday and a supported match count.";return false;}
  return true;
}
}
