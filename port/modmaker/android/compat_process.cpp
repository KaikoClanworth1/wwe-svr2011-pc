// The Mod Maker on Android: starting programs as tool_run.cpp does it with Win32 (compat/windows.h) - fork / exec,
// pipes, and a process group standing in for the job object. A handle is a small object of this file's own.
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "windows.h"  // (compat/)

namespace {

struct Handle {
  enum Kind { kPipe, kProcess, kThread, kJob, kFile, kFind } kind;
  int fd = -1;        // kPipe, kFile
  void* dir = nullptr;  // kFind: the DIR,
  std::string dir_path;  // and its folder (for a file's size)
  pid_t pid = 0;      // kProcess; kJob: the process group (0 = nothing assigned yet)
  bool reaped = false;
  int status = 0;     // (waitpid's, once reaped)
};

Handle* H(HANDLE h) { return h && h != INVALID_HANDLE_VALUE ? static_cast<Handle*>(h) : nullptr; }

// A Windows command line as its arguments (the rules of CommandLineToArgvW: quotes group, \" is a quote, 2n
// backslashes before a quote are n backslashes).
std::vector<std::string> SplitCommandLine(const std::string& s) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    if (i >= s.size()) break;
    std::string arg;
    bool quoted = false;
    for (; i < s.size(); ++i) {
      const char c = s[i];
      if (c == '\\') {
        size_t n = 0;
        while (i < s.size() && s[i] == '\\') ++n, ++i;
        if (i < s.size() && s[i] == '"') {
          arg.append(n / 2, '\\');
          if (n % 2) arg += '"';
          else quoted = !quoted;
        } else {
          arg.append(n, '\\');
          --i;
        }
      } else if (c == '"') {
        quoted = !quoted;
      } else if ((c == ' ' || c == '\t') && !quoted) {
        break;
      } else {
        arg += c;
      }
    }
    out.push_back(arg);
  }
  return out;
}

bool Reap(Handle* p, bool block) {
  if (p->reaped) return true;
  int st = 0;
  const pid_t r = waitpid(p->pid, &st, block ? 0 : WNOHANG);
  if (r == p->pid) p->reaped = true, p->status = st;
  else if (r < 0 && errno != EINTR) p->reaped = true, p->status = 0x7f00;  // (not ours any more: as a failed run)
  return p->reaped;
}

}  // namespace

BOOL CreatePipe(HANDLE* read, HANDLE* write, SECURITY_ATTRIBUTES*, DWORD) {
  int fds[2];
  if (pipe2(fds, O_CLOEXEC) != 0) return FALSE;  // (only the ends named in STARTUPINFOW reach the program: dup2)
  auto* r = new Handle{Handle::kPipe};
  auto* w = new Handle{Handle::kPipe};
  r->fd = fds[0], w->fd = fds[1];
  *read = r, *write = w;
  return TRUE;
}

BOOL SetHandleInformation(HANDLE, DWORD, DWORD) { return TRUE; }

