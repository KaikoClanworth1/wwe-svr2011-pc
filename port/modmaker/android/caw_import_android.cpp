// The Mod Maker on Android: a Created Superstar read out of a save (launcher/caw_import.c and stfs.c, the launcher's
// own code, compiled here as they are). They are Windows C files: their file calls go to the stand-ins of
// compat/windows.h, and since they take paths apart at the backslash, the paths are handed to them with
// backslashes; every stand-in takes either slash.
#include <string>

#include "windows.h"  // (compat/)
#include "shlobj.h"

extern "C" {
#include "../../launcher/stfs.h"
}
#include "win_wformat.h"
#define caw_import caw_import_windows_paths
#include "../../launcher/caw_import.h"
#include "../../launcher/caw_import.c"
#undef caw_import

extern "C" int caw_import(const WCHAR* src, const WCHAR* saves, WCHAR* name, size_t name_n, CawLogo** logos, int* n_logos, WCHAR* err,
                          size_t err_n) {
  std::wstring a = src ? src : L"", b = saves ? saves : L"";
  for (wchar_t& c : a)
    if (c == L'/') c = L'\\';
  for (wchar_t& c : b)
    if (c == L'/') c = L'\\';
  return caw_import_windows_paths(a.c_str(), b.c_str(), name, name_n, logos, n_logos, err, err_n);
}
