// WWE SmackDown vs. Raw 2011 - a backstage mod's room in an online match (online_rooms.h).
//
// Test aids: SVR2011_TEST_ONLINE_ROOM=1, on every game of the test: any room counts as agreed (without a lobby's answer). SVR2011_TEST_ROOM_PICK=
// <a row's name>: CREATE SESSION starts on that room (online_rules.cpp). SVR2011_TEST_ROOM_STATUS=missing | old | changed | checking | version |
// disc | files | other: this game tells the lobby that about its room, whatever it has. SVR2011_TEST_PLACE_FAIL (arena_mods.cpp): the room's file
// can't be put in place here. SVR2011_TEST_ROOM_PLATFORM=0 | 1 | 2: this game says that it is a PC | a Switch | an Android device.
// SVR2011_TEST_ROOM_ANY_DEVICE=1, on the host: rooms with every device, for the matches that are to show it (online_rooms_core.h Proven).
#include "online_rooms.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string_view>
#include <thread>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/thread.h>

#include "arena_mods.h"
#include "backstage_choice.h"
#include "online_access.h"
#include "backstage_match.h"
#include "fps_overlay.h"
#include "online_chat.h"
#include "online_rooms_core.h"
#include "online_rules.h"
#include "p2p.h"
#include "util.h"

