// A connection to the online server from the console, http or https (Mbed TLS): Report a problem (nx_report.cpp) and online
// play (src/online_net.cpp). The certificate and the server's name are always checked. No game code in here, so
// tests/reporttest can run it on its own.
#pragma once

#include <cstddef>
#include <memory>
#include <string>

namespace nx_net {

struct Url {
  bool https = false;
  std::string host, path;  // path: without a / at its end
  int port = 80;
};
bool ParseUrl(std::string url, Url& u);

// One thread at a time (one of its own may write while another object is read: each has its own state).
class Connection {
 public:
  Connection();
  ~Connection();
  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;

  // game_dir: where a test build finds nx_test_ca.pem, a private server's own certificate. A release build never reads it.
  bool Open(const Url& u, const std::string& game_dir, std::string& why, bool no_delay = false);
  bool Write(const void* p, size_t n);
  int Read(void* p, size_t n);  // bytes; 0: the server ended it; below 0: broken, or nothing for 30 seconds
  // Up to the end of the answer (the server closes: Connection: close). False: broken off, or more than `most`.
  bool ReadAll(std::string& out, size_t most = 1u << 20);

 private:
  struct Tls;
  bool StartTls(const Url& u, const std::string& game_dir, std::string& why);
  int fd_ = -1;
  std::unique_ptr<Tls> tls_;
  bool tls_on_ = false;
};

}  // namespace nx_net