BOOL CreateProcessW(const wchar_t* app, wchar_t* cmdline, void*, void*, BOOL, DWORD flags, void*, const wchar_t* cwd, STARTUPINFOW* si,
                    PROCESS_INFORMATION* pi) {
  std::vector<std::string> args = SplitCommandLine(cmdline ? mm_compat::Utf8(cmdline) : std::string());
  if (app && *app) {
    if (args.empty()) args.push_back(mm_compat::Utf8(app));
    else args[0] = mm_compat::Utf8(app);
  }
  if (args.empty()) return FALSE;
  std::vector<char*> argv;
  for (auto& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  const std::string dir = cwd ? mm_compat::Utf8(cwd) : std::string();
  const Handle* out = si && (si->dwFlags & STARTF_USESTDHANDLES) ? H(si->hStdOutput) : nullptr;
  const Handle* err = si && (si->dwFlags & STARTF_USESTDHANDLES) ? H(si->hStdError) : nullptr;
  // (exec's failure comes back through a pipe that closes by itself when exec works)
  int report[2];
  if (pipe2(report, O_CLOEXEC) != 0) return FALSE;
  const pid_t pid = fork();
  if (pid < 0) {
    close(report[0]), close(report[1]);
    return FALSE;
  }
  if (pid == 0) {  // the child: only calls that are safe after fork in a program with threads
    setpgid(0, 0);  // (a group of its own: the "job" - everything it starts is in it)
    const int null = open("/dev/null", O_RDWR);
    dup2(null, 0);
    dup2(out ? out->fd : null, 1);
    dup2(err ? err->fd : null, 2);
    if (!dir.empty() && chdir(dir.c_str()) != 0) {
      const int e = errno;
      (void)!write(report[1], &e, sizeof e);
      _exit(127);
    }
    if (flags & BELOW_NORMAL_PRIORITY_CLASS) setpriority(PRIO_PROCESS, 0, 5);
    execv(argv[0], argv.data());
    const int e = errno;
    (void)!write(report[1], &e, sizeof e);
    _exit(127);
  }
  setpgid(pid, pid);  // (also from here: whichever comes first)
  close(report[1]);
  int e = 0;
  const ssize_t got = read(report[0], &e, sizeof e);
  close(report[0]);
  if (got > 0) {  // exec (or chdir) failed
    int st = 0;
    waitpid(pid, &st, 0);
    SDL_Log("could not start %s: %s", args[0].c_str(), std::strerror(e));
    errno = e;
    return FALSE;
  }
  auto* p = new Handle{Handle::kProcess};
  p->pid = pid;
  auto* t = new Handle{Handle::kThread};
  pi->hProcess = p, pi->hThread = t;
  pi->dwProcessId = DWORD(pid), pi->dwThreadId = 0;
  return TRUE;
}

BOOL ReadFile(HANDLE h, void* buf, DWORD size, DWORD* got, void*) {
  Handle* p = H(h);
  if (got) *got = 0;
  if (!p || (p->kind != Handle::kPipe && p->kind != Handle::kFile)) return FALSE;
  ssize_t n;
  do n = read(p->fd, buf, size);
  while (n < 0 && errno == EINTR);
  if (n == 0 && p->kind == Handle::kFile) return TRUE;  // (a file's end: success with nothing read, as Win32)
  if (n <= 0) return FALSE;  // (0: every writer closed - Win32 says "broken pipe", a failure)
  if (got) *got = DWORD(n);
  return TRUE;
}

BOOL PeekNamedPipe(HANDLE h, void*, DWORD, DWORD*, DWORD* available, DWORD*) {
  Handle* p = H(h);
  if (available) *available = 0;
  if (!p || p->kind != Handle::kPipe) return FALSE;
  int n = 0;
  if (ioctl(p->fd, FIONREAD, &n) != 0) return FALSE;
  if (n > 0) {
    if (available) *available = DWORD(n);
    return TRUE;
  }
  struct pollfd pf = {p->fd, POLLIN, 0};
  if (poll(&pf, 1, 0) > 0 && (pf.revents & (POLLHUP | POLLERR)) && !(pf.revents & POLLIN)) return FALSE;  // (closed and empty)
  return TRUE;
}

DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
  Handle* p = H(h);
  if (!p || p->kind != Handle::kProcess) return WAIT_OBJECT_0;
  if (ms == INFINITE) {
    while (!Reap(p, true)) {}
    return WAIT_OBJECT_0;
  }
  for (DWORD waited = 0;; waited += 10) {
    if (Reap(p, false)) return WAIT_OBJECT_0;
    if (waited >= ms) return WAIT_TIMEOUT;
    usleep(10000);
  }
}

BOOL GetExitCodeProcess(HANDLE process, DWORD* code) {
  Handle* p = H(process);
  if (!p || p->kind != Handle::kProcess) return FALSE;
  if (!Reap(p, false)) return *code = 259, TRUE;  // (STILL_ACTIVE)
  *code = WIFEXITED(p->status) ? DWORD(WEXITSTATUS(p->status)) : DWORD(1);  // (ended by a signal: a failure)
  return TRUE;
}

