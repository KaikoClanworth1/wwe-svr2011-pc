// The Mod Maker on Android: Windows' wide text formatting for the launcher's own C files compiled here as they are
// (caw_import.c, stfs.c). In a wide format Windows reads %s and %c as WIDE and %S as narrow; everywhere else %s is
// narrow. Without this those files built every path from the first letter only (seen on the A51, 30 Dec 2026: the
// CAW import looked for its save in "\"). Included after compat/windows.h and before the C file.
#pragma once
#include <cstdarg>
#include <cwchar>
#include <string>

inline std::wstring mm_win_wide_format(const wchar_t* fmt) {
  std::wstring out;
  for (const wchar_t* p = fmt; *p; ++p) {
    if (*p != L'%') { out += *p; continue; }
    if (p[1] == L'%') { out += L"%%"; ++p; continue; }
    out += *p++;
    while (*p && std::wcschr(L"-+ #0123456789.*", *p)) out += *p++;  // flags, width, precision
    const bool sized = *p && std::wcschr(L"hlLqjzt", *p);
    while (*p && std::wcschr(L"hlLqjzt", *p)) out += *p++;           // a size already given: kept
    if (!*p) break;
    if (!sized && (*p == L's' || *p == L'c')) out += L'l', out += *p;
    else if (!sized && *p == L'S') out += L's';
    else if (!sized && *p == L'C') out += L'c';
    else out += *p;
  }
  return out;
}
inline int mm_swprintf_s(wchar_t* dst, size_t size, const wchar_t* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vswprintf(dst, size, mm_win_wide_format(fmt).c_str(), ap);
  va_end(ap);
  if (n < 0 && size) dst[size - 1] = 0;
  return n;
}
#define swprintf_s mm_swprintf_s
