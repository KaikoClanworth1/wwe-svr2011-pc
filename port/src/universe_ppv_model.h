#include "universe_card_limits.h"
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
#include <string>
#include <istream>
#include <ostream>
#include <sstream>
#include <map>
namespace svr2011 {
inline constexpr uint32_t kPpvDefaultTemplate=12,kMinorShowTemplate=13;
// Backlash supplies a valid ordinary event record. Default applies normal
// match rules separately and never exposes 12 as a native month index.
inline uint32_t PpvNativeTemplate(uint32_t theme){return theme<12?theme:3;}
struct UniversePpvSetting {uint32_t day=0,template_month=4,matches=6,hosts=3,stop_day=100000; bool operator==(const UniversePpvSetting&)const=default;};
inline bool PpvOrdinaryTemplate(uint32_t month) {
  return month==kPpvDefaultTemplate || month==3 || month==4 || month==5 || month==6 || month==8 || month==9 || month==11;
}
inline bool PpvRumbleDate(uint32_t day){return day<100000 && day%336==27;}
inline bool PpvWrestlemaniaDate(uint32_t day){return day<100000 && day%336==83;}
inline bool PpvNativeRoadDate(uint32_t day){return day<100000 && (day%336==27 || day%336==83);}
inline bool PpvProtectedDate(uint32_t day) {
  const auto month=(day/28)%12;
  // Verified against the native month->arena branches and arena-name strings.
  return day%28==27 && (month==0 || month==2 || month==7 || month==10 || month==1);
}
inline bool PpvSettingValid(const UniversePpvSetting& p) {
  if(p.stop_day!=100000 && (p.stop_day>=100000 || p.stop_day<=p.day ||
     p.stop_day%336!=p.day%336 || (PpvProtectedDate(p.day) && p.day%28==27) || p.template_month==kMinorShowTemplate))return false;
  if(p.template_month==kMinorShowTemplate)return p.day<100000 && p.day%28!=27 && p.matches>=3 && p.matches<=kUniverseWeeklyMax && p.hosts>=1 && p.hosts<=7;
  const bool theme=PpvProtectedDate(p.day)?p.template_month==(p.day/28)%12:PpvOrdinaryTemplate(p.template_month);
  return p.day<100000 && p.day%7>=5 && theme && p.matches>=3 && p.matches<=kUniversePpvMax && p.hosts>=1 && p.hosts<=7;
}
// Exclusive PPVs require unique participants, with an eight-person floor.
inline uint32_t PpvExclusiveMinimum(uint32_t matches){return matches*2<8?8:matches*2;}
inline std::string PpvExclusiveRosterError(const UniversePpvSetting& p,uint32_t men,uint32_t women){
 if(PpvNativeRoadDate(p.day))return {};
 return UniverseCapacityError(p.matches,men,women,p.template_month==10?1:0,p.template_month==kMinorShowTemplate?kUniverseWeeklyMax:kUniversePpvMax);
}
inline const UniversePpvSetting* PpvAt(const std::vector<UniversePpvSetting>& settings,uint32_t day) {
  const UniversePpvSetting* source=nullptr;
  for(const auto& p:settings){
    if(p.day==day)return &p;
    if(p.template_month!=kMinorShowTemplate && p.day<day && p.day%336==day%336 &&
       (!source || p.day>source->day))source=&p;
  }
  if(!source || source->stop_day<=day)return nullptr;
  // Stable per-date storage permits nested lookups without invalidating callers.
  static thread_local std::map<uint32_t,UniversePpvSetting> recurring;
  auto& result=recurring[day];result=*source;result.day=day;
  return &result;
}
inline bool PpvCustomDate(uint32_t day){return day<100000 && day%28!=27;}
inline bool PpvRetireSeries(std::vector<UniversePpvSetting>& settings,uint32_t day){
  const auto event=PpvAt(settings,day);
  if(!PpvCustomDate(day) || !event || event->template_month==kMinorShowTemplate)return false;
  const auto in_series=[day](const auto& p){
    return p.template_month!=kMinorShowTemplate && p.day%336==day%336;
  };
  std::erase_if(settings,[&](const auto& p){return p.day>=day && in_series(p);});
  UniversePpvSetting* prior=nullptr;
  for(auto& p:settings)
    if(in_series(p) && (!prior || p.day>prior->day))prior=&p;
  if(prior)prior->stop_day=std::min(day,prior->stop_day);
  return true;
}
inline const char* PpvTemplateName(uint32_t month) {
  constexpr const char* names[]={"ROYAL RUMBLE","ELIMINATION CHAMBER","WRESTLEMANIA","BACKLASH","EXTREME RULES","THE BASH","NIGHT OF CHAMPIONS","SUMMERSLAM","HELL IN A CELL","BRAGGING RIGHTS","SURVIVOR SERIES","TLC"};
  return month<12?names[month]:month==kPpvDefaultTemplate?"DEFAULT":month==kMinorShowTemplate?"MINOR SHOW":"UNKNOWN";
}
inline bool PpvHostsAllow(uint32_t mask,uint32_t native_brand) {
  if(native_brand>1)return false;
  // NXT is still a shared RAW/SD show, not a new native brand enum.
  return (mask&4) || (mask&(1u<<native_brand));
}
inline void WritePpvSettings(std::ostream& out,const std::vector<UniversePpvSetting>& settings) {
  const bool with_stops=std::any_of(settings.begin(),settings.end(),[](const auto& p){return p.stop_day!=100000;});
  out<<(with_stops?"SVRPPVC2\n":"SVRPPVC1\n");
  for(const auto& p:settings){
    out<<p.day<<' '<<p.template_month<<' '<<p.matches<<' '<<p.hosts;
    if(with_stops)out<<' '<<p.stop_day;
    out<<'\n';
  }
}
inline bool ReadPpvSettings(std::istream& in,std::vector<UniversePpvSetting>& settings) {
  std::string line,extra;
  if(!std::getline(in,line) || (line!="SVRPPVC1" && line!="SVRPPVC2"))return false;
  const bool with_stops=line=="SVRPPVC2";
  std::vector<UniversePpvSetting> result;
  while(std::getline(in,line)) {
    if(line.find_first_not_of(" \t\r")==std::string::npos)continue;
    std::istringstream row(line);UniversePpvSetting p;
    if(!(row>>p.day>>p.template_month>>p.matches>>p.hosts) || (with_stops && !(row>>p.stop_day)) || (row>>extra) || !PpvSettingValid(p) || result.size()>=2048)return false;
    for(const auto& prior:result)if(prior.day==p.day)return false;
    result.push_back(p);
  }
  if(!in.eof())return false;
  settings=std::move(result);return true;
}
}
