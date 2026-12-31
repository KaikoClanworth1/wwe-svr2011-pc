// The Mod Maker on Android: the stand-ins of compat/ that need the app around them - the Win32 file dialogs over the
// touch file picker, the known folders, the temp folder, "open with its program".
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <string>

#include <SDL3/SDL.h>

#include "commdlg.h"  // (compat/)
#include "file_picker.h"
#include "shell.h"
#include "shlobj.h"
#include "windows.h"

namespace {

std::wstring Wide(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
  std::wstring w(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), n);
  return w;
}
std::string Narrow(const std::wstring& w) { return mm_compat::Utf8(w.c_str()); }

wchar_t* Dup(const std::wstring& w) {
  auto* p = static_cast<wchar_t*>(std::malloc((w.size() + 1) * sizeof(wchar_t)));
  std::wmemcpy(p, w.c_str(), w.size() + 1);
  return p;
}

BOOL Ofn(OPENFILENAMEW* ofn, bool save) {
  mm::android::PickOptions o;
  o.title = ofn->lpstrTitle ? Narrow(ofn->lpstrTitle) : (save ? "Save as" : "Open");
  // "name\0pattern\0name\0pattern\0\0": every pattern, joined
  for (const wchar_t* p = ofn->lpstrFilter; p && *p;) {
    p += std::wcslen(p) + 1;
    if (!*p) break;
    o.pattern += (o.pattern.empty() ? "" : ";") + Narrow(p);
    p += std::wcslen(p) + 1;
  }
  if (ofn->lpstrInitialDir) o.start = Narrow(ofn->lpstrInitialDir);
  if (ofn->lpstrFile && *ofn->lpstrFile) o.name = Narrow(ofn->lpstrFile);
  if (ofn->lpstrDefExt) o.extension = Narrow(ofn->lpstrDefExt);
  const std::wstring got = Wide(save ? mm::android::PickSave(o) : mm::android::PickOpen(o));
  if (got.empty() || !ofn->lpstrFile || got.size() + 1 > ofn->nMaxFile) return FALSE;
  std::wmemcpy(ofn->lpstrFile, got.c_str(), got.size() + 1);
  return TRUE;
}

}  // namespace

BOOL GetOpenFileNameW(OPENFILENAMEW* ofn) { return Ofn(ofn, false); }
BOOL GetSaveFileNameW(OPENFILENAMEW* ofn) { return Ofn(ofn, true); }

HRESULT IShellItem::GetDisplayName(SIGDN, PWSTR* out) {
  *out = Dup(path);
  return S_OK;
}

HRESULT IFileDialog::SetFileTypes(UINT n, const COMDLG_FILTERSPEC* spec) {
  pattern.clear();
  for (UINT i = 0; i < n; ++i) pattern += (pattern.empty() ? L"" : L";") + std::wstring(spec[i].pszSpec);
  return S_OK;
}

HRESULT IFileDialog::Show(HWND) {
  mm::android::PickOptions o;
  o.title = Narrow(title);
  o.pattern = Narrow(pattern);
  o.start = Narrow(start);
  o.name = Narrow(name);
  o.extension = Narrow(extension);
  picked = Wide((options & FOS_PICKFOLDERS) ? mm::android::PickFolder(o) : save ? mm::android::PickSave(o) : mm::android::PickOpen(o));
  return picked.empty() ? int32_t(0x800704C7) : S_OK;  // (ERROR_CANCELLED)
}

HRESULT IFileDialog::GetResult(IShellItem** out) {
  if (picked.empty()) return int32_t(0x80004005);
  auto* item = new IShellItem;
  item->path = picked;
  *out = item;
  return S_OK;
}

// %APPDATA% / %LOCALAPPDATA%: the app's own files folder; Documents and Downloads: the phone's.
HRESULT SHGetKnownFolderPath(const MmKnownFolder& id, DWORD, HANDLE, wchar_t** out) {
  std::string dir = id.which == 3 ? mm::android::DownloadFolder() : id.which == 2 ? "/storage/emulated/0/Documents" : mm::android::OwnFolder();
  if (dir.empty()) return *out = nullptr, int32_t(0x80004005);
  *out = Dup(Wide(dir));
  return S_OK;
}

DWORD GetTempPathW(DWORD size, wchar_t* out) {
  const std::string dir = mm::android::OwnFolder() + "/tmp";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::wstring w = Wide(dir + "/");
  if (w.size() + 1 > size) return DWORD(w.size() + 1);
  std::wmemcpy(out, w.c_str(), w.size() + 1);
  return DWORD(w.size());
}

// A web address opens in the browser; a file or folder has no program to hand it to from here (Android gives other
// apps no plain paths): the place is put in the log, where the page's own message points.
HINSTANCE ShellExecuteW(HWND, const wchar_t*, const wchar_t* what, const wchar_t*, const wchar_t*, int) {
  const std::string s = what ? Narrow(what) : "";
  if (s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0) {
    SDL_OpenURL(s.c_str());
    return reinterpret_cast<HINSTANCE>(intptr_t(33));
  }
  SDL_Log("open: %s (no program to open it with on Android)", s.c_str());
  return reinterpret_cast<HINSTANCE>(intptr_t(2));
}

DWORD GetModuleFileNameW(HINSTANCE, wchar_t* out, DWORD size) {
  const std::wstring w = Wide(mm::android::OwnFolder() + "/modmaker");
  if (!out || w.size() + 1 > size) return 0;
  std::wmemcpy(out, w.c_str(), w.size() + 1);
  return DWORD(w.size());
}
