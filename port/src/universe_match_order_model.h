#pragma once
#include "universe_card_limits.h"
#include <array>
#include <cstdint>
#include <span>

namespace svr2011 {
enum class MatchOrderShow { Minor, Major, Ppv };

inline bool MatchOrderDestinations(std::span<const uint8_t> order,
                                   std::array<uint8_t,kUniversePpvMax>& destination){
 uint32_t seen=0;
 if(order.size()<2 || order.size()>destination.size())return false;
 for(uint32_t i=0;i<order.size();++i){
  const auto source=order[i];
  if(source>=order.size() || (seen&(1u<<source)))return false;
  seen|=1u<<source;
  destination[source]=uint8_t(i);
 }
 return true;
}

inline constexpr uint32_t MatchOrderPositionFactor(MatchOrderShow show,uint32_t slot,uint32_t count){
 if(!count || slot>=count)return 100;
 const auto position=slot+1==count?3:slot==0?0:slot+2==count?2:1;
 constexpr uint32_t factors[3][4]={{100,100,105,110},{100,105,110,120},{105,115,125,140}};
 return factors[static_cast<unsigned>(show)][position];
}
}
