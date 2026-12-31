// The Blender link: see blender_link.h and docs/BLENDER_COMPANION.md.
#include <winsock2.h>
#include <ws2tcpip.h>

#include "blender_link.h"

#include <bcrypt.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

#include "app.h"
#include "room_import.h"
#include "tool_run.h"

namespace blender_link {

using namespace mm;

namespace {

constexpr int kFirstPort = 47611, kPorts = 10;
constexpr uint32_t kFrameMax = 1 << 20;  // a frame is a small JSON text: files stay on disk
constexpr int kTries = 3;                // wrong proofs before the listener stops answering for kLockSeconds
constexpr int kLockSeconds = 30;
constexpr int kPairSeconds = 10;         // the whole pairing, from the connection
constexpr int kFrameSeconds = 15;        // a frame begun and not finished
using Clock = std::chrono::steady_clock;

std::mutex g_m;  // everything below
std::map<std::string, Handler> g_handlers;
std::thread g_thread;
std::atomic<bool> g_stop{false}, g_open{false}, g_paired{false};
SOCKET g_client = INVALID_SOCKET;
int g_port = 0, g_fixed_port = 0, g_fails = 0, g_next_id = 1, g_next_job = 1;
std::string g_code, g_session, g_peer;  // (g_peer: what the add-on said it is, for the popup)
// A Blender the Mod Maker starts itself gets a long random secret (32 bytes) in place of the six characters: for one
// pairing, within two minutes.
std::string g_launch;
Clock::time_point g_launch_until;
Clock::time_point g_locked_until;
std::map<int, std::function<void(bool, const Json&)>> g_waiting;  // our requests Blender has not answered yet
struct Later {
  std::string name, args;
  Clock::time_point until;
};
std::vector<Later> g_later;  // SendWhenPaired
std::vector<std::function<std::wstring()>> g_in_use;  // InUse

// ---- small pieces

std::string Hex(const uint8_t* d, size_t n) {
  static const char* k = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) s += k[d[i] >> 4], s += k[d[i] & 15];
  return s;
}

std::string RandomHex(size_t bytes) {
  std::vector<uint8_t> b(bytes);
  BCryptGenRandom(nullptr, b.data(), ULONG(b.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  return Hex(b.data(), b.size());
}

// Six characters that can't be mistaken for each other when read off the screen.
std::string NewCode() {
  static const char kSet[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";  // 31
  std::string c;
  while (c.size() < 6) {
    uint8_t b = 0;
    BCryptGenRandom(nullptr, &b, 1, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (b < 31 * 8) c += kSet[b % 31];
  }
  return c;
}

std::string HmacSha256(const std::string& key, const std::string& text) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE h = nullptr;
  uint8_t out[32] = {};
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0) return "";
  bool ok = BCryptCreateHash(alg, &h, nullptr, 0, PUCHAR(key.data()), ULONG(key.size()), 0) >= 0 &&
            BCryptHashData(h, PUCHAR(text.data()), ULONG(text.size()), 0) >= 0 && BCryptFinishHash(h, out, sizeof out, 0) >= 0;
  if (h) BCryptDestroyHash(h);
  BCryptCloseAlgorithmProvider(alg, 0);
  return ok ? Hex(out, sizeof out) : "";
}

bool SameText(const std::string& a, const std::string& b) {  // (no early way out: the time says nothing)
  if (a.size() != b.size() || a.empty()) return false;
  unsigned char d = 0;
  for (size_t i = 0; i < a.size(); ++i) d |= static_cast<unsigned char>(a[i] ^ b[i]);
  return d == 0;
}

fs::path LinkDir() { return g_game.empty() ? fs::path() : fs::path(g_game) / L"Mods" / L".convert" / L"blender_link"; }

void ClearJobs();
int JobNumber(const std::string& n) { return std::atoi(n.c_str() + n.find('_') + 1); }

bool JobNameOk(const std::string& n) {  // <letters>_<digits>, nothing else
  const size_t u = n.find('_');
  if (u == std::string::npos || u == 0 || u + 1 >= n.size() || n.size() > 40) return false;
  for (size_t i = 0; i < n.size(); ++i)
    if (i < u ? !(n[i] >= 'a' && n[i] <= 'z') : i > u ? !(n[i] >= '0' && n[i] <= '9') : false) return false;
  return true;
}

// ---- frames: "SVRL" + length (big-endian u32) + JSON

bool SendAll(SOCKET s, const char* d, size_t n) {
  while (n) {
    const int k = send(s, d, int(std::min<size_t>(n, 1 << 16)), 0);
    if (k <= 0) return false;
    d += k, n -= size_t(k);
  }
  return true;
}

bool SendFrame(SOCKET s, const std::string& json) {  // (g_m held, or the socket not shared yet)
  if (s == INVALID_SOCKET || json.size() > kFrameMax) return false;
  const uint32_t n = uint32_t(json.size());
  const char head[8] = {'S', 'V', 'R', 'L', char(n >> 24), char(n >> 16), char(n >> 8), char(n)};
  return SendAll(s, head, 8) && SendAll(s, json.data(), json.size());
}

// 1 a frame, 0 nothing within the wait, -1 closed / not ours
int ReadFrame(SOCKET s, std::string& buf, std::string& json, int wait_ms) {
  for (;;) {
    if (buf.size() >= 4 && std::memcmp(buf.data(), "SVRL", 4) != 0) return -1;  // (a browser's "GET " / "POST" ends here)
    if (buf.size() < 4 && !buf.empty() && std::memcmp(buf.data(), "SVRL", buf.size()) != 0) return -1;
    if (buf.size() >= 8) {
      const auto* u = reinterpret_cast<const uint8_t*>(buf.data());
      const uint32_t n = uint32_t(u[4]) << 24 | uint32_t(u[5]) << 16 | uint32_t(u[6]) << 8 | u[7];
      if (n > kFrameMax) return -1;
      if (buf.size() >= 8 + size_t(n)) {
        json = buf.substr(8, n), buf.erase(0, 8 + size_t(n));
        return 1;
      }
    }
    fd_set r;
    FD_ZERO(&r);
    FD_SET(s, &r);
    timeval tv = {wait_ms / 1000, (wait_ms % 1000) * 1000};
    if (select(0, &r, nullptr, nullptr, &tv) <= 0) return 0;
    char tmp[8192];
    const int k = recv(s, tmp, sizeof tmp, 0);
    if (k <= 0) return -1;
    buf.append(tmp, size_t(k));
  }
}

std::string ReplyText(int id, const Reply& r) {
  std::string t = "{\"id\":" + std::to_string(id) + ",\"ok\":" + (r.ok ? "true" : "false");
  if (!r.ok) t += ",\"error\":" + Quote(r.error.empty() ? "It did not work." : r.error);
  if (!r.fields.empty()) t += "," + r.fields;
  return t + "}";
}

void Answer(int id, const Reply& r) {
  std::lock_guard lock(g_m);
  if (g_paired) SendFrame(g_client, ReplyText(id, r));
}

// ---- one connection

void Dispatch(int id, const std::string& name, const Json& args) {
  Handler h;
  {
    std::lock_guard lock(g_m);
    if (const auto it = g_handlers.find(name); it != g_handlers.end()) h = it->second;
  }
  if (!h) return Answer(id, {false, "", "This Mod Maker does not know the request \"" + name + "\"."});
  Request rq{name, args, L""};
  if (const std::string job = args["job"].Str(); !job.empty()) {
    std::error_code ec;
    if (!JobNameOk(job) || !fs::is_directory(LinkDir() / Wide(job), ec)) return Answer(id, {false, "", "That job is not known."});
    rq.job = (LinkDir() / Wide(job)).wstring();
  }
  OnUiThread([h, rq, id] { h(rq, [id](Reply r) { Answer(id, r); }); });
}

void Serve(SOCKET c, SOCKET listener) {
  std::string buf, text, server_nonce, client_nonce, session;
  bool paired = false;
  const auto start = Clock::now();
  auto half_since = start;  // (when the bytes waiting in buf began to wait)
  while (!g_stop) {
    // a second Blender while one is here: told so, not served
    fd_set r;
    FD_ZERO(&r);
    FD_SET(listener, &r);
    timeval none = {0, 0};
    if (select(0, &r, nullptr, nullptr, &none) > 0) {
      if (const SOCKET other = accept(listener, nullptr, nullptr); other != INVALID_SOCKET) closesocket(other);
    }
    const bool had = !buf.empty();
    const int got = ReadFrame(c, buf, text, 250);
    if (got < 0) break;
    if (!paired && Clock::now() - start > std::chrono::seconds(kPairSeconds)) break;  // (nobody waits on a stranger)
    if (buf.empty() || !had) half_since = Clock::now();
    if (got == 0) {
      if (!buf.empty() && Clock::now() - half_since > std::chrono::seconds(kFrameSeconds)) break;  // (half a frame, then silence)
      continue;
    }
    Json j;
    if (!ParseJson(text, j) || j.type != Json::Type::kObject) break;
    const int id = j["id"].Int();
    const std::string name = j["req"].Str();
    if (!paired) {
      // only the two steps of the pairing, in order; anything else ends the connection
      if (name == "hello" && server_nonce.empty() && j["args"]["nonce"].Str().size() >= 16 && j["args"]["nonce"].Str().size() <= 128) {
        client_nonce = j["args"]["nonce"].Str(), server_nonce = RandomHex(16);
        {
          std::lock_guard lock(g_m);
          g_peer = j["args"]["blender"].Str().substr(0, 40);
        }
        if (!SendFrame(c, "{\"id\":" + std::to_string(id) + ",\"ok\":true,\"nonce\":\"" + server_nonce + "\",\"app\":\"SvR2011 Mod Maker\",\"protocol\":1}")) break;
        continue;
      }
      if (name == "auth" && !server_nonce.empty()) {
        // Blender proves first (label "blender"); only then does the Mod Maker prove (label "modmaker"), so neither
        // answer can be sent back as the other's. The key: the code on screen, or a started Blender's own secret.
        std::string code, launch;
        {
          std::lock_guard lock(g_m);
          code = g_code;
          if (Clock::now() < g_launch_until) launch = g_launch;
        }
        const std::string said = j["args"]["proof"].Str(), text2 = "blender:" + server_nonce + ":" + client_nonce;
        const bool by_launch = !launch.empty() && SameText(said, HmacSha256(launch, text2));
        if (by_launch) {
          code = launch;
          std::lock_guard lock(g_m);
          g_launch.clear();  // (once)
        }
        if (!by_launch && !SameText(said, HmacSha256(code, text2))) {
          {
            std::lock_guard lock(g_m);
            if (++g_fails >= kTries) g_locked_until = Clock::now() + std::chrono::seconds(kLockSeconds), g_fails = 0;
          }
          SendFrame(c, ReplyText(id, {false, "", "The code is not the one the Mod Maker shows."}));
          OnUiThread([] { Status("Blender link: a program tried to connect with the wrong code."); });
          break;
        }
        session = RandomHex(16);
        if (!SendFrame(c, "{\"id\":" + std::to_string(id) + ",\"ok\":true,\"proof\":\"" + HmacSha256(code, "modmaker:" + client_nonce + ":" + server_nonce) +
                              "\",\"session\":\"" + session + "\"}"))
          break;
        {
          std::lock_guard lock(g_m);
          g_client = c, g_session = session, g_fails = 0;
          g_paired = paired = true;
        }
        OnUiThread([] { Status("Blender is connected."); });
        continue;
      }
      break;
    }
    if (!SameText(j["session"].Str(), session)) break;
    if (!name.empty()) {
      Dispatch(id, name, j["args"]);
    } else {  // an answer to one of ours
      std::function<void(bool, const Json&)> done;
      {
        std::lock_guard lock(g_m);
        if (const auto it = g_waiting.find(id); it != g_waiting.end()) done = std::move(it->second), g_waiting.erase(it);
      }
      if (done) OnUiThread([done, j] { done(j["ok"].Truthy(), j); });
    }
  }
  std::vector<std::function<void(bool, const Json&)>> lost;
  {
    std::lock_guard lock(g_m);
    g_client = INVALID_SOCKET, g_paired = false, g_session.clear(), g_peer.clear();
    for (auto& [id, fn] : g_waiting) lost.push_back(std::move(fn));
    g_waiting.clear();
  }
  closesocket(c);
  if (paired && !g_stop) OnUiThread([] { Status("Blender has disconnected."); });
  for (auto& fn : lost)
    if (fn) OnUiThread([fn] { fn(false, Json()); });
}

void Run() {
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
  SOCKET l = INVALID_SOCKET;
  int port = 0;
  for (int i = 0; i < (g_fixed_port ? 1 : kPorts) && l == INVALID_SOCKET; ++i) {
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) break;
    BOOL only = TRUE;  // (nobody else may share the port)
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&only), sizeof only);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this PC only: never INADDR_ANY
    a.sin_port = htons(u_short(port = g_fixed_port ? g_fixed_port : kFirstPort + i));
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && listen(s, 2) == 0) l = s;
    else closesocket(s);
  }
  if (l == INVALID_SOCKET) {
    OnUiThread([] { Status("Blender link: no free port on this PC (47611-47620). It stays off."); });
    WSACleanup();
    return;
  }
  {
    std::lock_guard lock(g_m);
    g_port = port;
  }
  g_open = true;
  while (!g_stop) {
    fd_set r;
    FD_ZERO(&r);
    FD_SET(l, &r);
    timeval tv = {0, 250000};
    if (select(0, &r, nullptr, nullptr, &tv) <= 0) continue;
    sockaddr_in from = {};
    int n = sizeof from;
    const SOCKET c = accept(l, reinterpret_cast<sockaddr*>(&from), &n);
    if (c == INVALID_SOCKET) continue;
    bool locked;
    {
      std::lock_guard lock(g_m);
      locked = Clock::now() < g_locked_until;
    }
    if (locked || from.sin_addr.s_addr != htonl(INADDR_LOOPBACK)) {  // (the second: belt and braces, the bind is loopback)
      closesocket(c);
      continue;
    }
    Serve(c, l);
  }
  closesocket(l);
  g_open = false;
  WSACleanup();
}

