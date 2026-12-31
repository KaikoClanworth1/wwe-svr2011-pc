// nx_connection.cpp against server.py (a private server on this PC): sdmc:/SvR2011_connecttest/result.txt.
// On the console or in Eden. servers.txt there: the good server's port, the one with another name, the one with an unknown
// certificate, one per line; nx_test_ca.pem beside it. Nothing about a server is built in, and never the public one.
#include <switch.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "../../nx_connection.h"

extern "C" void userAppInit(void) {
  SocketInitConfig config = *socketGetDefaultInitConfig();
  config.num_bsd_sessions = 12;
  if (R_FAILED(socketInitialize(&config))) socketInitializeDefault();
}
extern "C" void userAppExit(void) { socketExit(); }

static const std::string kDir = "/SvR2011_connecttest";
static FILE* g_log = nullptr;
static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& more = {}) {
  std::fprintf(g_log, "%s  %s %s\n", ok ? "PASS" : "FAIL", what, more.c_str());
  std::fflush(g_log);
  if (!ok) ++g_fail;
}

static bool Get(const std::string& url, std::string& raw, std::string& why) {
  nx_net::Url u;
  nx_net::Connection c;
  if (!nx_net::ParseUrl(url, u) || !c.Open(u, kDir, why)) return false;
  const std::string head = "GET " + u.path + " HTTP/1.0\r\nHost: " + u.host + "\r\n\r\n";
  return c.Write(head.data(), head.size()) && c.ReadAll(raw, 32u << 20);
}

int main() {
  g_log = std::fopen((kDir + "/result.txt").c_str(), "w");
  if (!g_log) return 1;
  std::ifstream in(kDir + "/servers.txt");
  std::string good, other_name, unknown;
  in >> good >> other_name >> unknown;
  std::string raw, why;

  Check(Get(good + "/hello", raw, why) && raw.find("hello from the test") != std::string::npos, "https with the test certificate", why);
  raw.clear(), why.clear();
  Check(!Get(other_name + "/hello", raw, why) && raw.empty(), "a certificate for another name is refused:", why);
  raw.clear(), why.clear();
  Check(!Get(unknown + "/hello", raw, why) && raw.empty(), "an unknown certificate is refused:", why);
  raw.clear(), why.clear();
  bool ok = Get(good + "/big", raw, why);
  const size_t at = raw.find("\r\n\r\n");
  ok = ok && at != std::string::npos && raw.size() - at - 4 == (6u << 20);
  for (size_t i = at + 4; ok && i < raw.size(); ++i) ok = uint8_t(raw[i]) == uint8_t((i - at - 4) * 7);
  Check(ok, "6 MB whole and right", std::to_string(raw.size()));
  raw.clear();
  Check(!Get(good + "/cut", raw, why), "an answer cut off without TLS's goodbye isn't a clean end", std::to_string(raw.size()));

  // As the match relay: one connection that only reads and one that only writes, at the same time, for 20 seconds.
  {
    nx_net::Url u;
    nx_net::Connection down, up;
    nx_net::ParseUrl(good, u);
    const std::string get = "GET /down HTTP/1.0\r\nHost: t\r\n\r\n";
    const std::string post = "POST /up HTTP/1.1\r\nHost: t\r\nTransfer-Encoding: chunked\r\n\r\n";
    bool opened = down.Open(u, kDir, why, true) && down.Write(get.data(), get.size()) && up.Open(u, kDir, why, true) &&
                  up.Write(post.data(), post.size());
    std::atomic<size_t> got{0};
    std::atomic<bool> right{true};
    std::thread reader([&] {
      std::string head;
      char buf[4096];
      size_t skip = std::string::npos;
      for (int n; (n = down.Read(buf, sizeof buf)) > 0;) {
        const char* p = buf;
        if (skip == std::string::npos) {
          head.append(buf, size_t(n));
          skip = head.find("\r\n\r\n");
          if (skip == std::string::npos) continue;
          head.erase(0, skip + 4);
          p = head.data(), n = int(head.size());
        }
        for (int i = 0; i < n; ++i) right = right && p[i] == char('a' + (got + size_t(i)) % 26);
        got += size_t(n);
      }
    });
    size_t sent = 0;
    for (int k = 0; opened && k < 1200; ++k) {  // (60 a second, 100 bytes)
      std::string chunk = "64\r\n";
      for (int i = 0; i < 100; ++i) chunk += char('a' + (sent + size_t(i)) % 26);
      chunk += "\r\n";
      if (!up.Write(chunk.data(), chunk.size())) break;
      sent += 100;
      svcSleepThread(16'666'667);
    }
    up.Write("0\r\n\r\n", 5);
    reader.join();
    Check(opened && sent == 120000 && got == sent && right, "both ways at once, 1,200 packets, in order",
          std::to_string(sent) + " sent, " + std::to_string(got.load()) + " back " + why);
  }
  // Several at once (each thread its own), as the overlay, the relay and the pictures do.
  {
    std::atomic<int> fine{0};
    std::vector<std::thread> t;
    for (int k = 0; k < 4; ++k)
      t.emplace_back([&] {
        for (int i = 0; i < 5; ++i) {
          std::string body, reason;
          fine += Get(good + "/hello", body, reason) && body.find("hello from the test") != std::string::npos;
        }
      });
    for (auto& x : t) x.join();
    Check(fine == 20, "20 requests on 4 threads", std::to_string(fine.load()));
  }
  std::fprintf(g_log, "done, %d failed\n", g_fail);
  std::fclose(g_log);
  return 0;
}