BOOL TerminateProcess(HANDLE process, UINT) {
  Handle* p = H(process);
  if (!p || p->kind != Handle::kProcess || p->reaped) return FALSE;
  return kill(p->pid, SIGKILL) == 0;
}

DWORD ResumeThread(HANDLE) { return 1; }  // (nothing starts suspended here: the group is set in the child itself)

BOOL CloseHandle(HANDLE h) {
  Handle* p = H(h);
  if (!p) return FALSE;
  if ((p->kind == Handle::kPipe || p->kind == Handle::kFile) && p->fd >= 0) close(p->fd);
  if (p->kind == Handle::kProcess) Reap(p, false);  // (not left as a zombie when it has ended)
  delete p;
  return TRUE;
}

HANDLE CreateJobObjectW(void*, const wchar_t*) { return new Handle{Handle::kJob}; }
BOOL SetInformationJobObject(HANDLE, int, void*, DWORD) { return TRUE; }
BOOL AssignProcessToJobObject(HANDLE job, HANDLE process) {
  Handle* j = H(job);
  Handle* p = H(process);
  if (!j || !p) return FALSE;
  j->pid = p->pid;  // (the program's process group has its pid: CreateProcessW)
  return TRUE;
}
BOOL TerminateJobObject(HANDLE job, UINT) {
  Handle* j = H(job);
  if (!j || j->pid <= 0) return FALSE;
  return kill(-j->pid, SIGKILL) == 0;
}

DWORD SearchPathW(const wchar_t*, const wchar_t* name, const wchar_t*, DWORD size, wchar_t* out, wchar_t**) {
  const char* path = std::getenv("PATH");
  if (!path || !name) return 0;
  const std::string want = mm_compat::Utf8(name);
  for (const char* at = path; *at;) {
    const char* end = std::strchr(at, ':');
    const std::string dir(at, end ? size_t(end - at) : std::strlen(at));
    const std::string full = dir + "/" + want;
    if (!dir.empty() && access(full.c_str(), X_OK) == 0) {
      const int n = MultiByteToWideChar(CP_UTF8, 0, full.c_str(), -1, nullptr, 0);
      if (n <= 0 || DWORD(n) > size) return 0;
      MultiByteToWideChar(CP_UTF8, 0, full.c_str(), -1, out, n);
      return DWORD(n - 1);
    }
    if (!end) break;
    at = end + 1;
  }
  return 0;
}

BOOL GetFileAttributesExW(const wchar_t* path, int, void* out) {
  struct stat st;
  if (stat(mm_compat::Utf8(path).c_str(), &st) != 0) return FALSE;
  auto* a = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(out);
  a->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0x80u;
  a->nFileSizeHigh = DWORD(uint64_t(st.st_size) >> 32);
  a->nFileSizeLow = DWORD(uint64_t(st.st_size) & 0xFFFFFFFFu);
  return TRUE;
}

// ---------------------------------------------------------------- plain files (launcher/caw_import.c, stfs.c)
#include <dirent.h>

#include <filesystem>

namespace {
// A Win32 path as this system's: UTF-8, forward slashes.
std::string Path(const wchar_t* w) {
  std::string p = w ? mm_compat::Utf8(w) : std::string();
  for (char& c : p)
    if (c == '\\') c = '/';
  return p;
}
}  // namespace

HANDLE CreateFileW(const wchar_t* path, DWORD access, DWORD, void*, DWORD how, DWORD, HANDLE) {
  const int flags = (access & GENERIC_WRITE) ? (O_WRONLY | O_CREAT | (how == CREATE_ALWAYS ? O_TRUNC : 0)) : O_RDONLY;
  const int fd = open(Path(path).c_str(), flags | O_CLOEXEC, 0660);
  if (fd < 0) return INVALID_HANDLE_VALUE;
  auto* h = new Handle{Handle::kFile};
  h->fd = fd;
  return h;
}

