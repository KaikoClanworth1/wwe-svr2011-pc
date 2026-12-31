// Exhibition scenes: the one-scene story and the pool (exhib_story.cpp, docs/CUTSCENE_PORTING.md 12). Two hooks here: a page goes on without A, and the net under it;
// exhib_scenes.cpp calls these.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct PPCContext;
namespace rex::memory {
class Memory;
}

namespace svr2011 {

constexpr uint32_t kExhibHeaderSize = 20112, kExhibMomentSize = 4056;

// Two people of a match, as a moment names them (its cast record's first four bytes).
struct ExhibPerson {
  uint16_t who = 512;     // the character's number (a model's number / 100), 0-49 a created one, FFFF the player's own
  uint8_t attire = 0;     // +2: a character's attire (a model's number % 100 / 10); a created one's own second byte
  int8_t slot = -1;       // +3: -1, or the saved entry a created or edited one is read from
};

struct ExhibScene {
  int number = 0;         // the scene's number in this game, 0: none
  bool after = false;     // after the match (or before it)
  uint8_t first = 0;      // who is `a` in the scripts: before a match the one who attacks, after it the winner
  uint8_t second = 0;     // ... and `b`: the one attacked, or the loser
  uint8_t last_page = 0;  // the last page's slot (0, 5, 10 ..)
  bool title = false;     // shows a belt: only for a title match
};

// The scenes that can be played here now for this side: the game's own, and those of a player's mods that are loaded.
std::vector<ExhibScene> ExhibPool(bool after, bool title_match);
// One of them by a seed, never the last one built when there is another, or number == 0 when there is none.
ExhibScene ExhibPick(bool after, bool title_match, uint32_t seed);
// The scene with this number (a test's own choice), number == 0 when neither the pool nor the test-only list has it.
ExhibScene ExhibFind(int number, bool title_match);

// Fills a story header (kExhibHeaderSize bytes) and its one moment (kExhibMomentSize) at two guest addresses, by the
// game's own constructors, for sub_8262A1E8(play, header) and sub_8262A6A0(play, moment, 1). a / b: ExhibScene's first
// and second. arena: the match's own (a moment's +2). The game's own scenes get their words with it, in the game's language.
// Call it on a game thread; ctx is left as it was.
void ExhibBuildStory(PPCContext& ctx, uint8_t* base, uint32_t header, uint32_t moment, const ExhibScene& scene, const ExhibPerson& a,
                     const ExhibPerson& b, uint16_t arena);

// The number of a mod's scene (its key, "wwe13/5000") when a loaded mod has it, else 0; gives no number away
// (cutscene_mods.cpp; here, not in its header, which many files take in).
int CutsceneInstalled(const std::string& key);

// What a scene's story writes over, kept before it: the launch block (*0x82E3DDFC) and the match's own bytes.
struct ExhibKept {
  uint32_t at = 0;                  // the launch block's address then, 0: nothing kept
  std::vector<uint8_t> block;       // its 23,824 bytes
  std::vector<uint8_t> match;       // the match structure's first 10,424 bytes (sub_825740C8)
  uint32_t setup_at = 0;            // the match set-up (*0x82EDEB48: the picks, the rule, the options; the match reads it too)
  std::vector<uint8_t> setup;       // its 68,864 bytes
  uint32_t people_at = 0;           // the match's people table (**0x82EDEA88: ratings, moves, abilities, 1952 bytes each): only compared, never put back
  std::vector<uint8_t> people;      // its 9 x 1952 bytes
  std::vector<uint32_t> targets;    // for each word of the block: a sum of the 64 bytes it points to, 0 no pointer
};
// Before the runner starts (before anything of the launch block is changed for it).
ExhibKept ExhibKeep(const uint8_t* base, rex::memory::Memory* memory);
// After the story's end (sub_822FD0B0 left with the runner's +68 == 9): puts back what differs and logs it (a word that could be an address is left). False only when
// something could not be put back at all (no launch block, no match set-up): a line for the log, never a reason to keep the match from starting.
bool ExhibPutBack(uint8_t* base, rex::memory::Memory* memory, const ExhibKept& kept);

}  // namespace svr2011