void Start() {
  if (g_thread.joinable()) return;
  {
    std::lock_guard lock(g_m);
    g_fixed_port = 0, g_code = NewCode();
    // test aid: SVR2011_TEST_BLENDER_LINK=<port>,<code> (a hidden run's own port and code)
    if (const char* t = std::getenv("SVR2011_TEST_BLENDER_LINK"); t && std::strchr(t, ','))
      g_fixed_port = std::atoi(t), g_code = std::strchr(t, ',') + 1;
  }
  g_stop = false;
  g_thread = std::thread(Run);
}

void Stop() {
  if (!g_thread.joinable()) return;
  g_stop = true;
  g_thread.join();
  std::lock_guard lock(g_m);
  g_code.clear(), g_port = 0, g_later.clear();
}

}  // namespace

std::string Quote(const std::string& s) {
  std::string o = "\"";
  for (const char ch : s) {
    const auto c = static_cast<unsigned char>(ch);
    if (c == '"' || c == '\\') o += '\\', o += ch;
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c < 0x20) {
      char b[8];
      std::snprintf(b, sizeof b, "\\u%04x", c);
      o += b;
    } else o += ch;
  }
  return o + "\"";
}

void On(const std::string& name, Handler h) {
  std::lock_guard lock(g_m);
  g_handlers[name] = std::move(h);
}

