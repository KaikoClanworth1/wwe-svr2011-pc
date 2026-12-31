// Extra Universe Mode (docs/EXTRA_UNIVERSE.md), steps 1 and 2: a week plan for WWE Universe - stock shows on other
// days, and custom shows that borrow a stock show's type. Off unless the option extra_universe is on; off, nothing
// here reads or changes anything.
//
// The plan: Saves\.universe\extra_plan.txt, a line a day:
//   mon=raw | smackdown | superstars | none | <show name>,<raw | smackdown | superstars>[,<arena number>]
//   mon=<a show mod: its folder in Mods\\Shows, or its name>
// (tue ... sun the same). A day left out keeps its stock show. The pay-per-view Sunday is always the pay-per-view's.
// Each stock show at most once a week (a plan that breaks this is ignored, with a log line).
//
// A custom show's cards: the game books them into its base show's slots for the week; the base show's own cards
// wait in memory meanwhile and come back when the calendar leaves the day. Saves\.universe\extra.bin (written
// with each game save) keeps the custom shows' cards. The save file itself always gets the base show's cards and
// the day of the last stock show, so it loads as a stock Universe with the option off.
#pragma once

#include <cstdint>
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace rex::memory {
class Memory;
}

namespace svr2011 {

void InstallExtraUniverse(rex::memory::Memory* memory, const std::filesystem::path& saves);

// The game's text for string id (menu_hooks.cpp's lookup): a custom show's name for the hub, else 0.
uint32_t ExtraUniverseString(uint8_t* base, uint32_t id);

// The option extra_universe (on or off, whatever the plan).
bool ExtraUniverseOption();
std::string ExtraUniversePersonName(uint8_t* base, int id);  // (the roster's name for a person, "" none)

// The in-game editor (universe_edit.cpp). A day's choice is the word its plan line would hold: none, raw, smackdown,
// superstars, or a custom show (a show mod's folder; or "<name>,<base>[,<arena>]").
//   PlanTokens: the seven days' choices now. Choices: every choice there is. ChoiceName: its name for the screen.
//   SetPlan: writes the plan file and takes it at once - except today's show, which stays until the next advance.
std::array<std::string, 7> ExtraUniversePlanTokens();
std::vector<std::string> ExtraUniverseChoices();
std::string ExtraUniverseChoiceName(const std::string& token);
void ExtraUniverseSetPlan(uint8_t* base, const std::array<std::string, 7>& tokens);
// RESET UNIVERSE: the Universe block as the game makes it at start (day 84) - the calendar, the superstars' points,
// the allies and enemies, the cards, the news; the custom shows' cards cleared. The champions and the week plan
// stay. False: not possible now. The hub must be left and entered again after it (it books the first show then).
// RESET UNIVERSE (EXTRA_UNIVERSE.md 45): a backup first, then the Universe, its champions and our set-up as at the start.
// note: the line for the page (the backup's name, or why nothing was reset).
bool ExtraUniverseReset(uint8_t* base, void* guest_context, std::string* note);
uint32_t ExtraUniverseStartSave(void* guest_context, uint8_t* base);  // (the hub's own save, at once: 0 not started)
bool ExtraUniverseSaveBuilt();                                        // (since then, the save's image built)

// EDIT SHOWS: the show mods (Mods\Shows), in folder order. base: 1 RAW, 2 SmackDown, 4 Superstars; arena: the game's
// arena number (0-18), -1 the base show's own; arena_mod: an arena mod's folder, used before the number.
//   SetShow: writes base= / arena= / arena_mod= into the mod's manifest.txt and takes the plan again (today's show
//   stays until the next advance). NewShow: a new show mod "MY SHOW <n>" on RAW's base; its folder, or "".
// A look a custom show can take (EDIT SHOWS' LOOK row): the manifest's token and the name shown.
struct ExtraLook {
  std::string token, name;
};
// The looks to pick from for a show: ITS OWN, the other show mods that have pictures, the used Paint Tool images.
std::vector<ExtraLook> ExtraUniverseLooks(const std::string& folder);

struct ExtraShow {
  std::string folder, name, arena_mod;
  std::string look = "own";  // (a custom show's look: own, show:<folder>, paint:<slot>)
  bool own_rankings = false;  // (a custom show: its own set of ranking points - item 11)
  int base = 1, arena = -1;
  // One of the game's own shows ("raw", "smackdown", "superstars", "ppv" the pay-per-view; then no folder): only its
  // matches can be set (the pay-per-view: only their number).
  std::string stock;
  // The show's matches (Saves\.universe\extra_matches.txt; 0 = the game's own, nothing rewritten):
  int title_matches = 0;  // 0 pay-per-view only, 1 monthly, 2 every 2 weeks, 3 every week
  int contenders = 0;     // 0 the game's own, 1 shown (the "#1 CONTENDER'S MATCH" label on them), 2 none
  int matches = 0;        // 0 the game's own number; else the show's matches (5-8; the pay-per-view 7-10)
  bool no_scenes = false; // CUTSCENES OFF: no story scenes or run-ins on its nights (EXTRA_UNIVERSE.md 43)
  std::string referee, ring_announcer;  // (a custom show's own staff: staff mods' folders, "" the arena's or the game's)
};
// The day's custom show's own staff for a role ("referee" / "ring_announcer"), "" none - set at a Universe match's
// set-up on the show's day (the staff mods' model lookup asks it before the arena mod's).
std::string ExtraUniverseStaff(const char* role);
std::vector<ExtraShow> ExtraUniverseShows();
void ExtraUniverseSetShow(uint8_t* base, const ExtraShow& show);
// A show made in the game (CREATE SHOW): its folder from the name; the name as typed in its manifest. Empty: not made.
std::string ExtraUniverseNewShow(uint8_t* base, const std::string& name);
// A custom show's day in the week plan: 0 Monday .. 6 Sunday, -1 on none. Setting it takes the day (the show that
// was there leaves it) and gives the show's old day back to the game's own.
int ExtraUniverseShowDay(const std::string& folder);
void ExtraUniverseSetShowDay(uint8_t* base, const std::string& folder, int day);
// A custom show deleted: off the week plan, its folder moved to Mods\Shows\.removed (not read as a show there).
bool ExtraUniverseRemoveShow(uint8_t* base, const std::string& folder);
const char* ExtraUniverseArenaName(int arena);
// An arena mod's name for the screen (its manifest's name=, else its folder); "<folder> (NOT INSTALLED)" when
// Mods\Arenas has no such mod.
std::string ExtraUniverseArenaModName(const std::string& folder);

// EDIT CHAMPIONSHIPS: the belts a brand's shows defend - RAW's four, then SmackDown's four (world, tag team,
// mid-card, women's); a title's number (0-13), 255 none. A custom show defends its base show's belts.
// Saves\.universe\extra_titles.txt keeps them (raw=WWE,UNIFIED_TAG,US,DIVAS / smackdown=...).
//   TitleName: for the screen. TitleFits: a tag team title for the tag team slot, a singles title for the others.
std::array<int, 8> ExtraUniverseTitles();
void ExtraUniverseSetTitles(const std::array<int, 8>& titles);
const char* ExtraUniverseTitleName(int title);
bool ExtraUniverseTitleFits(int title, int slot);
// The title has a champion in the save now. A vacant title as a brand's belt never gets one: the game books only
// "#1 contender's" matches for it, at the pay-per-view too [seen over a month] - so the page offers held titles only.
bool ExtraUniverseTitleHeld(uint8_t* base, int title);
// The title's holder(s) by name - "A & B" for a tag team title, "" vacant (the save's title table).
std::string ExtraUniverseChampionNames(uint8_t* base, int title);

// For title_new.cpp's hooks: the class (0-3) EDIT CHAMPIONSHIPS' table has the title in, 4 in no brand; -1 while the
// belts are the game's own.
int ExtraUniverseBeltClass(uint32_t title);
// For title_new.cpp's hook of the contender-row lookup, sub_825B6BE0(list, title, slot): the row's guest address when
// a custom show has belts of its own (an own belt's row beside the save; a brand title's by our table), 0: the game's.
uint32_t ExtraUniverseOwnRow(uint32_t list, int title, uint32_t slot);
// For title_new.cpp (a new title, index 32 up, that CREATE BELT gave a custom show: extra_titles.txt
// show:<folder>=...,m:<mod folder>,...): the show's base brand, 0 RAW / 1 SmackDown, that its holder pick, its
// rankings row and its defences go by instead of brand=; -1 not a show's belt (brand= as ever). OnToday: its show is
// the day's show (its defences are booked on those nights only). Safe from the game thread; -1 / false with
// extra_universe off.
int ExtraUniverseNewTitleShowBrand(int index);
bool ExtraUniverseNewTitleOnToday(int index);
void TodayBelts(uint8_t* base);
// CREATE BELT (EXTRA_UNIVERSE.md 38): a show's own belts by place - 0 world, 1 tag team, 2 mid-card, 3 women's; -1:
// the base brand's. The titles free for a place. A belt made the show's starts vacant; -1 gives the place back.
std::array<int, 4> ExtraUniverseShowBelts(const std::string& folder);
std::vector<int> ExtraUniverseFreeTitles(int place);
bool ExtraUniverseSetShowBelt(uint8_t* base, const std::string& folder, int place, int title);
std::string ExtraUniverseBeltName(int title);  // (an own belt's typed name, "" none)
void ExtraUniverseSetBeltName(int title, const std::string& name);  // (the day's show's own belts taken for the hooks; the lock held)

// ---- match cards (UNIVERSE.md 3.3): read one, and write one of our own into a show's slot.
struct UniverseCard {
  int rule = 0;      // the match rule
  int title = 255;   // the title the match is about (255 none)
  int flags = 0;     // 01 a title match, 02 a "#1 contender's" match for `title`
  int kind = 0;      // +5: 10 = the winner becomes `title`'s number one contender (the after-match pass reads it)
  int state = 0;     // 0 empty, 1 booked, 2 finished (read only)
  int code = 0;      // the booking script's title code (+7; read only, ours are written with 0)
  int after = -1;    // +6, an added match only: the place in the show's list it goes after (-1: a regular card)
  struct Person {
    int id = 0x200, side = 0, place = 0;  // (place: the finishing place once played, read only)
  };
  std::vector<Person> people;  // up to 6
};
// False: an empty card, or one of the 30-man form.
bool ExtraUniverseReadCard(const uint8_t* card, UniverseCard* out);
// Our card in the slot, booked and not played. False (nothing written): the slot's match is finished, or the card
// cannot be written in this form (no people, more than 6, a 30-man rule).
bool ExtraUniverseWriteCard(uint8_t* card, const UniverseCard& in);
// A show's card in the save: table 1 RAW, 2 SmackDown, 4 Superstars (week 0-3, index 0-3 / 0-2), 3 the
// pay-per-view (index 0-5). The shows' ADDED matches (four a show type; UNIVERSE.md 4.4): table 11 RAW's, 12
// SmackDown's, 14 Superstars', 13 the pay-per-view's (index 0-3). Null: no save, or no such card.
uint8_t* ExtraUniverseCardAt(uint8_t* base, int table, uint32_t week, uint32_t index);

// Brand-exclusive pay-per-views (EXTRA_UNIVERSE.md 37): a word a month of the day counter - "" both brands (the
// game's own), "raw", "smackdown", "show:<folder>" (the show's base brand). Saves\.universe\extra_matches.txt, the
// line "ppv-brands=". On an exclusive night the other brand's title matches come off the card; that brand defends
// its titles on its weekly show in the event's week.
std::array<std::string, 12> ExtraUniversePpvBrands();
void ExtraUniverseSetPpvBrands(const std::array<std::string, 12>& brands);
// An event's typed name by month ("" the game's own: its logo): in the ticker's lines in place of the logo. The hub's
// logo picture, the loading picture and the arena stay the month's. Lines "ppv-name-<month>=" of the same file.
std::array<std::string, 12> ExtraUniversePpvNames();
void ExtraUniverseSetPpvNames(const std::array<std::string, 12>& names);
int ExtraUniverseEventBrand(uint32_t day);                    // (0 both, 1 RAW, 2 SmackDown; the lock held)
uint8_t* ExtraUniverseContenderRow(uint8_t* base, int title, int slot = 0);  // (the title's row in the save, null: none)

// Once a frame: today's booked cards changed by the show's match settings (ExtraShow::title_matches / contenders).
void ExtraUniverseMatchesTick(uint8_t* base);

// ---- divisions (EDIT CHAMPIONSHIPS -> DIVISIONS; Saves\.universe\extra_divisions.txt): which singles title a
// superstar goes after in Universe - 0 both (the game's own), 1 the world title only, 2 the mid-card title only.
struct ExtraPerson {
  int id = 0;
  std::string name;
  int division = 0;
};
// The roster's people with a name, in the roster's order.
std::vector<ExtraPerson> ExtraUniversePeople(uint8_t* base);
void ExtraUniverseSetDivision(int id, int division);

// ---- EDIT BRANDS (EXTRA_UNIVERSE.md 46): the roster record's Universe brand byte +17 - 0 RAW, 1 SmackDown, 6 free
// agent (4 the legends, 2 / 3 / 5 the selector's other logos) - the byte MY WWE's own brand page writes (+16 is left
// as it is, as there). In the save with the game's save.
struct ExtraBrandPerson {
  int id = 0;
  std::string name;
  int brand = 0;   // (+17)
  std::string folder;  // (+17 = 2: the custom show whose brand they are - extra_brands.txt; "" ECW's - EXTRA_UNIVERSE.md 49)
  int title = -1;  // (a title they hold, 0-13; -1 none)
};
// Everyone the game has in Universe (its own check), the legends left out, in the roster's order.
std::vector<ExtraBrandPerson> ExtraUniverseBrandPeople(void* guest_context, uint8_t* base);
void ExtraUniverseSetBrand(uint8_t* base, int id, int brand);
int ExtraUniverseBrandByte(uint8_t* base, int id);  // (the roster's +17 as it is; -1 no record)
// A Universe tag team's other members (the save's team table), empty: in no team.
std::vector<int> ExtraUniverseTeamPartners(uint8_t* base, int id);

// ---- typing a name with the game's own on-screen keyboard (EXTRA_UNIVERSE.md 28; a trial behind a test switch).
// The same three steps the hub's TEAMS page takes to rename a team, from the pad hook (guest_context: the hook's
// PPCContext, left as it was). ExtraUniverseTypeStart: the text input made (false: not possible now);
// ExtraUniverseTyped, each frame while ExtraUniverseTyping(): true once it is over, with the text (at most 21
// characters; "" when cancelled).
bool ExtraUniverseTypeStart(void* guest_context, uint8_t* base, const std::string& start_from);
bool ExtraUniverseTyping();
bool ExtraUniverseTyped(void* guest_context, uint8_t* base, std::string* text);

// ---- rankings (EDIT CHAMPIONSHIPS -> RANKINGS; EXTRA_UNIVERSE.md 29). A singles title's ranking as the game lists
// it (champion first, then by rank value downward), and two neighbours of it changing places - their points for
// the title's class are swapped (a tie: one point apart). guest_context: the calling hook's PPCContext, left as
// it was.
struct ExtraRank {
  int id = 0;
  std::string name;
  int value = 0;   // the rank value (1000: the champion)
  int points = 0;  // the rating at the last weekly snapshot (the list is ordered by `value`, not by this)
};
std::vector<ExtraRank> ExtraUniverseRanking(void* guest_context, uint8_t* base, int title);
bool ExtraUniverseRankSwap(void* guest_context, uint8_t* base, int title, const ExtraRank& upper, const ExtraRank& lower);
// The RANKINGS page's SHOW row (item 11): the sets of points to look at - "" the one in the save (the day's show),
// "*base" the base shows' while a show's own is in, then the shows with a set of their own - and a title's list by one.
std::vector<std::string> ExtraUniverseRankSets();
// Tournaments (items 6 and 5; EXTRA_UNIVERSE.md 36): a bracket of 4 or 8 on a weekly show, a round a week as that
// night's added matches, the final a "#1 contender's" match or a title match for a vacant belt.
struct ExtraTournament {
  std::string name, show;  // (show: raw, smackdown, superstars, show:<folder>)
  int title = 0, prize = 0, size = 4;
  bool qualifying = false, started = false;
  int stage = 0, pos = 0, winner = -1;
  std::vector<int> alive, winners;        // (this stage's people pair by pair; those through so far)
  std::vector<std::string> alive_names;
  std::string winner_name;
};
std::vector<ExtraTournament> ExtraUniverseTournaments(uint8_t* base);
// "" when made, else the reason in the page's words.
std::string ExtraUniverseNewTournament(void* guest_context, uint8_t* base, const std::string& name, const std::string& show, int title,
                                       int prize, int size, bool qualifying);
bool ExtraUniverseCancelTournament(int index);
bool ExtraUniverseTournamentSwap(void* guest_context, uint8_t* base, int index, int slot, int step);

// Rivalries (CREATE RIVALRY; EXTRA_UNIVERSE.md 39): two superstars of a show made enemies, a match a week on the
// show, a final on the next pay-per-view their brand is on. They stay enemies after it.
struct ExtraRivalry {
  std::string name, show, a_name, b_name, winner_name;
  int a = 0x200, b = 0x200, rule = 0, weeks = 0, state = 0, winner = -1;  // (state: 0 running, 1 the final is on the card, 2 over)
  bool for_title = false;
  int month = 0, days_left = 0;  // (the pay-per-view that ends it: its month; days until it)
};
std::vector<ExtraRivalry> ExtraUniverseRivalries(uint8_t* base);
// (free_only: without those in a running rivalry - CREATE RIVALRY's list; false - everybody, CREATE DIVISION's)
std::vector<ExtraRank> ExtraUniverseRivalryPeople(void* guest_context, uint8_t* base, const std::string& show, bool women, bool free_only = true);
int ExtraUniverseTitleOf(uint8_t* base, int id);  // (the singles title the superstar holds, -1 none)
// "" when made, else the reason in the page's words.
std::string ExtraUniverseNewRivalry(void* guest_context, uint8_t* base, const std::string& name, const std::string& show, int a, int b, int rule, bool for_title);
bool ExtraUniverseEndRivalry(int index);
// (inside the port: a night's rivalry matches for the list's filling, marked once on a card; the result as a day is left)
struct RivalNight {
  std::string name;
  int a = 0x200, b = 0x200;
  bool tag = false, final = false;
  int rule = 0;
  bool for_title = false;
};
std::vector<RivalNight> RivalryTonight(const std::string& key, uint32_t day);
void RivalryPlaced(const std::string& name, uint32_t day, bool final);
void RivalryResults(uint8_t* base, uint32_t day);  // (the lock held)

// Created divisions (CREATE DIVISION; EXTRA_UNIVERSE.md 40): a named group of a show's superstars around one singles
// title - only members go after it; closed: members go after no other singles title; matches: the show's extra
// matches put members against members. Saves\.universe\extra_divisions.txt, beside the per-superstar lines.
struct ExtraDivision {
  std::string name, show;
  int title = -1;
  bool closed = false, matches = true;
  std::vector<int> members;
};
std::vector<ExtraDivision> ExtraUniverseDivisionsList();
// "" when written (made, or `was` - its name before - changed), else the reason in the page's words.
std::string ExtraUniverseSaveDivision(const ExtraDivision& division, const std::string& was);
bool ExtraUniverseRemoveDivision(const std::string& name);
// A division's members by points (the title's holder left out); empty when no division has the title.
std::vector<ExtraRank> ExtraUniverseDivisionRanking(void* guest_context, uint8_t* base, int title);
std::vector<std::vector<int>> ExtraUniverseMatchGroups(const std::string& show);  // (members' lists, MATCHES on)

// Tag teams that last (item 8): with it the game takes nobody out of a team and wipes no team after a match.
bool ExtraUniverseTeamsLast();
void ExtraUniverseSetTeamsLast(bool last);
// The third brand (EXTRA_UNIVERSE.md 49): its members are the roster's +17 = 2 - MY WWE's ECW logo, a value the game's
// own booking leaves out - and its show: "off" (none - its members parked, as the game leaves them), "superstars"
// (the default: the game's spare weekly show) or "show:<folder>" (a show of the player's). extra_matches.txt's line
// "third-brand=". On that show's nights the game's card is re-cast with the brand's members (8 at least).
std::string ExtraUniverseThirdBrandShow();
void ExtraUniverseSetThirdBrandShow(const std::string& show);
// Custom shows as brands (49, 6b): Saves\.universe\extra_brands.txt - "show=<folder>" a show that is its own brand,
// "member=<id>,<folder>" its members (+17 = 2 as ECW's, so the game books them nowhere; the file tells the brands apart).
std::vector<std::string> ExtraUniverseBrandShows();
void ExtraUniverseSetBrandShow(const std::string& folder, bool own);
void ExtraUniverseSetBrandFolder(int id, const std::string& folder);  // ("" - not a custom brand's)
// The way back: every member of a custom brand (folder) - or ECW's ("") - to RAW / SmackDown: a custom show's to its
// base show's brand (Superstars: by turns), ECW's by turns. -> how many.
int ExtraUniverseReleaseBrand(uint8_t* base, const std::string& folder);
// A custom show's picture as a texture name the hub's bank has: its calendar tile's stand-in (cale_*, its picture all
// run long) - "" when it has none (not in the week plan, or no picture). For a tile of the show elsewhere (49).
std::string ExtraUniverseShowPictureName(const std::string& folder);
void ExtraUniverseTestPairs(void* guest_context, uint8_t* base);  // (test aid SVR2011_TEST_PAIR)
std::vector<ExtraRank> ExtraUniverseRankingOf(void* guest_context, uint8_t* base, int title, const std::string& set);

// More matches (ExtraShow::matches): once the game has booked today's show, the show's unused "added match" cards
// are filled - the brand's superstars who are not on the card yet, from the game's rankings down, a one-on-one
// match, then a tag team match every other one, no titles; put in before the show's last match (the game calls
// the last one the main event). From the pad hook (guest_context: its PPCContext, left as it was).
void ExtraUniverseFillMatches(void* guest_context, uint8_t* base);

// Pick the winner (report 31066d): on the MATCHES list LB / RB step left / right through the cursor's match's sides
// in the order the card draws them - the first press goes to the left-most (LB) or the right-most (RB), so two
// sides work as LB / RB + X always did; a Triple Threat's or Fatal 4-Way's every wrestler can be picked. SIMULATE
// (X) with a shoulder held, or alone once one is chosen (dir 0), makes the chosen side win the next match
// simulated (within a few seconds). A step past the left-most / right-most clears the choice (X is the game's own
// result again), and so do the cursor moving to another match and the list leaving the screen (B). The hint: the
// chosen side's names ("" none chosen). From the hub's pad reading and its button bar.
void ExtraUniversePickStep(void* guest_context, uint8_t* base, int dir);  // (guest_context: its PPCContext - Created Superstars' names)
void ExtraUniversePickCommit(void* guest_context, uint8_t* base, int dir);
// (the hint's label: the chosen side's names, shortened or the team's when they don't fit in `fits` letters, then
// `most`, cut last; where the side is drawn - "LEFT SIDE", "MIDDLE", "TOP LEFT" - when a name isn't found)
std::string ExtraUniversePickHint(void* guest_context, uint8_t* base, size_t fits, size_t most);
void ExtraUniversePickClear();  // (the list off the screen: no choice kept for a later visit)
// More than 8 matches (EXTRA_UNIVERSE.md 32.8): the MATCHES page in pages of 8 - the button bar's hint ("" while today
// has 8 or fewer) and LT / RT on the list (-1 / +1, taken by the page's next function).
std::string ExtraUniversePageHint(uint8_t* base);
void ExtraUniversePageStep(int step);
void ExtraUniversePageTick(void* guest_context, uint8_t* base);  // (the hub's tick: a step applied at once)
void ExtraUniversePagePlay(uint8_t* base);  // (A on the match list: the set-up takes the page's offset)

// For EDIT UNIVERSE's top picture: a picture object of the hub's menu textures by name ("PPV_BG_raw" ...), a copy of
// `model` (an object of a "dummy" sprite) set to the texture found in `bank`. guest_context: the calling hook's
// PPCContext, left as it was. 0: none.
uint32_t ExtraUniversePicture(void* guest_context, uint8_t* base, uint32_t model, uint32_t bank, const char* name);
// Whether texture bank 'bank' holds a picture named 'name' (no object made).
bool ExtraUniverseBankHas(void* guest_context, uint8_t* base, uint32_t bank, const char* name);

// For sub_825B7788's hook (universe_log.cpp): the show type of a day by the plan, or -1 for the game's own answer.
int ExtraUniverseShowType(uint32_t day, int stock);

// A save loaded (superstar_mods.cpp's sub_8257A218 hook).
void ExtraUniverseLoaded(uint8_t* base);

// Around the save writer (superstar_threads.cpp's sub_827235D8 hook): before, the stock view into the image and the
// side file written; after, the custom show back.
void ExtraUniverseForSave(uint8_t* base, bool before);

// Test aid SVR2011_TEST_EXTRA_VIEW (extra_universe.cpp); from the mods' frame tick.
void ExtraUniverseTestTick(uint8_t* base);

// OPTIONS -> GAME -> CUTSCENES (universe_scene_rate; extra_universe.cpp): how often a played WWE Universe match gets a
// story scene - -1 the game's own, 0-100. Works in Extra Universe Mode and without it. Until seen in a game, only with
// SVR2011_SCENE_RATE set: else the row is hidden (UniverseSceneRateRow) and the rate is the game's own.
bool UniverseSceneRateRow();
int UniverseSceneRate();
void StepUniverseSceneRate(int dir);  // (one step of the row, round: GAME'S OWN, 0, 10 ... 100 - set and saved)
std::string UniverseSceneRateText();  // (the row's value: GAME'S OWN or the number)

}  // namespace svr2011
