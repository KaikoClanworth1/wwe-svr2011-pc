#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
namespace svr2011 {
enum class TournamentStep { Brands, Format, Size, Division, Participants, Seeding, Event, Rules, Name, Confirm };
inline constexpr std::array tournament_steps{"BRANDS","FORMAT","SIZE","DIVISION","PARTICIPANTS","SEEDING","EVENT","RULES","NAME","CONFIRM"};
inline TournamentStep TournamentAdjacentStep(TournamentStep step,int direction){
 return TournamentStep(std::clamp(int(step)+direction,0,int(tournament_steps.size())-1));
}
inline uint32_t TournamentToggleBrand(uint32_t majors,uint32_t selected,uint32_t brand){
 return brand<3 && (majors&(1u<<brand))?selected^(1u<<brand):selected;
}
inline bool TournamentBrandsReady(uint32_t majors,uint32_t selected){
 return !(selected&~majors) && std::popcount(selected)>=2;
}
inline std::array<uint32_t,3> TournamentDefaultQuotas(uint32_t brands,uint32_t size){
 std::array<uint32_t,3> result{};
 const auto count=std::popcount(brands&7u);
 if(!count)return result;
 uint32_t remainder=size%count;
 for(uint32_t i=0;i<3;++i)if(brands&(1u<<i)){
  result[i]=size/count+(remainder?1:0);
  if(remainder)--remainder;
 }
 return result;
}
inline bool TournamentAdjustQuota(std::array<uint32_t,3>& quotas,uint32_t brand,int direction){
 if(brand>=3 || !quotas[brand] || (direction<0 && quotas[brand]<=2))return false;
 for(uint32_t offset=1;offset<3;++offset){
  const auto other=(brand+offset)%3;
  if(!quotas[other] || (direction>0 && quotas[other]<=2))continue;
  if(direction>0){++quotas[brand];--quotas[other];}
  else{--quotas[brand];++quotas[other];}
  return true;
 }
 return false;
}
struct TournamentListWindow {
 uint32_t first=0,visible=0,total=0;
 bool MoreAbove()const{return first>0;}
 bool MoreBelow()const{return first+visible<total;}
};
inline TournamentListWindow TournamentWindow(uint32_t cursor,uint32_t count,uint32_t capacity){
 if(!capacity)return {};
 cursor=std::min(cursor,count?count-1:0);
 return {cursor<capacity?0:cursor-capacity+1,std::min(count,capacity),count};
}
}
