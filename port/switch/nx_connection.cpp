// See nx_connection.h.

#include "nx_connection.h"

#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <switch.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <mutex>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

namespace nx_net {
namespace {

constexpr int kTimeoutSeconds = 30;

// The roots of the public server's certificates (Let's Encrypt).
const char kRoots[] =
    "-----BEGIN CERTIFICATE-----\n"
    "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\n"
    "-----END CERTIFICATE-----\n"
    "-----BEGIN CERTIFICATE-----\n"
    "MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw\n"
    "CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg\n"
    "R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00\n"
    "MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT\n"
    "ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw\n"
    "EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW\n"
    "+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9\n"
    "ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T\n"
    "AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI\n"
    "zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW\n"
    "tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1\n"
    "/q4AaOeMSQ+2b1tbFfLn\n"
    "-----END CERTIFICATE-----\n";

int RandomBytes(void*, unsigned char* out, size_t n) {
  randomGet(out, n);
  return 0;
}

int BioSend(void* ctx, const unsigned char* p, size_t n) {
  const ssize_t r = send(*static_cast<int*>(ctx), p, n, 0);
  return r < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : int(r);
}
int BioRecv(void* ctx, unsigned char* p, size_t n) {
  const ssize_t r = recv(*static_cast<int*>(ctx), p, n, 0);
  return r < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : int(r);
}

#if !defined(SVR_NX_REPORTS_LIVE)
bool ReadText(const std::string& path, std::string& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char buf[1024];
  for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) out.append(buf, n);
  std::fclose(f);
  return !out.empty();
}
#endif

}  // namespace

bool ParseUrl(std::string url, Url& u) {
  if (url.rfind("https://", 0) == 0) {
    u.https = true, u.port = 443;
    url = url.substr(8);
  } else if (url.rfind("http://", 0) == 0) {
    url = url.substr(7);
  } else if (url.find("://") != std::string::npos) {
    return false;
  }
  const size_t slash = url.find('/');
  u.path = slash == std::string::npos ? "" : url.substr(slash);
  while (!u.path.empty() && u.path.back() == '/') u.path.pop_back();
  std::string host = url.substr(0, slash);
  const size_t colon = host.rfind(':');
  if (colon != std::string::npos) {
    u.port = std::atoi(host.c_str() + colon + 1);
    host.resize(colon);
  }
  u.host = host;
  return !host.empty() && u.port > 0 && u.port < 65536;
}

struct Connection::Tls {
  mbedtls_ssl_context ssl;
  mbedtls_ssl_config conf;
  mbedtls_x509_crt roots;
  mbedtls_ctr_drbg_context drbg;
};

Connection::Connection() = default;

Connection::~Connection() {
  if (tls_on_) mbedtls_ssl_close_notify(&tls_->ssl);
  if (fd_ >= 0) close(fd_);
  if (tls_) {
    mbedtls_ssl_free(&tls_->ssl);
    mbedtls_ssl_config_free(&tls_->conf);
    mbedtls_x509_crt_free(&tls_->roots);
    mbedtls_ctr_drbg_free(&tls_->drbg);
  }
}

bool Connection::Open(const Url& u, const std::string& game_dir, std::string& why, bool no_delay) {
  addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* found = nullptr;
  char port[16];
  std::snprintf(port, sizeof port, "%d", u.port);
  if (getaddrinfo(u.host.c_str(), port, &hints, &found) != 0 || !found) {
    why = "Can't find the server. Is the console connected to the internet?";
    return false;
  }
  fd_ = socket(AF_INET, SOCK_STREAM, 0);
  if (fd_ >= 0) {
    timeval t = {kTimeoutSeconds, 0};
    setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
    const int one = 1;
    if (no_delay) setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  }
  const bool connected = fd_ >= 0 && connect(fd_, found->ai_addr, found->ai_addrlen) == 0;
  freeaddrinfo(found);
  if (!connected) {
    why = "Can't reach the server. Is the console connected to the internet?";
    return false;
  }
  return !u.https || StartTls(u, game_dir, why);
}

