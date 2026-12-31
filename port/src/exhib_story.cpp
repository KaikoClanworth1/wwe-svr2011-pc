// Exhibition scenes: a Story Designer scene (4000-4999) before or after an exhibition match, with the match's own two
// people in it - the story it is played from, and which scenes there are (docs/CUTSCENE_PORTING.md 12).
//
// The story: a header with one entry and one record, and one moment - byte for byte what the game's own one-scene
// builder makes (sub_82761198, which nothing calls). The runner takes them through sub_8262A1E8 and sub_8262A6A0
// (exhib_scenes.cpp).
//   header 20,112 bytes: +68 u16 0, +74 u16 1, +76 its sum (sub_826276D8), +112 the first entry (u16 0, +2 kind 3 a
//     scene), +4112 the first record (32 bytes: +24 moment 0, +26 its day 0, +28 / +29 0, +30 3)
//   moment 4,056 bytes: +0 type 1 (a scene), +4 its sum (sub_82626D40), +8 the body: +0 u16 the scene, +2 u16 the arena, +5 how
//     many people, +8 / +12 the first and last page's slot (the first of four branches), +16 six cast records of 8
//     bytes (u16 who, attire, saved entry, +4 the script's person he plays), +288 twelve captions of 260 bytes (the page's
//     slot, 1 a person of the scene or 3 a commentator, which one, 0, the text)
//
// The pool: scenes of exactly two men in the ring. Who attacks and who is on the mat was measured in the scenes' own
// track banks, page by page; two of the '13 scenes' descriptions (4125, 5007) name the wrong man.
#include "exhib_story.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/ppc.h>

#include "cutscene_mods.h"
#include "generated/default/svr2011_init.h"

REX_EXTERN(sub_82628680);  // (header): a story header's defaults
REX_EXTERN(sub_826276D8);  // (header): its sum
REX_EXTERN(sub_82627FB0);  // (moment, type, index): a moment's defaults
REX_EXTERN(sub_82626D40);  // (moment) -> its sum

