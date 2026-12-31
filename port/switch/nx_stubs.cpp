// What Windows and Android code provide that Switch doesn't have yet (the
// crash reporter), and the few C library calls newlib lacks on
// Horizon. Crash reports for now: __libnx_exception_handler in nx_main.cpp.
#include <fcntl.h>
#include <malloc.h>
#include <pthread.h>
#include <reent.h>
#include <switch.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "crash_report.h"
#include "media/nx_media_thread.h"

extern "C" char *fake_heap_start, *fake_heap_end;  // (libnx: the heap newlib's sbrk hands out)

namespace svr2011 {

// Threads that decode the player's music and movies (media/nx_media_thread.h): as nx_profile.cpp places the game's
// helpers - the fourth core first, at the priority where threads there share time - from their start.
namespace nx {
void MediaThreadStart() {
  u64 cores = 0;
  svcGetInfo(&cores, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0);
  if (cores & 8) {
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, 3, 0xF);
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3F);
  } else {
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, 2, 0x7);
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
  }
}
double MediaThreadSeconds() {
  u64 ticks = 0;
  svcGetInfo(&ticks, InfoType_ThreadTickCount, CUR_THREAD_HANDLE, UINT64_MAX);
  return double(ticks) / 19200000.0;
}
// The log's memory lines (perf_stats.cpp, ring_rules.cpp; there is no /proc here). The program's heap is given to it
// whole at the start, so the system's own "used" says little: how far malloc has taken it is the number that grows (it
// doesn't go down when memory is freed). Cheap: no walk over the heap.
std::string MemoryText() {
  u64 total = 0, used = 0;
  svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
  svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
  const char* top = static_cast<const char*>(_sbrk_r(_REENT, 0));
  char b[160];
  std::snprintf(b, sizeof b, "heap taken up to %.0f MB of %.0f; process %.0f MB of %.0f", (top - fake_heap_start) / 1048576.0,
                (fake_heap_end - fake_heap_start) / 1048576.0, used / 1048576.0, total / 1048576.0);
  return b;
}
// What malloc has given out and not got back. It walks the free blocks with the heap locked: for tests only.
double HeapInUseMb() { return double(mallinfo().uordblks) / 1048576.0; }
}  // namespace nx

void InstallCrashReporter(const std::filesystem::path&) {}
void SetCrashHook(void (*)()) {}
void SetCrashTextHook(void (*)(FILE*)) {}
void ReclaimCrashSignals() {}

}  // namespace svr2011

namespace {
std::mutex g_positional_io;  // pread / pwrite move the shared file offset here
}

extern "C" {

long sysconf(int name) {
#ifdef _SC_NPROCESSORS_ONLN
  if (name == _SC_NPROCESSORS_ONLN) return 3;
#endif
#ifdef _SC_NPROCESSORS_CONF
  if (name == _SC_NPROCESSORS_CONF) return 3;
#endif
#ifdef _SC_PAGESIZE
  if (name == _SC_PAGESIZE) return 0x1000;
#endif
  errno = EINVAL;
  return -1;
}

ssize_t pread(int fd, void* buffer, size_t size, off_t offset) {
  std::lock_guard<std::mutex> lock(g_positional_io);
  off_t saved = lseek(fd, 0, SEEK_CUR);
  if (lseek(fd, offset, SEEK_SET) < 0) return -1;
  ssize_t got = read(fd, buffer, size);
  lseek(fd, saved, SEEK_SET);
  return got;
}

ssize_t pwrite(int fd, const void* buffer, size_t size, off_t offset) {
  std::lock_guard<std::mutex> lock(g_positional_io);
  off_t saved = lseek(fd, 0, SEEK_CUR);
  if (lseek(fd, offset, SEEK_SET) < 0) return -1;
  ssize_t done = write(fd, buffer, size);
  lseek(fd, saved, SEEK_SET);
  return done;
}

// libnx has no thread detach: pthread_detach fails, and std::thread::detach throws.
// Online play starts a thread for each request, and a finished one keeps its 128 KB stack until it is joined: so the detached
// ones are remembered, and each detach joins those that have ended. (A pthread_t is libnx's Thread: newlib.c.)
int __wrap_pthread_detach(pthread_t thread) {
  static std::mutex lock;
  static std::vector<pthread_t> detached;
  std::vector<pthread_t> ended;
  {
    std::lock_guard<std::mutex> hold(lock);
    for (size_t i = 0; i < detached.size();) {
      if (R_SUCCEEDED(svcWaitSynchronizationSingle(reinterpret_cast<Thread*>(detached[i])->handle, 0))) {
        ended.push_back(detached[i]);
        detached[i] = detached.back();
        detached.pop_back();
      } else {
        ++i;
      }
    }
    detached.push_back(thread);
  }
  for (pthread_t t : ended) pthread_join(t, nullptr);
  return 0;
}

int creat(const char* path, mode_t mode) { return open(path, O_CREAT | O_WRONLY | O_TRUNC, mode); }

uid_t getuid(void) { return 0; }
int getpwuid_r(uid_t, void*, char*, size_t, void** result) {
  if (result) *result = nullptr;
  return ENOENT;
}

int execvp(const char*, char* const*) {
  errno = ENOSYS;
  return -1;
}
pid_t waitpid(pid_t, int*, int) {
  errno = ECHILD;
  return -1;
}

int _getentropy_r(struct _reent*, void* buffer, size_t size) {
  randomGet(buffer, size);
  return 0;
}

}  // extern "C"