bool Send(const std::string& name, const std::string& args, std::function<void(bool, const Json&)> done) {
  std::lock_guard lock(g_m);
  if (!g_paired) return false;
  const int id = g_next_id++;
  if (!SendFrame(g_client, "{\"id\":" + std::to_string(id) + ",\"req\":" + Quote(name) + ",\"session\":\"" + g_session + "\",\"args\":" +
                               (args.empty() ? "{}" : args) + "}"))
    return false;
  if (done) g_waiting[id] = std::move(done);
  return true;
}

bool Listening() { return g_open; }
bool Paired() { return g_paired; }
int Port() {
  std::lock_guard lock(g_m);
  return g_port;
}
std::string Code() {
  std::lock_guard lock(g_m);
  return g_code;
}

std::wstring NewJob(const std::string& kind) {
  if (g_game.empty() || !JobNameOk(kind + "_1")) return L"";
  std::error_code ec;
  std::lock_guard lock(g_m);
  // (numbers only go up, past every folder that is there: the highest of a kind is its newest)
  for (const auto& e : fs::directory_iterator(LinkDir(), ec))
    if (const std::string n = Utf8(e.path().filename().wstring()); JobNameOk(n)) g_next_job = (std::max)(g_next_job, JobNumber(n) + 1);
  const fs::path dir = LinkDir() / Wide(kind + "_" + std::to_string(g_next_job++));
  if (!fs::create_directories(dir / L"before", ec)) return L"";
  ClearJobs();  // (the jobs before it of its kind are finished: only their kept copies stay)
  return dir.wstring();
}

