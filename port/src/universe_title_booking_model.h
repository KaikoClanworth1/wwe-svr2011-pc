#pragma once
#include "universe_titles_model.h"
#include <span>
namespace svr2011 {
// Native 825B4E38 awards the challenge for compact category 10.
// 825CE308 copies template +24 to the booker's equivalent category byte.
inline constexpr uint32_t kNativeContenderChallenge=10;
// A shared belt has one real owner and contender pool. Revisit both hosts when
// its assignment changes, including a brand which kept its own four slots.
inline uint32_t TitleChangedBrands(const UniverseTitleBrands& before,const UniverseTitleBrands& after){
 uint32_t mask=0;
 for(unsigned b=0;b<2;++b)if(before[b]!=after[b]){
  mask|=1u<<b;
  for(unsigned r=0;r<4;++r)if(before[b][r]!=after[b][r])
   for(unsigned other=0;other<2;++other)for(unsigned k=0;k<4;++k)
    if(before[other][k]==before[b][r] || after[other][k]==after[b][r])mask|=1u<<other;
 }
 return mask;
}
inline bool TitleCardPrepared(std::span<const uint8_t> bytes){
 for(size_t p=0;p+88<=bytes.size();p+=88)if(bytes[p+3]==1)return true;
 return false;
}
inline bool TitleCardHasResults(std::span<const uint8_t> bytes){
 // 825C6BD8 writes 1 after generation; 825AE520 writes 2 on completion.
 // Unknown nonzero states are protected too, rather than guessed away.
 for(size_t p=0;p+88<=bytes.size();p+=88)if(bytes[p+3]>1)return true;
 return false;
}
inline bool TitleCardHasDefense(std::span<const uint8_t> bytes,uint32_t title){
 for(size_t p=0;p+88<=bytes.size();p+=88)
  if(bytes[p+3]==1 && (bytes[p+4]&1) && bytes[p+1]==title)return true;
 return false;
}
inline uint32_t TitlePpvTag(uint32_t hosts,uint32_t index,const UniverseTitleBrands& brands,uint32_t original){
 if(hosts==1)return brands[0][2];
 if(hosts==2)return brands[1][2];
 // NXT still admits both native rosters, including masks RAW+NXT / SD+NXT.
 if(hosts>=3 && hosts<=7){
  if(brands[0][2]==brands[1][2])return brands[0][2];
  return brands[index%2][2];
 }
 return original;
}
}