bool Connection::Write(const void* p, size_t n) {
  const char* c = static_cast<const char*>(p);
  while (n) {
    const int w = tls_on_ ? mbedtls_ssl_write(&tls_->ssl, reinterpret_cast<const unsigned char*>(c), n)
                          : int(send(fd_, c, n, 0));
    if (w <= 0) return false;
    c += w, n -= size_t(w);
  }
  return true;
}

int Connection::Read(void* p, size_t n) {
  if (!tls_on_) return int(recv(fd_, p, n, 0));
  const int r = mbedtls_ssl_read(&tls_->ssl, static_cast<unsigned char*>(p), n);
  // (0: closed without TLS's own goodbye - somebody may have cut it, so not a clean end)
  return r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ? 0 : r == 0 ? -1 : r;
}

bool Connection::ReadAll(std::string& out, size_t most) {
  char buf[4096];
  while (out.size() < most) {
    const int r = Read(buf, sizeof buf);
    if (r <= 0) return r == 0;
    out.append(buf, size_t(r));
  }
  return false;
}

bool Connection::StartTls(const Url& u, const std::string& game_dir, std::string& why) {
  tls_ = std::make_unique<Tls>();
  mbedtls_ssl_init(&tls_->ssl);
  mbedtls_ssl_config_init(&tls_->conf);
  mbedtls_x509_crt_init(&tls_->roots);
  mbedtls_ctr_drbg_init(&tls_->drbg);
  // (Mbed TLS builds its AES tables at the first use, without a lock of its own)
  static std::mutex setup;
  std::unique_lock lock(setup);
  bool good = mbedtls_ctr_drbg_seed(&tls_->drbg, RandomBytes, nullptr, nullptr, 0) == 0 &&
              mbedtls_x509_crt_parse(&tls_->roots, reinterpret_cast<const unsigned char*>(kRoots), sizeof kRoots) == 0;
#if !defined(SVR_NX_REPORTS_LIVE)
  // A test build: a private server's own certificate, from the SD card. Never read by a release build.
  std::string test_ca;
  if (good && ReadText(game_dir + "/nx_test_ca.pem", test_ca)) {
    test_ca.push_back('\0');
    good = mbedtls_x509_crt_parse(&tls_->roots, reinterpret_cast<const unsigned char*>(test_ca.data()), test_ca.size()) == 0;
  }
#else
  (void)game_dir;
#endif
  good = good &&
         mbedtls_ssl_config_defaults(&tls_->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                     MBEDTLS_SSL_PRESET_DEFAULT) == 0;
  if (!good) {
    why = "Secure connection: the setup failed.";
    return false;
  }
  mbedtls_ssl_conf_authmode(&tls_->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
  mbedtls_ssl_conf_ca_chain(&tls_->conf, &tls_->roots, nullptr);
  mbedtls_ssl_conf_rng(&tls_->conf, mbedtls_ctr_drbg_random, &tls_->drbg);
  good = mbedtls_ssl_setup(&tls_->ssl, &tls_->conf) == 0 && mbedtls_ssl_set_hostname(&tls_->ssl, u.host.c_str()) == 0;
  if (!good) {
    why = "Secure connection: the setup failed.";
    return false;
  }
  lock.unlock();
  mbedtls_ssl_set_bio(&tls_->ssl, &fd_, BioSend, BioRecv, nullptr);
  const int r = mbedtls_ssl_handshake(&tls_->ssl);
  if (r != 0) {
    const uint32_t flags = mbedtls_ssl_get_verify_result(&tls_->ssl);
    char s[160];
    if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && (flags & (MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE)))
      std::snprintf(s, sizeof s, "The server's certificate looks out of date. Is the console's clock right?");
    else
      std::snprintf(s, sizeof s, "Secure connection failed (error -0x%04X, certificate flags 0x%X).", unsigned(-r), unsigned(flags));
    why = s;
    return false;
  }
  tls_on_ = true;
  return true;
}

}  // namespace nx_net
