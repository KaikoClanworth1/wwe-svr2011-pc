// Test of src/title_rows_core.h without the game: made-up Saves\titles.txt files and made-up runs (which superstar
// mods are here), each loaded and saved the way title_new.cpp's NewTitlesLoaded / NewTitlesForSave do.
// Also the #card rows against universe_ids (title_rows_core.h CardAway / CardRowApplies) on a made-up save image, in
// both load orders.
//   clang++ -std=c++20 -I src tools/dev/test_title_rows.cpp -o <somewhere>/trows.exe
#include "title_rows_core.h"

#include <cstdio>
#include <map>
#include <set>

using namespace svr2011::title_rows;

namespace {
int bad = 0;
void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what), bad += !ok; }

struct Title {
  std::string folder, first;
  bool tag = false;
  uint32_t id[3] = {kNone, kNone, kNone};
  std::string away[3];
  bool in_file = false;
};

struct Run {
  std::map<std::string, uint32_t> mods;  // superstar mod folder -> its id this run (none: Mods\Superstars empty)
  IdOf id_of() const {
    return [this](const std::string& f) { const auto it = mods.find(f); return it == mods.end() ? 0u : it->second; };
  }
  FolderOf folder_of() const {
    return [this](uint32_t id) { for (const auto& [f, i] : mods) if (i == id) return f; return std::string(); };
  }
};

// NewTitlesLoaded, without the game: rows read, then the first champion for a title with no row.
void Load(const std::string& text, std::vector<Title>& titles, const Run& run) {
  for (Title& t : titles) t.id[0] = t.id[1] = t.id[2] = kNone, t.away[0] = t.away[1] = t.away[2] = "", t.in_file = false;
  size_t at = 0;
  while (at < text.size()) {
    size_t e = text.find('\n', at);
    if (e == std::string::npos) e = text.size();
    const std::string l = text.substr(at, e - at);
    at = e + 1;
    std::string folder, a, b, c;
    if (!SplitRow(l, folder, a, b, c) || folder == "#card") continue;
    for (Title& t : titles)
      if (t.folder == folder) {
        const Held h = ReadRow(a, b, c, t.tag, run.id_of());
        t.in_file = true;
        for (int i = 0; i < 3; ++i) t.id[i] = h.p[i].id, t.away[i] = h.p[i].away;
      }
  }
  for (Title& t : titles) {
    if (t.in_file || t.first.empty()) continue;
    const Held h = Seed(t.first, t.tag, run.id_of());
    t.id[0] = h.p[0].id, t.id[1] = h.p[1].id, t.away[0] = h.p[0].away, t.away[1] = h.p[1].away;
  }
}

// NewTitlesForSave, without the game.
std::string Save(const std::string& old, const std::vector<Title>& titles, const Run& run) {
  std::string out;
  for (const std::string& l : KeptLines(old, [&](const std::string& f) {
         for (const Title& t : titles) if (t.folder == f) return true;
         return false;
       }))
    out += l + "\n";
  for (const Title& t : titles) {
    uint32_t id[3] = {t.id[0], t.tag ? t.id[1] : kNone, t.id[2]};
    std::string away[3] = {t.away[0], t.away[1], t.away[2]};
    if (t.tag && (id[0] != kNone || id[1] != kNone)) away[0].clear(), away[1].clear();
    out += RowLine(t.folder, id, away, run.folder_of()) + "\n";
  }
  return out;
}

// ---- #card rows and universe_ids ----
namespace ids = svr2011::ids;
constexpr uint32_t kCard = ids::kCards + 3 * 88;  // (card 3)
constexpr uint8_t kTitle = 32;

struct IdsRun {
  std::map<uint32_t, std::string> slots;  // id -> mod folder this run
  std::set<uint32_t> pool;
  bool there = true;
  ids::World world() const {
    ids::World w;
    w.folder_at = [this](uint32_t id) { const auto it = slots.find(id); return it == slots.end() ? std::string() : it->second; };
    w.id_of = [this](const std::string& f) { for (const auto& [id, g] : slots) if (g == f) return id; return 0u; };
    w.empty_pool = [this] { std::set<uint32_t> e; for (uint32_t id : pool) if (!slots.count(id)) e.insert(id); return e; };
    w.stand_in = [](const std::string&, uint32_t) { return 115u; };
    w.base_at = [](uint32_t) { return 115u; };
    w.mods_there = there, w.why = there ? "" : "Mods\\Superstars is not there";
    return w;
  }
};

