// Superstar mods named in the save while they are away (2.3.0; reports 094236 / d28ee2): Universe's teams and
// stables, the title holders, Universe's cards and Universe's list keep raw superstar ids. With per_mod_saves off (the
// default) a mod switched off, Start Without Mods, a drive not there or an id given to another mod left those fields
// naming a slot with no superstar (an entrance with no record behind a person) or another mod.
//
// universe_ids.cpp keeps the file as it is and changes only what the running game sees:
// - Saves\.universe\mod_ids.txt, written with every save (tmp + rename): each field that holds a mod's id and the
//   mod's folder. A line counts only while the field still holds that id (a restored backup, a save from elsewhere).
// - After a load (and at the first frame with a save, as the boot load has no hook): a field whose mod is installed
//   at another id now follows it there; one whose mod is not installed (or whose slot holds another mod now) is
//   "nobody" while playing - a team without that member (the others move up), a title vacant, a card's person and a
//   list entry 0x200. A field with no line is left alone, unless its slot is an empty pool slot (the crash case).
// - Around the save writer: those fields get their original value back for the writer, then "nobody" again - so the
//   file never loses anyone, and the mod back gets its places again. A place the player (or the game) filled since
//   keeps the new value. A save is never stopped by this: anything unexpected writes the save as the game would.
// - Mods\Superstars missing, unreadable or empty while the save names mods: nothing is changed, a log line says why.
// - per_mod_saves on: refs.bin does this already - nothing here runs.
#pragma once

#include <cstdint>
#include <vector>

namespace svr2011 {

// The save loaded (sub_8257A218's hook, beside PerModSavesLoaded).
void UniverseModIdsLoaded(uint8_t* base);
// Around the save writer (PerModSavesForSave, with per_mod_saves off): saving true - the originals in, mod_ids.txt
// written; false - "nobody" again.
void UniverseModIdsForSave(uint8_t* base, bool saving);
// Once a frame (UniverseModsTick): the first save of the run, and the loader's late write of the title holders.
void UniverseModIdsTick(uint8_t* base);
// New titles (title_new.cpp, title_rows_core.h): is anyone on the card at `card` (its offset in the save image) a
// superstar mod away this run - by the save's own ids, whether this file's pass has run yet or not. False with
// per_mod_saves on (refs.bin's), or no save.
// sig: the card's signature as the save has it (title_rows_core.h CardSig), when not null. One snapshot of what this run
// has (Mods\Superstars, the empty mod slots, mod_ids.txt until it is written again) serves every ask.
bool UniverseCardHasAwayMod(uint8_t* base, uint32_t card, std::vector<uint8_t>* sig = nullptr);
// Is `id` a superstar mod's id with its mod away (an empty mod slot, or one mod_ids.txt names while no mod is there):
// never a new title's holder.
bool UniverseIdIsAwayMod(uint32_t id);

}  // namespace svr2011