namespace svr2011 {
namespace {

struct Row {
  const char* source;  // "" the game's own, else a mod scene's key without its number ("wwe13/")
  int number;          // the scene's number there
  bool after;
  uint8_t first, second, last_page;
  bool title;
};
constexpr bool kBefore = false, kAfter = true;
const Row kPool[] = {
    // before: first attacks, second is beaten
    {"", 4107, kBefore, 0, 2, 10, false},        // KICKED
    {"", 4111, kBefore, 0, 2, 20, false},        // OBJECT
    {"", 4112, kBefore, 0, 2, 10, false},        // BIG DIVE
    {"", 4113, kBefore, 0, 2, 15, false},        // UNDER THE RING
    {"wwe13/", 4123, kBefore, 0, 2, 5, false},   // CHARGE OPPONENT ENTRANCE
    {"wwe13/", 5000, kBefore, 0, 1, 0, false},   // ASSAULT FROM BEHIND 1
    {"wwe13/", 5004, kBefore, 0, 2, 5, false},   // PREEMPTIVE ATTACK 1
    {"wwe13/", 5007, kBefore, 0, 2, 15, false},  // PRE-MATCH SURPRISE ATTACK
    {"wwe13/", 5015, kBefore, 0, 2, 0, false},   // ASSAULT FROM BEHIND 2
    {"wwe13/", 5019, kBefore, 0, 2, 15, false},  // ASSAULT FROM BEHIND 4
    {"wwe13/", 5205, kBefore, 0, 1, 15, false},  // SKIRMISH 1
    // after: first has won, second has lost
    {"", 4150, kAfter, 0, 2, 15, false},        // NOT DONE
    {"", 4151, kAfter, 2, 0, 20, false},        // REVERSED (the loser is the script's first man)
    {"", 4156, kAfter, 0, 1, 20, false},        // HAND SHAKE
    {"", 4157, kAfter, 2, 0, 20, false},        // BITTER (the loser is the script's first man)
    {"", 4160, kAfter, 0, 1, 30, false},        // TITLE WIN (its script has no belt, none was seen: for any match)
    {"wwe13/", 4125, kAfter, 2, 0, 15, false},  // RIVAL'S TRON 2
    {"wwe13/", 4166, kAfter, 0, 1, 15, false},  // POST MATCH ATTACK-AND-REVERSAL
    {"wwe13/", 4281, kAfter, 0, 2, 10, false},  // RIVAL'S TRON 1
    {"wwe13/", 5600, kAfter, 0, 2, 5, false},   // DOUBLE CHECKING
    {"wwe13/", 5601, kAfter, 0, 2, 0, false},   // ASSAULT WITH CHAIR 1
    {"wwe13/", 5605, kAfter, 0, 1, 10, false},  // RESPECT
    {"wwe13/", 5606, kAfter, 0, 1, 15, false},  // DISRESPECT
    {"wwe13/", 5609, kAfter, 2, 0, 10, false},  // HIT WITH A PIPE
    {"wwe13/", 5614, kAfter, 2, 0, 10, false},  // WATCH YOUR BACK
    {"wwe13/", 5628, kAfter, 2, 0, 20, false},  // HANDSHAKE RESPONSE
    {"wwe13/", 5639, kAfter, 0, 1, 5, false},   // RIVAL APPEARS 1
    {"wwe13/", 5642, kAfter, 0, 1, 5, false},   // DECLARATION OF WAR 1
    {"wwe13/", 5653, kAfter, 0, 1, 30, false},  // PRAISE FOR THE WINNER 1
    {"wwe13/", 5658, kAfter, 2, 0, 10, false},  // ORTON'S TEACHING
};
// Not in the pool, so no player gets it: only ExhibFind (a test's own choice) knows it. None now. NOT DONE (4150) was here
// for a page all white; that came from the test's story file, not from the scene: a moment copied from the game's own story
// kept its 8 camera entries (28 bytes each, at +3184 in sas.pac, +64 in memory; first byte FF = none), which hand a page to the
// match's ring camera. With them emptied 43 of 43 pictures were right (30 Dec). ExhibBuildStory's moment has none: sub_82627FB0 empties all 8.
const std::vector<Row> kTestOnly = {};

// The words of the game's own scenes, whose people move their mouths ("TALKING:YES" in the scene list; the '13 scenes are
// all "TALKING:NO" and stay without). For any two people: no name, show, title, comeback, he or she. The game's own story
// (THE ANIMAL UNLEASHED) has the two commentators speak over these scenes too, on 4151 and 4156 on every page; only a
// title's winner speaks. Which page: read from the scenes' tracks (who stands, who is down). One line of the box each: at most 50 letters (the game's own: 53).
enum Speaker : uint8_t { kCommentator0, kCommentator1, kFirst };
struct Line {
  int number;
  uint8_t page;  // its slot (0, 5, 10 ..)
  Speaker speaker;
  const char *en, *fr, *de, *es, *it;
};
#define MATCH_NEXT "This match is just moments away!", "Ce match va commencer dans un instant !", "Dieses Match beginnt jeden Moment!", \
                   "¡Este combate está a punto de empezar!", "Questo match sta per cominciare!"
#define AMBUSH "What an ambush!", "Quelle embuscade !", "Was für ein Überfall!", "¡Qué emboscada!", "Che imboscata!"
#define NO_BELL "And the bell hasn't even rung yet!", "Et la cloche n'a même pas encore sonné !", "Und es wurde noch nicht mal eingeläutet!", \
                "¡Y aún no ha sonado la campana!", "E la campana non è ancora suonata!"
#define MATCH_OVER "This match is over!", "Ce match est terminé !", "Dieses Match ist vorbei!", "¡El combate ha terminado!", "Il match è finito!"
#define NOT_DONE "But somebody isn't done yet!", "Mais ce n'est pas fini pour tout le monde !", "Aber jemand hat noch nicht genug!", \
                 "¡Pero alguien no ha tenido bastante!", "Ma qualcuno non ne ha ancora abbastanza!"
#define WHAT_MATCH "What a match!", "Quel match !", "Was für ein Match!", "¡Qué combate!", "Che match!"
constexpr Line kLines[] = {
    {4107, 0, kCommentator1, MATCH_NEXT},
    {4107, 5, kCommentator0, AMBUSH},
    {4107, 10, kCommentator1, NO_BELL},
    {4111, 0, kCommentator1, MATCH_NEXT},
    {4111, 10, kCommentator0, AMBUSH},
    {4111, 20, kCommentator1, NO_BELL},
    {4112, 0, kCommentator1, MATCH_NEXT},
    {4112, 5, kCommentator0, AMBUSH},
    {4112, 10, kCommentator1, NO_BELL},
    {4113, 0, kCommentator1, MATCH_NEXT},
    {4113, 5, kCommentator0, AMBUSH},
    {4113, 15, kCommentator1, NO_BELL},
    {4150, 0, kCommentator1, MATCH_OVER},
    {4150, 5, kCommentator0, NOT_DONE},
    {4150, 10, kCommentator1, "There's no need for this!", "Tout cela est inutile !", "Das muss doch nicht sein!", "¡Esto no hace falta!",
     "Non ce n'è alcun bisogno!"},
    {4150, 15, kCommentator0, "Somebody has to stop this!", "Il faut que quelqu'un arrête ça !", "Das muss doch jemand stoppen!",
     "¡Alguien tiene que parar esto!", "Qualcuno deve fermare tutto questo!"},
    {4151, 0, kCommentator1, MATCH_OVER},
    {4151, 5, kCommentator0, NOT_DONE},
    {4151, 15, kCommentator1, "The tables have turned!", "La situation s'est renversée !", "Das Blatt hat sich gewendet!", "¡Se han vuelto las tornas!",
     "La situazione si è ribaltata!"},
    {4151, 20, kCommentator0, "That did not go as planned!", "Ça ne s'est pas passé comme prévu !", "Das lief nicht nach Plan!",
     "¡Eso no ha salido según lo previsto!", "Non è andata come previsto!"},
    {4156, 0, kCommentator1, WHAT_MATCH},
    {4156, 5, kCommentator0, "They both gave it everything.", "Ils ont tout donné.", "Beide haben alles gegeben.", "Lo han dado todo.",
     "Hanno dato il massimo."},
    {4156, 15, kCommentator1, "You have to respect that.", "Ça mérite le respect.", "Das verdient Respekt.", "Eso merece respeto.",
     "Questo merita rispetto."},
    {4157, 0, kCommentator1, WHAT_MATCH},
    {4157, 5, kCommentator0, "A helping hand. You have to respect that.", "Un beau geste. Ça mérite le respect.", "Eine helfende Hand. Das verdient Respekt.",
     "Un buen gesto. Eso merece respeto.", "Un bel gesto. Questo merita rispetto."},
    {4157, 15, kCommentator1, "Somebody can't take a loss!", "Quelqu'un n'accepte pas la défaite !", "Da kann jemand nicht verlieren!",
     "¡Alguien no sabe perder!", "Qualcuno non sa perdere!"},
    // (pages 0 and 20 end with the camera on the loser, 10 and the scene's end on the winner [seen, 29 Dec]: he speaks there)
    {4160, 0, kCommentator1, MATCH_OVER},
    {4160, 10, kFirst, "That's right, keep walking!", "C'est ça, continue à marcher !", "Genau, geh nur weiter!", "¡Eso es, sigue andando!",
     "Esatto, continua a camminare!"},
    {4160, 30, kFirst, "This is my night!", "C'est ma soirée !", "Das ist mein Abend!", "¡Esta es mi noche!", "Questa è la mia serata!"},
};
#undef MATCH_NEXT
#undef AMBUSH
#undef NO_BELL
#undef MATCH_OVER
#undef NOT_DONE
#undef WHAT_MATCH

// (user_language, the Xbox 360's ids: the game's own five; any other plays in English)
const char* Words(const Line& l) {
  switch (rex::cvar::Query<uint32_t>("user_language")) {
    case 3: return l.de;
    case 4: return l.fr;
    case 5: return l.es;
    case 6: return l.it;
    default: return l.en;
  }
}

ExhibScene Of(const Row& r) {
  ExhibScene s;
  s.number = *r.source ? CutsceneInstalled(r.source + std::to_string(r.number)) : r.number;
  // (2K14 and 2K15 hold the same scenes under the same numbers: whichever game the player's mod was made from)
  if (*r.source)
    for (const char* const twin : {"wwe2k14/", "wwe2k15/"})
      if (!s.number) s.number = CutsceneInstalled(twin + std::to_string(r.number));
  s.after = r.after, s.first = r.first, s.second = r.second, s.last_page = r.last_page, s.title = r.title;
  return s;
}

void Put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 8), p[1] = uint8_t(v); }
void Put32(uint8_t* p, uint32_t v) { Put16(p, v >> 16), Put16(p + 2, v & 0xFFFF); }
uint32_t Get32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

