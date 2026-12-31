// The Mod Maker on Android: a stand-in for <shellapi.h> (see windows.h here). What the pages use of it is declared in
// windows.h / shobjidl.h; the Windows-only callers live in app_win.cpp and never compile here.
#pragma once
#include "windows.h"
#include "shobjidl.h"
