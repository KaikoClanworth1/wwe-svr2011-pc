#pragma once
#include <cstdint>
#include "universe_ppv_model.h"
#include <span>
#include <set>
#include <vector>
#include <algorithm>
namespace svr2011 {
inline bool PpvNativeRoadNeedsRepair(uint32_t day,std::span<const uint8_t> records){
 if(!PpvNativeRoadDate(day) || records.size()<6*88)return false;
 for(size_t i=0;i+88<=records.size();i+=88)if(records[i+3]>1)return false;
 if(day%336==27)return records[5*88]!=0x18 || records[5*88+3]!=1;
 for(size_t i=0;i+88<=records.size();i+=88)if(records[i+3])return false;
 return true;
}
inline bool PpvSurvivorTagRecord(std::span<const uint8_t> r){
 if(r.size()<88 || r[0]!=0x0B || r[2]!=6 || !r[3])return false;
 const auto a=r[19],z=r[19+3*12];if(a==z)return false;
 for(unsigned i=0;i<6;++i)if(r[19+i*12]!=(i<3?a:z))return false;
 return true;
}
inline void PpvEnsureSurvivorTagTeams(std::span<uint8_t> r){
 if(r.size()<88 || r[0]!=0x0B || r[2]!=6 || r[3]!=1)return;
 for(unsigned i=0;i<6;++i)r[19+i*12]=i<3?0:1;
}
inline bool PpvSurvivorPendingNeedsRebook(uint32_t day,uint32_t current,uint32_t theme,std::span<const uint8_t> records){
 if(theme!=10 || day<current)return false;
 bool six=false;
 for(size_t i=0;i+88<=records.size();i+=88){if(records[i+3]>1)return false;if(PpvSurvivorTagRecord(records.subspan(i,88)))six=true;}
 return !six;
}
inline uint32_t PpvNextChampionshipEvent(uint32_t day){
 const auto date=day/336*336+6*28+27;return date>day?date:date+336;
}
// Families verified in native 825BCE08; IDs are resolved by that native function.
inline uint32_t PpvRuleFamily(uint32_t theme,uint32_t slot,uint32_t count){
 if(theme==4)return 13; // Extreme Rules, every supported match
 if(theme==8 && slot+2>=count)return 5; // two Hell in a Cell main events
 if(theme==11 && slot+3>=count)return slot+1==count?12:slot+2==count?7:11; // tables, ladder, TLC
 return 0;
}
inline bool PpvRuleMatchesFamily(uint32_t family,uint32_t rule){
 switch(family){case 5:return rule>=0x31&&rule<=0x35;case 7:return rule>=0x37&&rule<=0x3A;case 11:return rule>=0x44&&rule<=0x47;case 12:return rule>=0x48&&rule<=0x4B;case 13:return rule>=0x4D&&rule<=0x50;default:return false;}
}
inline uint32_t PpvHiaCNormalShape(uint32_t rule){
 // Native family5 maps shapes1,4,8,9,13 to rules49..53.
 constexpr uint32_t shapes[]={1,4,8,9,13};return rule>=49&&rule<=53?shapes[rule-49]:1;
}
inline bool PpvHiaCExcess(uint32_t theme,uint32_t slot,uint32_t count,uint32_t rule){
 return theme==8 && slot+3<count && PpvRuleMatchesFamily(5,rule);
}
inline uint32_t PpvRoadRuleFamily(uint32_t rule){
 if(rule>=43&&rule<=48)return 4;if(rule>=49&&rule<=53)return 5;
 if(rule>=55&&rule<=58)return 7;if(rule>=68&&rule<=71)return 11;
 if(rule>=77&&rule<=80)return 12;return 1;
}
inline bool PpvRepairRoadExtraManagers(std::span<uint8_t> records,uint32_t count){
 if(count<=6 || count>12 || records.size()<count*88)return false;bool changed=false;
 for(unsigned i=5;i+1<count;++i){auto r=records.subspan(i*88,88);const auto n=r[2];
  if(r[3]!=1 || (n!=2&&n!=4))continue;
  bool legacy=true;for(unsigned k=0;k<n;++k)legacy&=r[18+k*12]==14 && ((uint32_t(r[16+k*12])<<8)|r[17+k*12])<512;
  if(legacy){for(unsigned k=0;k<n;++k)r[18+k*12]=0;changed=true;}
 }
 return changed;
}
inline bool PpvValidateBookedTitle(uint8_t* record,const std::vector<uint32_t>& registered,std::set<uint32_t>& defended){
 const auto read=[&](unsigned p){return uint32_t(record[p])<<24|uint32_t(record[p+1])<<16|uint32_t(record[p+2])<<8|record[p+3];};
 const auto write=[&](unsigned p,uint32_t v){record[p]=v>>24;record[p+1]=v>>16;record[p+2]=v>>8;record[p+3]=v;};
 const auto flags=read(12),belt=read(4);if(!(flags&1))return true;
 if(std::find(registered.begin(),registered.end(),belt)!=registered.end()&&defended.insert(belt).second)return true;
 write(12,flags&~1u);write(4,255);record[24]=4;return false;
}
}
