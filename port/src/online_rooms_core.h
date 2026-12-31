// WWE SmackDown vs. Raw 2011 - a backstage mod's room in an online match: who has it, and what the lobby agrees on (online_rooms.h has the
// game's side). Std only, so it can be tested without the game (tools/dev/test_online_rooms.cpp). No game parts in here.
//
// The host picks a room; the session says which (its number). Every game works out its own files' value (backstage_match.h) and tells the
// lobby. The host decides - the room, or the game's own backstage area in its place - and sends the answer as one word, numbered; each
// player's game sends word and number back once it has taken it. The match starts when all have the last one, so no two games can start
// differently, whatever messages were lost or late: once a player may have heard a yes, only his answer to the host's LAST word counts.
// The rooms themselves are never sent to anyone: every player installs the same file of them.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace svr2011::rooms {

// A room's number in the session: FNV-1a, 32 bits, over "<the package's id=>/<the row's folder>" (never 0: that is no room).
inline uint32_t RoomNumber(std::string_view id) {
  uint32_t h = 0x811C9DC5u;
  for (const char c : id) h = (h ^ uint8_t(c)) * 0x01000193u;
  return h ? h : 1;
}

enum class Files : uint8_t { kNone, kChecking, kReady, kChanged, kOld, kBlocked };  // (kNone: this player hasn't got the room; kBlocked: it can't be put in place)
constexpr uint8_t kFilesLast = uint8_t(Files::kBlocked);

// What a player's game runs on.
enum class Platform : uint8_t { kPc, kSwitch, kAndroid };  // (as it came from another game it can be any number: Together)
constexpr uint8_t kPlatformLast = uint8_t(Platform::kAndroid);
// Which of them have shown that they work out the same in a room, step by step: true once such a match was played to its end in step.
// Until then a match between the two goes to the game's own area. (In the ring they all play together: nothing here is asked there)
struct Proven {
  bool pc_switch = false;
  bool pc_phone = true;  // (30 Dec, a PC and a Fold: Corridor to a pin, 32446 of 32446 steps the same, and Times Square with the phone at 30 a second)
  bool two_phones = true;  // (31 Dec, a Fold and an A51 (Snapdragon, Exynos): SYM's Corridor, 11035 of 11035 steps the same)
};
constexpr Proven kProvenRooms{};

struct Status {
  Files files = Files::kNone;
  std::string value, content, disc, own;  // (value: worked out by that player's own game; the others only say why two differ)
  Platform platform = Platform::kPc;
  bool operator==(const Status&) const = default;
};

enum class Why : uint8_t { kWaiting, kAgreed, kMissing, kOld, kChanged, kVersion, kDisc, kOwnFiles, kDifferent, kNoAnswer, kSilent, kBlocked, kSwitch, kPhone, kTwoPhones, kDevice };
constexpr uint8_t kWhyLast = uint8_t(Why::kDevice);

// Two devices in a room together: kAgreed, or why not. (A Switch and a phone: when each does with a PC)
constexpr Why Together(Platform a, Platform b, const Proven& p = kProvenRooms) {
  if (uint8_t(a) > kPlatformLast || uint8_t(b) > kPlatformLast) return Why::kDevice;  // (one this version doesn't know has shown nothing)
  if (a == b) return a != Platform::kAndroid || p.two_phones ? Why::kAgreed : Why::kTwoPhones;
  const bool with_switch = a == Platform::kSwitch || b == Platform::kSwitch, with_phone = a == Platform::kAndroid || b == Platform::kAndroid;
  if (with_switch && !p.pc_switch) return Why::kSwitch;
  return with_phone && !p.pc_phone ? Why::kPhone : Why::kAgreed;
}

struct Verdict {
  Why why = Why::kWaiting;
  uint64_t who = 0;    // whose room it is about (0: nobody's in particular)
  uint64_t word = 0;   // the answer all must have taken: 0, the game's own area
  bool operator==(const Verdict&) const = default;
};

