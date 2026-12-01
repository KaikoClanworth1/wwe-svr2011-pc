#pragma once
#include <array>
#include <vector>
#include <set>
#include <algorithm>
#include <cstdint>
#include <string>
#include <cstring>
namespace svr2011 {
inline void UniverseWriteAllianceTeam(uint8_t* record,uint32_t a,uint32_t z,const std::string& name){
 record[0]=0;record[1]=2;for(unsigned i=0;i<5;++i){const auto id=i==0?a:i==1?z:512;record[2+i*2]=id>>8;record[3+i*2]=id;}std::memset(record+0x50,0,48);std::memcpy(record+0x50,name.data(),std::min<size_t>(47,name.size()));
}
inline bool UniverseSparseTeamOpportunity(uint32_t teams,bool assigned,uint32_t monthly_roll){return assigned && teams>=1 && teams<=2 && monthly_roll<20;}
struct UniverseAllianceCandidate {std::array<uint32_t,2> pair;uint32_t since=0,score=0;};
inline std::vector<UniverseAllianceCandidate> UniverseSelectTagAlliances(std::vector<UniverseAllianceCandidate> allies,std::set<uint32_t> unavailable,uint32_t wanted,uint32_t slots,bool contenders){
 std::vector<UniverseAllianceCandidate> selected;if(contenders)return selected;
 std::stable_sort(allies.begin(),allies.end(),[](const auto& a,const auto& z){return a.since!=z.since?a.since<z.since:a.score!=z.score?a.score>z.score:a.pair<z.pair;});
 for(const auto& ally:allies){if(selected.size()>=std::min(wanted,slots))break;if(ally.score<64 || ally.pair[0]==ally.pair[1] || unavailable.contains(ally.pair[0]) || unavailable.contains(ally.pair[1]))continue;selected.push_back(ally);unavailable.insert(ally.pair[0]);unavailable.insert(ally.pair[1]);}return selected;
}
}