// A save with card 3 a plain one on one, 300 (mod carlito when the line says so) against 145, its title cleared.
std::vector<uint8_t> CardSave(uint32_t a = 300, uint32_t b = 145) {
  std::vector<uint8_t> s(ids::kImageSize + 16, 0);
  for (uint32_t c = ids::kCards; c + 88 <= ids::kList; c += 88)
    for (uint32_t k = 0; k < 6; ++k) ids::Wr16(s.data() + c + 16 + k * 12, ids::kNobody);
  for (uint32_t k = 0; k < ids::kTitles * 2; ++k) ids::Wr16(s.data() + ids::kHolders + k * 2, ids::kNobody);
  s[kCard + 1] = 255, s[kCard + 2] = 2;
  ids::Wr16(s.data() + kCard + 16, a), ids::Wr16(s.data() + kCard + 28, b);
  return s;
}

// One load in a given order: universe_ids' pass (MakePlan + PutUnits) and the #card row (CardAway + CardRowApplies,
// then CardTitle as title_new.cpp does). Returns the card as the running game has it, and whether the row went on.
std::pair<std::vector<uint8_t>, bool> LoadCard(std::vector<uint8_t> save, const ids::IdLines& lines, const IdsRun& run,
                                               bool ids_first, bool holder_away = false) {
  std::vector<ids::Unit> units;
  const auto ids_pass = [&] {
    ids::Plan p = ids::MakePlan(save.data(), lines, run.world());
    if (!p.blocked) ids::PutUnits(save.data(), p.units), units = p.units;
  };
  bool on = false;
  const auto title_pass = [&] {
    const ids::World w = run.world();
    const bool someone = CardAway(save.data(), kCard, units, lines, w, w.empty_pool());
    on = CardRowApplies(holder_away, someone);
    if (on && save[kCard + 1] == 255 && !(save[kCard + 4] & 1)) save[kCard + 1] = kTitle, save[kCard + 4] |= 1;
  };
  if (ids_first) ids_pass(), title_pass();
  else title_pass(), ids_pass();
  return {std::vector<uint8_t>(save.begin() + kCard, save.begin() + kCard + 88), on};
}

// The game's champion change (sub_828BD5B8): the kept name is replaced.
void Win(Title& t, uint32_t a, uint32_t b = kNone) {
  t.id[0] = a, t.id[1] = t.tag ? b : kNone, t.away[0].clear(), t.away[1].clear();
}
}  // namespace

