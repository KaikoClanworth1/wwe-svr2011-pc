#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace svr2011 {
using UniverseRankEntry = std::array<uint32_t,2>;
using UniverseRankOrder = std::vector<UniverseRankEntry>;
inline constexpr uint32_t kUniverseRankLimit=49;
inline constexpr uint32_t kUniverseTopContenderDays=28;
inline constexpr uint32_t kUniverseManualRankAdjustmentDays=40;
inline constexpr size_t kUniverseManualRankMaxDrop=3;

inline UniverseRankEntry UniverseRankKey(uint32_t first,uint32_t second=512){
 if(first>second)std::swap(first,second);
 return {first,second};
}
inline size_t UniverseRankPosition(const UniverseRankOrder& order,UniverseRankEntry entry){
 return size_t(std::find(order.begin(),order.end(),entry)-order.begin());
}

struct UniverseRankDraft {
 UniverseRankOrder rows,before_pick;
 uint32_t focus=0,held=512;
 bool swap=false;
 void Move(int delta){
  if(rows.empty())return;
  const auto next=uint32_t(std::clamp(int(focus)+delta,0,int(rows.size())-1));
  if(held<rows.size()&&!swap){std::swap(rows[held],rows[next]);held=next;}
  focus=next;
 }
 void Select(){
  if(rows.empty())return;
  if(held>=rows.size()){before_pick=rows;held=focus;return;}
  if(swap)std::swap(rows[held],rows[focus]);
  held=512;before_pick.clear();swap=false;
 }
 bool CancelPick(){
  if(held>=rows.size())return false;
  const auto selected=rows[held];rows=std::move(before_pick);
  focus=uint32_t(UniverseRankPosition(rows,selected));held=512;swap=false;
  return true;
 }
};

struct UniverseQueuedTitleShot {
 UniverseRankEntry entry{512,512};
 uint32_t day=100000;
 bool temporary_tag=false;
 bool operator==(const UniverseQueuedTitleShot&)const=default;
};

struct UniverseRankSeed {
 UniverseRankOrder rows;
 std::vector<uint32_t> points;
 uint32_t edit_day=100000,rivalry_day=100000;
 uint32_t week=100000,losses=0,result_day=100000,result_slots=0;
 uint32_t home=3,cancelled_day=100000,deferred_ppv=100000;
 bool defense_completed=false;
 std::vector<uint32_t> week_start,last_order;
 bool earned=false;
 bool temporary_tag=false;
 std::array<UniverseQueuedTitleShot,3> queued{};
 uint32_t rival_ppv=100000;
 UniverseRankEntry prior_rival{512,512};
 bool operator==(const UniverseRankSeed&)const=default;
};

inline bool UniverseRankProtected(const UniverseRankSeed& seed,uint32_t day,uint32_t ppv=100000){
 return !seed.rows.empty() && day<100000 && day>=seed.edit_day && (seed.earned || seed.losses<2) &&
        !seed.defense_completed && seed.cancelled_day==100000 && ((seed.earned && ppv<100000) || day-seed.edit_day<kUniverseTopContenderDays ||
        (day==ppv && day-seed.edit_day==kUniverseTopContenderDays)) && day<=ppv;
}
inline int UniverseRankMatchOutcome(const uint8_t* record,UniverseRankEntry entry){
 if(record[3]!=2 || record[2]<2 || record[2]>6)return 0;
 const uint8_t* first=nullptr;
 const uint8_t* partner=nullptr;
 for(uint32_t i=0;i<record[2];++i){
  const auto wrestler=record+16+i*12;
  if(wrestler[2])continue;
  const uint32_t id=uint32_t(wrestler[0])*256+wrestler[1];
  if(id==entry[0])first=wrestler;
  if(id==entry[1])partner=wrestler;
 }
 if(!first)return 0;
 const auto won=[](uint8_t result){return result==1 || result==3;};
 const auto lost=[](uint8_t result){return result==2 || result==4;};
 if(entry[1]>=512){
  if(won(first[5]))return 1;
  if(lost(first[5]))return -1;
  if(first[5]==5)return 2;
 }else if(!partner || first[3]!=partner[3])return 0;
 for(uint32_t i=0;i<record[2];++i){
  const auto wrestler=record+16+i*12;
  if(!wrestler[2] && won(wrestler[5]))return wrestler[3]==first[3]?1:-1;
 }
 return first[5]==5 || (partner && partner[5]==5)?2:0;
}

inline UniverseRankOrder UniverseRankFromPoints(UniverseRankSeed& seed,const std::vector<uint32_t>& points,
                                               uint32_t day,bool preserve_top){
 if(seed.points.size()!=seed.rows.size() || points.size()!=seed.rows.size() || day>=100000)return seed.rows;
 const auto week=day/7;
 if(seed.last_order.size()!=points.size()){
  seed.last_order.clear();
  for(uint32_t i=0;i<points.size();++i)seed.last_order.push_back(i);
 }
 if(seed.week!=week || seed.week_start.size()!=points.size()){
  seed.week_start=seed.last_order;seed.week=week;
 }
 auto positions=seed.week_start;
 std::vector<size_t> initial(positions.size());
 for(size_t i=0;i<positions.size();++i)initial[positions[i]]=i;
 const auto score=[&](uint32_t i){return int64_t(points[i])-seed.points[i];};
 const bool settling=day>=seed.edit_day && day-seed.edit_day<kUniverseManualRankAdjustmentDays;
 const size_t weekly_limit=settling?1:2;
 if(preserve_top){
  const auto top=std::find(positions.begin(),positions.end(),0);
  std::rotate(positions.begin(),top,top+1);
 }
 // Equal point gains preserve the week's opening order. Early declines are
 // limited from the edited order as well as from the week's opening order.
 // An older save already below that range can still climb naturally.
 bool changed;
 do{
  changed=false;
  for(size_t i=preserve_top?2:1;i<positions.size();++i){
   const auto a=positions[i-1],b=positions[i];
   const auto lowest=settling?std::max(initial[a],size_t(a)+kUniverseManualRankMaxDrop):
                              initial[a]+weekly_limit;
   if(score(b)>score(a) && i<=lowest && i<=initial[a]+weekly_limit &&
      initial[b]<=(i-1)+weekly_limit){
    std::swap(positions[i-1],positions[i]);changed=true;
   }
  }
 }while(changed);
 seed.last_order=positions;
 UniverseRankOrder result;
 for(auto i:positions)result.push_back(seed.rows[i]);
 return result;
}
}
