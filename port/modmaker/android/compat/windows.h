// The Mod Maker on Android: a stand-in for <windows.h>, on the include path of the Android build only
// (port/modmaker/android/compat). The pages are written against Win32 names; here are the few they use, with the
// same meaning on Android, so the pages themselves stay as they are. Nothing here is seen by the Windows build.
#pragma once
#ifndef __ANDROID__
#error "port/modmaker/android/compat is for the Android build only"
#endif

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

using BOOL = int;
using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using UINT = unsigned int;
using LONG = int32_t;
using ULONG = uint32_t;
using HRESULT = int32_t;
using WPARAM = uintptr_t;
using LPARAM = intptr_t;
using LRESULT = intptr_t;
using HANDLE = void*;
using HINSTANCE = void*;
struct MmWindow;  // (the one window: android/shell.cpp)
using HWND = MmWindow*;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define MAX_PATH 4096
#define S_OK 0
#define SUCCEEDED(hr) (int32_t(hr) >= 0)
#define FAILED(hr) (int32_t(hr) < 0)
#define WM_APP 0x8000
#define WM_USER 0x0400
#define WM_CLOSE 0x0010

// COM's base, for the pictures (d3d11.h here) and ReleaseAfterFrame(IUnknown*).
struct IUnknown {
  virtual ULONG AddRef() { return ++refs_; }
  virtual ULONG Release() {
    const ULONG n = --refs_;
    if (!n) delete this;
    return n;
  }
  virtual ~IUnknown() = default;
 protected:
  ULONG refs_ = 1;
};

namespace mm_compat {
// wchar_t is UTF-32 on Android; files are named in UTF-8.
std::string Utf8(const wchar_t* w);
// A message to the window from any thread: handed to the page framework's own handler on the UI thread before the
// next frame (android/shell.cpp), as the Win32 queue does.
bool Post(UINT msg, WPARAM w, LPARAM l);
}  // namespace mm_compat

inline FILE* _wfopen(const wchar_t* name, const wchar_t* mode) {
  return std::fopen(mm_compat::Utf8(name).c_str(), mm_compat::Utf8(mode).c_str());
}
inline int _fseeki64(FILE* f, int64_t off, int whence) { return fseeko64(f, off, whence); }
inline int64_t _ftelli64(FILE* f) { return ftello64(f); }
// (the returned text stays valid until the same thread asks again)
const wchar_t* _wgetenv(const wchar_t* name);
inline BOOL PostMessageW(HWND, UINT msg, WPARAM w, LPARAM l) { return mm_compat::Post(msg, w, l) ? TRUE : FALSE; }
#define PostMessage PostMessageW
void Sleep(DWORD ms);
uint64_t GetTickCount64();
inline int _wcsicmp(const wchar_t* a, const wchar_t* b) { return wcscasecmp(a, b); }
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
inline int _strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }
// (std::filesystem::path::c_str() is UTF-8 here, wide on Windows: the same call sites take either)
inline FILE* _wfopen(const char* name, const wchar_t* mode) { return std::fopen(name, mm_compat::Utf8(mode).c_str()); }

// ---- more of the names the pages use (29 Dec 2026, second pass)
using WCHAR = wchar_t;
using PWSTR = wchar_t*;
using LPWSTR = wchar_t*;
using LPCWSTR = const wchar_t*;
using HKEY = void*;
#define ERROR_SUCCESS 0
#define ERROR_FILE_NOT_FOUND 2
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu
#define FILE_ATTRIBUTE_DIRECTORY 0x10u
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400u
#define HKEY_CURRENT_USER (static_cast<HKEY>(nullptr))
#define HKEY_CLASSES_ROOT (static_cast<HKEY>(nullptr))
#define HKEY_LOCAL_MACHINE (static_cast<HKEY>(nullptr))
#define RRF_RT_REG_SZ 2
#define COINIT_APARTMENTTHREADED 2
#define COINIT_MULTITHREADED 0

