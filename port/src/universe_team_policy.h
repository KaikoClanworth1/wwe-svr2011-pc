#pragma once
#include <cstdint>
#include <algorithm>
#include <array>
#include <span>
#include <vector>
namespace svr2011 {
struct UniverseWeeklyTagPartners {
  std::array<std::vector<uint32_t>,512> partners;

  void Add(uint32_t left,uint32_t right){
    if(left>=partners.size() || right>=partners.size() || left==right)return;
    if(std::find(partners[left].begin(),partners[left].end(),right)!=partners[left].end())return;
    partners[left].push_back(right);
    partners[right].push_back(left);
  }

  bool Allows(uint32_t left,uint32_t right) const {
    if(left>=partners.size() || right>=partners.size() || left==right)return false;
    const auto& known=partners[left];
    if(known.empty())return partners[right].empty();
    return std::find(known.begin(),known.end(),right)!=known.end();
  }

  bool AllowsSides(std::span<const uint32_t> people,std::span<const uint32_t> sides) const {
    for(size_t i=0;i<people.size();++i)
      for(size_t j=i+1;j<people.size();++j)
        if(sides[i]==sides[j] && !Allows(people[i],people[j]))return false;
    return true;
  }

  std::vector<uint32_t> PickMatch(std::span<const uint32_t> pool) const {
    std::vector<std::array<uint32_t,2>> pairs;
    for(size_t i=0;i<pool.size();++i)
      for(size_t j=i+1;j<pool.size();++j)
        if(Allows(pool[i],pool[j]))pairs.push_back({pool[i],pool[j]});
    // In a deep roster use the rotated order within each group, favoring
    // established teams over newly assembled sides.
    std::stable_partition(pairs.begin(),pairs.end(),[&](const auto& pair){
      return !partners[pair[0]].empty();
    });
    for(const auto& a:pairs)for(const auto& z:pairs){
      if(a[0]==z[0] || a[0]==z[1] || a[1]==z[0] || a[1]==z[1])continue;
      return {a[0],a[1],z[0],z[1]};
    }
    return {};
  }
};
// Year 1 starts at native day 84. Keep the restored disc teams unchanged
// through the opening week, including after saving and restarting the game.
inline bool UniverseTeamEvolutionReady(uint32_t day){return day>=91 && day<100000;}
inline bool UniverseProtectTeam(uint32_t age,bool established,bool champions){return champions || age<(established?168u:56u);}
inline bool UniverseTeamBreakupAllowed(uint32_t age,bool established,bool champions,uint32_t hostile_days,uint32_t monthly_roll){return !UniverseProtectTeam(age,established,champions) && hostile_days>=28 && monthly_roll<8;}
inline bool UniverseTagAffinity(uint32_t a,uint32_t z,int relation,uint32_t alliance_days){
 if(!a || !z || relation<0)return false;
 const auto gap=a>z?a-z:z-a;
 if(relation>=96 && alliance_days>=56)return true;
 if(relation>=64)return alliance_days>=28 && gap<=12;
 return a<88 && z<88 && gap<=8;
}
inline bool UniverseAnnualTeamEligible(uint32_t age,bool established,bool champions,uint32_t hostile_days){
 return !UniverseProtectTeam(age,established,champions) && (established?age>=336 && hostile_days>=28:age>=168);
}
// Preserve positive observations across sparse queries; only an observed
// relationship change (or a reset/backwards date) invalidates its tenure.
inline uint32_t UniverseAllianceSince(uint32_t since,uint32_t day,bool allied){return !allied || since>day?day:since;}
inline bool UniverseSharedTeamDue(uint32_t owners,uint32_t home,uint32_t since,uint32_t day,uint32_t local_teams){
 return home<3 && (owners&(owners-1)) && (owners&(1u<<home)) && local_teams==0 && since<=day && day-since>=84;
}
inline uint32_t UniverseTagTeamTarget(uint32_t owners,uint32_t men){return owners && !(owners&(owners-1))?std::min(4u,men/2):0u;}
inline bool UniverseKeepTagDivision(uint32_t local_remaining,uint32_t title_remaining){return local_remaining>=2 && title_remaining>=2;}
inline bool UniverseTeamReviewReady(uint32_t since,uint32_t day,bool weak,bool champions,bool safe){return since<=day && day-since>=28 && weak && !champions && safe;}
inline int UniverseNeutralTagScore(uint32_t a,uint32_t z,uint32_t style_gap,int relation,bool emergency){
 if(!a || !z || relation<0)return -1;const auto gap=a>z?a-z:z-a;
 if(gap>8 || style_gap>18 || (!emergency && (a>=88 || z>=88)))return -1;
 return 200-int(gap)*12-int(style_gap)*3+std::min(63,std::max(0,relation));
}

}
