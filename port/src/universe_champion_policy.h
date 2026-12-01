#pragma once
#include <array>
#include <map>
#include <vector>
#include <cstdint>
namespace svr2011 {
struct ChampionClaim {uint32_t title,owners;std::array<uint32_t,2> holders;bool tag;};
struct ChampionHomes {bool valid=true;uint32_t conflict=512;std::map<uint32_t,uint32_t> homes;};
inline ChampionHomes ResolveChampionHomes(const std::vector<ChampionClaim>& claims,const std::map<uint32_t,uint32_t>& prior){
 ChampionHomes out;std::map<uint32_t,uint32_t> parent,masks;
 for(const auto& c:claims)if(c.owners)for(unsigned k=0;k<(c.tag?2u:1u);++k)if(c.holders[k]<512){const auto id=c.holders[k];parent[id]=id;if(!masks.contains(id))masks[id]=7;masks[id]&=c.owners;}
 const auto root=[&](uint32_t id){while(parent[id]!=id)id=parent[id];return id;};
 for(const auto& c:claims)if(c.owners&&c.tag&&c.holders[0]<512&&c.holders[1]<512)parent[root(c.holders[1])]=root(c.holders[0]);
 std::map<uint32_t,uint32_t> groups;
 for(auto [id,mask]:masks){const auto group=root(id);if(!groups.contains(group))groups[group]=7;groups[group]&=mask;}
 for(auto [group,mask]:groups){if(!mask){out.valid=false;out.conflict=group;return out;}
  uint32_t home=3;for(auto [id,p]:prior)if(parent.contains(id)&&root(id)==group&&p<3&&(mask&(1u<<p))){home=p;break;}
  if(home>=3){home=0;while(!(mask&(1u<<home)))++home;}
  for(auto [id,p]:parent)if(root(id)==group)out.homes[id]=home;
 }
 return out;
}
}
