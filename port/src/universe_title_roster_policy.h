#pragma once
#include <cstdint>
namespace svr2011 {
inline bool TitleRosterOwns(uint32_t mask,uint32_t home){return home<3 && (mask&(1u<<home));}
inline bool TitleRosterPair(uint32_t mask,uint32_t a,uint32_t b){return a==b && TitleRosterOwns(mask,a);}
inline bool TitleRosterTagPair(uint32_t mask,uint32_t a,uint32_t b){
 return TitleRosterOwns(mask,a) && TitleRosterOwns(mask,b);
}
inline bool TitleRosterSharedVisit(uint32_t mask,uint32_t hosts,uint32_t home,bool shared_title){
 return shared_title && (mask&(mask-1))!=0 && (mask&hosts)!=0 && TitleRosterOwns(mask,home);
}
}
