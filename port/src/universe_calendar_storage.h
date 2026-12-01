#pragma once
#include "universe_calendar_model.h"
#include <istream>
#include <ostream>
#include <sstream>
namespace svr2011 {
inline bool ReadCalendarSettings(std::istream& in,std::vector<UniverseCalendarConfig>& history,uint32_t& revision) {
  std::string line,magic,extra;
  if(!std::getline(in,line))return false;
  std::istringstream header(line);uint32_t parsed_revision=0;
  if(!(header>>magic>>parsed_revision) || magic!="SVRCAL1" || !parsed_revision || (header>>extra))return false;
  std::vector<UniverseCalendarConfig> parsed;
  while(std::getline(in,line)) {
    if(line.find_first_not_of(" \t\r")==std::string::npos)continue;
    std::istringstream row(line);UniverseCalendarConfig c;
    if(!(row>>c.from_day>>c.days[0]>>c.days[1]>>c.days[2]>>c.matches[0]>>c.matches[1]>>c.matches[2]) ||
       (row>>extra) || !CalendarConfigValid(c) || parsed.size()>=4096 ||
       (parsed.empty()?c.from_day!=0:c.from_day<=parsed.back().from_day))return false;
    parsed.push_back(c);
  }
  if(!in.eof() || parsed.empty())return false;
  history=std::move(parsed);revision=parsed_revision;return true;
}
inline void WriteCalendarSettings(std::ostream& out,const std::vector<UniverseCalendarConfig>& history,uint32_t revision) {
  out<<"SVRCAL1 "<<revision<<'\n';
  for(const auto& c:history)out<<c.from_day<<' '<<c.days[0]<<' '<<c.days[1]<<' '<<c.days[2]<<' '
    <<c.matches[0]<<' '<<c.matches[1]<<' '<<c.matches[2]<<'\n';
}
}