inline int _wtoi(const wchar_t* s) { return int(std::wcstol(s, nullptr, 10)); }
// (the pages' swscanf_s calls read numbers only - no %s / %c, whose size arguments would differ)
#define swscanf_s swscanf
#define sscanf_s sscanf
// No registry on Android: every lookup says "not there" (Steam's folder, a file type's program).
inline LONG RegGetValueW(HKEY, const wchar_t*, const wchar_t*, DWORD, DWORD*, void*, DWORD*) { return ERROR_FILE_NOT_FOUND; }
// No COM either: the calls around a Windows media reader succeed and do nothing.
inline HRESULT CoInitializeEx(void*, DWORD) { return S_OK; }
inline void CoUninitialize() {}
// The environment of this process (converters started from it inherit it, as on Windows).
BOOL SetEnvironmentVariableW(const wchar_t* name, const wchar_t* value);
DWORD GetEnvironmentVariableW(const wchar_t* name, wchar_t* out, DWORD size);
DWORD GetCurrentProcessId();
// A path's attributes: only "is a folder" and "is a link" are told apart (junctions do not exist; a symlink counts).
DWORD GetFileAttributesW(const wchar_t* path);
DWORD GetFileAttributesW(const char* path);

// ---- what app.cpp's shared part uses (30 Dec 2026)
// Text: wchar_t holds whole code points here (UTF-32), so the two converters are UTF-8 <-> UTF-32. As Win32: with
// no room given (size 0) the count needed comes back; nothing is zero-terminated unless the source length was -1.
#define CP_UTF8 65001u
#define CP_ACP 0u
int WideCharToMultiByte(UINT cp, DWORD flags, const wchar_t* in, int in_len, char* out, int out_size, const char*, BOOL*);
int MultiByteToWideChar(UINT cp, DWORD flags, const char* in, int in_len, wchar_t* out, int out_size);
#define _TRUNCATE (size_t(-1))
template <size_t N>
inline int wcsncpy_s(wchar_t (&dst)[N], const wchar_t* src, size_t) {
  size_t n = std::wcslen(src);
  if (n > N - 1) n = N - 1;
  std::wmemcpy(dst, src, n);
  dst[n] = 0;
  return 0;
}
// Files. The last error is errno's, kept as a number for the log; app_android.inc puts it in words.
DWORD GetLastError();
BOOL MoveFileExW(const wchar_t* from, const wchar_t* to, DWORD flags);
BOOL MoveFileExW(const char* from, const char* to, DWORD flags);
// The temp folder is the app's own cache folder, with a slash at the end as Win32 gives it.
DWORD GetTempPathW(DWORD size, wchar_t* out);
// %APPDATA% and %LOCALAPPDATA% are both the app's own files folder (android/shell.h OwnFolder).
struct MmKnownFolder { int which; };
inline constexpr MmKnownFolder FOLDERID_RoamingAppData{0}, FOLDERID_LocalAppData{1}, FOLDERID_Documents{2}, FOLDERID_Downloads{3};
HRESULT SHGetKnownFolderPath(const MmKnownFolder& id, DWORD flags, HANDLE token, wchar_t** out);
void CoTaskMemFree(void* p);
// "Open this with its program": a folder opens in the app's own file list, a web address in the browser.
#define SW_SHOWNORMAL 1
HINSTANCE ShellExecuteW(HWND, const wchar_t* verb, const wchar_t* what, const wchar_t* args, const wchar_t* dir, int show);
// "Where is this program": the app's own files folder stands in for the folder of the .exe (what lies beside the
// Windows program - the guide's pages - would lie there).
DWORD GetModuleFileNameW(HINSTANCE, wchar_t* out, DWORD size);

