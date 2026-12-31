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
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include <rex/ppc.h>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

// Own belts (belt_band= / belt_ids=: a belt's SOBJ entries in hundreds 7-9 of their own, title_port / the Mod Maker)
// get their band at start, before the move packs read the packs (move_packs.cpp calls this first): each in folder order
// keeps the band it had at the last start (Mods\SuperstarOverlay\titlebelts\bands.txt), else its own, else a free
// one; one given another band is served from a moved copy (svrfmt/belt_copy.h, same-length renames) in
// titlebelts\<folder>\, made once and kept while the mod's files are the same - the mod's own files are never
// written. Three bands, three own belts: a fourth shows the game's belt (logged). -> the folders whose own pack.txt the
// move packs leave out (their copy's is read instead: titlebelts is one of the roots).
std::set<std::string> PrepareTitleBelts(const std::filesystem::path& game);
// The band PrepareTitleBelts gave a title's own belt (0: none - the game's belt), by its folder.
int TitleBeltBand(const std::string& folder);
// Own belts on a borrowed id (docs/OWN_BELT_STRAP.md): "/SOBJ/<lender id>" -> the own copy's name while a match lends it
// (sub_826B87B0's hook), 0 none; a match loads (sub_823EEB98: the lenders chosen at its first belt getter call); the
// menus are back (the loans end).
uint32_t BeltLendAlias(const char* name);
void BeltLendNewMatch();
void BeltLendOff();
// At start: reads Mods\Titles for new=1 mods.
void InstallNewTitles(rex::memory::Memory* memory);
int NewTitleCount();
// For Extra Universe's CREATE BELT (extra_universe.cpp): the installed new titles. All empty / -1 / no-op while the gate
// is off (test aid SVR2011_TEST_NEW_TITLES_OFF). An index is for this run only (folders by name, from 32
// up): keep the folder, look the index up each time. Call from the game thread, as the hooks that change holders run
// there; a lock of its own keeps a copy whole.
struct NewTitleInfo {
  int index = -1;
  std::string folder, name /* as the manifest has it */, shown /* in capitals, as the game's lists */;
  bool tag = false;
  int cls = 4;     // Universe's rank class of its like= title (sub_825B74D0): 0 world, 1 tag, 2 mid-card, 3 women, 4 none
  int brand = -1;  // brand=: 0 RAW, 1 SmackDown, 7 both, -1 not in Universe
  uint32_t holder[2] = {0x200, 0x200};  // 0x200: none
};
std::vector<NewTitleInfo> NewTitles();
// The game's title (0-13) whose belt a new title carries (belt=; a tag title's: the WWE tag title's), -1: no new title's index.
int NewTitleBeltOf(int index);
// A new title's own copy of the SOBJ belt entry `stock` (belt_ids=, in its band), 0: it has none.
uint32_t NewTitleOwnBelt(int index, uint32_t stock);
int NewTitleIndexOf(const std::string& folder);  // -1: not installed, switched off, or the gate is off
// The title's holders (0x200 = vacant); kept in Saves\titles.txt when the game's save is next written, as a title
// changing hands is.
void NewTitleSetHolders(int index, uint32_t a, uint32_t b);
// A new title's picture (its folder's picture.dds, 256 x 256 DXT5: the size of a superstar's small render, the
// SSFC kind) goes through the game's render manager under a render name of its own, SSFC/<id> with id 10001 up
// (title_new.cpp kTitleRenderFirst). Superstar renders are always 4 digits (attire * 1000 + id, id under 1000, attire
// under 10), so a 5-digit name is never one of theirs. The vfs lookup's hook (superstar_mods.cpp) asks this first:
// the guest name of the title pictures' overlay entry (titlepics.pac, TTLA/<n>), 0 for any other name.
uint32_t TitleArtAlias(const char* name);
// After the game loads a save (superstar_mods.cpp).
void NewTitlesLoaded(uint8_t* base, bool cards_in = true);  // (cards_in false: the start's catch-up, the save maybe not read in yet)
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
// The first screen using new titles, when no save load has come through sub_8257A218 since the start (the boot's
// doesn't): NewTitlesLoaded and the test aids, once.
void NewTitlesCatchUp(PPCContext& ctx, uint8_t* base);

}  // namespace svr2011