std::string JobName(const std::wstring& job) { return Utf8(fs::path(job).filename().wstring()); }

std::wstring JobFile(const std::wstring& job, const std::string& rel) {
  if (job.empty() || rel.empty() || rel.size() > 200) return L"";
  const fs::path r = fs::path(Wide(rel)).lexically_normal();
  if (r.is_absolute() || r.has_root_name() || r.has_root_directory()) return L"";
  static const wchar_t* kDevices[] = {L"con", L"prn", L"aux", L"nul", L"conin$", L"conout$"};
  for (const auto& part : r) {
    std::wstring n = part.wstring();
    if (part == L".." || n.find(L':') != std::wstring::npos || n.find(L'~') != std::wstring::npos) return L"";  // (name:stream, 8.3 names)
    if (!n.empty() && (n.back() == L'.' || n.back() == L' ')) return L"";  // (Windows drops them: another name)
    n = n.substr(0, n.find(L'.'));
    for (auto& ch : n) ch = wchar_t(towlower(ch));
    for (const wchar_t* d : kDevices)
      if (n == d) return L"";
    if (n.size() == 4 && (n.rfind(L"com", 0) == 0 || n.rfind(L"lpt", 0) == 0) && n[3] >= L'0' && n[3] <= L'9') return L"";
  }
  // where it really is (links and junctions followed) must still be inside the job folder
  std::error_code ec;
  const fs::path root = fs::canonical(job, ec);
  if (ec) return L"";
  const fs::path real = fs::weakly_canonical(fs::path(job) / r, ec);
  if (ec) return L"";
  const std::wstring a = root.wstring() + L"\\", b = real.wstring();
  if (b.size() <= a.size() || _wcsnicmp(a.c_str(), b.c_str(), a.size()) != 0) return L"";
  return real.wstring();
}