// ---- starting programs and reading what they print (tool_run.cpp: the converters), 30 Dec 2026.
// Android runs a program only from the app's own library folder, so the programs the Mod Maker starts (Python,
// svrmod, ffmpeg, vgmstream) are packed there and reached through links with the names the Windows code looks for
// (python.exe ...: android/tools_setup.cpp). Behind these names are fork / exec, pipes and a process group
// (compat_process.cpp). Only what tool_run.cpp uses exists.
using ULONGLONG = uint64_t;
using HFONT = void*;
using LPVOID = void*;
struct NMHDR;
struct SECURITY_ATTRIBUTES {
  DWORD nLength;
  void* lpSecurityDescriptor;
  BOOL bInheritHandle;
};
struct STARTUPINFOW {
  DWORD cb;
  DWORD dwFlags = 0;
  HANDLE hStdInput = nullptr, hStdOutput = nullptr, hStdError = nullptr;
};
struct PROCESS_INFORMATION {
  HANDLE hProcess, hThread;
  DWORD dwProcessId, dwThreadId;
};
#define STARTF_USESTDHANDLES 0x100
#define HANDLE_FLAG_INHERIT 1
#define CREATE_NO_WINDOW 0x08000000
#define CREATE_SUSPENDED 0x4
#define BELOW_NORMAL_PRIORITY_CLASS 0x4000
#define INFINITE 0xFFFFFFFFu
#define WAIT_OBJECT_0 0u
#define WAIT_TIMEOUT 258u
#define INVALID_HANDLE_VALUE (reinterpret_cast<HANDLE>(intptr_t(-1)))
BOOL CreatePipe(HANDLE* read, HANDLE* write, SECURITY_ATTRIBUTES* sa, DWORD size);
BOOL SetHandleInformation(HANDLE h, DWORD mask, DWORD flags);
BOOL CreateProcessW(const wchar_t* app, wchar_t* cmdline, void*, void*, BOOL inherit, DWORD flags, void* env, const wchar_t* cwd,
                    STARTUPINFOW* si, PROCESS_INFORMATION* pi);
BOOL ReadFile(HANDLE h, void* buf, DWORD size, DWORD* got, void* overlapped);
BOOL PeekNamedPipe(HANDLE h, void*, DWORD, DWORD*, DWORD* available, DWORD*);
DWORD WaitForSingleObject(HANDLE h, DWORD ms);
BOOL GetExitCodeProcess(HANDLE process, DWORD* code);
BOOL TerminateProcess(HANDLE process, UINT code);
DWORD ResumeThread(HANDLE thread);
BOOL CloseHandle(HANDLE h);
// A job object is the started program's process group: ending the job ends the program and all it started.
struct JOBOBJECT_BASIC_LIMIT_INFORMATION { DWORD LimitFlags = 0; };
struct JOBOBJECT_EXTENDED_LIMIT_INFORMATION { JOBOBJECT_BASIC_LIMIT_INFORMATION BasicLimitInformation; };
#define JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE 0x2000
#define JobObjectExtendedLimitInformation 9
HANDLE CreateJobObjectW(void*, const wchar_t*);
BOOL SetInformationJobObject(HANDLE job, int cls, void* info, DWORD size);
BOOL AssignProcessToJobObject(HANDLE job, HANDLE process);
BOOL TerminateJobObject(HANDLE job, UINT code);
// A program by its name: looked for in the folders of PATH ("" = not found). No ".exe" is added.
DWORD SearchPathW(const wchar_t* path, const wchar_t* name, const wchar_t* ext, DWORD size, wchar_t* out, wchar_t** file_part);
struct WIN32_FILE_ATTRIBUTE_DATA { DWORD dwFileAttributes, nFileSizeHigh, nFileSizeLow; };
#define GetFileExInfoStandard 0
BOOL GetFileAttributesExW(const wchar_t* path, int level, void* out);
inline LONG InterlockedExchange(volatile LONG* target, LONG value) { return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST); }
// swprintf_s into an array, or with the size given. (%hs is a narrow text in both worlds.)
#include <cstdarg>
template <size_t N>
inline int swprintf_s(wchar_t (&dst)[N], const wchar_t* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vswprintf(dst, N, fmt, ap);
  va_end(ap);
  if (n < 0) dst[N - 1] = 0;
  return n;
}
inline int swprintf_s(wchar_t* dst, size_t size, const wchar_t* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vswprintf(dst, size, fmt, ap);
  va_end(ap);
  if (n < 0 && size) dst[size - 1] = 0;
  return n;
}

