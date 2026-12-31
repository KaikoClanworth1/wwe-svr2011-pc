// The player's own music and sound effects in Story Designer's scenes (story_music.cpp; user, 24 + 29 Dec 2026, suggestion 138b03).
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// `saves`: the stories' folder - its .universe\story_music.txt and story_sounds.txt keep each file's number.
void InstallStoryMusic(rex::memory::Memory* memory, const std::filesystem::path& saves);

// The game's sound events (superstar_mods.cpp's PostEvent hook): the song and the sound pause, resume and stop with the game's.
void StoryMusicEvent(const char* e);

// The text of one of our string ids (a song's or sound's name in the list, their section's), 0 for any other.
uint32_t StoryMusicString(uint32_t id);

// The player's songs and sounds a story names (its file's bytes): "music <name>", "sound <name>". For the Community Creations upload check.
std::vector<std::string> StoryOwnMusic(const uint8_t* story, size_t size);

}  // namespace svr2011