namespace {
// What finished jobs leave: the newest job of each kind stays whole (Blender may still have it open); of the older
// ones everything but their before\ (the copies Send back kept) is removed, and a job with nothing kept goes whole.
void ClearJobs() {
  std::error_code ec;
  const fs::path dir = LinkDir();
  if (dir.empty() || !fs::is_directory(dir, ec)) return;
  std::map<std::string, int> newest;  // kind -> its highest number
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (const std::string n = Utf8(e.path().filename().wstring()); JobNameOk(n)) {
      int& top = newest[n.substr(0, n.find('_'))];
      top = (std::max)(top, JobNumber(n));
    }
  // (the newest ARENA job that holds an arena Blender sent back - arena_edit_<n>.fbx - stays whole too: the next
  // Edit in Blender made a new job and emptied it, and the user's pasted stage, 33 MB of work, was gone from here)
  int newest_sent_arena = -1;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    const std::string n = Utf8(e.path().filename().wstring());
    if (!e.is_directory(ec) || !JobNameOk(n) || n.rfind("arena_", 0) != 0) continue;
    for (const auto& f : fs::directory_iterator(e.path(), ec))
      if (const std::wstring fn = f.path().filename().wstring(); fn.rfind(L"arena_edit_", 0) == 0 && f.path().extension() == L".fbx")
        newest_sent_arena = (std::max)(newest_sent_arena, JobNumber(n));
  }
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    const std::string n = Utf8(e.path().filename().wstring());
    if (!e.is_directory(ec) || e.is_symlink(ec) || !JobNameOk(n) || JobNumber(n) == newest[n.substr(0, n.find('_'))]) continue;
    if (n.rfind("arena_", 0) == 0 && JobNumber(n) == newest_sent_arena) continue;
    bool used = false;  // (a page's model is still a file in it: the Superstar page's FBX from an earlier Send back)
    for (const auto& fn : g_in_use)
      if (const fs::path f = fn(); !f.empty() && f.parent_path() == e.path()) used = true;
    // (a superstar model Blender sent back - model_<n>.fbx - may be a saved project's FBX, or the one its entrance-only
    // parts come from: no page of THIS run need have it open - another Mod Maker window, or the project not opened yet.
    // Such a folder goes only by the player's own "Delete them" in the Blender button's popup.)
    for (const auto& f : fs::directory_iterator(e.path(), ec))
      if (const std::wstring fn = f.path().filename().wstring(); fn.rfind(L"model_", 0) == 0 && f.path().extension() == L".fbx") used = true;
    if (used) continue;
    bool kept = false;
    for (const auto& f : fs::directory_iterator(e.path(), ec)) {
      if (f.path().filename() == L"before" && f.is_directory(ec) && !fs::is_empty(f.path(), ec)) kept = true;
      else fs::remove_all(f.path(), ec);
    }
    if (!kept) fs::remove_all(e.path(), ec);
  }
}