// ---- plain files the Win32 way (launcher/caw_import.c, stfs.c: a CAW read out of a save), 30 Dec 2026.
// A path may be written with backslashes ("%s\\SaveData.dat"): every call here takes either slash.
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1u
#define OPEN_EXISTING 3u
#define CREATE_ALWAYS 2u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define MOVEFILE_REPLACE_EXISTING 1u
#define MOVEFILE_WRITE_THROUGH 8u
union LARGE_INTEGER {
  int64_t QuadPart;
};
struct WIN32_FIND_DATAW {
  DWORD dwFileAttributes;
  DWORD nFileSizeHigh, nFileSizeLow;
  wchar_t cFileName[MAX_PATH];
};
HANDLE CreateFileW(const wchar_t* path, DWORD access, DWORD share, void*, DWORD how, DWORD flags, HANDLE);
BOOL GetFileSizeEx(HANDLE file, LARGE_INTEGER* size);
BOOL WriteFile(HANDLE file, const void* data, DWORD size, DWORD* put, void*);
BOOL DeleteFileW(const wchar_t* path);
BOOL CreateDirectoryW(const wchar_t* path, void*);
int SHCreateDirectoryExW(HWND, const wchar_t* path, void*);  // (with the folders above it; 0 = made or there)
BOOL CopyFileW(const wchar_t* from, const wchar_t* to, BOOL fail_if_there);
HANDLE FindFirstFileW(const wchar_t* pattern, WIN32_FIND_DATAW* out);  // (only "<folder>\*" is asked for)
BOOL FindNextFileW(HANDLE find, WIN32_FIND_DATAW* out);
BOOL FindClose(HANDLE find);
int _wfopen_s(FILE** f, const wchar_t* path, const wchar_t* mode);
template <size_t N>
inline int wcscpy_s(wchar_t (&dst)[N], const wchar_t* src) { return wcsncpy_s(dst, src, _TRUNCATE); }
inline int wcscpy_s(wchar_t* dst, size_t n, const wchar_t* src) {
  if (!n) return 1;
  size_t k = std::wcslen(src);
  if (k > n - 1) k = n - 1;
  std::wmemcpy(dst, src, k);
  dst[k] = 0;
  return 0;
}
template <size_t N, class... A>
inline int sprintf_s(char (&dst)[N], const char* fmt, A... a) { return std::snprintf(dst, N, fmt, a...); }
template <class... A>
inline int sprintf_s(char* dst, size_t n, const char* fmt, A... a) { return std::snprintf(dst, n, fmt, a...); }

// A program file's version record (room_import.cpp asks Blender's): there is none on Android - "no record",
// which the callers read as "not that program".
struct VS_FIXEDFILEINFO {
  DWORD dwSignature, dwStrucVersion, dwFileVersionMS, dwFileVersionLS, dwProductVersionMS, dwProductVersionLS;
};
inline DWORD GetFileVersionInfoSizeW(const wchar_t*, DWORD* handle) {
  if (handle) *handle = 0;
  return 0;
}
inline BOOL GetFileVersionInfoW(const wchar_t*, DWORD, DWORD, void*) { return FALSE; }
inline BOOL VerQueryValueW(const void*, const wchar_t*, void**, UINT*) { return FALSE; }
#ifndef HIWORD
#define HIWORD(v) (static_cast<WORD>((static_cast<DWORD>(v) >> 16) & 0xFFFF))
#endif
#ifndef LOWORD
#define LOWORD(v) (static_cast<WORD>(static_cast<DWORD>(v) & 0xFFFF))
#endif