int main() {
  const Run all{{{"carlito", 300}, {"sabu", 301}}};
  const Run no_carlito{{{"sabu", 301}}};
  const Run carlito_moved{{{"carlito", 305}, {"sabu", 301}}};
  const Run empty{};  // (Mods\Superstars missing or empty)

  // 1. A holder whose mod is off: the row comes through unchanged, and the title stays vacant here.
  {
    std::vector<Title> t = {{"classic", "139"}};
    const std::string file = "classic\tm:carlito\t-\tm:sabu\n";
    Load(file, t, no_carlito);
    check(t[0].id[0] == kNone && t[0].away[0] == "m:carlito", "1 holder's mod off: vacant here, the name kept");
    check(t[0].id[2] == 301, "1 the contender (a mod that is here) read as its id");
    const std::string saved = Save(file, t, no_carlito);
    check(saved == file, "1 saved: the row unchanged (m:carlito kept, not \"-\")");
    Load(saved, t, no_carlito);
    check(t[0].id[0] == kNone && t[0].away[0] == "m:carlito", "1 next load: not re-crowned with champion_id 139");
    Load(saved, t, carlito_moved);
    check(t[0].id[0] == 305, "1 the mod back (another id): Carlito holds it again");
  }
  // 2. A new champion while the holder's mod is off: the kept name is replaced.
  {
    std::vector<Title> t = {{"classic", "139"}};
    Load("classic\tm:carlito\t-\t-\n", t, no_carlito);
    Win(t[0], 145);
    const std::string saved = Save("classic\tm:carlito\t-\t-\n", t, no_carlito);
    check(saved == "classic\t145\t-\t-\n", "2 a new champion meanwhile replaces m:carlito");
  }
  // 3. The contender's mod off: kept; a new contender (a mod here) replaces it.
  {
    std::vector<Title> t = {{"classic", ""}};
    const std::string file = "classic\t145\t-\tm:carlito\n";
    Load(file, t, no_carlito);
    check(t[0].id[2] == kNone && t[0].away[2] == "m:carlito", "3 contender's mod off: none here, kept");
    check(Save(file, t, no_carlito) == file, "3 saved unchanged");
    t[0].id[2] = 301;
    check(Save(file, t, no_carlito) == "classic\t145\t-\tm:sabu\n", "3 a new contender replaces it");
  }
  // 4. First champion: only for a title with no row.
  {
    std::vector<Title> t = {{"classic", "139"}};
    Load("", t, all);
    check(t[0].id[0] == 139, "4 no row: the maker's first champion 139");
    Load("classic\t-\t-\t-\n", t, all);
    check(t[0].id[0] == kNone, "4 a row that says vacant: not seeded again");
    std::vector<Title> m = {{"classic", "m:carlito"}};
    Load("", m, no_carlito);
    check(m[0].id[0] == kNone && m[0].away[0] == "m:carlito", "4 first champion a mod not here: vacant, kept");
    const std::string saved = Save("", m, no_carlito);
    check(saved == "classic\tm:carlito\t-\t-\n", "4 saved with the first champion's name");
    Load(saved, m, all);
    check(m[0].id[0] == 300, "4 that mod installed later: it holds the title");
  }
  // 5. A title whose own mod is away: its row stays as it is (and #card rows go).
  {
    std::vector<Title> t = {{"classic", ""}};
    const std::string file = "other\tm:carlito\t-\t145\n#card\t3\tother\nclassic\t145\t-\t-\n";
    Load(file, t, all);
    check(Save(file, t, all) == "other\tm:carlito\t-\t145\nclassic\t145\t-\t-\n",
          "5 a title not installed: its row kept word for word; #card rows dropped");
  }
  // 6. A tag title with one holder away: both kept as read, vacant here; a new team replaces both.
  {
    std::vector<Title> t = {{"tagbelt", "", true}};
    const std::string file = "tagbelt\tm:carlito\t145\t-\n";
    Load(file, t, no_carlito);
    check(t[0].id[0] == kNone && t[0].id[1] == kNone, "6 tag, one holder away: vacant here (no team of one)");
    check(Save(file, t, no_carlito) == file, "6 saved unchanged (145 kept beside m:carlito)");
    Load(file, t, all);
    check(t[0].id[0] == 300 && t[0].id[1] == 145, "6 the mod back: both hold it");
    Load(file, t, no_carlito);
    Win(t[0], 110, 111);
    check(Save(file, t, no_carlito) == "tagbelt\t110\t111\t-\n", "6 a new team replaces both");
    std::vector<Title> s = {{"tagbelt", "m:carlito,145", true}};
    Load("", s, no_carlito);
    check(Save("", s, no_carlito) == "tagbelt\tm:carlito\t145\t-\n", "6 a tag first champion with one away: kept whole");
  }
  // 7. Mods\Superstars missing or empty: every row comes through unchanged.
  {
    std::vector<Title> t = {{"classic", "139"}, {"tagbelt", "", true}};
    const std::string file = "classic\tm:carlito\t-\tm:sabu\ntagbelt\tm:sabu\tm:carlito\t-\ngone\tm:x\t-\t-\n";
    Load(file, t, empty);
    const std::string saved = Save(file, t, empty);
    check(saved == "gone\tm:x\t-\t-\nclassic\tm:carlito\t-\tm:sabu\ntagbelt\tm:sabu\tm:carlito\t-\n",
          "7 no superstar mods: all rows kept (only order: titles not installed first, as before)");
    Load(saved, t, all);
    check(t[0].id[0] == 300 && t[0].id[2] == 301 && t[1].id[0] == 301 && t[1].id[1] == 300,
          "7 the mods back: every holder and contender as before");
  }
  // 8. Game ids and junk.
  {
    check(ReadPlace("139", all.id_of()).id == 139 && ReadPlace("-", all.id_of()).id == kNone, "8 an id, a dash");
    check(ReadPlace("600", all.id_of()).id == kNone && ReadPlace("x", all.id_of()).id == kNone, "8 out of range / junk: none");
    std::string f, a, b, c;
    check(SplitRow("classic\t1\t2\r", f, a, b, c) && c.empty() && b == "2", "8 a 3-field row with CR (older files)");
    check(!SplitRow("", f, a, b, c) && !SplitRow("classic\t1", f, a, b, c), "8 short lines skipped");
  }
  // 9. #card rows against universe_ids, both load orders.
  {
    ids::IdLines carlito;
    carlito[kCard + 16] = ids::IdLine{300, "carlito", 115};
    const IdsRun here{{{300, "carlito"}}}, gone{{}}, moved{{{305, "carlito"}}}, blocked{{}, {}, false};
    for (const bool first : {false, true}) {
      const char* o = first ? " (universe_ids first)" : " (new titles first)";
      char m[160];
      auto [c1, on1] = LoadCard(CardSave(), carlito, here, first);
      std::snprintf(m, sizeof m, "9 everyone here: the row goes on, a title match%s", o);
      check(on1 && c1[1] == kTitle && (c1[4] & 1) && ids::Rd16(c1.data() + 16) == 300, m);
      auto [c2, on2] = LoadCard(CardSave(), carlito, gone, first);
      std::snprintf(m, sizeof m, "9 challenger's mod away: the row stays off, the stand-in on a plain card%s", o);
      check(!on2 && c2[1] == 255 && !(c2[4] & 1) && ids::Rd16(c2.data() + 16) == 115, m);
      auto [c3, on3] = LoadCard(CardSave(), carlito, moved, first);
      std::snprintf(m, sizeof m, "9 the mod moved to another id: here - the row goes on, the card follows it (305)%s", o);
      check(on3 && c3[1] == kTitle && ids::Rd16(c3.data() + 16) == 305, m);
      auto [c4, on4] = LoadCard(CardSave(), carlito, here, first, true);
      std::snprintf(m, sizeof m, "9 the title's holder kept for a mod away: the row stays off%s", o);
      check(!on4 && c4[1] == 255 && !(c4[4] & 1), m);
      auto [c5, on5] = LoadCard(CardSave(), carlito, blocked, first);
      std::snprintf(m, sizeof m, "9 Mods\\Superstars missing: the lined mod counts as away - the row stays off%s", o);
      check(!on5 && c5[1] == 255, m);
      IdsRun pool{{}, {300}};
      auto [c6, on6] = LoadCard(CardSave(), {}, pool, first);
      std::snprintf(m, sizeof m, "9 no line, an empty mod slot on the card: away - the row stays off%s", o);
      check(!on6 && c6[1] == 255, m);
    }
    const auto a = LoadCard(CardSave(), carlito, gone, false), b = LoadCard(CardSave(), carlito, gone, true);
    const auto c = LoadCard(CardSave(), carlito, here, false), d = LoadCard(CardSave(), carlito, here, true);
    const auto e = LoadCard(CardSave(), carlito, moved, false), f = LoadCard(CardSave(), carlito, moved, true);
    check(a == b && c == d && e == f, "9 the same card in memory whichever load came first (away, here, moved)");
    auto [c7, on7] = LoadCard(CardSave(160, 145), {}, here, false);
    check(on7 && c7[1] == kTitle, "9 game superstars only: the row goes on");
  }
  // 10. A row counts only for the card it was saved for (CardSig).
  {
    ids::IdLines carlito;
    carlito[kCard + 16] = ids::IdLine{300, "carlito", 115};
    const IdsRun gone{{}}, moved{{{305, "carlito"}}};
    std::vector<uint8_t> save = CardSave();
    const auto then = CardSig(save.data(), kCard, {});
    save[kCard + 1] = kTitle, save[kCard + 4] |= 1;
    check(CardSig(save.data(), kCard, {}) == then, "10 the title the row puts on doesn't change the card's signature");
    for (const IdsRun* run : {&gone, &moved}) {
      std::vector<uint8_t> s2 = CardSave();
      ids::Plan p = ids::MakePlan(s2.data(), carlito, run->world());
      ids::PutUnits(s2.data(), p.units);
      check(ids::Rd16(s2.data() + kCard + 16) != 300 && CardSig(s2.data(), kCard, p.units) == then,
            run == &gone ? "10 a stand-in put on by universe_ids: the same card" : "10 a mod moved to another id: the same card");
    }
    std::vector<uint8_t> played = CardSave();
    played[kCard + 3] = 2;
    check(CardSig(played.data(), kCard, {}) != then, "10 its night played (the card's state changed): not that card");
    const auto rebooked = CardSave(160, 145);
    check(CardSig(rebooked.data(), kCard, {}) != then, "10 a new card booked at that index (other people): not that card");
    std::vector<uint8_t> rule = CardSave();
    rule[kCard] = 3;
    check(CardSig(rule.data(), kCard, {}) != then, "10 the same people under another rule: not that card");
  }
  // 11. The hash kept in titles.txt: a row goes on only when its card is in memory, whenever it is asked.
  {
    ids::IdLines carlito;
    carlito[kCard + 16] = ids::IdLine{300, "carlito", 115};
    const IdsRun here{{{300, "carlito"}}}, gone{{}}, moved{{{305, "carlito"}}};
    // the save: card 3 a title match on the new title, written with the title cleared (as NewTitlesBeforeSave does)
    std::vector<uint8_t> at_save = CardSave();
    const std::string saved = CardHash(CardSig(at_save.data(), kCard, {}));
    // one ask, as FileCardOn: the step, and what ok becomes
    const auto ask = [&](int& ok, std::string& hash, const std::vector<uint8_t>& mem, const std::vector<ids::Unit>& units,
                         bool cards_in) {
      const std::string now = CardHash(CardSig(mem.data(), kCard, units));
      const RowStep st = CardRowStep(ok, !hash.empty(), now == hash, cards_in);
      if (st == RowStep::kDrop) ok = 0;
      if (st == RowStep::kJudge) {
        if (hash.empty()) hash = now;
        ok = 1;
      }
      return st;
    };
    {
      int ok = -1;
      std::string h = saved;
      std::vector<uint8_t> empty(at_save.size(), 0);  // (the start: the save pointer set, the card not read in)
      check(ask(ok, h, empty, {}, false) == RowStep::kWait && ok == -1, "11 an empty card first (catch-up): the row waits");
      check(ask(ok, h, CardSave(), {}, false) == RowStep::kJudge && ok == 1, "11 the real card later: judged, put on");
      check(ask(ok, h, CardSave(), {}, true) == RowStep::kKeep, "11 asked again, the same card: kept");
      std::vector<uint8_t> played = CardSave();
      played[kCard + 3] = 2;
      check(ask(ok, h, played, {}, true) == RowStep::kDrop && ok == 0, "11 its night played: dropped for good");
      check(ask(ok, h, CardSave(), {}, true) == RowStep::kDrop, "11 dropped stays dropped (the same bytes again)");
    }
    {
      int ok = -1;
      std::string h = saved;
      const auto other = CardSave(160, 145);  // (another save, or an older backup beside this titles.txt)
      check(ask(ok, h, other, {}, false) == RowStep::kWait, "11 another save's card at that index, cards not in: waits");
      check(ask(ok, h, other, {}, true) == RowStep::kDrop && ok == 0, "11 ... and once the save's cards are in: dropped");
    }
    for (const IdsRun* run : {&gone, &moved, &here}) {
      int ok = -1;
      std::string h = saved;
      std::vector<uint8_t> mem = CardSave();
      ids::Plan p = ids::MakePlan(mem.data(), carlito, run->world());
      ids::PutUnits(mem.data(), p.units);
      check(ask(ok, h, mem, p.units, true) == RowStep::kJudge,
            run == &gone ? "11 a stand-in put on by universe_ids: the card's hash still matches"
            : run == &moved ? "11 a mod moved to another id: the hash still matches" : "11 everyone here: matches");
    }
    {
      // the hash as the save gets it, whichever runs first: universe_ids' originals put back for the writer, or not yet
      std::vector<uint8_t> mem = CardSave();
      ids::Plan p = ids::MakePlan(mem.data(), carlito, gone.world());
      ids::PutUnits(mem.data(), p.units);
      const std::string before = CardHash(CardSig(mem.data(), kCard, p.units));
      std::vector<std::string> log;
      std::vector<ids::Unit> units = p.units;
      ids::BeforeSave(mem.data(), units, log);
      check(CardHash(CardSig(mem.data(), kCard, units)) == before && before == saved,
            "11 the hash at save: the same before and after universe_ids puts the originals back");
      ids::Wr16(mem.data() + kCard + 16, 145);  // (the player put someone else in while playing: that is saved)
      std::vector<ids::Unit> units2 = p.units;
      check(CardHash(CardSig(mem.data(), kCard, units2)) != saved, "11 a person changed while playing: the new card's hash");
    }
    {
      int ok = -1;
      std::string h;  // (a row from before hashes)
      check(ask(ok, h, CardSave(), {}, false) == RowStep::kJudge && !h.empty(), "11 a row without a hash: judged as now, its card's hash taken");
    }
  }
  std::printf("%s\n", bad ? "FAILED" : "all passed");
  return bad ? 1 : 0;
}