// The kept copies: how many bytes, in how many files.
uintmax_t KeptBytes(int& files) {
  std::error_code ec;
  uintmax_t n = 0;
  files = 0;
  const fs::path dir = LinkDir();
  if (dir.empty() || !fs::is_directory(dir, ec)) return 0;
  for (const auto& e : fs::recursive_directory_iterator(dir, ec))
    if (e.is_regular_file(ec)) n += e.file_size(ec), ++files;
  return n;
}
}  // namespace

bool StartBlender(std::string& why, const std::wstring& blend_file) {
  if (Paired()) return true;
  if (!Listening()) return why = "Switch Blender integration on first (Settings, or the Blender button, at the top right).", false;
  std::wstring exe = BlenderExe();
  if (exe.empty()) return why = "Blender was not found on this PC. It is a free program from blender.org.", false;
  std::error_code ec;
  // (blender.exe shows a console window; the launcher beside it does not)
  // test aid SVR2011_TEST_BLENDER_OPEN=<more command line>: Blender starts in background mode, with no window at all,
  // and the text goes after the start script (a hidden run's own test script). Its process id goes into the log.
  const char* test_open = std::getenv("SVR2011_TEST_BLENDER_OPEN");
  if (const fs::path l = fs::path(exe).parent_path() / L"blender-launcher.exe"; !test_open && fs::is_regular_file(l, ec)) exe = l.wstring();
  const fs::path start = fs::path(ToolsDir()) / L"blender_addon" / L"start_session.py";
  if (!fs::is_regular_file(start, ec)) return why = "The add-on is missing from the Mod Maker's tools folder (blender_addon).", false;
  // the port and the code go to this one process, in its environment
  std::wstring env;
  if (wchar_t* e = GetEnvironmentStringsW()) {
    for (const wchar_t* p = e; *p; p += wcslen(p) + 1) env.append(p), env.push_back(L'\0');
    FreeEnvironmentStringsW(e);
  }
  env += L"SVR2011_LINK_PORT=" + std::to_wstring(Port()), env.push_back(L'\0');
  std::string secret = RandomHex(32);
  for (auto& ch : secret) ch = char(std::toupper(static_cast<unsigned char>(ch)));
  {
    std::lock_guard lock(g_m);
    g_launch = secret, g_launch_until = Clock::now() + std::chrono::minutes(2);
  }
  env += L"SVR2011_LINK_CODE=" + Wide(secret), env.push_back(L'\0');
  env.push_back(L'\0');
  std::wstring cmd = mm::Quote(exe) + (test_open ? L" -b --factory-startup" : L"") + (blend_file.empty() ? L"" : L" " + mm::Quote(blend_file)) +
                     L" --python " + mm::Quote(start.wstring()) + (test_open ? L" " + Wide(test_open) : L"");
  STARTUPINFOW si = {sizeof si};
  PROCESS_INFORMATION pi = {};
  if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT | (test_open ? CREATE_NO_WINDOW : 0), env.data(), nullptr, &si, &pi))
    return why = "Blender could not be started.", false;
  if (test_open) Log("test: hidden Blender, pid " + std::to_string(pi.dwProcessId));
  CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
  Status("Blender is starting...");
  return true;
}

// false: it can't go (the link is off, no Blender on this PC...) and the status line says why.
bool SendWhenPaired(const std::string& name, const std::string& args) {
  if (Send(name, args)) return true;
  std::string why;
  if (!StartBlender(why)) return Status(why), false;
  std::lock_guard lock(g_m);
  g_later.push_back({name, args, Clock::now() + std::chrono::minutes(2)});
  return true;
}

