#pragma once
#include "universe_story_model.h"
#include <algorithm>
#include <array>
namespace svr2011 {
inline StoryPlan BuildMinorExposurePlan(std::vector<StoryPerson> members,const std::array<uint32_t,512>& appearances,uint32_t day,uint32_t count){
 StoryPlan result;
 std::stable_sort(members.begin(),members.end(),[&](const auto& a,const auto& z){
  const auto x=a.id<512?appearances[a.id]:100000u,y=z.id<512?appearances[z.id]:100000u;
  return x==y?(a.id+day/7)%512<(z.id+day/7)%512:x<y;
 });
 while(result.matches.size()<count && members.size()>=2){
  auto first=members.begin();auto second=std::find_if(first+1,members.end(),[&](const auto& p){return p.woman==first->woman;});
  if(second==members.end()){members.erase(first);continue;}
  result.matches.push_back({{first->id,second->id},-1,first->brand,0,0});members.erase(second);members.erase(members.begin());
 }
 return result;
}
}
