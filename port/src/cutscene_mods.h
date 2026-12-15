// Cutscenes from mods in Story Designer (cutscene_mods.cpp, docs/CUTSCENE_PORTING.md).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "../modmaker/svrfmt/bytes.h"

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// At the start, before the packs are merged: the scenes of Mods\Cutscenes get their numbers (Mods\Cutscenes\numbers.txt)
// and become one generated move pack under Mods\SuperstarOverlay\cutscenes. `saves`: the stories' folder (its scene
// notes give a lost number back). load_scenes false (Start Without Mods): the numbers are only read.
void PrepareCutscenes(const std::filesystem::path& game, const std::filesystem::path& saves, bool load_scenes);
void InstallCutscenes(rex::memory::Memory* memory);

// Is `n` a Story Designer scene's number (the game's own rule)?
inline bool IsStoryScene(int n) { return n >= 4000 && n <= 4999; }

// The text of one of our string ids (a scene's name or description), 0 for any other.
uint32_t CutsceneString(uint32_t id);

// For a file no pac has (superstar_mods.cpp's lookup): the name of one of the game's scene pictures when it is a modded
// scene's (/RSCP/<number>), else 0.
uint32_t ScenePictureMissing(const char* name);

// The key of the scene a mod has or had under `number` ("" - none known here), and the number of a key (given now when
// it has none yet; 0: no number left).
std::string CutsceneKeyOf(int number);
int CutsceneNumberOf(const std::string& key);

// The mods' scenes a story names (its file's bytes, or a guest copy of them): "MOD: <name>", or the number when no mod
// here has it. For the Community Creations upload check (online.cpp).
std::vector<std::string> StoryModScenes(const uint8_t* story, size_t size);

// Stories (story_mods.cpp): which scene key each moment uses, kept beside the saves (.universe\story_scenes.txt).
// PutScenesRight: at the start, a noted moment whose key has another number here gets it (its sum follows; *delta: the
// file's) - the moments changed. NoteScenes: a story as it is now - true when its notes changed. SaveSceneNotes: the file.
int PutScenesRight(const std::string& story, svrfmt::Bytes& d, int64_t* delta);
bool NoteScenes(const std::string& story, const svrfmt::Bytes& d);
void SaveSceneNotes();

}  // namespace svr2011