namespace {
constexpr int kBlenderMajor = 5, kBlenderMinor = 2;  // the Blender the add-on was tried in: older ones are not taken
// The Pick button's deed (and the test aid's): the file is kept only when it is Blender 5.2 or newer. What to say.
std::string TakeBlenderExe(std::wstring exe) {
  std::error_code ec;
  if (Lower(FileName(exe)) == "blender-launcher.exe") exe = (fs::path(exe).parent_path() / L"blender.exe").wstring();  // (the same program, without its console)
  int major = 0, minor = 0;
  if (!fs::is_regular_file(exe, ec) || !BlenderVersion(exe, major, minor)) return "That file is not Blender. Pick blender.exe in the folder Blender is installed in.";
  if (major < kBlenderMajor || (major == kBlenderMajor && minor < kBlenderMinor))
    return "That is Blender " + std::to_string(major) + "." + std::to_string(minor) + ". The Mod Maker works with Blender 5.2 or newer: it is free at blender.org.";
  g_settings.blender_exe = exe;
  SaveSettings();
  return "";
}
}  // namespace

void Init() {
  // the two requests that belong to the link itself
  On("job.new", [](const Request& rq, std::function<void(Reply)> done) {
    const std::wstring job = NewJob(rq.args["kind"].Str());
    if (job.empty()) return done({false, "", "The Mod Maker has no game folder to work in yet (or its Mods folder can't be written to)."});
    done({true, "\"job\":" + Quote(JobName(job)) + ",\"folder\":" + Quote(Utf8(job)), ""});
  });
  On("status", [](const Request& rq, std::function<void(Reply)> done) {
    Status("Blender: " + rq.args["text"].Str().substr(0, 200));
    done({});
  });
  ClearJobs();
  // test aid SVR2011_TEST_BLENDER_EXE=<file>[|<file>...]: what Settings' Pick button does with each, said in the log
  if (const char* t = std::getenv("SVR2011_TEST_BLENDER_EXE")) {
    std::string all = t;
    for (size_t at = 0; at <= all.size();) {
      const size_t end = (std::min)(all.find('|', at), all.size());
      const std::string why = TakeBlenderExe(Wide(all.substr(at, end - at)));
      Log("test: blender exe " + all.substr(at, end - at) + ": " + (why.empty() ? "taken, BlenderExe() = " + Utf8(BlenderExe()) : why));
      at = end + 1;
    }
  }
  if (g_settings.blender_link || std::getenv("SVR2011_TEST_BLENDER_LINK")) Start();
}

void Shutdown() { Stop(); }

void Tick() {
  if (!Paired()) {
    std::lock_guard lock(g_m);
    std::erase_if(g_later, [](const Later& l) { return Clock::now() > l.until; });
    return;
  }
  std::vector<Later> now;
  {
    std::lock_guard lock(g_m);
    now.swap(g_later);
  }
  for (const auto& l : now) Send(l.name, l.args);
}

void InUse(std::function<std::wstring()> file) { g_in_use.push_back(std::move(file)); }

void SetOn(bool on) {
  g_settings.blender_link = on;
  SaveSettings();
  if (on) Start();
  else Stop();
}

void SettingsSection() {
  bool on = g_settings.blender_link;
  if (ImGui::Checkbox("Let Blender connect##settings", &on)) SetOn(on);
  ImGui::TextDisabled("For Launch in Blender and Send model to Blender on the Superstar page, Edit in Blender on the Arena page and the "
                      "weapon templates. Only Blender on this PC can connect; nothing goes to the internet.");
  // which Blender: the picked one, else the newest found (looked up when the window opens or the pick changes)
  static std::wstring shown_for = L"?", exe;
  static int major = 0, minor = 0;
  static bool is_blender = false;
  static std::string refused;
  if (ImGui::IsWindowAppearing() || shown_for != g_settings.blender_exe) {
    shown_for = g_settings.blender_exe;
    exe = BlenderExe();
    is_blender = !exe.empty() && BlenderVersion(exe, major, minor);
  }
  const bool picked = !g_settings.blender_exe.empty() && exe == g_settings.blender_exe;
  if (ImGui::Button("Pick blender.exe...")) {
    const COMDLG_FILTERSPEC spec[] = {{L"Blender (blender.exe)", L"blender*.exe"}};
    const std::wstring f = PickFile(false, L"blender.exe of Blender 5.2 or newer", spec, 1, nullptr, nullptr, exe.empty() ? std::wstring() : fs::path(exe).parent_path().wstring());
    if (!f.empty()) refused = TakeBlenderExe(f);
  }
  if (picked) {
    ImGui::SameLine();
    if (ImGui::Button("Find it for me")) g_settings.blender_exe.clear(), SaveSettings(), refused.clear();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Forget the picked file: the newest Blender installed on this PC is used.");
  }
  if (!refused.empty()) ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", refused.c_str());
  if (exe.empty()) {
    ImGui::TextColored(ImVec4(1, 0.8f, 0.35f, 1), "Blender was not found on this PC. Install it (free, blender.org) or pick its blender.exe.");
  } else {
    ImGui::Text("%s", picked ? "Picked:" : "Found:");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", Utf8(exe).c_str());
    if (!is_blender) ImGui::TextColored(ImVec4(1, 0.8f, 0.35f, 1), "Its version can't be read: Blender 5.2 or newer is needed.");
    else if (major < kBlenderMajor || (major == kBlenderMajor && minor < kBlenderMinor))
      ImGui::TextColored(ImVec4(1, 0.8f, 0.35f, 1), "It is Blender %d.%d: older than 5.2, it may not work. Pick a newer one.", major, minor);
    else ImGui::TextDisabled("Blender %d.%d", major, minor);
  }
}