struct Player {
  Status status;
  bool known = false;  // (it has told of this room)
  int64_t heard = -(1ll << 40);  // (when the host sent what this player had heard last as it told: ms, Host::SentAt)
  uint64_t took = 0;   // (the word it has taken ...
  uint32_t seen = 0;   //  ... from the host's answer of this number)
  bool late = false;   // (it had its time, and is still silent, checking, or without the word)
};

// The word for a room everyone has alike: from the session, the room and the value, so an old answer is never taken for a new one.
inline uint64_t AgreedWord(uint64_t session, uint32_t room, const std::string& value) {
  uint64_t h = 0xCBF29CE484222325ull;
  const auto add = [&](uint8_t b) { h = (h ^ b) * 0x100000001B3ull; };
  for (int i = 0; i < 8; ++i) add(uint8_t(session >> (8 * i)));
  for (int i = 0; i < 4; ++i) add(uint8_t(room >> (8 * i)));
  for (const char c : value) add(uint8_t(c));
  return h | 1;
}

// (both sides usable, the values differ: the first reason there is - the converter's step, the PS2 disc, the player's own 2011 files)
inline Verdict Difference(uint64_t me, const Status& mine, uint64_t other, const Status& theirs) {
  const auto known = [](const std::string& a, const std::string& b) { return !a.empty() && !b.empty() && a != "-" && b != "-" && a != b; };
  if (known(mine.content, theirs.content)) {
    const long a = std::strtol(mine.content.c_str(), nullptr, 10), b = std::strtol(theirs.content.c_str(), nullptr, 10);
    return {Why::kVersion, a < b ? me : other, 0};  // (the one to make them again)
  }
  if (known(mine.disc, theirs.disc)) return {Why::kDisc, other, 0};
  if (known(mine.own, theirs.own)) return {Why::kOwnFiles, other, 0};
  return {Why::kDifferent, other, 0};
}

// The host's decision. A clear no from anybody comes before the wait for others.
inline Verdict Decide(uint64_t session, uint32_t room, uint64_t me, const Status& mine, const std::map<uint64_t, Player>& others, const Proven& proven = kProvenRooms) {
  const auto unusable = [](uint64_t who, const Status& s) -> Verdict {
    return {s.files == Files::kNone ? Why::kMissing : s.files == Files::kOld ? Why::kOld : s.files == Files::kBlocked ? Why::kBlocked : Why::kChanged, who, 0};
  };
  const auto usable = [](const Status& s) { return s.files == Files::kReady && !s.value.empty(); };
  if (mine.files == Files::kChecking) return {Why::kWaiting, me, 0};
  if (!usable(mine)) return unusable(me, mine);
  Verdict wait{Why::kAgreed, 0, AgreedWord(session, room, mine.value)};
  // (first: no file they could install would change it)
  for (const auto& [who, p] : others) {
    if (!p.known) continue;
    if (const Why w = Together(mine.platform, p.status.platform, proven); w != Why::kAgreed) return {w, who, 0};
    for (const auto& [x, q] : others)  // (two players who aren't the host)
      if (const Why w = Together(q.status.platform, p.status.platform, proven); q.known && x != who && w != Why::kAgreed) return {w, who, 0};
  }
  for (const auto& [who, p] : others) {
    if (!p.known || p.status.files == Files::kChecking) {
      if (p.known && p.late) return {Why::kNoAnswer, who, 0};
      if (wait.why == Why::kAgreed) wait = {Why::kWaiting, who, 0};
      continue;
    }
    if (!usable(p.status)) return unusable(who, p.status);
    if (p.status.value != mine.value) return Difference(me, mine, who, p.status);
    if (p.late) return {Why::kNoAnswer, who, 0};
  }
  // (a game that never said a word about the room may be a build that doesn't know them: it wouldn't play the area either, but the ring)
  if (const auto p = others.find(wait.who); wait.why == Why::kWaiting && p != others.end() && p->second.late) wait.why = Why::kSilent;
  return wait;
}

