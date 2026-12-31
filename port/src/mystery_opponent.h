// WWE SmackDown vs. Raw 2011 - MYSTERY OPPONENT: ONE ON ONE -> NORMAL MATCH
// -> MYSTERY OPPONENT (a row match_types.cpp adds). The player picks only
// their own superstar; the opponent is a random one, hidden until their
// entrance (always played) shows who it is.

#pragma once

#include <cstdint>

#include <string>
#include <vector>

#include <rex/ppc.h>

namespace rex::memory {
class Memory;
}
namespace rex::ui {
class ImGuiDrawer;
}

namespace svr2011 {

// The row's label and description (match_types.cpp MatchTypeString).
constexpr uint32_t kMysteryLabel = 0x0FA0B108, kMysteryText = 0x0FA0B109;
uint32_t MysteryOpponentString(uint32_t id, rex::memory::Memory* memory);  // (0: not one of them)

// A match is set up (sub_827374A0, before the game's own): on for a MYSTERY
// OPPONENT one (the 1 on 1 rule 0x00, not in a story).
// `given` (KING OF THE RING): the opponent is the one it names for the player's pick, and nobody hides them - no "?",
// no held controller, the game's own entrance order and entrances setting.
using MysteryGiven = uint32_t (*)(uint8_t* base, uint32_t player);
void MysteryOpponentSetup(uint8_t* base, bool on, MysteryGiven given = nullptr);

// Someone the player can meet: not themselves nor anyone of `taken` (by id, name or same person), their gender unless
// mixed_gender_matches is on. 0: nobody left. (Also their name - "" when there is no such record - and that comparison.)
uint32_t RandomSuperstar(uint8_t* base, uint32_t player, const std::vector<uint32_t>& taken);
std::string SuperstarName(uint8_t* base, uint32_t id);
bool SameSuperstar(uint8_t* base, uint32_t a, uint32_t b);

// An ONLINE MYSTERY OPPONENT match (online_rules.cpp's port rules; set up
// by match_types.cpp): the lobby's CPU is the hidden one - it enters last.
void MysteryOpponentOnline(bool on);
bool MysteryOpponentMatch();

// The match's people are built (sub_828BBEF0, before the game's own): the
// opponent's slot filled with the hidden pick (and the title they hold).
void MysteryOpponentFill(PPCContext& ctx, uint8_t* base, uint32_t match);

// A title's new holder (sub_828BD5B8, title_new.cpp): in a MYSTERY OPPONENT match the COM panel's replaced pick
// becomes the hidden opponent (report c00163: the title went to the select's pick, not the winner). Else `id`.
uint32_t MysteryOpponentHolder(uint32_t id);

// The match's result is in (replays.cpp, the match end task's step 1+): MYSTERY OPPONENT off - the title-screen demo and
// later matches are plain. Only the won title's holder fix-up (above) waits for the title route, once.
void MysteryOpponentMatchOver();

// The live rules are built (sub_828C48E8, after the game's own): entrances on.
void MysteryOpponentLive(uint8_t* base, uint32_t live);

// The character select screen draws a panel (sub_82467C18, pad_icons.cpp).
void MysterySelectFrame(uint8_t* base);

// Every sound event the game posts by name (jukebox.cpp's JukeboxEvent): the
// entrances starting take the "?" away.
void MysteryOpponentEvent(const char* e);

// The game sees an idle controller while a MYSTERY OPPONENT match's
// entrances run (graphics_page.cpp's input hold) until a few seconds into the
// opponent's: nothing skips the reveal, the opponent's entrance can be skipped.
bool MysteryOpponentHoldsInput();

// The match is running (menu_hooks.cpp: its frame count counting, the
// entrances' end): the "?" goes if it is still up - entrances whose music
// isn't a Play_MUS_ / Play_Ent_ event (DLC, mods), entrances skipped or off.
void MysteryOpponentReveal(const char* why);

// The "?" over the VS screen until the entrances start.
void InstallMysteryOpponentOverlay(rex::ui::ImGuiDrawer* drawer);

}  // namespace svr2011