BOOL GetFileSizeEx(HANDLE file, LARGE_INTEGER* size) {
  Handle* p = H(file);
  struct stat st;
  if (!p || p->kind != Handle::kFile || fstat(p->fd, &st) != 0) return FALSE;
  size->QuadPart = st.st_size;
  return TRUE;
}

BOOL WriteFile(HANDLE file, const void* data, DWORD size, DWORD* put, void*) {
  Handle* p = H(file);
  if (put) *put = 0;
  if (!p || p->kind != Handle::kFile) return FALSE;
  size_t done = 0;
  while (done < size) {
    const ssize_t n = write(p->fd, static_cast<const char*>(data) + done, size - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return FALSE;
    done += size_t(n);
  }
  if (put) *put = DWORD(done);
  return TRUE;
}

BOOL DeleteFileW(const wchar_t* path) { return unlink(Path(path).c_str()) == 0; }
BOOL CreateDirectoryW(const wchar_t* path, void*) { return mkdir(Path(path).c_str(), 0770) == 0; }
int SHCreateDirectoryExW(HWND, const wchar_t* path, void*) {
  std::error_code ec;
  std::filesystem::create_directories(Path(path), ec);
  return std::filesystem::is_directory(Path(path), ec) ? 0 : 3;  // (ERROR_PATH_NOT_FOUND)
}
BOOL CopyFileW(const wchar_t* from, const wchar_t* to, BOOL fail_if_there) {
  std::error_code ec;
  return std::filesystem::copy_file(Path(from), Path(to), fail_if_there ? std::filesystem::copy_options::none : std::filesystem::copy_options::overwrite_existing, ec) && !ec;
}

BOOL FindNextFileW(HANDLE find, WIN32_FIND_DATAW* out) {
  Handle* p = H(find);
  if (!p || p->kind != Handle::kFind || !p->dir) return FALSE;
  const dirent* e = readdir(static_cast<DIR*>(p->dir));
  if (!e) return FALSE;
  const int n = MultiByteToWideChar(CP_UTF8, 0, e->d_name, -1, out->cFileName, MAX_PATH);
  if (n <= 0) out->cFileName[0] = 0;
  struct stat st = {};
  const bool known = stat((p->dir_path + "/" + e->d_name).c_str(), &st) == 0;
  out->dwFileAttributes = (known ? S_ISDIR(st.st_mode) : e->d_type == DT_DIR) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
  out->nFileSizeHigh = known ? DWORD(uint64_t(st.st_size) >> 32) : 0;
  out->nFileSizeLow = known ? DWORD(uint64_t(st.st_size) & 0xFFFFFFFFu) : 0;
  return TRUE;
}
HANDLE FindFirstFileW(const wchar_t* pattern, WIN32_FIND_DATAW* out) {
  std::string dir = Path(pattern);
  if (dir.size() >= 2 && dir.compare(dir.size() - 2, 2, "/*") == 0) dir.resize(dir.size() - 2);
  DIR* d = opendir(dir.c_str());
  if (!d) return INVALID_HANDLE_VALUE;
  auto* h = new Handle{Handle::kFind};
  h->dir = d;
  h->dir_path = dir;
  if (!FindNextFileW(h, out)) {
    closedir(d);
    delete h;
    return INVALID_HANDLE_VALUE;
  }
  return h;
}
BOOL FindClose(HANDLE find) {
  Handle* p = H(find);
  if (!p || p->kind != Handle::kFind) return FALSE;
  if (p->dir) closedir(static_cast<DIR*>(p->dir));
  delete p;
  return TRUE;
}

int _wfopen_s(FILE** f, const wchar_t* path, const wchar_t* mode) {
  *f = std::fopen(Path(path).c_str(), mm_compat::Utf8(mode).c_str());
  return *f ? 0 : errno;
}
