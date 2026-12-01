#pragma once
#include <cstdint>
namespace svr2011 {
// Retain the native 0..7 menu states. A separate selection adds a final item
// without indexing the game's fixed eight-entry tables with a ninth value.
inline bool UniverseMenuRoute(uint32_t state,uint32_t direction,bool roots_only,
                              bool& customize,uint32_t& result) {
  if(state>7 || direction>1)return false;
  if(customize){customize=false;result=direction?0:(roots_only?6:7);return true;}
  if((state==0 && direction==0) ||
     (direction==1 && (state==7 || (roots_only && state==6)))) {
    customize=true;result=state;return true;
  }
  return false;
}
inline bool UniverseThirdRankRoute(uint32_t state,uint32_t direction,bool roots_only,
                                   bool enabled,bool& third,uint32_t& result){
  // Native state 5 is NEWS. Moving up from it lands on the last ranking row
  // (native goes straight to SD, state 4, even with collapsed roots), which is
  // the third brand when one is active.
  if(enabled && state==5 && direction==0){third=true;result=4;return true;}
  if(!enabled || roots_only){third=false;return false;}
  if(state!=4){third=false;return false;}
  if(direction>1)return false;
  if(third){
    third=false;
    if(direction==0){result=4;return true;}
    return false;
  }
  if(direction==1){third=true;result=4;return true;}
  return false;
}
inline uint32_t UniverseMenuExtraY(uint32_t group){return group==7 || group==9?90:132;}
}
