#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace svr2011 {
using UniverseTitleSlots=std::array<uint32_t,4>;
using UniverseTitleBrands=std::array<UniverseTitleSlots,2>;
inline constexpr UniverseTitleBrands kDefaultUniverseTitles{{{0,5,2,11},{1,4,3,7}}};
// Keep the stock Unified division until explicit title assignments are saved.
inline constexpr UniverseTitleBrands kStockUniverseTitles{{{0,5,12,11},{1,4,12,7}}};
inline constexpr const char* kUniverseTitleRoles[]={"WORLD","SINGLES","TAG TEAM","WOMEN"};
inline bool UniverseTitleTag(uint32_t t){return t==2 || t==3 || t==12;}
inline bool UniverseTitleWomen(uint32_t t){return t==7 || t==11;}
inline bool UniverseTitleFits(uint32_t t,uint32_t role){
 return t<14 && role<4 && (role==2?UniverseTitleTag(t):role==3?UniverseTitleWomen(t):!UniverseTitleTag(t)&&!UniverseTitleWomen(t));
}
inline std::vector<uint32_t> UniverseTitleOptions(uint32_t role){std::vector<uint32_t> v;for(uint32_t t=0;t<14;++t)if(UniverseTitleFits(t,role))v.push_back(t);return v;}
inline bool UniverseTitleValidate(const UniverseTitleBrands& brands,std::string& error){
 for(const auto& slots:brands){
  for(uint32_t role=0;role<4;++role)if(!(role && slots[role]==255) && !UniverseTitleFits(slots[role],role)){error="This championship is not compatible with that category.";return false;}
  if(slots[0]<14 && slots[0]==slots[1]){error="The same title cannot be WORLD and SINGLES.";return false;}
 }
 // One real belt has one ranking class, even when both brands share it.
 for(uint32_t a=0;a<4;++a)for(uint32_t b=0;b<4;++b)if(a!=b && brands[0][a]<14 && brands[0][a]==brands[1][b]){
  error="This title already has a different category on the other show.";return false;
 }
 return true;
}
inline int UniverseTitleRole(const UniverseTitleBrands& brands,uint32_t title){
 for(const auto& slots:brands)for(int role=0;role<4;++role)if(slots[role]==title)return role;return -1;
}
struct UniverseNativeTitlePolicy {int enabled=0,rank=4,brand=7;uint32_t owners=0;};
inline UniverseNativeTitlePolicy UniverseTitleNativePolicy(const std::array<UniverseTitleSlots,3>& brands,uint32_t active,uint32_t title){
 UniverseNativeTitlePolicy result;if(title>=14)return result;
 uint32_t owners=0;int role=-1;
 for(uint32_t b=0;b<3;++b)if(active&(1u<<b))for(int r=0;r<4;++r)if(brands[b][r]==title){owners|=1u<<b;if(role<0)role=r;}
 result.owners=owners;result.enabled=owners!=0;constexpr int classes[]={0,2,1,3};result.rank=role<0?4:classes[role];
 result.brand=owners==1?0:owners==2?1:7;return result;
}
inline int UniverseTitleClassForRole(int role){constexpr int classes[]={0,2,1,3};return role>=0&&role<4?classes[role]:4;}
}
