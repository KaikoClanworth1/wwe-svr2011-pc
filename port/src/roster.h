// WWE SmackDown vs. Raw 2011 - roster rules the port lifts (roster.cpp).
#pragma once

#include <cstdint>

namespace svr2011 {

// While it lives, `attacker` picks none of the game's man-and-diva grapple scenes in a Royal Rumble, which doesn't
// load them (roster.cpp). `target`: the other one's index in the match's people (for the log).
class NoMixedGrappleScene {
 public:
  NoMixedGrappleScene(uint8_t* base, uint32_t attacker, uint32_t target);
  ~NoMixedGrappleScene();
  NoMixedGrappleScene(const NoMixedGrappleScene&) = delete;
  NoMixedGrappleScene& operator=(const NoMixedGrappleScene&) = delete;

 private:
  uint8_t* count_ = nullptr;
  uint8_t was_ = 0;
};

}  // namespace svr2011