// --- what a story writes over ---
constexpr uint32_t kLaunch = 0x82E3DDFC;    // -> the launch block
constexpr uint32_t kMatch = 0x82E3DE00;     // the match structure
constexpr uint32_t kLaunchSize = 23824, kMatchSize = 10424, kModeNumber = 10416;
// The launch block's parts. `back`: put back, else only looked at.
struct Part {
  const char* name;
  uint32_t from, to;
  bool back;
};
const Part kParts[] = {{"start", 0, 76, false},       {"launch", 76, 112, true},     {"start", 112, 128, false},
                       {"people", 128, 5872, true},   {"setup", 5872, 8680, true},   {"after the setup", 8680, kLaunchSize, false}};
// The match set-up: one flat object, made once (sub_82578610, 0x10D00 bytes; no pointers in its constructor sub_828BCFE0). A story
// moment writes its own mode, cast and options into it (sub_822FE280) and copies them to the match structure (sub_828BBEF0:
// +0..+63 the options, which the CPU's AI reads too); the match after it reads both.
//
// No address is known in the launch block, the match structure or the set-up: the launch block's own destructor (sub_82573FD8) frees nothing
// in it, the set-up's constructor makes none, and of the 165 words of the three that could be followed through the game's functions none
// is used as one (29 Dec; not every word could be followed). So every word goes back - but one that points into real memory and isn't a round
// number (2.0 is 40000000, 50.0 42480000: the low half 0) is left as it is and named in the log: an old address put back could crash, a
// setting left over can't. It never keeps the match from starting.
constexpr uint32_t kSetup = 0x82EDEB48, kSetupSize = 0x10D00;
// The match's people table (sub_828B5DA0: 9 records of 1952 bytes). A story builds its cast into it (sub_822FDCD8 -> sub_828B5E28), by reading
// from the same own data as the match's; the line at the story's end shows whether that is so. Not put back.
constexpr uint32_t kPeople = 0x82EDEA88, kPeopleRecord = 1952, kPeopleSize = 9 * kPeopleRecord;