// This player has said all the host needs: its room, and that it has the last answer. (While not, its time runs: Player::late.)
inline bool Settled(const Player& p, const Verdict& v, uint32_t number, bool said_yes) {
  return p.known && p.status.files != Files::kChecking && (said_yes ? p.seen == number && p.took == v.word : v.word == 0);
}

// May the match start: the decision is made, and every other game has taken it (number: the host's last). *who: the one still to come.
// said_yes (Host): until a room's word was sent to anyone, every game plays the game's own area - a no needs no answer then. One that never spoke of the room holds
// the start: nothing says that it knows rooms at all.
inline bool AllTook(const Verdict& v, uint32_t number, bool said_yes, const std::map<uint64_t, Player>& others, uint64_t* who) {
  if (v.why == Why::kWaiting || v.why == Why::kSilent) return *who = v.who, false;
  for (const auto& [x, p] : others)
    if (!p.known) return *who = x, false;
    else if (said_yes ? p.seen != number || p.took != v.word : v.word != 0) return *who = x, false;
  return true;
}

// The word a player takes from the host's message: the room's only when it fits what this game worked out itself.
inline uint64_t Take(uint64_t session, uint32_t room, const Status& mine, uint64_t word) {
  return word && mine.files == Files::kReady && !mine.value.empty() && word == AgreedWord(session, room, mine.value) ? word : 0;
}

// The host's side of one lobby, with one room. now: ms, any clock that only goes up.
struct Host {
  static constexpr int64_t kPatience = 30000;  // for a player's check of its files, or its answer
  static constexpr int64_t kStarted = 5000;    // START was let through: the answer stays as it is this long at least
  static constexpr int64_t kFresh = 5000;      // an answer from longer ago may be from before that game was closed and started again. How long ago:
                                               // by the host's own message it names - an answer that was long on its way doesn't pass for a new one

  uint64_t me = 0, session = 0;
  uint32_t room = 0;
  Proven proven = kProvenRooms;
  std::map<uint64_t, Player> others;
  std::map<uint64_t, int64_t> since;  // waiting for it since
  bool said_yes = false;              // a room's word was sent in this session: any player may have it, one just come in or back too
  std::map<uint64_t, int64_t> sent;   // this game's last messages: count -> when
  Status mine;                        // as the last Turn had it
  Verdict verdict;
  uint32_t number = 0;
  uint64_t started_word = 0;  // the answer START was last let through with
  int64_t started_at = -1;    // (-1: START was refused since, or never asked)

  void Sent(uint64_t count, int64_t now) {
    sent[count] = now;
    while (sent.size() > 60) sent.erase(sent.begin());
  }
  int64_t SentAt(uint64_t count) const {
    const auto it = sent.find(count);
    return it != sent.end() ? it->second : -(1ll << 40);
  }

  // starting: the lobby is on its way into the match (OnlineLobbyStarting). From the START that was let through until the match begins or the
  // start is given up, the answer stays, however long that takes: the match begins with started_word here, with the last word taken there.
  void Turn(const std::vector<uint64_t>& members, const Status& mine_now, int64_t now, bool starting) {
    mine = mine_now;
    if (started_at >= 0 && (starting || now - started_at < kStarted)) return;
    const auto gone = [&](const auto& e) { return std::find(members.begin(), members.end(), e.first) == members.end(); };
    std::erase_if(others, gone);
    std::erase_if(since, gone);
    for (const uint64_t x : members) {
      if (x == me) continue;
      Player& p = others[x];
      if (Settled(p, verdict, number, said_yes)) since.erase(x), p.late = false;
      else if (now - since.try_emplace(x, now).first->second > kPatience) p.late = true;
    }
    const Verdict v = Decide(session, room, me, mine, others, proven);
    if (v.word != verdict.word || !number) ++number;
    verdict = v;
    if (v.word) said_yes = true;
  }

