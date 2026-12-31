// The lobby's agreement on a backstage mod's room (src/online_rooms_core.h) without the game: 2 to 4 players, messages lost, late and out of
// order, rooms alike, missing or different, players leaving and coming in, a start at any moment. No two games may start differently.
//   clang++ -std=c++20 -O1 port/tools/dev/test_online_rooms.cpp -o test_online_rooms && ./test_online_rooms
#include <cstdio>
#include <deque>
#include <random>

#include "../../src/online_rooms_core.h"

using namespace svr2011::rooms;

namespace {
int g_bad = 0, g_checks = 0;
void Check(bool ok, const char* what) {
  ++g_checks;
  if (!ok) ++g_bad, std::printf("BAD: %s\n", what);
}
Status Ready(const char* v, const char* content = "1", const char* disc = "d1", const char* own = "o1") {
  return {Files::kReady, v, content, disc, own};
}
Player Has(const Status& s) {
  Player p;
  return p.status = s, p.known = true, p;
}

constexpr uint64_t kSession = 77;
constexpr uint32_t kRoom = 5;
constexpr int64_t kTurn = 250;  // (ms)

struct Game {  // (as online_rooms.cpp keeps it)
  uint64_t me = 0;
  Status mine, later;  // (later: what its check ends with)
  int ready_at = 0;
  bool dumb = false;     // (a build that knows nothing of rooms)
  int back_at = -1;      // (out of the session until then)
  int changed = -1000;   // (when its room changed. The real game's stays for the whole run: only here, to move the host's mind)
  int silent = -1;       // (crashed: its game is started again by then, the host still has it in the session)
  uint64_t count = 0;
  Host host;  // (the first one's)
  std::map<uint64_t, uint64_t> heard;
  // a player
  uint64_t took = 0, host_count = 0;
  uint32_t seen = 0;
};
struct Post {
  int at;
  uint64_t to;
  std::vector<uint8_t> bytes;
};

// One lobby; true when a match started. *room: played in the room.
bool Lobby(std::mt19937& rng, int players, double loss, bool* room, int* total, int* again) {
  const auto roll = [&](int n) { return int(rng() % uint32_t(n)); };
  std::map<uint64_t, Game> g;
  const Status kinds[] = {Ready("a"), Ready("a"), Ready("a"), Ready("a"), Ready("b"), {}, {Files::kOld, "", "", "", ""}};
  uint64_t next = 1;
  const auto join = [&](int t) {
    Game n;
    n.me = next++, n.host.me = n.me, n.host.session = kSession, n.host.room = kRoom, n.mine.files = Files::kChecking, n.later = kinds[n.me == 1 ? 0 : roll(7)], n.ready_at = t + (roll(6) ? roll(20) : roll(200)), n.dumb = n.me != 1 && roll(40) == 0;
    g[n.me] = n;
  };
  for (int i = 0; i < players; ++i) join(0);
  std::deque<Post> mail;
  const int start_from = roll(60);
  const int slow = roll(4) ? 8 : 24;  // (messages take up to 2 s, or 6 s)
  int started = -1;                // (START was let through at that turn; each other game begins the match up to 10 s later)
  int matches = 0;
  std::map<uint64_t, Game> away;   // (left for a moment, everything it knew kept; the host may not have seen it gone)
  std::map<uint64_t, int> starts;
  uint64_t word = 0;
  for (int t = 0; t < 1500; ++t) {
    if (t > 5 && g.size() > 1 && roll(started < 0 ? 40 : 10) == 0) {  // (one leaves, another comes: also while the match is starting)
      const uint64_t out = std::next(g.begin(), 1 + roll(int(g.size()) - 1))->first;
      if (roll(2)) {
        if (started < 0) away[out] = g[out], away[out].back_at = t + 1 + roll(24);
        else join(t);
      } else join(t);
      g.erase(out), starts.erase(out);
    }
    for (auto it = away.begin(); it != away.end();)
      if (t >= it->second.back_at) {
        if (int(g.size()) < players + 1) g[it->first] = it->second;
        it = away.erase(it);
      } else ++it;
    if (g.size() > 1 && roll(200) == 0) {
      Game& n = std::next(g.begin(), 1 + roll(int(g.size()) - 1))->second;
      if (n.silent < 0) n.silent = t + 24 + roll(20), n.took = 0, n.seen = 0, n.host_count = 0, n.mine = {Files::kChecking, "", "", "", ""}, n.ready_at = n.silent + roll(20), starts.erase(n.me);
    }
    for (auto& [x, n] : g)
      if (n.silent >= 0 && t >= n.silent) n.silent = -1;
    Game& h = g.begin()->second;
    for (auto& [x, n] : g)
      if (t >= n.ready_at) n.mine = n.later;
    std::vector<uint64_t> members;
    for (auto& [x, n] : g) members.push_back(x);
    if (t % 4 == 0) h.host.Turn(members, h.mine, t * kTurn, started >= 0);  // (once a second, as the game does)
    // everyone's message
    for (auto& [x, n] : g) {
      if (n.dumb || n.silent >= 0) continue;
      Message m;
      m.session = kSession, m.from = x, m.count = ++n.count, m.host = x == h.me, m.name = "P", m.room = kRoom, m.status = n.mine;
      m.took = n.took, m.number = x == h.me ? h.host.number : n.seen, m.verdict = x == h.me ? h.host.verdict : Verdict{};
      if (x == h.me) h.host.Sent(m.count, t * kTurn);
      else m.echo = n.host_count;
      for (auto& [to, other] : g)
        if (to != x && rng() / double(rng.max()) >= loss) mail.push_back({t + roll(slow), to, Write(4, m)});
    }
    for (size_t i = 0; i < mail.size();) {
      if (mail[i].at > t) { ++i; continue; }
      const Post p = mail[i];
      mail.erase(mail.begin() + long(i));
      Message m;
      if (!g.count(p.to) || g[p.to].dumb || g[p.to].silent >= 0) continue;
      Check(Read(p.bytes.data(), p.bytes.size(), &m), "a message reads back");
      Game& n = g[p.to];
      if (n.me == h.me) {
        if (!g.count(m.from) || m.count <= n.heard[m.from]) continue;
        n.heard[m.from] = m.count;
        Player& q = n.host.others[m.from];
        q.status = m.status, q.known = true, q.took = m.took, q.seen = m.number, q.heard = n.host.SentAt(m.echo);
      } else if (m.host && m.count > n.host_count) {
        n.host_count = m.count;
        if (m.number != n.seen) n.seen = m.number, n.took = Take(kSession, kRoom, n.mine, m.verdict.word);
      }
    }
    // START, at any moment from here on
    uint64_t who = 0;
    if (started < 0 && t >= start_from && g.size() > 1 && h.host.MayStart(members, t * kTurn, false, &who)) {
      started = t, word = h.host.started_word;
      for (auto& [x, n] : g)
        if (x != h.me && n.silent < 0) starts[x] = t + roll(41);
      for (auto& [x, n] : g) Check(!n.dumb, "never started with a game that knows no rooms");
      if (word)
        for (auto& [x, n] : g) Check(n.silent >= 0 || t - n.changed < 60 || t - h.changed < 60 || n.mine == h.mine, "in the room only with the same room");
    }
    for (auto& [x, at] : starts)
      if (at == t) Check(g[x].took == word, "every game starts with the host's word");
    if (started >= 0 && t > started && roll(20) == 0) {  // (a player's room changes while the match is starting)
      Game& n = std::next(g.begin(), roll(int(g.size())))->second;
      if (n.silent < 0 && n.mine.files == Files::kReady) n.mine = n.later = Status{Files::kChanged, "", "", "", ""}, n.changed = t;
    }
    if (started >= 0 && t > started && roll(300) == 0) started = -1, starts.clear();  // (given up: back in the lobby)
    if (started >= 0 && t > started + 41) {
      *room = word != 0, ++*total;
      if (++matches == 3) return true;
      if (matches > 1 && word) ++*again;
      started = -1, starts.clear();  // (back in the lobby: the next match in the same session)
    }
  }
  return matches > 0;
}
}  // namespace