bool Readable(rex::memory::Memory* memory, uint32_t a) {
  auto* heap = memory->LookupHeap(a);
  rex::memory::HeapAllocationInfo info{};
  return heap && heap->QueryRegionInfo(a & ~0xFFFu, &info) && info.region_size && (info.state & rex::memory::kMemoryAllocationCommit) &&
         (info.protect & rex::memory::kMemoryProtectRead);
}
uint32_t PeopleTable(const uint8_t* base, rex::memory::Memory* memory) {
  const auto there = [&](uint32_t a, uint32_t size) { return a >= 0x40000000u && a < 0xC0000000u && Readable(memory, a) && Readable(memory, a + size - 1); };
  const uint32_t holder = Get32(base + kPeople);
  const uint32_t table = there(holder, 4) ? Get32(base + holder) : 0;
  return there(table, kPeopleSize) ? table : 0;
}
// A sum of the 64 bytes a word points to, 0 when it is no pointer. (Real memory only: a float of 2 or more has a
// pointer's high bits too, and such a word is a pointer here only when something lies there.)
uint32_t Target(const uint8_t* base, rex::memory::Memory* memory, uint32_t v) {
  if (v < 0x40000000u || v >= 0xC0000000u || (v & 3) || !Readable(memory, v) || !Readable(memory, v + 63)) return 0;
  uint32_t h = 2166136261u;
  for (uint32_t i = 0; i < 64; ++i) h = (h ^ base[v + i]) * 16777619u;
  return h ? h : 1;
}

// Could this word be an address? (see kSetup's note)
bool Address(const uint8_t* base, rex::memory::Memory* memory, uint32_t v) { return (v & 0xFFFF) && Target(base, memory, v); }

struct Differs {
  int plain = 0, pointers = 0, moved = 0, looked_at = 0;
};
// Compares (and with `write` puts back) the block; at most *lines lines.
Differs Compare(uint8_t* base, rex::memory::Memory* memory, const ExhibKept& kept, uint32_t at, bool write, const char* when, int* lines) {
  Differs d;
  for (const Part& p : kParts)
    for (uint32_t o = p.from; o < p.to; o += 4) {
      const uint32_t was = Get32(&kept.block[o]), now = Get32(base + at + o);
      const uint32_t was_target = kept.targets[o / 4], now_target = Target(base, memory, now);
      const bool pointer = (was_target && (was & 0xFFFF)) || (now_target && (now & 0xFFFF));
      if (was == now && was_target == now_target) continue;
      if (was == now) {  // (nothing to put back; what lies at that address changed, if it is one)
        ++d.moved;
        continue;
      }
      const char* what = pointer ? " (LOOKS LIKE AN ADDRESS, left alone)" : "";
      ++(!p.back ? d.looked_at : pointer ? d.pointers : d.plain);
      if ((*lines)-- > 0)
        REXLOG_INFO("[svr2011] exhib scenes: {} - {} +{}: {:08X} -> {:08X}{}{}", when, p.name, o, was, now, what, p.back ? "" : " (only looked at)");
      if (write && p.back && !pointer) Put32(base + at + o, was);
    }
  return d;
}

// Puts a flat structure's words back; how many differed (the first 24 named, and those left alone), how many of them were left alone.
int PutWords(uint8_t* base, rex::memory::Memory* memory, uint32_t at, const std::vector<uint8_t>& kept, const char* name, int* addresses) {
  int differ = 0;
  std::string where;
  for (uint32_t o = 0; o + 4 <= kept.size(); o += 4) {
    const uint32_t was = Get32(&kept[o]), now = Get32(base + at + o);
    if (was == now) continue;
    const bool pointer = Address(base, memory, was) || Address(base, memory, now);
    if (++differ <= 24 || (pointer && *addresses < 24)) where += fmt::format(" +{} {:08X} -> {:08X}{}", o, was, now, pointer ? " (LOOKS LIKE AN ADDRESS, left alone)" : "");
    if (pointer) ++*addresses;
    else Put32(base + at + o, was);
  }
  if (differ) REXLOG_INFO("[svr2011] exhib scenes: after the story - {}:{}", name, where);
  return differ;
}

}  // namespace

std::vector<ExhibScene> ExhibPool(bool after, bool title_match) {
  std::vector<ExhibScene> out;
  for (const Row& r : kPool)
    if (r.after == after && (title_match || !r.title))
      if (const ExhibScene s = Of(r); s.number) out.push_back(s);
  return out;
}

// (the last scene that was really built (ExhibBuildStory), not the last one picked: a pick is made for every match, also one that gets no
// scene. Never the same one twice in a row, as long as there is another. Game thread only.)
static int s_last_built = 0;

ExhibScene ExhibPick(bool after, bool title_match, uint32_t seed) {
  std::vector<ExhibScene> all = ExhibPool(after, title_match);
  if (all.size() > 1) std::erase_if(all, [](const ExhibScene& s) { return s.number == s_last_built; });
  return all.empty() ? ExhibScene{} : all[seed % all.size()];
}

ExhibScene ExhibFind(int number, bool title_match) {
  for (const bool after : {false, true})
    for (const ExhibScene& s : ExhibPool(after, title_match))
      if (s.number == number) return s;
  for (const Row& r : kTestOnly)
    if (const ExhibScene s = Of(r); s.number == number && (title_match || !r.title)) return s;
  return {};
}

