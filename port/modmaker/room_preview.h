// The Room Maker's Preview: a window over the page with two of the game's superstars standing in the shown room, at their
// real size, as the match starts - how big the room is against people, and whether anything is in the way.
#pragma once

#include <string>

#include "svrfmt/room_build.h"

namespace mm::room_preview {

// The page's button, every frame the page shows a room (the window goes when the page does).
void PageButton(svrfmt::RoomWorld& world, int room);
void Draw();     // every frame, after the page
bool Focused();  // (keys are the window's, not the page's)
// Test aid --room-preview <left id>,<right id>[,near|whole|above]: opens as soon as the page shows a room (--room-test).
void TestOpen(const std::wstring& spec);

}  // namespace mm::room_preview
