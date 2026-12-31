// WWE SmackDown vs. Raw 2011 - the motion sets of the weapon types no match loads (weapon_grips.h): made from the game's
// own (m.pac MOT/WE00, which has every type's bank). Bytes in, bytes out: no game memory here.
#pragma once

#include <map>

#include "../modmaker/svrfmt/bytes.h"

namespace svr2011 {

constexpr int kGripBat = 21, kGripExtinguisher = 37, kGripTire = 41, kGripDumbbell = 58;
constexpr int kGripChair = 3, kGripKendo = 44, kGripSmall = 63;  // (types with motions the sets are made from)

// `banks`: MOT/WE00's children by type (unpacked YMKs: 3, 37, 44, 58 and 63). `out`: one bank with the four types'
// sets, in order, as the game keeps a bank in memory (its head and table big-endian, the tracks as in the file).
// False (and *why) when a bank isn't as expected.
bool BuildGripBank(const std::map<int, svrfmt::Bytes>& banks, svrfmt::Bytes& out, std::string* why);

}  // namespace svr2011
