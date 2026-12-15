// WWE SmackDown vs. Raw 2011 - new titles: championships beyond the game's own (Mods\Titles\<folder>, manifest
// type=title, new=1, name=, champion=, kind=tag; docs/TITLE_MODS.md).
//
// The game's titles are a table of 14 rows (0x82EDEB50) and holders in the save (14 x 2 u16). A new title takes an
// index from 32 up, in folder order, for this run only: nothing keeps the index. The title module's functions
// (title_new.cpp) answer for those indices, and the holders live beside the save, by the mod's folder, in
// Saves\titles.txt - never in the save itself, so a removed mod takes only its holders with it. With no new
// title installed each hook is the game's own function.
#pragma once

#include <cstdint>
#include <vector>

#include <rex/ppc.h>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// At start: reads Mods\Titles for new=1 mods.
void InstallNewTitles(rex::memory::Memory* memory);
int NewTitleCount();
// After the game loads a save (superstar_mods.cpp).
void NewTitlesLoaded(uint8_t* base);
// Around the game building its save (superstar_threads.cpp): the cards on a new title.
void NewTitlesBeforeSave(uint8_t* base);
void NewTitlesAfterSave(uint8_t* base);
// The holders' file written.
void NewTitlesForSave();
// Each frame: the holders written when the save file has changed (the game builds its save
// before it asks, so a save turned down at its prompt doesn't count).
void NewTitlesTick(uint8_t* base);
// One superstar twice on a side (same_superstar_twice, roster.cpp) can win a tag team title: he would be saved as both
// champions, and Universe would book him beside himself from then on. Around the two functions that hand titles over
// after a played match (sub_8243D680, title_exhibition.cpp; sub_825B1488, title_new.cpp): the champions before, and put
// back where one superstar now holds both places.
struct TagChampions {
  struct Held {
    uint32_t title, a, b;
  };
  std::vector<Held> held;
};
TagChampions TagChampionsBefore(PPCContext& ctx, uint8_t* base);
void TagChampionsAfter(const TagChampions& before, PPCContext& ctx, uint8_t* base);
// Test aid SVR2011_TEST_NEW_TITLES (after a save load).
void NewTitlesTestCheck(PPCContext& ctx, uint8_t* base);

}  // namespace svr2011
