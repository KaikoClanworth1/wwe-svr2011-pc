// The ring announcer's call of a superstar from another game (the user, 30 Dec: "bring in Announcer calls from other
// games"): a game with its disc set (My game discs; WWE '12, '13, 2K16, 2K17 - tools/ra_calls.py), one of its
// superstars, their calls as short clips with Listen, and "Use this one": the clip becomes the project's own name
// recording (voice=). Which call a clip is isn't written in the game's files, so the maker picks by ear.
#pragma once

#include <string>

namespace mm {
namespace call_pick {

// Opens the window, on that game and superstar when the project's look came from there ("" / -1: none).
void Open(const std::string& game_hint, int id_hint);
// Every frame. True once when a clip was chosen: `file` is a sound file to take as the name recording.
bool Draw(std::wstring& file);

}  // namespace call_pick
}  // namespace mm
