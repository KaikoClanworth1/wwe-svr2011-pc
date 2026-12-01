#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
namespace svr2011 {
inline constexpr uint32_t kUniverseWeeklyMax=7, kUniversePpvMax=12;
inline constexpr uint32_t kUniverseMatchBytes=88;
inline uint32_t UniverseSinglesCapacity(uint32_t men,uint32_t women){return men/2+women/2;}
inline uint32_t UniverseEventCapacity(uint32_t men,uint32_t women,uint32_t six_person_matches=0){
 if(men<six_person_matches*6)return 0;
 return six_person_matches+UniverseSinglesCapacity(men-six_person_matches*6,women);
}
inline std::string UniverseCapacityError(uint32_t wanted,uint32_t men,uint32_t women,uint32_t special=0,uint32_t limit=kUniversePpvMax){
 const auto maximum=std::min(limit,UniverseEventCapacity(men,women,special));
 if(wanted<=maximum)return {};
 return "ROSTER CAPACITY\nMaximum supported matches: "+std::to_string(maximum)+
  "\nRequested matches: "+std::to_string(wanted)+"\nEligible Superstars: "+std::to_string(men+women)+
  "\nAdd eligible members or participating brands, or reduce matches.";
}
}
