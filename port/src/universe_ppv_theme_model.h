#pragma once
#include "universe_story_model.h"
namespace svr2011 {
inline void ApplyPpvTheme(StoryPlan& plan,uint32_t theme,uint32_t count,uint32_t hosts,std::vector<StoryPerson> people,const std::vector<StoryRace>& races,uint32_t rumble_winner=512,uint32_t rumble_world=255){
 const auto title_home=[&](uint32_t id,uint32_t brands){for(const auto& p:people)if(p.id==id)return p.brand<3 && (brands&(1u<<p.brand));return false;};
  if(theme==10 || theme==1){

   std::erase_if(people,[&](const auto& p){const auto home=p.brand;return p.woman || home>=3 || !(hosts&(1u<<home));});
   if(theme==10){
    // Prefer a complete brand team against another participating brand.
    // Within a brand, the caller orders members by their established alliances.
    const auto reservation=[&](uint32_t id){unsigned cost=0;for(const auto& m:plan.matches)if(std::find(m.people.begin(),m.people.end(),id)!=m.people.end())cost=std::max(cost,m.title<0?1u:m.billing?m.billing:m.priority);return cost;};
    std::stable_sort(people.begin(),people.end(),[&](const auto& a,const auto& z){return reservation(a.id)<reservation(z.id);});
    std::vector<uint32_t> pool;
    std::vector<std::pair<unsigned,std::vector<uint32_t>>> sides;
    for(uint32_t brand=0;brand<3;++brand){
      std::vector<uint32_t> side;unsigned cost=0;
      for(const auto& p:people)if(p.brand==brand && side.size()<3){side.push_back(p.id);cost+=reservation(p.id);}
      if(side.size()==3)sides.push_back({cost,side});
    }
    std::stable_sort(sides.begin(),sides.end(),[](const auto& a,const auto& z){return a.first<z.first;});
    for(const auto& side:sides)if(pool.size()<6)pool.insert(pool.end(),side.second.begin(),side.second.end());
    if(pool.size()<6){pool.clear();for(const auto& p:people)pool.push_back(p.id);}
    if(pool.size()>=6 && count){
      pool.resize(6);
      StoryMatch team;team.people=pool;team.priority=200;team.billing=200;
      std::erase_if(plan.matches,[&](const auto& match){return std::any_of(match.people.begin(),match.people.end(),[&](auto id){return std::find(pool.begin(),pool.end(),id)!=pool.end();});});
      if(plan.matches.size()>=count){
        auto lowest=std::min_element(plan.matches.begin(),plan.matches.end(),[&](const auto& a,const auto& z){return StoryBilling(a,races)<StoryBilling(z,races);});
        if(lowest!=plan.matches.end())plan.matches.erase(lowest);
      }
      if(plan.matches.size()<count)plan.matches.push_back(team);
      else plan.notices.push_back("Survivor Series: no free slot for elimination main event.");
    }else plan.notices.push_back("Survivor Series: fewer than six eligible men.");
   }else for(const auto& race:races)if(race.role==0 && (race.brands&hosts)){
    const auto excluded=race.title==rumble_world?rumble_winner:512u;
    const auto champion=race.holders[0];
    if(champion<512 && (champion==excluded || !title_home(champion,race.brands)))continue;
    std::vector<uint32_t> pool;if(champion<512)pool.push_back(champion);
    for(const auto& p:people)if(p.id<512 && p.id!=excluded && title_home(p.id,race.brands) && std::find(pool.begin(),pool.end(),p.id)==pool.end()){
     bool reserved=false;for(const auto& m:plan.matches)if(m.title>=0 && m.title!=int32_t(race.title))reserved|=std::find(m.people.begin(),m.people.end(),p.id)!=m.people.end();if(!reserved)pool.push_back(p.id);
    }
    if(pool.size()<6){plan.notices.push_back("Chamber: fewer than six eligible men for title "+std::to_string(race.title));continue;}
    pool.resize(6);std::erase_if(plan.matches,[&](const auto& m){return m.title==int32_t(race.title) || (m.title<0 && std::any_of(m.people.begin(),m.people.end(),[&](auto id){return std::find(pool.begin(),pool.end(),id)!=pool.end();}));});
    if(plan.matches.size()>=count){auto low=std::min_element(plan.matches.begin(),plan.matches.end(),[](const auto& a,const auto& z){return a.priority<z.priority;});if(low->priority<100)plan.matches.erase(low);}
    if(plan.matches.size()<count){
     const auto first=std::find_if(people.begin(),people.end(),[&](const auto& p){return p.id==pool.front();});
     plan.matches.push_back({pool,int32_t(race.title),first->brand,0,100});
    }
   }
  }


}
}
