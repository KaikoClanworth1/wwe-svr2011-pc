// WWE SmackDown vs. Raw 2011 - arena mods in Story Designer (story_arenas.cpp).
#pragma once
#include <cstdint>

namespace svr2011 {
// A custom arena's row in a scene's place list: its name (a guest string; 0: not one of ours). menu_hooks.cpp asks it.
uint32_t StoryArenaString(uint32_t id);
}  // namespace svr2011
