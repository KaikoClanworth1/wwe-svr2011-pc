#include "universe_card_limits.h"
#pragma once
#include "universe_calendar_model.h"
#include "universe_title_booking_model.h"
#include <array>
#include <cstring>
namespace svr2011 {
struct UniverseProtectedCard {
 uint32_t day=100000,show=0,address=0,count=0,native_address=0,native_count=0;
 int weekly_slot=-1;uint8_t expanded=0;
 std::array<uint8_t,kUniversePpvMax*88> data{};
 uint32_t extra_address=0;std::array<uint8_t,4*88> extras{};
 bool preserve_prepared=false;
 bool valid()const{
  if(!address || !count || count>kUniversePpvMax)return false;
  const std::span records(data.data(),count*88);
  return (preserve_prepared && TitleCardPrepared(records)) || TitleCardHasResults(records) ||
         (extra_address && TitleCardHasResults(extras));
 }
 bool Serialize(uint32_t current,uint8_t* b,uint32_t record,uint32_t index)const{
  if(!record||day!=current||!valid())return false;
  if(extra_address&&record>=extra_address&&uint64_t(record)<uint64_t(extra_address)+extras.size()&&(record-extra_address)%88==0){std::memcpy(b+record,extras.data()+record-extra_address,88);return true;}
  uint32_t pick=index;
  if(record>=address&&uint64_t(record)<uint64_t(address)+count*88&&(record-address)%88==0)pick=(record-address)/88;
  else if(record>=native_address&&uint64_t(record)<uint64_t(native_address)+native_count*88&&(record-native_address)%88==0){pick=(record-native_address)/88;if(pick+1==native_count)pick=count-1;}
  if(pick>=count)return false;
  std::memcpy(b+record,data.data()+pick*88,88);return true;
 }
};
inline uint32_t UniverseStoredWeeklyDay(const std::vector<UniverseCalendarConfig>& history,uint32_t show,uint32_t week,uint32_t today){
 if(show>=3||week>=4||today>=100000)return 100000;
 const auto base=today/28*28+week*7;const auto config=CalendarConfigAt(history,base);
 const auto day=base+config.days[show];if(day<=today)return day;if(base<28)return 100000;const auto previous=base-28;return previous+CalendarConfigAt(history,previous).days[show];
}
}
