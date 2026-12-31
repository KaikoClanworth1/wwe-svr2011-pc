// The Mod Maker on Android: a stand-in for <commdlg.h> (see windows.h here). What the pages use of it is declared in
// windows.h / shobjidl.h; the Windows-only callers live in app_win.cpp and never compile here.
#pragma once
#include "windows.h"
#include "shobjidl.h"

// GetOpenFileNameW / GetSaveFileNameW (editor.cpp): the same touch file picker. lpstrFilter is the Win32 list of
// "name\0pattern\0" pairs ended by an empty string.
struct OPENFILENAMEW {
  DWORD lStructSize;
  HWND hwndOwner;
  HINSTANCE hInstance;
  const wchar_t* lpstrFilter;
  wchar_t* lpstrCustomFilter;
  DWORD nMaxCustFilter, nFilterIndex;
  wchar_t* lpstrFile;
  DWORD nMaxFile;
  wchar_t* lpstrFileTitle;
  DWORD nMaxFileTitle;
  const wchar_t* lpstrInitialDir;
  const wchar_t* lpstrTitle;
  DWORD Flags;
  uint16_t nFileOffset, nFileExtension;
  const wchar_t* lpstrDefExt;
};
#define OFN_OVERWRITEPROMPT 0x2
#define OFN_FILEMUSTEXIST 0x1000
#define OFN_PATHMUSTEXIST 0x800
#define OFN_NOCHANGEDIR 0x8
BOOL GetOpenFileNameW(OPENFILENAMEW* ofn);
BOOL GetSaveFileNameW(OPENFILENAMEW* ofn);