namespace svr2011 {
namespace {

using namespace rooms;
int64_t TimeMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

constexpr uint32_t kProperty = 0x1000F00A;    // the session's room (RoomNumber), beside PORT RULES' BACKSTAGE; 0 or none: the game's own area
constexpr uint32_t kBackstageMode = 9;        // (online_rules.cpp kBackstage)
constexpr uint32_t kAccessMode = 11;          // (... kAccess: backstage access from the ring, the set is the choice, backstage_choice.h)

uint64_t Me() {
  static const uint64_t x = std::strtoull(rex::cvar::Query<std::string>("online_xuid").c_str(), nullptr, 16);
  return x;
}

// A row's id for the network: "<id= of its package>/<its folder>"; pack: the package's name= (its id without one), for the lobby's line.
std::string RowId(const BackstageRow& row, std::string* pack) {
  const auto name = [](const std::filesystem::path& p) {
    const auto u = p.filename().u8string();
    return std::string(u.begin(), u.end());
  };
  const bool in_package = row.folder.parent_path().filename() == "rows";
  const auto package = in_package ? row.folder.parent_path().parent_path() : row.folder;
  std::string id, title;
  std::ifstream in(package / "manifest.txt", std::ios::binary);
  for (std::string l; std::getline(in, l);)
    if (l.rfind("id=", 0) == 0) id = l.substr(3);
    else if (l.rfind("name=", 0) == 0) title = l.substr(5);
  for (std::string* s : {&id, &title})
    while (!s->empty() && (s->back() == '\r' || s->back() == ' ')) s->pop_back();
  if (id.empty()) id = name(package);
  *pack = PackName(title.empty() ? id : title);
  return id + "/" + name(row.folder);
}

struct Row {
  std::string id, pack;
  uint32_t number = 0;
};
const std::vector<Row>& Rows() {  // (as BackstageRows, which is there before anything here runs)
  static const std::vector<Row> rows = [] {
    std::vector<Row> out;
    for (const auto& r : BackstageRows()) {
      Row n;
      if (r.hctp > 0) n.id = RowId(r, &n.pack), n.number = RoomNumber(n.id);
      out.push_back(std::move(n));
    }
    return out;
  }();
  return rows;
}
int RowOf(uint32_t number) {
  const auto& rows = Rows();
  for (size_t i = 0; number && i < rows.size(); ++i)
    if (rows[i].number == number) return int(i);
  return -1;
}

Status StatusOf(int row) {
  Status s;
  if (row < 0) return s;
  const RoomValue v = BackstageRoomValue(BackstageModsRoot(), BackstageRows()[size_t(row)].folder);
  s.files = v.files == RoomFiles::kReady     ? Files::kReady
            : v.files == RoomFiles::kChecking ? Files::kChecking
            : v.files == RoomFiles::kOld      ? Files::kOld
                                              : Files::kChanged;
  s.value = v.value, s.content = v.content, s.disc = v.disc, s.own = v.own;
  return s;
}

Platform MyPlatform() {
  static const std::string test = Env("SVR2011_TEST_ROOM_PLATFORM");
  if (!test.empty()) return Platform(std::atoi(test.c_str()));
#if defined(__SWITCH__)
  return Platform::kSwitch;
#elif defined(__ANDROID__)
  return Platform::kAndroid;
#else
  return Platform::kPc;
#endif
}

Status MyStatus(uint32_t number) {
  Status s = StatusOf(RowOf(number));
  s.platform = MyPlatform();
  static const std::string test = Env("SVR2011_TEST_ROOM_STATUS");
  if (test.empty()) return s;
  if (test == "missing") return {Files::kNone, "", "", "", "", s.platform};
  if (test == "checking") return {Files::kChecking, "", "", "", "", s.platform};
  if (test == "old") return {Files::kOld, "", "", "", "", s.platform};
  if (test == "changed") return {Files::kChanged, "", "", "", "", s.platform};
  s.value = "00000000000000000000000000000000";
  if (test == "version") s.content = "0";
  if (test == "disc") s.disc = "0000000000000000";
  if (test == "files") s.own = "0000000000000000";
  return s;
}

// The session's room, and the game's own area it has beside it (0: none) - or the backstage access it is for (0: the match is played there).
uint32_t SessionRoom(int* area = nullptr, int* access = nullptr) {
  const auto rules = PortRules();
  if (!rules || (*rules >> 16 != kBackstageMode && (*rules >> 16 != kAccessMode || !OnlineAccessOffered()))) return 0;
  const bool from_ring = *rules >> 16 == kAccessMode;
  if (area) *area = from_ring ? -1 : int(*rules & 0xFF);  // (the area; over it 6-MAN's kind, online_rules.cpp)
  if (access) *access = from_ring ? int(*rules & 0xFFFF) : 0;
  return P2PSessionProperty(kProperty).value_or(0);
}

std::mutex g_mutex;
std::condition_variable g_wake;  // (something to tell the lobby at once)
bool g_tell = false;

struct Lobby {
  uint64_t session = 0;
  uint32_t room = 0;
  int area = 0;
  int access = 0;     // (the choice of backstage access it is for; 0: the match is played there)
  bool host = false;
  std::string label;  // the room's name (a player without it: as the host calls it)
  std::string pack;   // the mod it is from, as the host has it
  Status mine;
  Verdict verdict;      // the host's decision, here or as it came
  uint32_t number = 0;  // ... its number
  uint64_t took = 0;    // (a player) the word this game has taken
  uint64_t echo = 0;    // ... and the count of the host's last message it has heard
  Host h;               // (the host)
  std::map<uint64_t, std::string> names;
  std::map<uint64_t, uint64_t> counts;           // each one's last message
  std::string said;                              // the CHAT's line
  std::set<std::pair<Why, uint64_t>> noticed;    // what stood on the screen as a notice: each reason and player once in a lobby
} g_lobby;

std::atomic<bool> g_agreed{false};
std::atomic<bool> g_started{false};  // (from the match's start until the lobby is made again: nothing of the lobby's puts a file in place any more)
std::atomic<uint32_t> g_agreed_room{0};
std::atomic<int> g_agreed_access{0};  // (backstage access: this match's choice)

// The room's file in the backstage arena's place while the lobby still talks, before this game says that it is ready: a game that can't (a full
// drive, a file held by another program) would play another room than the others. A thread of its own: the first time, a phone without hard links
// copies every arena.
constexpr int kBackstageArena = 78;
std::mutex g_place_mutex;           // (held while a file is put there or taken away; never taken with g_mutex held)
std::string g_lobby_file;           // (under it: the file the lobby put there, until a match starts in it)
std::atomic<bool> g_placing{false};
std::atomic<int> g_place_failed{-1};  // (the row)
std::atomic<int64_t> g_place_failed_at{0};

void RoomOut() {
  std::lock_guard lock(g_place_mutex);
  if (g_agreed || g_lobby_file.empty()) return;  // (a match in it: arena_mods.cpp's row then, put back with it)
  if (ArenaFileNow(kBackstageArena) == g_lobby_file) {
    RedirectArena(kBackstageArena, g_active_row < 0 ? "" : BackstageRows()[size_t(g_active_row)].file);
    REXLOG_INFO("online rooms: the room of the lobby isn't played - its file is out again");
  }
  g_lobby_file.clear();
}

// kReady: it is in place. kChecking: being put there. kBlocked: it can't be (tried again after 10 s).
Files RoomIn(int row) {
  if (g_placing) return g_place_failed == row ? Files::kBlocked : Files::kChecking;  // (a new try: the answer stays a no until it has worked)
  if (g_place_failed == row && TimeMs() - g_place_failed_at < 10000) return Files::kBlocked;
  const std::string file = BackstageRows()[size_t(row)].file;
  {
    std::lock_guard lock(g_place_mutex);
    if (ArenaFileNow(kBackstageArena) == file) return g_lobby_file = file, Files::kReady;
  }
  g_placing = true;
  std::thread([row, file] {
    bool in;
    {
      std::lock_guard lock(g_place_mutex);
      in = g_started || RedirectArena(kBackstageArena, file);
      if (in && !g_started) g_lobby_file = file;
    }
    g_place_failed_at = TimeMs(), g_place_failed = in ? -1 : row;
    g_placing = false;
    {
      std::lock_guard lock(g_mutex);
      g_tell = true;
    }
    g_wake.notify_one();
  }).detach();
  return g_place_failed == row ? Files::kBlocked : Files::kChecking;
}

// (under g_mutex)
std::string NameOf(uint64_t who) {
  if (who == Me()) return "";
  const auto it = g_lobby.names.find(who);
  return it != g_lobby.names.end() && !it->second.empty() ? it->second : "A player";
}
std::string LineNow() { return Line(g_lobby.verdict, NameOf(g_lobby.verdict.who), OnlineAreaName(g_lobby.area), g_lobby.access != 0, g_lobby.pack); }

void Say() {  // (under g_mutex: a decision, once in the CHAT and the log)
  const std::string line = LineNow();
  if (g_lobby.verdict.why == Why::kWaiting || !g_lobby.number || line == g_lobby.said) return;
  g_lobby.said = line;
  REXLOG_INFO("online rooms: {} ({:08X}, answer {}, word {:016X}, reason {}): {}", g_lobby.label, g_lobby.room, g_lobby.number, g_lobby.verdict.word,
              int(g_lobby.verdict.why), line);
  OnlineChatShow("", g_lobby.label + ": " + line);
  // (not in the room: also as a notice, once. The CHAT isn't the tab a lobby opens with, so its line went unread [30 Dec, a real lobby's pictures])
  if (g_lobby.verdict.why != Why::kAgreed && g_lobby.noticed.emplace(g_lobby.verdict.why, g_lobby.verdict.who).second)
    ShowNotice(g_lobby.label + ": " + line, 8.0f);
}

// Once a second, and when there is something to answer.
void Turn() {
  const P2PLobby lobby = P2PMatchLobby();
  int area = 0, access = 0;
  const uint32_t room = lobby.in ? SessionRoom(&area, &access) : 0;
  Status mine = MyStatus(room);
  // (in a match the answer, and the file, stay as they are; out of the session for a moment and in again: the file stays too)
  static int64_t in_at = 0;
  if (lobby.in) in_at = TimeMs();
  if (room && OnlineLobbySeenWithin(1500) && !g_started) {
    if (access || mine.files != Files::kReady) RoomOut();
    else if (const Files f = RoomIn(RowOf(room)); f != Files::kReady) mine.files = f;
  } else if (!room && !g_placing && (lobby.in || TimeMs() - in_at > 5000)) {
    RoomOut();
  }
  std::vector<uint8_t> out;
  {
    std::lock_guard lock(g_mutex);
    // (out of the session for a moment and in again: what this game has taken stays with it - the host may not have seen it gone)
    if (!lobby.in) return;
    if (g_lobby.session != (room ? lobby.session : 0) || g_lobby.room != room) {
      g_lobby = {};
      if (room) {
        g_lobby.session = lobby.session, g_lobby.room = room, g_lobby.access = access;
        const int row = RowOf(room);
        g_lobby.label = access ? OnlineAccessName(access) : row >= 0 ? OnlineRoomName(row) : "BACKSTAGE ROOM";
        if (lobby.host && row >= 0) g_lobby.pack = Rows()[size_t(row)].pack;
        REXLOG_INFO("online rooms: session {:016X} plays room {:08X} ({})", lobby.session, room, row >= 0 ? Rows()[size_t(row)].id : "not installed here");
      }
    }
    if (!room || !OnlineLobbySeenWithin(1500)) return;  // (a match runs: its answer stays as it is)
    Lobby& l = g_lobby;
    l.area = area, l.host = lobby.host;
    if (!g_started) l.mine = mine;
    const auto gone = [&](uint64_t x) { return std::find(lobby.members.begin(), lobby.members.end(), x) == lobby.members.end(); };
    std::erase_if(l.names, [&](const auto& e) { return gone(e.first); });
    if (l.host) {
      l.h.me = Me(), l.h.session = l.session, l.h.room = l.room;
      static const bool any = EnvFlag("SVR2011_TEST_ROOM_ANY_DEVICE");
      if (any) l.h.proven = {true, true, true};
      l.h.Turn(lobby.members, l.mine, TimeMs(), OnlineLobbyStarting());
      l.verdict = l.h.verdict, l.number = l.h.number;
      if (lobby.members.size() >= 2) Say();
    }
    if (lobby.members.size() < 2) return;
    // (from the clock: a game started again in the same session doesn't count from the beginning)
    static uint64_t count = uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    Message m;
    m.session = l.session, m.from = Me(), m.count = ++count, m.host = l.host, m.name = rex::cvar::Query<std::string>("online_name");
    m.room = l.room, m.label = l.host ? l.label : "", m.pack = l.host ? l.pack : "", m.status = l.mine;
    m.took = l.host ? l.verdict.word : l.took, m.number = l.number;
    if (l.host) m.verdict = l.verdict, l.h.Sent(m.count, TimeMs());
    else m.echo = l.echo;
    out = Write(kOnlineRoomMessage, m);
  }
  P2PSendMods(out);
}

void Loop() {
  rex::thread::set_current_thread_name("online rooms");
  for (;;) {
    {
      std::unique_lock lock(g_mutex);
      g_wake.wait_for(lock, std::chrono::seconds(1), [] { return g_tell; });
      g_tell = false;
    }
    // (the rooms' values: begun when the player goes online, so they are there when a session is made or joined)
    if (static bool begun = false; !begun && P2POnlineMode()) begun = true, (void)BackstageRoomValue(BackstageModsRoot(), BackstageRows().front().folder);
    Turn();
  }
}

}  // namespace

bool OnlineRoomAgreed() {
  static const bool test = EnvFlag("SVR2011_TEST_ONLINE_ROOM");
  return test || OnlineRoomStands();  // (this session's: not the room of one played before)
}

void InstallOnlineRooms() {
  if (!rex::cvar::Query<bool>("online_enabled")) return;
  std::thread([] {
    if (!BackstageRows().empty()) return Loop();
    // (none installed: a session's room is still named, and the host told that it isn't here)
    for (;;) {
      std::unique_lock lock(g_mutex);
      g_wake.wait_for(lock, std::chrono::seconds(1), [] { return g_tell; });
      g_tell = false;
      lock.unlock();
      Turn();
    }
  }).detach();
}

std::string OnlineRoomName(int row) {
  if (row < 0 || size_t(row) >= BackstageRows().size()) return "";
  const BackstageRow& r = BackstageRows()[size_t(row)];
  const std::string family = !r.menu.empty() ? r.menu : r.hctp >= 30 && r.hctp < 40 ? "HCTP" : r.hctp >= 100 && r.hctp < 200 ? "SYM" : "ROOM";
  return Upper(family + ": " + r.label);
}

OnlineRoomOffer OnlineRoomsToHost(bool more_than_two) {
  constexpr size_t kStartsForAll = 15;  // (match_types.cpp kHctpStarts: 2 + 3 + 4 + 6 people)
  OnlineRoomOffer out;
  if (!rex::cvar::Query<bool>("online_enabled")) return out;
  size_t checking = 0, again = 0;
  for (size_t i = 0; i < BackstageRows().size(); ++i) {
    const BackstageRow& r = BackstageRows()[i];
    if (r.hctp <= 0 || r.area < 0 || r.area >= 7 || (more_than_two && r.starts.size() != kStartsForAll)) continue;
    const Status s = StatusOf(int(i));
    if (s.files == Files::kReady && !s.value.empty()) out.rows.push_back(int(i));
    else ++(s.files == Files::kChecking ? checking : again);
  }
  if (checking) out.note = "Your backstage rooms are being checked...";
  else if (again)
    out.note = fmt::format("{} of your backstage rooms can't be played online: install the newest file of these rooms.", again);
  return out;
}

void OnlineRoomPick(int row) {
  const uint32_t number = row >= 0 && size_t(row) < Rows().size() ? Rows()[size_t(row)].number : 0;
  P2PSetHostProperty(kProperty, number);
  if (number) REXLOG_INFO("online rooms: {} picked ({}, {:08X})", OnlineRoomName(row), Rows()[size_t(row)].id, number);
}

bool OnlineRoomLobby(std::string* name, std::string* line) {
  std::lock_guard lock(g_mutex);
  if (!g_lobby.room) return false;
  *name = g_lobby.label;
  *line = LineNow();
  return true;
}

bool OnlineRoomMayStart(std::string* why) {
  std::lock_guard lock(g_mutex);
  Lobby& l = g_lobby;
  if (!SessionRoom()) return true;
  const P2PLobby lobby = P2PMatchLobby();
  if (!l.room || !l.host || l.session != lobby.session) return *why = "the backstage room is still being checked", false;
  uint64_t who = 0;
  if (l.h.MayStart(lobby.members, TimeMs(), OnlineLobbyStarting(), &who)) return true;
  *why = l.verdict.why != Why::kWaiting && l.verdict.why != Why::kSilent && who != Me() ? NameOf(who) + "'s game hasn't taken the answer about the backstage room yet"
         : l.verdict.why == Why::kSilent ? NameOf(who) + "'s game doesn't answer about the backstage room (they can leave and join again)"
         : who == Me()                  ? "your backstage room is still being checked"
                                        : NameOf(who) + "'s backstage room is still being checked";
  return false;
}

std::string OnlineAccessName(int choice) {
  const char* label = BackstageChoiceLabel(choice);
  return label ? std::string("BACKSTAGE ACCESS: ") + label : "BACKSTAGE ACCESS";
}

void OnlineRoomLobbyMade() {
  g_started = false;
  g_agreed_access = 0;
  if (g_agreed.exchange(false)) REXLOG_INFO("online rooms: back in the lobby - the room of the last match is no longer agreed");
  g_agreed_room = 0;
}

void OnlineRoomMatchStart() {
  g_started = true;
  int access = 0;
  const uint32_t room = SessionRoom(nullptr, &access);
  int row = -1;
  if (room) {
    std::lock_guard lock(g_mutex);
    const Lobby& l = g_lobby;
    const uint64_t word = l.host ? l.h.started_word : l.took;
    if (l.room == room && l.session == P2PMatchLobby().session && word) row = RowOf(room);  // (word: only ever one that fits this game's room)
    REXLOG_INFO("online rooms: the match starts {} (room {:08X}, word {:016X} of answer {})",
                access ? (row >= 0 ? "with " : "without ") + l.label : row >= 0 ? "in " + l.label : "in the game's own " + OnlineAreaName(l.area), room, word, l.number);
  }
  // (at the ring, with the way backstage: its rooms come with the arena's file, BackstageChoiceAtLoad)
  g_agreed_access = row >= 0 && row == BackstageChoiceRow(access) ? access : 0;
  if (access) row = -1;
  g_agreed = row >= 0, g_agreed_room = row >= 0 ? room : 0;
  if (row < 0) return RoomOut();
  std::lock_guard lock(g_place_mutex);  // (nothing of the lobby's still puts a file there)
  g_lobby_file.clear();
  if (UseBackstageRow(row)) return;
  // (it was in place when the lobby agreed. The set-up both games compare names no room then: the difference is told, not silent)
  g_agreed = false, g_agreed_room = 0;
  REXLOG_WARN("online rooms: the room's file was in place in the lobby and isn't any more - this game can't play in it");
}

int OnlineRoomAccess() { return g_agreed_access.load(); }

bool OnlineRoomStands() { return g_agreed.load() && SessionRoom() == g_agreed_room.load(); }

std::string OnlineRoomSetup() {
  const uint32_t room = g_agreed_room.load();
  if (const int access = g_agreed_access.load()) return fmt::format(", access {}", access);
  return room ? fmt::format(", room {:08X}", room) : std::string();
}

void OnlineRoomMessage(const uint8_t* data, size_t size) {
  Message m;
  if (!Read(data, size, &m) || m.from == Me()) return;
  const P2PLobby lobby = P2PMatchLobby();
  if (!lobby.in || m.session != lobby.session || std::find(lobby.members.begin(), lobby.members.end(), m.from) == lobby.members.end()) return;
  std::lock_guard lock(g_mutex);
  Lobby& l = g_lobby;
  if (l.session != m.session || l.room != m.room) return;  // (this game's own turn hasn't come to the session yet: the next one is taken)
  if (uint64_t& last = l.counts[m.from]; m.count <= last) return;
  else last = m.count;
  l.names[m.from] = m.name;
  if (l.host) {
    if (m.host) return;
    Player& p = l.h.others[m.from];
    const Player was = p;
    p.status = m.status, p.known = true, p.took = m.took, p.seen = m.number, p.heard = l.h.SentAt(m.echo);
    if (!was.known || !(was.status == p.status)) g_tell = true;
  } else if (m.host) {
    if (!OnlineLobbySeenWithin(1500)) return;  // (while the lobby shows only: the answer a match was started with stays)
    l.echo = m.count;
    if (RowOf(l.room) < 0 && !m.label.empty()) l.label = m.label;
    l.pack = m.pack;
    const bool other = m.number != l.number, news = other || !(m.verdict == l.verdict);
    l.verdict = m.verdict, l.number = m.number;
    if (other) l.took = Take(l.session, l.room, l.mine, m.verdict.word);  // (once for each answer: what was confirmed to the host stays)
    Say();
    g_tell |= news;
  }
  if (g_tell) g_wake.notify_one();
}

}  // namespace svr2011
