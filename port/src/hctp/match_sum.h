// One of the step check's sums (match_sums.cpp), for the core and for a room game's own part of it (RoomGame::sums).
#pragma once

#include <bit>

#include "hctp.h"

namespace svr2011::hctp {

struct Sum {
  uint32_t v = 2166136261u;  // (FNV-1a, 32 bits)
  void Add(uint32_t n) {
    for (int k = 0; k < 4; ++k) v = (v ^ (n >> (8 * k) & 0xFF)) * 16777619u;
  }
  void Add(int n) { Add(uint32_t(n)); }
  void Add(bool n) { Add(uint32_t(n)); }
  void Add(float n) { Add(std::bit_cast<uint32_t>(n == 0.0f ? 0.0f : n)); }  // (-0 is 0)
  template <typename... T>
  void All(T... n) { (Add(n), ...); }
};

// (a man by his slot, 0xFF: none)
inline uint32_t Who(const uint8_t* base, uint32_t f) {
  for (uint32_t i = 0; f && i < 8; ++i)
    if (Rd32(base + kChars + 4 * i) == f) return i;
  return 0xFF;
}

}  // namespace svr2011::hctp