  // START: false, and *who the one still to come.
  bool MayStart(const std::vector<uint64_t>& members, int64_t now, bool starting, uint64_t* who) {
    const bool first = started_at < 0 || !starting;
    started_at = -1;
    for (const uint64_t x : members)
      if (x != me && !others.count(x)) return *who = x, false;  // (just came in: no turn of this has seen it)
    if (!number || !AllTook(verdict, number, said_yes, others, who)) return false;
    // (START itself, not the checks on the way in: what was heard since the last decision counts - two matches in a row, a start given up)
    if (first)
      if (const Verdict v = Decide(session, room, me, mine, others, proven); v.word != verdict.word) return *who = v.who, false;
    for (const auto& [x, p] : others)
      if (now - p.heard > kFresh) return *who = x, false;
    return started_word = verdict.word, started_at = now, true;
  }
};

// A mod's name for the lobby's one line, also as another player's game sends it: at most 40 bytes, never half a character, no control
// characters or line breaks. (It is only ever put into a sentence, never read as a format)
inline std::string PackName(std::string s) {
  constexpr size_t kMost = 40;
  if (s.size() > kMost) {
    size_t n = kMost - 3;
    while (n && (uint8_t(s[n]) & 0xC0) == 0x80) --n;
    s.resize(n), s += "...";
  }
  for (char& c : s)
    if (uint8_t(c) < 0x20 || c == 0x7F) c = ' ';
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

// -- the message: every game's, once a second while the lobby shows ------------------------

struct Message {
  uint64_t session = 0, from = 0;
  uint64_t count = 0;   // (goes up with each of a sender's messages: an older one that comes later is left out)
  bool host = false;
  std::string name;   // the player's
  uint32_t room = 0;
  std::string label;  // (the host) the room's name, for those who haven't got it
  Status status;
  uint64_t took = 0;    // (a player) the word its game has taken ...
  uint32_t number = 0;  // ... from the host's answer of this number; the host's: its answer's
  uint64_t echo = 0;    // (a player) the count of the host's last message its game has heard
  Verdict verdict;    // (the host)
  std::string pack;   // (the host) the name of the mod its room is from ("" from a build before 30 Dec)
};

inline std::vector<uint8_t> Write(uint8_t kind, const Message& m) {
  std::vector<uint8_t> o{kind};
  const auto put = [&](uint64_t v, int bytes) {
    for (int i = bytes - 1; i >= 0; --i) o.push_back(uint8_t(v >> (8 * i)));
  };
  const auto str = [&](const std::string& s) {
    const size_t n = s.size() < 64 ? s.size() : 64;
    o.push_back(uint8_t(n));
    o.insert(o.end(), s.begin(), s.begin() + long(n));
  };
  put(m.session, 8), put(m.from, 8), put(m.count, 8), put(m.host, 1), str(m.name), put(m.room, 4), str(m.label);
  put(uint8_t(m.status.files), 1), str(m.status.value), str(m.status.content), str(m.status.disc), str(m.status.own);
  put(m.took, 8), put(m.number, 4), put(m.echo, 8), put(uint8_t(m.verdict.why), 1), put(m.verdict.who, 8), put(m.verdict.word, 8);
  put(uint8_t(m.status.platform), 1), str(m.pack);
  return o;
}

// (what another PC sent: nothing in it is trusted to be there, or to be short)
inline bool Read(const uint8_t* p, size_t n, Message* m) {
  size_t at = 1;
  bool ok = n > 1;
  const auto get = [&](int bytes) {
    uint64_t v = 0;
    if (!(ok = ok && n - at >= size_t(bytes))) return v;
    for (int i = 0; i < bytes; ++i) v = v << 8 | p[at++];
    return v;
  };
  const auto str = [&] {
    const size_t k = size_t(get(1));
    std::string s;
    if (!(ok = ok && k <= 64 && n - at >= k)) return s;
    for (size_t i = 0; i < k; ++i, ++at) s += p[at] < 0x20 || p[at] == 0x7F ? ' ' : char(p[at]);
    return s;
  };
  m->session = get(8), m->from = get(8), m->count = get(8), m->host = get(1) != 0, m->name = str(), m->room = uint32_t(get(4)), m->label = str();
  const uint8_t files = uint8_t(get(1));
  m->status.value = str(), m->status.content = str(), m->status.disc = str(), m->status.own = str();
  m->took = get(8), m->number = uint32_t(get(4)), m->echo = get(8);
  const uint8_t why = uint8_t(get(1));
  m->verdict.who = get(8), m->verdict.word = get(8);
  m->status.platform = Platform(get(1));  // (a test build from before it was told isn't read at all: no released one knows these messages)
  if (ok && at < n) m->pack = PackName(str());  // (not there: a build from before it)
  if (!ok || files > kFilesLast || why > kWhyLast || !m->from || !m->room) return false;
  m->status.files = Files(files), m->verdict.why = Why(why);
  return true;
}

// -- what both sides read ----------------------------------------------------------------------

// (players install a finished .svrmod; only who makes one needs the discs. So a line says which file to install, on one line of the lobby)

// name: whose room it is about ("" when it is this player); area: the game's own one played instead; pack: the mod's name, as the host has it.
// access: it isn't the match's place but where backstage access from the ring leads.
inline std::string Line(const Verdict& v, const std::string& name, const std::string& area, bool access = false, const std::string& pack = "") {
  const bool you = name.empty();
  const std::string file = pack.empty() ? "file of these rooms" : "\"" + pack + "\"";  // (the newest "Backstage: HCTP and SYM")
  std::string s;
  if (v.why == Why::kSilent) return name + "'s game doesn't answer about this room. They can leave and join again.";
  switch (v.why) {
    case Why::kWaiting: return "Checking that everyone has the same room...";
    case Why::kAgreed:
      return access ? "Everyone has these rooms: press Y at the top of the ramp to go backstage." : "Everyone has this room: the match is played there.";
    case Why::kMissing:
      s = you ? "You don't have this room: get the newest " + file + " in Discovery (the launcher's Mods)."
              : name + " doesn't have this room: they need the same " + file + " as you, the newest one.";
      break;
    case Why::kOld:
      s = you ? "Your " + file + " is too old for online play: install the newest one, the same as the other player's."
              : name + "'s " + file + " is too old for online play: they need the newest one, the same as yours.";
      break;
    case Why::kChanged:
      s = you ? "Your files of this room were changed or are damaged: install the newest " + file + " again."
              : name + "'s files of this room were changed or are damaged: they need to install the newest " + file + " again.";
      break;
    case Why::kVersion:
      s = you ? "Your " + file + " is an older one: install the newest, the same as the other player's."
              : name + "'s " + file + " is an older one: they need the newest, the same as yours.";
      break;
    // (which of the three it is stands in the log)
    case Why::kDisc:
    case Why::kOwnFiles:
    case Why::kDifferent:
      s = (you ? std::string("Your") : name + "'s") + " room isn't the same as the host's: everyone needs the same " + file + ", the newest one.";
      break;
    case Why::kSilent: break;
    case Why::kBlocked: s = (you ? std::string("Your") : name + "'s") + " game can't put this room's file in place (is the drive full?)."; break;
    case Why::kSwitch: s = "Rooms from mods don't work yet between a Switch and a PC or phone."; break;
    case Why::kPhone: s = "Rooms from mods don't work yet between a phone or tablet and a PC."; break;
    case Why::kTwoPhones: s = "Rooms from mods don't work yet between two phones or tablets."; break;
    case Why::kDevice: s = "Rooms from mods don't work yet between these two devices."; break;
    case Why::kNoAnswer: s = (you ? std::string("Your") : name + "'s") + " game gave no answer about this room."; break;
  }
  return s + (access ? " The match is played without backstage access." : " The match is played in " + area + " instead.");
}

}  // namespace svr2011::rooms