ExhibKept ExhibKeep(const uint8_t* base, rex::memory::Memory* memory) {
  ExhibKept k;
  k.at = Get32(base + kLaunch);
  if (!memory || k.at < 0x40000000u || k.at >= 0xC0000000u) return k.at = 0, k;
  k.block.assign(base + k.at, base + k.at + kLaunchSize);
  k.match.assign(base + kMatch, base + kMatch + kMatchSize);
  k.targets.resize(kLaunchSize / 4);
  for (uint32_t o = 0; o < kLaunchSize; o += 4) k.targets[o / 4] = Target(base, memory, Get32(&k.block[o]));
  const uint32_t setup = Get32(base + kSetup);
  if (setup >= 0x40000000u && setup < 0xC0000000u && Readable(memory, setup) && Readable(memory, setup + kSetupSize - 1))
    k.setup_at = setup, k.setup.assign(base + setup, base + setup + kSetupSize);
  if (const uint32_t people = PeopleTable(base, memory)) k.people_at = people, k.people.assign(base + people, base + people + kPeopleSize);
  return k;
}

bool ExhibPutBack(uint8_t* base, rex::memory::Memory* memory, const ExhibKept& kept) {
  const uint32_t at = Get32(base + kLaunch);
  if (!memory || !kept.at || at < 0x40000000u || at >= 0xC0000000u) {
    REXLOG_WARN("[svr2011] exhib scenes: nothing to put back (kept from {:08X}, the launch block is {:08X})", kept.at, at);
    return false;
  }
  if (at != kept.at) REXLOG_INFO("[svr2011] exhib scenes: the launch block moved, {:08X} -> {:08X}", kept.at, at);
  int lines = 32;
  const Differs a = Compare(base, memory, kept, at, true, "after the story", &lines);

  const uint32_t mode = Get32(base + kMatch + kModeNumber), was = Get32(&kept.match[kModeNumber]);
  int addresses = a.pointers;
  const int match_words = PutWords(base, memory, kMatch, kept.match, "match structure", &addresses);
  int setup_words = 0;
  // (made once, so it is where it was; should it ever be another one, the same words belong there: it is flat)
  const uint32_t setup = Get32(base + kSetup);
  const bool setup_there = setup >= 0x40000000u && setup < 0xC0000000u && Readable(memory, setup) && Readable(memory, setup + kSetupSize - 1);
  const bool setup_ok = kept.setup_at && setup_there;
  if (setup_ok) setup_words = PutWords(base, memory, setup, kept.setup, "match set-up", &addresses);
  if (!setup_ok || setup != kept.setup_at)
    REXLOG_WARN("[svr2011] exhib scenes: the match set-up {} (kept from {:08X}, now {:08X})", setup_ok ? "moved, put back at its new place" : "NOT put back",
                kept.setup_at, setup);

  if (const uint32_t people = PeopleTable(base, memory); people && !kept.people.empty()) {
    std::string where;
    int differ = 0;
    for (uint32_t o = 0; o < kPeopleSize; o += 2) {
      const uint32_t before = uint32_t(kept.people[o]) << 8 | kept.people[o + 1], now = uint32_t(base[people + o]) << 8 | base[people + o + 1];
      if (before != now && ++differ <= 24) where += fmt::format(" person {} +{} {:04X} -> {:04X}", o / kPeopleRecord, o % kPeopleRecord, before, now);
    }
    REXLOG_INFO("[svr2011] exhib scenes: after the story - people table: {} value(s) differ (only looked at){}{}", differ, differ ? ":" : "", where);
  }

  lines = 5;
  const Differs b = Compare(base, memory, kept, at, false, "still", &lines);
  REXLOG_INFO("[svr2011] exhib scenes: put back - {} value(s) of the launch block, {} more only looked at; mode number {} -> {}; {} word(s) of the "
              "match structure, {} of the match set-up; {} word(s) left alone (look like an address); now {} value(s) differ",
              a.plain, a.looked_at, mode, was, match_words, setup_words, addresses, b.plain);
  return setup_ok && !b.plain;
}

void ExhibBuildStory(PPCContext& ctx, uint8_t* base, uint32_t header, uint32_t moment, const ExhibScene& scene, const ExhibPerson& a,
                     const ExhibPerson& b, uint16_t arena) {
  const PPCContext saved = ctx;
  s_last_built = scene.number;

  ctx.r3.u64 = header;
  sub_82628680(ctx, base);
  uint8_t* const h = base + header;
  Put16(h + 68, 0), Put16(h + 74, 1);
  Put16(h + 112, 0), h[112 + 2] = 3;
  uint8_t* const record = h + 4112;
  Put16(record + 24, 0), Put16(record + 26, 0);
  record[28] = 0, record[29] = 0, record[30] = 3;
  ctx.r3.u64 = header;
  sub_826276D8(ctx, base);

  ctx.r3.u64 = moment, ctx.r4.u64 = 1, ctx.r5.u64 = 0;
  sub_82627FB0(ctx, base);
  uint8_t* const body = base + moment + 8;
  Put16(body, uint32_t(scene.number)), Put16(body + 2, arena);
  body[5] = 2, body[8] = 0, body[12] = scene.last_page;
  const auto cast = [&](int k, const ExhibPerson& p, uint8_t plays) {
    uint8_t* const c = body + 16 + 8 * k;
    Put16(c, p.who), c[2] = p.attire, c[3] = uint8_t(p.slot), c[4] = plays;
  };
  cast(0, a, scene.first), cast(1, b, scene.second);
  // (twelve at most: a thirteenth would lie on the moment's choice record, and the scene waits for a choice for ever)
  int n = 0;
  for (const Line& l : kLines) {
    if (l.number != scene.number || l.page > scene.last_page || n >= 12) continue;
    const char* const words = Words(l);
    uint8_t* const c = body + 288 + 260 * n++;
    c[0] = l.page, c[1] = l.speaker == kFirst ? 1 : 3, c[2] = l.speaker == kFirst ? scene.first : uint8_t(l.speaker), c[3] = 0;
    const size_t len = std::min<size_t>(std::strlen(words), 255);
    std::memcpy(c + 4, words, len);
    c[4 + len] = 0;
  }
  ctx.r3.u64 = moment;
  sub_82626D40(ctx, base);
  Put32(base + moment + 4, ctx.r3.u32);

  ctx = saved;
}

}  // namespace svr2011

