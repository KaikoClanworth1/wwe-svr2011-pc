// Test of src/universe_ids_core.h without the game: a made-up save image and a made-up run (which mods are where).
//   clang++ -std=c++20 -I src tools/dev/test_universe_ids.cpp -o <somewhere>/uids.exe
#include "universe_ids_core.h"

#include <cstdio>

using namespace svr2011::ids;

namespace {
int bad = 0;
void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what), bad += !ok; }

struct Run {
  std::map<uint32_t, std::string> slots;  // id -> mod folder this run
  std::set<uint32_t> pool;                // the mod pool's ids (those with no mod are empty slots)
  bool there = true;
  std::map<std::string, uint32_t> bases = {{"a", 115}, {"b", 115}};  // (a card's stand-in: the mod's base)
  bool folders_there = true;  // (false: deleted mods - only the line's base is left)
  World world() const {
    World w;
    w.folder_at = [this](uint32_t id) { const auto it = slots.find(id); return it == slots.end() ? std::string() : it->second; };
    w.id_of = [this](const std::string& f) { for (const auto& [id, g] : slots) if (g == f) return id; return 0u; };
    w.empty_pool = [this] { std::set<uint32_t> e; for (uint32_t id : pool) if (!slots.count(id)) e.insert(id); return e; };
    w.stand_in = [this](const std::string& f, uint32_t line_base) {
      const auto it = bases.find(f);
      return folders_there && it != bases.end() ? it->second : line_base;
    };
    w.base_at = [this](uint32_t id) { const auto s = slots.find(id); if (s == slots.end()) return 0u; const auto b = bases.find(s->second); return b == bases.end() ? 0u : b->second; };
    w.mods_there = there, w.why = there ? "" : "Mods\\Superstars is not there";  // (the core's block - the game never asks now)
    return w;
  }
};

constexpr uint32_t kTeam3 = kTeams + 3 * kTeamSize, kTitle4 = kHolders + 4 * 4, kTitle12 = kHolders + 12 * 4;
constexpr uint32_t kCard0 = kCards + 16, kList0 = kList;

// A save: team 3 = 102, 300 (mod a), 104 (3 members); title 4 held by 300; tag title 12 = 300 & 145; card 0's first
// person 300; list row 0 = 300; team 5 = 310 (mod b), 111.
std::vector<uint8_t> MakeSave() {
  std::vector<uint8_t> s(kImageSize + 16, 0);
  for (const uint32_t off : Fields()) Wr16(s.data() + off, kNobody);
  for (uint32_t t = 0; t < kTeamCount; ++t) Wr16(s.data() + kTeams + t * kTeamSize, 0);
  Wr16(s.data() + kTeam3, 3), Wr16(s.data() + kTeam3 + 2, 102), Wr16(s.data() + kTeam3 + 4, 300), Wr16(s.data() + kTeam3 + 6, 104);
  Wr16(s.data() + kTitle4, 300);
  Wr16(s.data() + kTitle12, 300), Wr16(s.data() + kTitle12 + 2, 145);
  Wr16(s.data() + kCard0, 300);
  Wr16(s.data() + kList0, 300);
  const uint32_t t5 = kTeams + 5 * kTeamSize;
  Wr16(s.data() + t5, 2), Wr16(s.data() + t5 + 2, 310), Wr16(s.data() + t5 + 4, 111);
  return s;
}

// The run with every mod in place, a save written: its mod_ids.txt.
IdLines FirstSave(const std::vector<uint8_t>& s, const Run& r) {
  std::vector<Unit> none;
  return ParseIds(IdsText(s.data(), none, r.world()));
}

// One session as the game has it: the load's plan, play (`play` may change memory), one save - the file written
// (`s` becomes it) and its mod_ids.txt (returned).
IdLines Session(std::vector<uint8_t>& s, const IdLines& lines, const Run& r, const std::function<void(uint8_t*)>& play = {}) {
  Plan p = MakePlan(s.data(), lines, r.world());
  PutUnits(s.data(), p.units);
  if (play) play(s.data());
  std::vector<std::string> log;
  BeforeSave(s.data(), p.units, log);
  const IdLines out = ParseIds(IdsText(s.data(), p.units, r.world(), nullptr, &p.kept));
  AfterSave(s.data(), p.units);
  BeforeSave(s.data(), p.units, log);  // (the image as written: originals in)
  return out;
}
}  // namespace

