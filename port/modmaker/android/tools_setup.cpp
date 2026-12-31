// The Mod Maker on Android: tools_setup.h.
//
// In the APK:   lib/arm64-v8a/libmmpython.so (the python program), libpython3.14.so, libcrypto_python.so,
//               libsqlite3_python.so;  assets/python.zip (the standard library, lib-dynload, numpy),
//               assets/tools.zip (port/tools: the converters), assets/tools_stamp.txt (changes with either zip).
// On the phone: <app files>/modmaker's sister folders, named as tool_run.cpp's Check() looks for them on Windows:
//               Tools/python/python.exe -> the python program (a link), Tools/python/lib/python3.14/... (PYTHONHOME),
//               Mod Maker Tools/*.py.
#include "tools_setup.h"

#include <dlfcn.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>

#include <SDL3/SDL.h>

#include "shell.h"
#include "windows.h"  // (compat/)

extern "C" {
#include "../../launcher/unzip.h"
}

namespace mm::android {
namespace {

namespace fs = std::filesystem;

std::string ReadAsset(const char* name) {
  size_t n = 0;
  void* p = SDL_LoadFile(name, &n);  // (a relative name is read from the APK's assets)
  if (!p) return {};
  std::string s(static_cast<const char*>(p), n);
  SDL_free(p);
  return s;
}

std::wstring Wide(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
  std::wstring w(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), n);
  return w;
}

// One asset zip unpacked into `to` (emptied first). "" = done.
std::string Unpack(const char* asset, const fs::path& to, const fs::path& tmp) {
  std::error_code ec;
  const fs::path zip = tmp / asset;
  {
    size_t n = 0;
    void* p = SDL_LoadFile(asset, &n);
    if (!p) return std::string("the app has no ") + asset;
    FILE* f = std::fopen(zip.c_str(), "wb");
    const bool ok = f && std::fwrite(p, 1, n, f) == n;
    if (f) std::fclose(f);
    SDL_free(p);
    if (!ok) return std::string("no room to unpack ") + asset;
  }
  fs::remove_all(to, ec);
  fs::create_directories(to, ec);
  const int ok = unzip_file(Wide(zip.string()).c_str(), Wide(to.string()).c_str());
  fs::remove(zip, ec);
  return ok ? std::string() : std::string("unpacking ") + asset + " failed (is the phone's storage full?)";
}

void Link(const fs::path& target, const fs::path& link) {
  std::error_code ec;
  fs::create_directories(link.parent_path(), ec);
  fs::remove(link, ec);
  fs::create_symlink(target, link, ec);
}

}  // namespace

std::string NativeLibraryDir() {
  Dl_info info = {};
  if (!dladdr(reinterpret_cast<void*>(&NativeLibraryDir), &info) || !info.dli_fname) return {};
  return fs::path(info.dli_fname).parent_path().string();
}

void SetUpTools(std::function<void(const std::string&)> status, std::function<void(const std::string&)> done) {
  const fs::path own = OwnFolder();
  const fs::path home = own / "Tools" / "python";
  const std::string libs = NativeLibraryDir();
  // The environment every program started from here inherits (set before any thread starts one).
  setenv("PYTHONHOME", home.c_str(), 1);
  setenv("PYTHONDONTWRITEBYTECODE", "1", 1);  // (no __pycache__ growing in the app's folder)
  setenv("PYTHONIOENCODING", "utf-8", 1);
  setenv("LD_LIBRARY_PATH", libs.c_str(), 1);  // (libpython and its two helpers, for the python program)
  setenv("HOME", own.c_str(), 1);
  std::thread([=] {
    std::error_code ec;
    const std::string want = ReadAsset("tools_stamp.txt");
    std::string have;
    if (FILE* f = std::fopen((own / "tools_stamp.txt").c_str(), "rb")) {
      char b[256];
      const size_t n = std::fread(b, 1, sizeof b, f);
      have.assign(b, n);
      std::fclose(f);
    }
    std::string error;
    if (want.empty()) {
      error = "this build carries no converters";
    } else if (want != have) {
      const fs::path tmp = own / "tmp";
      fs::create_directories(tmp, ec);
      if (status) status("Unpacking the converters (once after an install, about a minute) ...");
      error = Unpack("python.zip", home, tmp);
      if (error.empty()) error = Unpack("tools.zip", own / "Mod Maker Tools", tmp);
      if (error.empty())
        if (FILE* f = std::fopen((own / "tools_stamp.txt").c_str(), "wb")) std::fwrite(want.data(), 1, want.size(), f), std::fclose(f);
    }
    // (the links every start: the app's library folder moves with each install)
    if (error.empty() && !libs.empty()) {
      Link(fs::path(libs) / "libmmpython.so", home / "python.exe");
      Link(fs::path(libs) / "libsvrmod.so", own / "Mod Maker Tools" / "svrmod.exe");
      if (access((fs::path(libs) / "libffmpeg.so").c_str(), X_OK) == 0)
        Link(fs::path(libs) / "libffmpeg.so", own / "Tools" / "ffmpeg" / "ffmpeg.exe"),
            // (and by its plain name: the scripts' shutil.which('ffmpeg') adds no ".exe" off Windows)
            Link(fs::path(libs) / "libffmpeg.so", own / "Tools" / "ffmpeg" / "ffmpeg");
      if (access((fs::path(libs) / "libvgmstream.so").c_str(), X_OK) == 0)
        Link(fs::path(libs) / "libvgmstream.so", own / "Mod Maker Tools" / "vgmstream" / "vgmstream-cli.exe"),
            Link(fs::path(libs) / "libvgmstream.so", own / "Mod Maker Tools" / "vgmstream" / "vgmstream-cli");
      if (access((fs::path(libs) / "libmmpython.so").c_str(), X_OK) != 0) error = "the python program is not in the app (" + libs + ")";
    }
    if (done) done(error);
  }).detach();
}

}  // namespace mm::android
