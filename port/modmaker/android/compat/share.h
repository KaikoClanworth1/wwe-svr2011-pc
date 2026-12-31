// The Mod Maker on Android: a stand-in for <share.h>. Android has no share modes: every open is "deny none".
#pragma once
#include "windows.h"
#define _SH_DENYNO 0
#define _SH_DENYWR 0
#define _SH_DENYRW 0
inline FILE* _wfsopen(const wchar_t* name, const wchar_t* mode, int) { return _wfopen(name, mode); }
// (std::filesystem::path::c_str() is UTF-8 here, wide on Windows: the same call sites take either)
inline FILE* _wfsopen(const char* name, const wchar_t* mode, int) { return std::fopen(name, mm_compat::Utf8(mode).c_str()); }