// A page of a scene of ours never waits for A for ever (Main, 29 Dec: i1s stood 5 minutes on 4107's last page). A page with one after it
// goes on by itself at its tracks' end; the last one doesn't, when it has words (sub_826978D0: a caption and no loop -> the page
// player's +112 = 1, and its end sub_82763EF8 does nothing until A has cleared it). So, only while a scene of ours is on: what A does there
// (sub_82697B68's own branches), after 10 seconds in which the page shows nothing new.
//
// Seen on 4107's last page (f1s on m38f, 29 Dec): it LOOPS. The clock runs past 301 of the page's 334 and goes back by 120, for
// ever: never still, +52 never 1, and +112 is 0 (sub_826978D0 sets it only on a page that doesn't loop). So the rules that asked for
// those never came true. The page's own mark is its camera's slot +208, 9999 no loop (sub_82764EC8 -> the box's +1548); of the pool's
// last pages only 4107's, 4111's and 4112's have one.
//
// So the 10 seconds run from the first of: the clock gone back within the page, the clock still, the tracks at their end (+52) - with the
// words all there, or 5 seconds after the page came. Behind it: 20 seconds after the page came when it waits for A (+112), else 40, and never before
// its own length and 10 seconds (+112 is set on pages before the last one too, a long one must not be cut).
//
// The caption box: +32 the page player, +1344 1 up, +1348 captions on the page, +1352 which one, +1440 1 its words are all there. The page
// player: +36 the page, +48 its length, +52 1 its tracks are at their end (or A), +96 the answers' box (its +44: 1-4 a choice is up), +112 1 it
// waits for A, +116 1 a page is up. The scene's clock: +272 (a float) of [0x82E3CD50], what the page's end is measured by (sub_8276A3F0).
// This step runs 60 times a second in the update pass; 0x82E3CCFC is the pause word it stands still for, and so does our count.
namespace svr2011 {
bool ExhibSceneOn();    // (exhib_scenes.cpp: a scene of ours is under way)
uint32_t PadPresses();  // (frame_rate.cpp: presses on any pad so far)
void ExhibSceneSeen(uint32_t* page, bool* pressed);  // (exhib_scenes.cpp asks it)
}
// (between this step and the page player's below; both run in the update pass, on one thread)
static uint32_t s_box_steps = 0, s_box_ticks = 0, s_box_still = 0, s_box_wait = 0;  // this step's calls, its three counts
static uint32_t s_scene_no = 0;  // one more at each scene's end (ExhibSceneSeen): neither step below is called between two scenes, so they can't see the end themselves
static uint32_t s_player_quiet = 0;                                 // this step's calls since the page player's last one
REX_EXTERN(sub_82695C70);  // (box): the speaker's mouth stops
REX_EXTERN(sub_82695D80);  // (box): the next speaker's starts
REX_EXTERN(sub_82697620);  // (box): the caption +1352 is set up
REX_EXTERN(sub_82763DB8);  // (page player): its slot +24, "on": +52 = 1, +112 = 0
REX_EXTERN(__imp__sub_82697C80);
REX_HOOK_RAW(sub_82697C80) {
  const uint32_t box = ctx.r3.u32;
  const auto saved = ctx;
  __imp__sub_82697C80(ctx, base);
  ++s_box_steps, ++s_player_quiet;
  static uint32_t s_box = 0, s_page = 0, s_caption = 0, s_clock = 0, s_still = 0, s_ticks = 0, s_lines = 0, s_wait = 0;
  static bool s_back = false;  // the clock has gone back within this page
  static uint32_t s_scene = 0;
  if (std::exchange(s_scene, s_scene_no) != s_scene_no) s_box = s_still = s_ticks = s_lines = s_wait = 0, s_back = false;  // (a new scene)
  if (!svr2011::ExhibSceneOn()) {
    s_box = s_still = s_ticks = s_lines = 0;
    s_box_ticks = s_box_still = s_box_wait = s_player_quiet = s_wait = 0;
    return;
  }
  auto rd = [base](uint32_t a) {
    const uint8_t* p = base + a;
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  };
  auto wr = [base](uint32_t a, uint32_t v) {
    base[a] = uint8_t(v >> 24), base[a + 1] = uint8_t(v >> 16), base[a + 2] = uint8_t(v >> 8), base[a + 3] = uint8_t(v);
  };
  auto guest = [](uint32_t a) { return a >= 0x40000000u && a < 0xC0000000u; };
  const uint32_t paused = rd(0x82E3CCFC), player = rd(box + 32);
  static uint32_t s_out = ~0u;  // (why it left at once the last time: told when it changes)
  const uint32_t out = paused ? 1 : !guest(player) ? 2 : 0;
  if (std::exchange(s_out, out) != out && s_lines < 40) {
    ++s_lines;
    REXLOG_INFO("[svr2011] exhib scenes: the words' box {:08X}: {} (pause word {}, page player {:08X})", box,
                out == 1 ? "paused, the count stands" : out == 2 ? "no page player" : "counting", paused, player);
  }
  if (s_player_quiet == 60 && s_lines < 40) {
    ++s_lines;
    REXLOG_WARN("[svr2011] exhib scenes: the page player's step (sub_82764250) not called for a second, the words' box's is - the net stands too");
  }
  if (out) return;
  const uint32_t page = rd(player + 36), caption = rd(box + 1352), captions = rd(box + 1348);
  const uint32_t answers = rd(player + 96);
  const uint32_t choice = guest(answers) ? rd(answers + 44) : 0;
  const uint32_t timer = rd(0x82E3CD50), clock = guest(timer) ? rd(timer + 272) : 0;
  const bool up = rd(box + 1344) == 1 && captions && caption < captions && !(choice >= 1 && choice <= 4);
  const bool fresh = box != s_box || page != s_page || caption != s_caption;
  if (box != s_box || page != s_page) s_back = false, s_clock = clock;
  if (fresh) s_box = box, s_page = page, s_caption = caption, s_ticks = s_still = s_wait = 0;
  // (not in a page's first half second: the clock is set back for a new page too)
  if (s_ticks > 30 && std::bit_cast<float>(clock) < std::bit_cast<float>(s_clock)) s_back = true;
  if (clock != s_clock) s_clock = clock, s_still = 0;
  // (what it sees: at each new page and every 5 seconds, 40 lines a scene - a page that stands says why)
  if ((fresh || (s_ticks && s_ticks % 300 == 0)) && s_lines < 40) {
    ++s_lines;
    REXLOG_INFO("[svr2011] exhib scenes: page {}, caption {} of {}: box up {}, words there {}, choice {}, length {}, at its end {}, waits for A {}, "
                "clock {:.1f} (still for {} updates), {} updates up", page, caption + 1, captions, rd(box + 1344), rd(box + 1440), choice,
                rd(player + 48), rd(player + 52), rd(player + 112), std::bit_cast<float>(clock), s_still, s_ticks);
  }
  if (!up) {
    s_ticks = s_still = s_wait = s_box_ticks = s_box_still = s_box_wait = 0;
    return;
  }
  constexpr uint32_t kSecond = 60;
  ++s_ticks, ++s_still;
  const bool words = rd(box + 1440) || s_ticks >= 5 * kSecond;
  s_wait = words && (s_back || s_still > 2 || rd(player + 52)) ? s_wait + 1 : 0;
  s_box_ticks = s_ticks, s_box_still = s_still, s_box_wait = s_wait;
  const uint32_t length = std::min(rd(player + 48), 120 * kSecond);
  const uint32_t latest = std::max((rd(player + 112) ? 20 : 40) * kSecond, length + 10 * kSecond);
  if (s_wait < 10 * kSecond && s_ticks < latest) return;
  const uint32_t waited = std::exchange(s_wait, 0);
  const uint32_t was_up = std::exchange(s_ticks, 0);
  s_still = 0;
  const uint32_t vtable = rd(player);
  if (caption + 1 >= captions && (vtable < 0x82000000u || vtable >= 0x82150000u || rd(vtable + 24) != 0x82763DB8u)) {
    static bool told = false;
    if (!told) REXLOG_WARN("[svr2011] exhib scenes: page {} waits for A, its player is another kind ({:08X}) - left alone", page, vtable);
    told = true;
    return;
  }
  REXLOG_INFO("[svr2011] exhib scenes: page {}, caption {} of {}: {} - on by itself ({} updates up{})", page,
              caption + 1, captions, waited >= 10 * kSecond ? "10 seconds without A" : "the latest time", was_up, s_back ? ", the page loops" : "");
  const auto after = ctx;
  auto call = [&](auto fn, uint32_t r3) {
    ctx = saved;
    ctx.r3.u64 = r3;
    fn(ctx, base);
  };
  if (caption + 1 < captions) {
    wr(box + 1352, caption + 1);
    call(sub_82695C70, box), call(sub_82695D80, box), call(sub_82697620, box);
  } else {
    call(sub_82763DB8, player);
    wr(player + 116, 0);  // (sub_82763E00)
  }
  ctx = after;
}

