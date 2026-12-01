#pragma once
#include "universe_card_limits.h"
#include <array>
#include <vector>
#include <functional>
#include <numeric>
namespace svr2011 {
struct UniverseRequiredBout {uint32_t title=255,brand=0;std::vector<std::vector<uint32_t>> choices;std::vector<uint32_t> holders;uint32_t priority=0;};
// The same assignment is used by pre-save validation and actual NoC booking.
inline bool UniverseAssignRequiredBouts(const std::vector<UniverseRequiredBout>& bouts,
 const std::array<uint8_t,512>& eligible,uint32_t count,std::vector<std::vector<uint32_t>>& chosen,bool champion_defenses=false,const std::array<uint8_t,512>* homes=nullptr){
 if(bouts.size()>count)return false;
 std::vector<size_t> order(bouts.size());std::iota(order.begin(),order.end(),0);
 const auto tag=[&](size_t i){return !bouts[i].choices.empty() && bouts[i].choices.front().size()==4;};
 std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){if(tag(a)!=tag(b))return !tag(a);return bouts[a].priority!=bouts[b].priority?bouts[a].priority>bouts[b].priority:bouts[a].choices.size()<bouts[b].choices.size();});
 const auto first_tag=std::find_if(order.begin(),order.end(),tag)-order.begin();
 bool individuals_reserved=false;
 std::array<uint16_t,512> used{},holder_titles{};
 for(const auto& bout:bouts)for(auto id:bout.holders)if(id<512)++holder_titles[id];
 if(!champion_defenses)for(auto n:holder_titles)if(n>1)return false;
 chosen.assign(bouts.size(),{});uint32_t visits=0;
 const auto capacity=[&]{std::array<uint32_t,3> men{},women{};for(size_t id=0;id<512;++id)if(!used[id]){const auto home=homes?(*homes)[id]:0u;if(home>=3)continue;men[home]+=eligible[id]==1;women[home]+=eligible[id]==2;}uint32_t total=0;for(unsigned h=0;h<3;++h)total+=UniverseSinglesCapacity(men[h],women[h]);return total;};
 std::function<bool(size_t)> solve=[&](size_t depth){
  if(++visits>250000)return false;
  // Once a complete ranked individual assignment is found, tag booking may
  // try every lower ranked team but cannot replace an individual challenger.
  if(depth==size_t(first_tag))individuals_reserved=true;
  if(depth==order.size())return capacity()+bouts.size()>=count;
  const auto index=order[depth];
  for(const auto& ids:bouts[index].choices){
   std::array<bool,512> own{};bool valid=ids.size()==2||ids.size()==4;
   for(auto id:ids){
    if(id>=512||own[id]){valid=false;break;}
    const bool holder=std::find(bouts[index].holders.begin(),bouts[index].holders.end(),id)!=bouts[index].holders.end();
    // Reserve titleholders for their actual defenses. A multiple champion may
    // defend each belt at NoC; never reuse an ordinary challenger or filler.
    if((holder_titles[id]&&!holder)||(used[id]&&!(champion_defenses&&holder))){valid=false;break;}
    own[id]=true;
   }
   if(!valid)continue;
   for(auto id:ids)++used[id];chosen[index]=ids;
   if(solve(depth+1))return true;
   for(auto id:ids)--used[id];
   if(!tag(index) && individuals_reserved)return false;
  }
  return false;
 };
 return solve(0);
}
}
