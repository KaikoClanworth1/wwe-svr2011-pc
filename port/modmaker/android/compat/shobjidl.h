// The Mod Maker on Android: a stand-in for <shobjidl.h> - the file dialogs' filter rows, which the Android file
// picker (android/file_picker.cpp) reads the same way ("*.png;*.jpg").
#pragma once
#include "windows.h"

struct COMDLG_FILTERSPEC {
  const wchar_t* pszName;
  const wchar_t* pszSpec;
};

// ---- the system's file dialog as editor.cpp asks for it itself (the pages go through app.h's PickFile). Behind it
// is the same touch file picker (android/compat_dialogs.cpp): Show() answers before it returns.
#include <string>
enum { FOS_PICKFOLDERS = 0x20, FOS_ALLOWMULTISELECT = 0x200 };
enum SIGDN { SIGDN_FILESYSPATH = 0 };
#define CLSCTX_INPROC_SERVER 1
struct MmClsid { int which; };
inline constexpr MmClsid CLSID_FileOpenDialog{0}, CLSID_FileSaveDialog{1};
struct IShellItem : IUnknown {
  std::wstring path;
  HRESULT GetDisplayName(SIGDN, PWSTR* out);  // (freed with CoTaskMemFree)
};
struct IFileDialog : IUnknown {
  DWORD options = 0;
  bool save = false;
  std::wstring title, picked, name, extension, pattern, start;
  HRESULT GetOptions(DWORD* out) { *out = options; return S_OK; }
  HRESULT SetOptions(DWORD o) { options = o; return S_OK; }
  HRESULT SetTitle(const wchar_t* t) { title = t ? t : L""; return S_OK; }
  HRESULT SetFileName(const wchar_t* n) { name = n ? n : L""; return S_OK; }
  HRESULT SetDefaultExtension(const wchar_t* e) { extension = e ? e : L""; return S_OK; }
  HRESULT SetFileTypes(UINT n, const COMDLG_FILTERSPEC* spec);
  HRESULT Show(HWND owner);  // (a failure code when nothing was picked, as the real one)
  HRESULT GetResult(IShellItem** out);
};
struct IFileOpenDialog : IFileDialog {};
struct IFileSaveDialog : IFileDialog { IFileSaveDialog() { save = true; } };
template <class T>
inline HRESULT CoCreateInstance(const MmClsid& id, void*, DWORD, T** out) {
  *out = new T;
  (*out)->save = id.which == 1;
  return S_OK;
}
#define IID_PPV_ARGS(pp) (pp)
