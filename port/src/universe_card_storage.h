#pragma once
#include "universe_card_limits.h"
#include <array>
#include <cstring>
#include <istream>
#include <set>
#include <vector>
namespace svr2011 {
inline bool UniverseReadWeeklyCards(std::istream& in,std::array<uint8_t,12>& flags,
 std::array<uint8_t,12*kUniverseWeeklyMax*88>& prior,std::array<uint8_t,12*kUniverseWeeklyMax*88>& saved){
 char magic[8]{};in.read(magic,8);
 std::array<uint8_t,12> decoded_flags{};
 // Explicit independent storage: never mutate caller buffers on a bad archive.
 std::array<uint8_t,12*kUniverseWeeklyMax*88> p{},s{};
 if(!in.read(reinterpret_cast<char*>(decoded_flags.data()),decoded_flags.size()))return false;
 if(!std::memcmp(magic,"SVRSHOW2",8)){
  if(!in.read(reinterpret_cast<char*>(p.data()),p.size())||!in.read(reinterpret_cast<char*>(s.data()),s.size()))return false;
  for(auto n:decoded_flags)if(n && (n<3 || n>kUniverseWeeklyMax))return false;
 }else if(!std::memcmp(magic,"SVRSHOW1",8)){
  std::array<uint8_t,12*5*88> old_p{},old_s{};
  if(!in.read(reinterpret_cast<char*>(old_p.data()),old_p.size())||!in.read(reinterpret_cast<char*>(old_s.data()),old_s.size()))return false;
  for(uint32_t slot=0;slot<12;++slot){
   if(decoded_flags[slot]>2)return false;
   decoded_flags[slot]=decoded_flags[slot]==1?5:decoded_flags[slot]==2?4:0;
   std::memcpy(p.data()+slot*kUniverseWeeklyMax*88,old_p.data()+slot*5*88,5*88);
   std::memcpy(s.data()+slot*kUniverseWeeklyMax*88,old_s.data()+slot*5*88,5*88);
  }
 }else return false;
 flags=decoded_flags;prior=p;saved=s;return true;
}
struct UniverseStoredPpvCard {uint32_t day=0,n=0,revision=0,requested=0;std::array<uint8_t,kUniversePpvMax*88> data{};};
inline uint32_t UniverseCardReadU32(std::istream& in){uint8_t b[4]{};in.read(reinterpret_cast<char*>(b),4);return uint32_t(b[0])<<24|uint32_t(b[1])<<16|uint32_t(b[2])<<8|b[3];}
inline bool UniverseReadPpvCards(std::istream& in,uint64_t expected_hash,std::vector<UniverseStoredPpvCard>& cards,bool& version4){
 char magic[8]{};in.read(magic,8);unsigned version=0;
 for(unsigned v=1;v<=5;++v){char candidate[8]={'S','V','R','P','P','V',char('0'+v),0};if(!std::memcmp(magic,candidate,8))version=v;}
 if(!version)return false;
 const auto hi=UniverseCardReadU32(in),lo=UniverseCardReadU32(in);
 if((uint64_t(hi)<<32|lo)!=expected_hash)return false;
 const auto revision=version==2?UniverseCardReadU32(in):0u,count=UniverseCardReadU32(in);
 if(!in||count>2048)return false;
 std::vector<UniverseStoredPpvCard> parsed;std::set<uint32_t> days;
 for(uint32_t i=0;i<count;++i){UniverseStoredPpvCard c;c.day=UniverseCardReadU32(in);c.n=UniverseCardReadU32(in);c.revision=version>=3?UniverseCardReadU32(in):revision;c.requested=version==5?UniverseCardReadU32(in):c.n;
  if(!in||c.day>=100000||c.n<1||c.n>(version==5?kUniversePpvMax:8u)||c.requested<c.n||c.requested>kUniversePpvMax||!days.insert(c.day).second)return false;
  if(!in.read(reinterpret_cast<char*>(c.data.data()),(version==5?kUniversePpvMax:8u)*88))return false;
  parsed.push_back(c);
 }
 cards=std::move(parsed);version4=version>=4;return true;
}
}