int main(int argc, char** argv) {  // (how many lobbies, and the first number of the draw)
  const int lobbies = argc > 1 ? std::atoi(argv[1]) : 60000;
  const uint64_t me = 1, other = 2;
  const auto why = [&](const Status& mine, const Status& theirs) { return Decide(kSession, kRoom, me, mine, {{other, Has(theirs)}}); };
  Check(why(Ready("a"), Ready("a")).why == Why::kAgreed && why(Ready("a"), Ready("a")).word != 0, "the same room is agreed");
  Check(why(Ready("a"), Ready("a", "2", "d2", "o2")).why == Why::kAgreed, "equal values are equal rooms whatever the stamps");
  Check(why(Ready("a"), {}) == Verdict{Why::kMissing, other, 0}, "a player without the room");
  Check(why(Ready("a", "2"), Ready("b", "1")) == Verdict{Why::kVersion, other, 0}, "the older one is named (theirs)");
  Check(why(Ready("a", "2"), Ready("b", "10")) == Verdict{Why::kVersion, me, 0}, "the older one is named (mine), by number");
  Check(why(Ready("a"), Ready("b", "1", "d2", "o2")).why == Why::kDisc, "another disc before other 2011 files");
  Check(why(Ready("a"), Ready("b", "1", "d1", "o2")).why == Why::kOwnFiles, "other 2011 files");
  Check(why(Ready("a"), Ready("b", "1", "-", "o1")).why == Why::kDifferent, "a stamp that isn't known says nothing");
  Check(why(Ready("a"), {Files::kOld, "", "", "", ""}).why == Why::kOld, "rooms from before");
  Status blocked = Ready("a");
  blocked.files = Files::kBlocked;  // (its files are right, but it can't put the room in place)
  Check(why(Ready("a"), blocked) == Verdict{Why::kBlocked, other, 0} && why(blocked, Ready("a")) == Verdict{Why::kBlocked, me, 0}, "a room that can't be put in place isn't played");
  Check(!Take(kSession, kRoom, blocked, AgreedWord(kSession, kRoom, "a")), "nor taken by the game that can't");
  Check(why(Ready("a"), {Files::kChanged, "", "", "", ""}).why == Why::kChanged, "changed files");
  Check(why(Ready(""), Ready("")).word == 0, "no value is never agreed");
  {  // which devices play rooms together: each pair once a match has shown it
    using enum Platform;
    const auto on = [](Status s, Platform p) { return s.platform = p, s; };
    const Proven none{false, false, false}, all{true, true, true}, pc_switch{true, false, false}, both{true, true, false};
    const auto who = [&](const Status& mine, const Status& theirs, const Proven& p) { return Decide(kSession, kRoom, me, mine, {{other, Has(theirs)}}, p); };
    const struct { Platform a, b; Why none, pc_switch, both; } pairs[] = {
        {kPc, kPc, Why::kAgreed, Why::kAgreed, Why::kAgreed},         {kSwitch, kSwitch, Why::kAgreed, Why::kAgreed, Why::kAgreed},
        {kPc, kSwitch, Why::kSwitch, Why::kAgreed, Why::kAgreed},     {kPc, kAndroid, Why::kPhone, Why::kPhone, Why::kAgreed},
        {kSwitch, kAndroid, Why::kSwitch, Why::kPhone, Why::kAgreed}, {kAndroid, kAndroid, Why::kTwoPhones, Why::kTwoPhones, Why::kTwoPhones}};
    for (const auto& p : pairs)
      for (const auto& [a, b] : {std::pair{p.a, p.b}, std::pair{p.b, p.a}}) {
        const Status x = on(Ready("a"), a), y = on(Ready("a"), b);
        Check(who(x, y, none).why == p.none && who(x, y, pc_switch).why == p.pc_switch && who(x, y, both).why == p.both && who(x, y, all).why == Why::kAgreed, "who plays rooms with whom, whoever is the host");
        Check((who(x, y, none).word != 0) == (p.none == Why::kAgreed), "... and only then there is a word");
      }
    for (const int n : {3, 7, 255})
      for (const Platform p : {kPc, kSwitch, kAndroid, Platform(n)})
        Check(who(on(Ready("a"), p), on(Ready("a"), Platform(n)), all).why == Why::kDevice, "a device this version doesn't know: never in a room");
    const Verdict shut{Why::kSwitch, other, 0};
    Check(who(Ready("a"), on({}, kSwitch), none) == shut && who(Ready("a"), on({Files::kChecking, "", "", "", ""}, kSwitch), none) == shut, "said before any file they could install or check");
    Check(Decide(kSession, kRoom, me, Ready("a"), {{2, Has(on(Ready("a"), kAndroid))}, {3, Has(on(Ready("a"), kAndroid))}}, both).why == Why::kTwoPhones, "two phones with a PC as the host");
    Check(Decide(kSession, kRoom, me, Ready("a"), {{2, Has(on(Ready("a"), kAndroid))}, {3, Has(on(Ready("a"), kSwitch))}}, both).why == Why::kAgreed, "a PC, a phone and a Switch, both proven");
    Host h;
    h.me = me, h.session = kSession, h.room = kRoom, h.proven = none;
    uint64_t late = 0;
    h.others[other] = Has(on({Files::kChecking, "", "", "", ""}, kSwitch)), h.others[other].heard = 0;
    h.Turn({me, other}, Ready("a"), 0, false);
    Check(h.MayStart({me, other}, 0, false, &late) && !h.started_word, "shut: the match starts in the area at once");
    for (const Platform p : {kPc, kSwitch, kAndroid}) {
      Message m, out;
      m.from = 2, m.room = 3, m.status = on(Ready("a"), p);
      const auto b = Write(4, m);
      Check(Read(b.data(), b.size(), &out) && out.status == m.status, "the platform comes over");
    }
    for (const Why w : {Why::kSwitch, Why::kPhone, Why::kTwoPhones, Why::kDevice})
      Check(Line({w, other, 0}, "Rob", "PARKING LOT") == Line({w, other, 0}, "", "PARKING LOT") && Line({w, other, 0}, "Rob", "PARKING LOT").ends_with(" The match is played in PARKING LOT instead."), "both read the same line");
  }
  Check(why({Files::kChecking, "", "", "", ""}, Ready("a")).why == Why::kWaiting, "the host still checking");
  Check(Decide(kSession, kRoom, me, Ready("a"), {{2, Player{}}, {3, Has({})}}).why == Why::kMissing, "a clear no before the wait");
  Check(Take(kSession, kRoom, Ready("b"), AgreedWord(kSession, kRoom, "a")) == 0, "a word that doesn't fit isn't taken");
  Check(AgreedWord(1, 1, "a") != AgreedWord(2, 1, "a") && AgreedWord(1, 1, "a") != AgreedWord(1, 2, "a"), "words differ by session and room");
  Check(RoomNumber("backstage_classics/hctpworld31") != 0, "a room has a number");
  {  // a player's check runs out of time: the area, by the host's word alone; its answer then comes, and the room is back
    Host h;
    h.me = me, h.session = kSession, h.room = kRoom;
    uint64_t who = 0;
    const auto start = [&](std::vector<uint64_t> members, int64_t now) {
      h.others[other].heard = now;
      return h.MayStart(members, now, false, &who);
    };
    h.others[other] = Has({Files::kChecking, "", "", "", ""});
    h.Turn({me, other}, Ready("a"), 0, false);
    Check(!start({me, other}, 0) && who == other, "a running check holds the start");
    h.Turn({me, other}, Ready("a"), 30001, false);
    Check(h.verdict.why == Why::kNoAnswer && start({me, other}, 30001), "out of time: the area, and it may start");
    h.others[other].status = Ready("a");
    h.Turn({me, other}, Ready("a"), 31000, false);
    Check(h.verdict.word == 0, "an answer that comes while the match starts changes nothing");
    h.Turn({me, other}, Ready("a"), 36000, false);
    Check(h.verdict.why == Why::kAgreed && !start({me, other}, 36000), "later the room is back, once it is taken");
    h.others[other].took = h.verdict.word, h.others[other].seen = h.number;
    Check(start({me, other}, 36001) && h.started_word, "taken: the room");
    h.others[other].status = {Files::kChanged, "", "", "", ""};
    h.Turn({me, other}, Ready("a"), 44500, true);
    Check(h.verdict.word == h.started_word, "8 s of lobby after START and a room changed: the answer stays until the match begins");
    h.others[other].status = Ready("a");
    Check(!h.MayStart({me, other}, 60000, false, &who) && who == other, "an answer from long ago doesn't count");
    h.Turn({me, other, 3}, Ready("a"), 62000, false);
    h.Turn({me, other, 3}, Ready("a"), 93000, false);
    Check(h.verdict.why == Why::kSilent && !start({me, other, 3}, 93000) && who == 3, "a game that never speaks holds the start");
  }
  // Traced from a run (seed 3 before this rule): a player confirms the room, its game crashes at 18.25 s, its last message - sent at 17.75 s -
  // gets there at 19.25 s, and the game is back at 24.25 s without the room as the host presses START. By its arrival the answer is 5 s
  // old, by the host's message that it names 6.5 s. (late: the same with the message 5 s on its way)
  for (const int64_t late : {int64_t(1500), int64_t(5000)}) {
    Host h;
    h.me = me, h.session = kSession, h.room = kRoom;
    uint64_t who = 0, count = 0;
    h.others[other] = Has(Ready("a"));
    h.Turn({me, other}, Ready("a"), 10000, false);
    for (int64_t t = 10000; t <= 24000; t += 1000) h.Sent(++count, t);  // (the 8th at 17 s: the last one the player's game heard)
    Player& p = h.others[other];
    p.took = h.verdict.word, p.seen = h.number, p.heard = h.SentAt(8);
    Check(h.MayStart({me, other}, 17750 + late, false, &who) == (late < 4250), "its answer counts while it is 5 s old at most");
    Check(!h.MayStart({me, other}, 24250, false, &who) && who == other, "the crashed game's last answer isn't one of the new game's");
  }
  std::mt19937 rng(argc > 2 ? uint32_t(std::atoi(argv[2])) : 20261224u);
  Message m;
  m.session = 1, m.from = 2, m.room = 3, m.name = "Rob", m.label = "TIMES SQUARE", m.pack = "Backstage: HCTP and SYM", m.status = Ready("0123456789abcdef0123456789abcdef");
  const auto whole = Write(4, m);
  for (size_t n = 0; n < whole.size(); ++n) {
    Message out;
    const bool before = n == whole.size() - 1 - m.pack.size();  // (as a build from before the mod's name sends it)
    Check(Read(whole.data(), n, &out) == before && (!before || (out.pack.empty() && out.status == m.status)), "a message cut short isn't read, one without the mod's name is");
  }
  {
    Message out;
    Check(Read(whole.data(), whole.size(), &out) && out.pack == m.pack, "the mod's name comes over");
    // (the name comes from another player's file)
    Message odd = m;
    const auto sent = [&](const std::string& s) { odd.pack = s; const auto b = Write(4, odd); return Read(b.data(), b.size(), &out) ? out.pack : std::string("not read"); };
    Check(sent("a\nb\tc\x7F" "d\r\n") == "a b c d", "no control characters or line breaks");
    Check(sent("%s%n{}{0}") == "%s%n{}{0}" && Line({Why::kMissing, other, 0}, "", "PARKING LOT", false, out.pack).find("\"%s%n{}{0}\"") != std::string::npos, "never a format");
    Check(sent(std::string(200, 'x')) == std::string(37, 'x') + "...", "a long one is cut");
    std::string wide;
    for (int i = 0; i < 30; ++i) wide += "\xE2\x82\xAC";  // (three bytes each: the cut must not leave a part of one)
    Check(sent(wide) == wide.substr(0, 36) + "...", "... between two characters");
    Check(sent(std::string(40, 'y')) == std::string(40, 'y') && sent(" \n ").empty(), "40 stay whole; nothing but blanks is no name");
    out.pack = m.pack;
    for (const Why w : {Why::kMissing, Why::kOld, Why::kChanged, Why::kVersion, Why::kDisc, Why::kOwnFiles, Why::kDifferent})
      for (const char* who : {"", "Rob"})
        for (const bool access : {false, true}) {
          const std::string s = Line({w, other, 0}, who, "PARKING LOT", access, m.pack), t = Line({w, other, 0}, who, "PARKING LOT", access);
          Check(s.find("\"" + m.pack + "\"") != std::string::npos && s.find("file of these rooms") == std::string::npos, "the line names the mod");
          Check(t.find("file of these rooms") != std::string::npos && t.find('"') == std::string::npos, "... or not, when nobody said it");
          if (argc > 3) std::printf("%s\n", s.c_str());
        }
  }
  for (int i = 0; i < 200000; ++i) {  // (rubbish: must not crash or read past its end)
    std::vector<uint8_t> b(rng() % 200);
    for (auto& x : b) x = uint8_t(rng());
    Message out;
    (void)Read(b.data(), b.size(), &out);
  }
  int started = 0, in_room = 0, all = 0, total = 0, again = 0;
  for (int i = 0; i < lobbies; ++i) {
    bool room = false;
    const double loss[] = {0.0, 0.1, 0.4, 0.8};
    ++all;
    if (Lobby(rng, 2 + i % 3, loss[i / 3 % 4], &room, &total, &again)) ++started, in_room += room;
  }
  std::printf("%d lobbies, %d with a match, %d matches, %d lobbies last in the room, %d rematches there; %d checks, %d bad\n", all, started, total, in_room, again, g_checks, g_bad);
  return g_bad != 0;
}
