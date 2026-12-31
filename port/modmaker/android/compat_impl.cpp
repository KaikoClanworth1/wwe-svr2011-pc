// The Mod Maker on Android: the small Win32 stand-ins of compat/windows.h that need no window (the rest is in
// shell.cpp, with the window).
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <string>

#include "windows.h"  // (compat/)

BOOL SetEnvironmentVariableW(const wchar_t* name, const wchar_t* value) {
  const std::string n = mm_compat::Utf8(name);
  if (!value) return unsetenv(n.c_str()) == 0;
  std::string v = mm_compat::Utf8(value);
  if (n == "PATH")  // (the pages join folders with ';' as Windows does)
    for (char& c : v)
      if (c == ';') c = ':';
  return setenv(n.c_str(), v.c_str(), 1) == 0;
}

DWORD GetEnvironmentVariableW(const wchar_t* name, wchar_t* out, DWORD size) {
  const wchar_t* v = _wgetenv(name);
  if (!v) return 0;
  const size_t n = std::wcslen(v);
  if (n + 1 > size) return DWORD(n + 1);  // (as Win32: the size needed when it does not fit)
  std::wmemcpy(out, v, n + 1);
  return DWORD(n);
}

DWORD GetCurrentProcessId() { return DWORD(getpid()); }

DWORD GetFileAttributesW(const char* path) {
  struct stat st;
  if (lstat(path, &st) != 0) return INVALID_FILE_ATTRIBUTES;
  DWORD attr = 0;
  if (S_ISLNK(st.st_mode)) {
    attr |= FILE_ATTRIBUTE_REPARSE_POINT;
    struct stat target;
    if (stat(path, &target) == 0 && S_ISDIR(target.st_mode)) attr |= FILE_ATTRIBUTE_DIRECTORY;
  } else if (S_ISDIR(st.st_mode)) {
    attr |= FILE_ATTRIBUTE_DIRECTORY;
  }
  return attr ? attr : 0x80u;  // (FILE_ATTRIBUTE_NORMAL)
}

DWORD GetFileAttributesW(const wchar_t* path) {
  std::string p = mm_compat::Utf8(path);  // (either slash: the launcher's C files ask with backslashes)
  for (char& c : p)
    if (c == '\\') c = '/';
  return GetFileAttributesW(p.c_str());
}

// ---- text (UTF-8 <-> UTF-32)
int WideCharToMultiByte(UINT, DWORD, const wchar_t* in, int in_len, char* out, int out_size, const char*, BOOL*) {
  const size_t n = in_len < 0 ? std::wcslen(in) + 1 : size_t(in_len);
  int made = 0;
  for (size_t i = 0; i < n; ++i) {
    uint32_t c = uint32_t(in[i]);
    if (c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) c = 0xFFFD;
    char b[4];
    int len;
    if (c < 0x80) b[0] = char(c), len = 1;
    else if (c < 0x800) b[0] = char(0xC0 | (c >> 6)), b[1] = char(0x80 | (c & 63)), len = 2;
    else if (c < 0x10000) b[0] = char(0xE0 | (c >> 12)), b[1] = char(0x80 | ((c >> 6) & 63)), b[2] = char(0x80 | (c & 63)), len = 3;
    else b[0] = char(0xF0 | (c >> 18)), b[1] = char(0x80 | ((c >> 12) & 63)), b[2] = char(0x80 | ((c >> 6) & 63)), b[3] = char(0x80 | (c & 63)), len = 4;
    if (out_size > 0) {
      if (made + len > out_size) return 0;
      std::memcpy(out + made, b, size_t(len));
    }
    made += len;
  }
  return made;
}

int MultiByteToWideChar(UINT, DWORD, const char* in, int in_len, wchar_t* out, int out_size) {
  const size_t n = in_len < 0 ? std::strlen(in) + 1 : size_t(in_len);
  int made = 0;
  for (size_t i = 0; i < n;) {
    const uint8_t b = uint8_t(in[i]);
    uint32_t c = 0xFFFD;
    size_t len = 1;
    if (b < 0x80) c = b;
    else if ((b & 0xE0) == 0xC0) len = 2, c = b & 0x1F;
    else if ((b & 0xF0) == 0xE0) len = 3, c = b & 0x0F;
    else if ((b & 0xF8) == 0xF0) len = 4, c = b & 0x07;
    if (len > 1) {
      if (i + len > n) c = 0xFFFD, len = 1;
      else
        for (size_t k = 1; k < len; ++k) {
          if ((uint8_t(in[i + k]) & 0xC0) != 0x80) { c = 0xFFFD, len = 1; break; }
          c = (c << 6) | (uint8_t(in[i + k]) & 63);
        }
    }
    if (out_size > 0) {
      if (made >= out_size) return 0;
      out[made] = wchar_t(c);
    }
    ++made;
    i += len;
  }
  return made;
}

// ---- files
#include <cerrno>
#include <cstdio>

DWORD GetLastError() { return DWORD(errno); }
BOOL MoveFileExW(const char* from, const char* to, DWORD) { return std::rename(from, to) == 0; }
BOOL MoveFileExW(const wchar_t* from, const wchar_t* to, DWORD) {
  // (either slash, as every other file stand-in: the launcher's C files build their paths with backslashes - seen
  // on the A51, 30 Dec 2026: the CAW import wrote its file and could not rename it into place)
  std::string a = mm_compat::Utf8(from), b = mm_compat::Utf8(to);
  for (char& c : a)
    if (c == '\\') c = '/';
  for (char& c : b)
    if (c == '\\') c = '/';
  return std::rename(a.c_str(), b.c_str()) == 0;
}
void CoTaskMemFree(void* p) { std::free(p); }

// ---- text, the environment, time (here, not in shell.cpp: the svrmod program uses them too, without a window)
#include <chrono>
#include <thread>

namespace mm_compat {

std::string Utf8(const wchar_t* w) {
  std::string out;
  if (!w) return out;
  for (; *w; ++w) {
    const uint32_t c = uint32_t(*w);
    if (c < 0x80) {
      out += char(c);
    } else if (c < 0x800) {
      out += char(0xC0 | (c >> 6));
      out += char(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out += char(0xE0 | (c >> 12));
      out += char(0x80 | ((c >> 6) & 0x3F));
      out += char(0x80 | (c & 0x3F));
    } else {
      out += char(0xF0 | (c >> 18));
      out += char(0x80 | ((c >> 12) & 0x3F));
      out += char(0x80 | ((c >> 6) & 0x3F));
      out += char(0x80 | (c & 0x3F));
    }
  }
  return out;
}

}  // namespace mm_compat

const wchar_t* _wgetenv(const wchar_t* name) {
  static thread_local std::wstring value;
  const char* v = std::getenv(mm_compat::Utf8(name).c_str());
  if (!v) return nullptr;
  value.clear();
  // (UTF-8 -> UTF-32)
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(v); *p;) {
    uint32_t c = *p++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more) c &= 0x3F >> more;
    while (more-- && *p) c = (c << 6) | (*p++ & 0x3F);
    value += wchar_t(c);
  }
  return value.c_str();
}

void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

uint64_t GetTickCount64() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch()).count());
}