int main() {
  Run all;
  all.slots = {{300, "a"}, {310, "b"}}, all.pool = {300, 310, 320};
  const std::vector<uint8_t> file = MakeSave();
  const IdLines lines = FirstSave(file, all);
  check(lines.size() == 6 && lines.at(kTitle4).second == "a" && lines.at(kTeam3 + 4).second == "a" && lines.at(kTeams + 5 * kTeamSize + 2).second == "b",
        "mod_ids.txt names each field's mod (6 fields)");

  {  // every mod here: nothing changes, and the save written is the file byte for byte
    auto s = file;
    Plan p = MakePlan(s.data(), lines, all.world());
    PutUnits(s.data(), p.units);
    std::vector<std::string> log;
    BeforeSave(s.data(), p.units, log);
    check(p.units.empty() && s == file, "all mods installed: no part changed, the save as it was");
  }
  {  // mod a off (or Start Without Mods): nobody while playing, the file unchanged at every save
    Run off = all;
    off.slots.erase(300);
    auto s = file;
    Plan p = MakePlan(s.data(), lines, off.world());
    PutUnits(s.data(), p.units);
    check(p.away == 5 && p.units.size() == 5, "a off: 5 fields of a nobody (team, title, tag title, card, list)");
    check(Rd16(s.data() + kTeam3) == 2 && Rd16(s.data() + kTeam3 + 2) == 102 && Rd16(s.data() + kTeam3 + 4) == 104 &&
              Rd16(s.data() + kTeam3 + 6) == kNobody,
          "team 3 plays as 102, 104 (count 2, 104 moved up)");
    check(Rd16(s.data() + kTitle4) == kNobody, "title 4 vacant while playing");
    check(Rd16(s.data() + kTitle12) == kNobody && Rd16(s.data() + kTitle12 + 2) == kNobody, "tag title 12: both holders out (not one)");
    check(Rd16(s.data() + kCard0) == 115 && Rd16(s.data() + kList0) == kNobody, "card person: a's stand-in 115 (never nobody); list entry nobody");
    std::vector<std::string> log;
    const int put = BeforeSave(s.data(), p.units, log);
    check(put == 5 && s == file, "the save written: the original file, byte for byte");
    const std::string text = IdsText(s.data(), p.units, off.world());
    check(ParseIds(text) == lines, "mod_ids.txt written as before (a's fields still named a)");
    check(AfterSave(s.data(), p.units) == 0 && Rd16(s.data() + kTitle4) == kNobody, "after the save: nobody again");
    // ... a second save, still away
    BeforeSave(s.data(), p.units, log);
    check(s == file, "a second save while away: still the original file");
    AfterSave(s.data(), p.units);
  }
  {  // removed and back: the file had the originals all along
    auto s = file;
    Plan p = MakePlan(s.data(), lines, all.world());
    check(p.units.empty() && s == file, "a back: its teams, titles, card and list as they were");
  }
  {  // a place filled while away: the player's choice stays
    Run off = all;
    off.slots.erase(300);
    auto s = file;
    Plan p = MakePlan(s.data(), lines, off.world());
    PutUnits(s.data(), p.units);
    Wr16(s.data() + kTitle4, 161);                // (title 4 won by 161 while a was away)
    Wr16(s.data() + kTeam3 + 6, 150), Wr16(s.data() + kTeam3, 3);  // (150 joins team 3)
    std::vector<std::string> log;
    BeforeSave(s.data(), p.units, log);
    check(Rd16(s.data() + kTitle4) == 161, "title 4 saved with its new champion (161), not a");
    check(Rd16(s.data() + kTeam3 + 4) == 104 && Rd16(s.data() + kTeam3 + 6) == 150, "team 3 saved as the player made it");
    check(Rd16(s.data() + kTitle12) == 300 && Rd16(s.data() + kCard0) == 300, "the parts not changed: originals saved");
    check(log.size() == 2, "two lines: what was changed while playing");
    const auto saved = s;  // (the file as written, and mod_ids.txt written with it - the originals in)
    const IdLines saved_lines = ParseIds(IdsText(saved.data(), p.units, off.world()));
    AfterSave(s.data(), p.units);
    // a back next time: the title stays 161's (the file has 161), the team the player's
    auto next = saved;
    Plan back = MakePlan(next.data(), saved_lines, all.world());
    check(back.units.empty(), "a back after that: nothing to change (the player's version stands)");
  }
  {  // the folder missing (a drive not there): nothing changes at all
    Run gone = all;
    gone.slots.clear(), gone.there = false;
    auto s = file;
    Plan p = MakePlan(s.data(), lines, gone.world());
    check(p.blocked && p.units.empty() && s == file, "Mods\\Superstars not there: nothing changed, one line");
  }
  {  // a moved to another slot (its id given away while it was out): it follows; b in its old slot isn't made a's
    Run moved;
    moved.slots = {{300, "c"}, {310, "b"}, {320, "a"}}, moved.pool = all.pool;
    auto s = file;
    Plan p = MakePlan(s.data(), lines, moved.world());
    PutUnits(s.data(), p.units);
    check(p.moved == 5 && Rd16(s.data() + kTitle4) == 320 && Rd16(s.data() + kTeam3 + 4) == 320, "a at 320 now: its places follow it (c at 300 gets none)");
    std::vector<std::string> log;
    BeforeSave(s.data(), p.units, log);
    check(s == file, "the save written: the file as it was (the next load follows again)");
  }
  {  // another mod in a's slot and a not installed: nobody, not the other mod
    Run other;
    other.slots = {{300, "c"}, {310, "b"}}, other.pool = all.pool;
    auto s = file;
    Plan p = MakePlan(s.data(), lines, other.world());
    PutUnits(s.data(), p.units);
    check(p.away == 5 && Rd16(s.data() + kTitle4) == kNobody, "slot 300 holds c now: a's title vacant, c isn't champion");
  }
  {  // no mod_ids.txt yet (the first load after the update): an empty slot is nobody, another mod left alone
    Run r;
    r.slots = {{310, "b"}}, r.pool = all.pool;
    auto s = file;
    Plan p = MakePlan(s.data(), IdLines(), r.world());
    PutUnits(s.data(), p.units);
    check(p.emptied == 5 && Rd16(s.data() + kTitle4) == kNobody && Rd16(s.data() + kCard0) == 300 && p.cards_left == 1,
          "no lines, 300 an empty slot: nobody while playing - the card left as it is (no folder, no stand-in)");
    Run r2;
    r2.slots = {{300, "c"}, {310, "b"}}, r2.pool = all.pool;
    auto s2 = file;
    Plan p2 = MakePlan(s2.data(), IdLines(), r2.world());
    check(p2.units.empty(), "no lines, 300 holds c: left alone (who it was can't be known)");
    std::vector<std::string> log;
    BeforeSave(s.data(), p.units, log);
    check(s == file, "the empty slot's fields: originals in the save");
  }
  {  // a line that doesn't match the save (a restored backup): ignored
    IdLines drifted = lines;
    drifted[kTitle4].first = 301;
    Run off = all;
    off.slots.erase(300);
    auto s = file;
    Plan p = MakePlan(s.data(), drifted, off.world());
    check(p.drift == 1, "a line whose id the save doesn't hold: counted as drift");
    PutUnits(s.data(), p.units);
    check(Rd16(s.data() + kTitle4) == kNobody && p.emptied == 1, "... that field goes by the no-line rule: 300 is an empty slot now, so nobody");
  }
  {  // cards: a title card, a stand-in already on the card, two away mods with one base on one card
    Run off = all;
    off.slots.erase(300), off.slots.erase(310);
    auto t = file;
    t[kCards + 4] |= 1;  // (card 0 a title match)
    Plan p = MakePlan(t.data(), lines, off.world());
    PutUnits(t.data(), p.units);
    check(Rd16(t.data() + kCard0) == 300 && p.cards_left == 1, "a title card: left as it is (a stand-in's win must not make it champion)");
    auto u = file;
    Wr16(u.data() + kCard0 + 12, 115);  // (115 is card 0's other person)
    IdLines l2 = lines;
    Plan q = MakePlan(u.data(), ParseIds(IdsText(u.data(), {}, all.world())), off.world());
    PutUnits(u.data(), q.units);
    check(Rd16(u.data() + kCard0) == 300 && q.cards_left == 1, "the stand-in already on the card: left as it is");
    auto v = file;
    Wr16(v.data() + kCard0 + 12, 310);  // (card 0: a vs b, both away, both on base 115)
    Plan r2 = MakePlan(v.data(), ParseIds(IdsText(v.data(), {}, all.world())), off.world());
    PutUnits(v.data(), r2.units);
    const uint32_t x = Rd16(v.data() + kCard0), y = Rd16(v.data() + kCard0 + 12);
    check(x != y && ((x == 115) != (y == 115)), "two away mods on one card with one base: one stand-in, the other card place left");
    std::vector<std::string> log;
    BeforeSave(v.data(), r2.units, log);
    check(Rd16(v.data() + kCard0) == 300 && Rd16(v.data() + kCard0 + 12) == 310, "the save: the card's own ids back");
  }
  {  // the base column: written while installed; a deleted mod's card gets it; an old line without one: (a)
    check(lines.at(kCard0).base == 115, "mod_ids.txt keeps a's base (115) beside its card line");
    Run gone = all;
    gone.slots.erase(300), gone.folders_there = false;
    auto s = file;
    Plan p = MakePlan(s.data(), lines, gone.world());
    PutUnits(s.data(), p.units);
    check(Rd16(s.data() + kCard0) == 115, "a deleted (folder gone): its card gets the line's base, not the empty slot's placeholder");
    IdLines old = lines;
    for (auto& [off, l] : old) l.base = 0;
    auto t = file;
    Plan q = MakePlan(t.data(), old, gone.world());
    PutUnits(t.data(), q.units);
    check(Rd16(t.data() + kCard0) == 300 && q.cards_left == 1, "an older line without a base: the card stays as it is");
    const IdLines read = ParseIds("0F5CE\t121\tcarlito\n3A4A2\t121\tcarlito\t276\n");
    check(read.at(0x0F5CE).base == 0 && read.at(0x3A4A2).base == 276 && read.at(0x0F5CE).second == "carlito",
          "lines with and without the base column both read");
    std::vector<std::string> log;
    BeforeSave(s.data(), p.units, log);
    check(ParseIds(IdsText(s.data(), p.units, gone.world())).at(kCard0).base == 115, "a save while it's gone keeps the base on the line");
  }
  {  // Main: lines not acted on are kept - a title card with a's folder deleted, through two saves
    Run gone = all;
    gone.slots.erase(300), gone.folders_there = false;
    auto s = file;
    s[kCards + 4] |= 1;  // (card 0 a title match: left as it is, no unit)
    const auto start = s;
    const IdLines l1 = Session(s, lines, gone);
    check(l1.count(kCard0) && l1.at(kCard0).first == 300 && l1.at(kCard0).second == "a" && l1.at(kCard0).base == 115,
          "title card, a deleted: the first save keeps the card's line (a, base 115)");
    const IdLines l2 = Session(s, l1, gone);
    check(l2 == lines && s == start, "... and the second save too: every line as before, the file unchanged");
    // the same with another mod (c) in a's slot now
    Run other = all;
    other.slots = {{300, "c"}, {310, "b"}}, other.folders_there = false;
    auto t = start;
    const IdLines m1 = Session(t, lines, other);
    const IdLines m2 = Session(t, m1, other);
    check(m1 == lines && m2 == lines, "title card, c in a's slot: both saves name a on the card (not c)");
    // the game writes another id into the kept field: the line follows the new value
    auto u = start;
    const IdLines g1 = Session(u, lines, gone, [](uint8_t* m) { Wr16(m + kCard0, 310); });
    check(g1.count(kCard0) && g1.at(kCard0).first == 310 && g1.at(kCard0).second == "b",
          "a kept card field the game changed (310): its line is the new mod's (b)");
  }
  {  // Main: a blocked session that saves keeps every line; then a back at another id, or a deleted
    Run blocked = all;
    blocked.slots.clear(), blocked.there = false;
    auto s = file;
    Plan p = MakePlan(s.data(), lines, blocked.world());
    check(p.blocked && p.kept == lines, "blocked: every line kept by the plan");
    const IdLines b1 = Session(s, lines, blocked);
    check(b1 == lines && s == file, "blocked session saves: mod_ids.txt as before (bases too), the file unchanged");
    Run moved;
    moved.slots = {{320, "a"}, {310, "b"}}, moved.pool = all.pool;
    auto m = s;
    Plan q = MakePlan(m.data(), b1, moved.world());
    PutUnits(m.data(), q.units);
    check(q.moved == 5 && Rd16(m.data() + kTitle4) == 320 && Rd16(m.data() + kCard0) == 320,
          "next session, a back at 320: its places follow it");
    Run gone = all;
    gone.slots.erase(300), gone.folders_there = false;
    auto d = s;
    Plan r = MakePlan(d.data(), b1, gone.world());
    PutUnits(d.data(), r.units);
    check(Rd16(d.data() + kCard0) == 115 && Rd16(d.data() + kTitle4) == kNobody,
          "next session, a deleted: its card's stand-in from the line's base (115), title vacant");
  }
  {  // Main (2.3.0): the player deletes mods - one left, then none left: the same stand-in either way, not blocked
    for (const bool last : {false, true}) {
      Run left = all;
      if (last) left.slots.clear();
      else left.slots.erase(300);
      left.folders_there = false;  // (a's folder deleted: only its line's base is left)
      const char* tag = last ? "none left" : "one left (b)";
      auto s = file;
      Plan p = MakePlan(s.data(), lines, left.world());
      PutUnits(s.data(), p.units);
      std::printf("      (%s: %d away, %d stand-in(s), blocked %d)\n", tag, p.away, p.stood_in, int(p.blocked));
      check(!p.blocked && p.stood_in == 1 && Rd16(s.data() + kCard0) == 115, last ? "none left: not blocked, card 0 gets a's base 115"
                                                                                     : "one left (b): not blocked, card 0 gets a's base 115");
      const uint32_t t5 = kTeams + 5 * kTeamSize;
      check(Rd16(s.data() + kTitle4) == kNobody && Rd16(s.data() + kTeam3) == 2 && Rd16(s.data() + kTeam3 + 4) == 104 &&
                (last ? Rd16(s.data() + t5) == 1 && Rd16(s.data() + t5 + 2) == 111 : Rd16(s.data() + t5) == 2 && Rd16(s.data() + t5 + 2) == 310),
            last ? "none left: a's title vacant, a out of team 3, b out of team 5 (in memory)"
                 : "one left (b): a's title vacant, a out of team 3, b keeps its team 5 place");
      auto t = file;
      const IdLines saved = Session(t, lines, left);
      check(t == file && saved == lines, last ? "none left, a save: the file byte for byte as it was, mod_ids.txt as before"
                                               : "one left (b), a save: the file byte for byte as it was, mod_ids.txt as before");
      Plan back = MakePlan(t.data(), saved, all.world());
      check(back.units.empty(), last ? "none left, then both back: every place theirs again (nothing to change)"
                                     : "one left (b), then a back: every place its own again (nothing to change)");
    }
  }
  {  // Main (2.3.0): Mods\Superstars missing or unreadable - the game loaded no mod: an ordinary run with none, never
     // the block. The block's harm: the save's 300 stays on a placeholder, the game's night drops it from team 3, saved.
    auto drop = [](uint8_t* m) {  // (the game's night: a team member it has no superstar for leaves the team)
      if (Rd16(m + kTeam3 + 4) == 300) Wr16(m + kTeam3, 2), Wr16(m + kTeam3 + 4, 104), Wr16(m + kTeam3 + 6, kNobody);
    };
    Run blocked = all;
    blocked.slots.clear(), blocked.there = false;
    auto b = file;
    Session(b, lines, blocked, drop);
    check(Rd16(b.data() + kTeam3) == 2 && Rd16(b.data() + kTeam3 + 4) == 104,
          "(the old block, folder missing: a's team 3 place lost in the file for good - the harm Main saw)");
    Run none = all;  // (what the game runs now with the folder missing or unreadable: no mod loaded, folders gone)
    none.slots.clear(), none.folders_there = false;
    auto s = file;
    Plan p = MakePlan(s.data(), lines, none.world());
    check(!p.blocked && p.stood_in == 1 && p.away == 6, "folder missing: an ordinary run - every mod field away, card 0's stand-in");
    auto t = file;
    const IdLines saved = Session(t, lines, none, drop);
    check(t == file && saved == lines, "folder missing, a night saved: team 3 keeps a (300) in the file, mod_ids.txt as before");
    Plan back = MakePlan(t.data(), saved, all.world());
    check(back.units.empty(), "folder back: every place its own again");
    check(ModsFolderNote(false, true) == "Mods\\Superstars is not there" && ModsFolderNote(true, false) == "Mods\\Superstars could not be read" &&
              ModsFolderNote(true, true).empty(),
          "the log's note: not there / could not be read / none when it's there");
  }
  {  // the loader's late write of the title holders: set again
    Run off = all;
    off.slots.erase(300);
    auto s = file;
    Plan p = MakePlan(s.data(), lines, off.world());
    PutUnits(s.data(), p.units);
    std::memcpy(s.data() + kHolders, file.data() + kHolders, kTitles * 4);  // (block B from the file again)
    check(LateWrite(s.data(), p.units) == 2 && Rd16(s.data() + kTitle4) == kNobody, "late write of the holders: both titles vacant again");
  }
  std::printf("\n%s - %d failed\n", bad ? "FAILED" : "all passed", bad);
  return bad ? 1 : 0;
}