void TopBarButton() {
  const bool paired = Paired();
  if (paired) ImGui::PushStyleColor(ImGuiCol_Button, kGood);
  if (ImGui::Button("Blender")) ImGui::OpenPopup("blender_link");
  if (paired) ImGui::PopStyleColor();
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip(paired ? "Blender is connected." : Listening() ? "The Blender link is on: waiting for Blender." : "Work together with Blender on this PC (off).");
  if (!ImGui::BeginPopup("blender_link")) return;
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 380 * g_scale);
  ImGui::TextUnformatted("With the SvR 2011 add-on, Blender and the Mod Maker pass models to each other: check and send a superstar, "
                         "edit an arena, replace a weapon's model.");
  ImGui::TextDisabled("Only programs on this PC can connect, and only with the code below. Nothing goes to the internet.");
  ImGui::PopTextWrapPos();
  ImGui::Separator();
  bool on = g_settings.blender_link;
  if (ImGui::Checkbox("Let Blender connect", &on)) SetOn(on);
  if (Listening()) {
    ImGui::Text("Code:  %s", Code().c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("(port %d)", Port());
    std::string who;
    {
      std::lock_guard lock(g_m);
      who = g_peer;
    }
    if (paired) ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.5f, 1), "Connected%s%s.", who.empty() ? "" : ": Blender ", who.c_str());
    else ImGui::TextDisabled("In Blender: the SvR 2011 tab at the side of the 3D view, Connect, type the code.");
    if (!paired && ImGui::Button("Open Blender")) {  // (started from here it needs no code and no installed add-on)
      std::string why;
      if (!StartBlender(why)) Status(why);
    }
    ImGui::SameLine();
  }
  // the copies Send back kept: where, how large, and the button that removes them (nothing else does)
  static uintmax_t kept = 0;
  static int kept_files = 0;
  if (ImGui::IsWindowAppearing()) kept = KeptBytes(kept_files);
  if (kept_files) {
    ImGui::Separator();
    ImGui::Text("Kept copies: %d file%s, %.1f MB", kept_files, kept_files == 1 ? "" : "s", double(kept) / 1048576.0);
    ImGui::TextDisabled("What Send back replaced, and the newest job of each kind: Mods\\.convert\\blender_link");
    if (ImGui::Button("Show them")) ShellOpen(LinkDir().wstring());
    ImGui::SameLine();
    if (ImGui::Button("Delete them")) ImGui::OpenPopup("blender_kept");
    if (ImGui::BeginPopup("blender_kept")) {
      ImGui::TextUnformatted("Delete every kept copy? This cannot be undone.");
      if (ImGui::Button("Delete")) {
        std::error_code ec;
        fs::remove_all(LinkDir(), ec);
        kept = KeptBytes(kept_files);
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button("Keep")) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    ImGui::Separator();
  }
  if (ImGui::Button("Show the add-on")) ShellOpen((fs::path(ToolsDir()) / L"blender_addon").wstring());
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("The folder with svr2011_companion.zip: in Blender, Edit > Preferences > Add-ons > Install from Disk.");
  ImGui::EndPopup();
}

}  // namespace blender_link
