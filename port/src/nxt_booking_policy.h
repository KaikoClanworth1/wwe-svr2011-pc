#pragma once
#include <array>
#include <cstdint>

namespace svr2011 {
// This selector's native availability array has 322 entries. Never extend its bounds here.
struct NxtBookingPolicy {
  static constexpr uint32_t kIds = 322;
  std::array<uint32_t, kIds> appearances{};
  std::array<bool, kIds> selected{};
  bool Allows(uint32_t id, uint32_t ceiling, bool allow_repeat) const {
    return id < kIds && appearances[id] <= ceiling && (allow_repeat || !selected[id]);
  }
  void ObserveCard(const uint8_t* records, uint32_t count) {
    std::array<bool,kIds> seen{};
    for(uint32_t i=0;i<count;++i) {
      const auto r=records+i*88;
      if(!r[3] || r[2]>6) continue;
      for(uint32_t j=0;j<r[2];++j) {
        const uint32_t id=uint32_t(r[16+j*12])<<8 | r[17+j*12];
        if(id<kIds && !seen[id]) { ++appearances[id]; seen[id]=true; }
      }
    }
  }
};
}