// The net under it (Main, 29 Dec): a player reaches the match in any case. It asks none of the words above, the caption box not at all: it
// sits in the page player's own step (sub_82764250, vtable 0x82061600 slot 1), which turns the pages. A page of ours that has stood its own
// length and 60 seconds more with no press on any pad ends as A ends it (slot +24, sub_82763DB8: +52 = 1, +112 = 0; +116 = 0) - this same step
// then turns to the next page or ends the scene. A press starts the count again. As long as nobody has pressed anything in the scene no
// pause menu can be open, so the pause word isn't asked; after a press the count stands while it is set. Still there 5 seconds later: again.
// The count is in 60ths of a second (0x82EDDC24, the step's length in them), as the page's length +48 is.
//
// With SVR2011_TEST_EXHIB_SCENE set, once a second: every word either rule looks at.
// (the scene's last page seen and the presses at its start: ExhibSceneSeen, for the line at its end)
static uint32_t s_seen_page = 0, s_seen_presses = 0;
void svr2011::ExhibSceneSeen(uint32_t* page, bool* pressed) { *page = s_seen_page, *pressed = PadPresses() != s_seen_presses, ++s_scene_no; }
REX_EXTERN(__imp__sub_82764250);
REX_HOOK_RAW(sub_82764250) {
  static const bool s_tell = [] {
    const char* v = std::getenv("SVR2011_TEST_EXHIB_SCENE");
    return v && *v;
  }();
  static uint32_t s_player = 0, s_page = 0, s_presses = 0, s_calls = 0, s_box_seen = 0, s_lines = 0;
  static float s_stood = 0;
  static bool s_on = false, s_pressed = false;
  static uint32_t s_scene = 0;
  if (std::exchange(s_scene, s_scene_no) != s_scene_no) s_on = false;  // (a new scene)
  s_player_quiet = 0;
  const uint32_t player = ctx.r3.u32;
  if (!svr2011::ExhibSceneOn()) {
    s_on = false;
    __imp__sub_82764250(ctx, base);
    return;
  }
  auto rd = [base](uint32_t a) {
    const uint8_t* p = base + a;
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  };
  auto guest = [](uint32_t a) { return a >= 0x40000000u && a < 0xC0000000u; };
  const uint32_t page = rd(player + 36), paused = rd(0x82E3CCFC), presses = svr2011::PadPresses();
  if (!std::exchange(s_on, true)) s_player = 0, s_pressed = false, s_presses = s_seen_presses = presses, s_calls = s_lines = 0, s_box_seen = s_box_steps;
  s_seen_page = page;
  if (player != s_player || page != s_page) s_player = player, s_page = page, s_stood = 0;
  if (presses != s_presses) s_presses = presses, s_pressed = true, s_stood = 0;
  float step = std::bit_cast<float>(rd(0x82EDDC24));
  if (!(step >= 0.25f && step <= 4.0f)) step = 1.0f;
  if (!(paused && s_pressed)) s_stood += step;

  if (s_tell && ++s_calls % 60 == 0 && s_lines < 900) {
    ++s_lines;
    const uint32_t box = rd(player + 92), answers = rd(player + 96), timer = rd(0x82E3CD50);
    const bool b = guest(box), t = guest(timer);
    REXLOG_INFO("[svr2011] exhib scenes: a second: pause word {}, player {:08X}, page {}, caption {} of {}, box +1344 {} +1440 {}, player +32 {} +48 {} +52 {} "
                "+112 {} +116 {}, choice {}, clock {:.1f} (+260 {}, +1140 {}), our count {} (still {}, waiting {}), the net's {:.0f}, pressed {}",
                paused, player, page, b ? rd(box + 1352) + 1 : 0, b ? rd(box + 1348) : 0, b ? rd(box + 1344) : 0, b ? rd(box + 1440) : 0, rd(player + 32),
                rd(player + 48), rd(player + 52), rd(player + 112), rd(player + 116), guest(answers) ? rd(answers + 44) : 0,
                t ? std::bit_cast<float>(rd(timer + 272)) : 0.0f, t ? rd(timer + 260) : 0, t ? rd(timer + 1140) : 0, s_box_ticks, s_box_still, s_box_wait, s_stood,
                s_pressed ? "yes" : "no");
    if (s_box_steps == s_box_seen)
      REXLOG_WARN("[svr2011] exhib scenes: the words' box's step (sub_82697C80) not called for a second (box {:08X}, its vtable {:08X})", box, b ? rd(box) : 0);
    s_box_seen = s_box_steps;
  }

  // (a length out of all reason isn't waited for: no page here lasts two minutes)
  const int32_t length = std::clamp(int32_t(rd(player + 48)), 0, 120 * 60);
  if (!rd(player + 32) && s_stood >= float(length + 60 * 60)) {
    REXLOG_WARN("[svr2011] exhib scenes: page {} stood {:.0f} seconds without a press (its length {:.1f} s) - ended by the net (pause word {}, +52 {}, +112 {}, "
                "+116 {})", page, s_stood / 60, float(length) / 60, paused, rd(player + 52), rd(player + 112), rd(player + 116));
    s_stood -= 5 * 60;
    const auto saved = ctx;
    sub_82763DB8(ctx, base);
    std::memset(base + player + 116, 0, 4);  // (sub_82763E00)
    ctx = saved;
  }
  __imp__sub_82764250(ctx, base);
}
