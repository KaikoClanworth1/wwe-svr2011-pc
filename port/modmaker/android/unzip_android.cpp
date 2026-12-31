// The Mod Maker on Android: launcher/unzip.h (reading a .svrmod / .zip) without Win32 - the same rules as
// launcher/unzip.c (stored and deflated entries, no zip64, no encryption, nothing written outside the target
// folder), the inflating done by Android's own zlib.
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "windows.h"  // (compat/: mm_compat::Utf8)

extern "C" {
#include "../../launcher/unzip.h"
}

namespace {

uint32_t Rd16(const uint8_t* p) { return p[0] | (p[1] << 8); }
uint32_t Rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }

struct Mapped {
  const uint8_t* z = nullptr;
  size_t n = 0;
  explicit Mapped(const wchar_t* file) {
    const int fd = open(mm_compat::Utf8(file).c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size >= 22 && uint64_t(st.st_size) <= 0xFFFFFFFFull) {
      void* p = mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
      if (p != MAP_FAILED) z = static_cast<const uint8_t*>(p), n = size_t(st.st_size);
    }
    close(fd);
  }
  ~Mapped() {
    if (z) munmap(const_cast<uint8_t*>(z), n);
  }
  // The end of central directory record (after it, a comment of up to 64 KB).
  const uint8_t* Eocd() const {
    if (!z) return nullptr;
    for (size_t i = n - 22;; --i) {
      if (Rd32(z + i) == 0x06054b50) return z + i;
      if (i == 0 || n - i > 22 + 65535) return nullptr;
    }
  }
};

bool WriteAll(const std::filesystem::path& path, const uint8_t* data, size_t n) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = n == 0 || std::fwrite(data, 1, n, f) == n;
  return std::fclose(f) == 0 && ok;
}

}  // namespace

extern "C" int unzip_inflate(const unsigned char* in, size_t in_len, unsigned char* out, size_t out_len) {
  z_stream s = {};
  if (inflateInit2(&s, -15) != Z_OK) return 0;  // (raw deflate, as a zip entry holds it)
  s.next_in = const_cast<Bytef*>(in);
  s.avail_in = uInt(in_len);
  s.next_out = out;
  s.avail_out = uInt(out_len);
  const int r = inflate(&s, Z_FINISH);
  const bool ok = r == Z_STREAM_END && s.total_out == out_len;
  inflateEnd(&s);
  return ok ? 1 : 0;
}

extern "C" long long unzip_total(const wchar_t* zip) {
  const Mapped m(zip);
  const uint8_t* e = m.Eocd();
  if (!e) return -1;
  long long total = 0;
  uint32_t left = Rd16(e + 10);
  for (size_t at = Rd32(e + 16); left > 0 && at + 46 <= m.n && Rd32(m.z + at) == 0x02014b50; --left) {
    total += Rd32(m.z + at + 24);
    at += 46 + Rd16(m.z + at + 28) + Rd16(m.z + at + 30) + Rd16(m.z + at + 32);
  }
  return total;
}

extern "C" int unzip_file(const wchar_t* zip, const wchar_t* to) {
  namespace fs = std::filesystem;
  const Mapped m(zip);
  const uint8_t* e = m.Eocd();
  if (!e) return 0;
  const fs::path root = mm_compat::Utf8(to);
  const uint32_t count = Rd16(e + 10);
  size_t cd = Rd32(e + 16);
  std::error_code ec;
  for (uint32_t entry = 0; entry < count; ++entry) {
    const uint8_t* c = m.z + cd;
    if (cd + 46 > m.n || Rd32(c) != 0x02014b50) return 0;
    const uint32_t flags = Rd16(c + 8), method = Rd16(c + 10), csize = Rd32(c + 20), usize = Rd32(c + 24);
    const uint32_t nlen = Rd16(c + 28), xlen = Rd16(c + 30), clen = Rd16(c + 32), loff = Rd32(c + 42);
    if (nlen == 0 || nlen >= 260 || cd + 46 + nlen > m.n || (flags & 1)) return 0;  // (or encrypted)
    std::string name(reinterpret_cast<const char*>(c + 46), nlen);
    cd += 46 + nlen + xlen + clen;
    for (char& ch : name)
      if (ch == '\\') ch = '/';
    // Nothing outside `to`.
    if (name[0] == '/' || name.find(':') != std::string::npos || name == ".." || name.find("../") != std::string::npos ||
        (name.size() >= 3 && name.compare(name.size() - 3, 3, "/..") == 0) || name.find('\0') != std::string::npos)
      return 0;
    const fs::path path = root / fs::u8path(name);
    if (name.back() == '/') {  // a folder
      fs::create_directories(path, ec);
      continue;
    }
    fs::create_directories(path.parent_path(), ec);
    if (size_t(loff) + 30 > m.n || Rd32(m.z + loff) != 0x04034b50) return 0;
    const size_t data = size_t(loff) + 30 + Rd16(m.z + loff + 26) + Rd16(m.z + loff + 28);
    if (data + csize > m.n) return 0;
    if (method == 0 && csize == usize) {
      if (!WriteAll(path, m.z + data, usize)) return 0;
    } else if (method == 8) {
      std::vector<uint8_t> out(usize ? usize : 1);
      if (!unzip_inflate(m.z + data, csize, out.data(), usize) || !WriteAll(path, out.data(), usize)) return 0;
    } else {
      return 0;  // another method (or zip64)
    }
  }
  return 1;
}
