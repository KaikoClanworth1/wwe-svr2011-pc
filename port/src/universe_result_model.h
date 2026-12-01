#pragma once
#include <cstdint>
#include <cstring>
namespace svr2011 {
inline bool UniverseSameResultMatch(const uint8_t* a,const uint8_t* b){
 if(!a[3]||!b[3]||a[0]!=b[0]||a[1]!=b[1]||a[2]!=b[2]||a[2]>6||(a[4]&1)!=(b[4]&1))return false;
 for(unsigned i=0;i<a[2];++i){const auto offset=16+i*12;if(a[offset]!=b[offset]||a[offset+1]!=b[offset+1]||a[offset+3]!=b[offset+3])return false;}return true;
}
// Return true only for a genuinely replaced native bout, never for a result.
inline bool UniverseMergeResultRecord(uint8_t* native,uint8_t* side,const uint8_t* prior,bool initialized){
 const bool native_changed=!initialized||std::memcmp(native,prior,88)!=0;
 const bool side_changed=initialized&&std::memcmp(side,prior,88)!=0;
 if(!native_changed){if(side_changed)std::memcpy(native,side,88);return false;}
 const bool same=UniverseSameResultMatch(native,side);
 // Explicit native generation can reuse the same participants on a later card.
 const bool regenerated=initialized&&prior[3]==2&&native[3]==1&&!side_changed;
 if(same&&!regenerated){
  if(side[3]==2&&native[3]!=2)std::memcpy(native,side,88);
  else if(native[3]==2||!side_changed)std::memcpy(side,native,88);
  else std::memcpy(native,side,88);
  return false;
 }
 const bool replaced=initialized&&!UniverseSameResultMatch(native,prior);
 std::memcpy(side,native,88);return replaced;
}
}
