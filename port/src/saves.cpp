// WWE SmackDown vs. Raw 2011 - saves as plain files (saves.h).

#include "saves.h"

#include <chrono>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xam/content_manager.h>

#include "generated/default/svr2011_init.h"

#include "fps_overlay.h"
#include "save_safe.h"

namespace svr2011 {

namespace {

namespace fs = std::filesystem;

constexpr const char* kTitleDir = "5451085D";
constexpr const char* kSavedGameDir = "00000001";

// Where the save and the installed DLC are, for the sub_827237B0 hook below (set by UseFlatSaves).
fs::path g_saves_dir, g_user_data_dir;

bool IsProfileDir(const fs::path& p) {
  const std::string name = p.filename().string();
  if (name.size() != 16 || name == "0000000000000000") return false;
  for (char c : name)
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
  return true;
}

// One package folder -> <saves>\<name> (its single file) or, with more files,
// the folder itself; header and thumbnail -> <saves>\.info.
void MovePackage(const fs::path& package, const fs::path& header, const fs::path& saves) {
  const std::string name = package.filename().string();
  const fs::path info = saves / ".info";
  std::error_code ec;
  if (fs::exists(saves / name)) {
    REXLOG_WARN("[svr2011] saves: {} is already in {}; the old copy stays in {}", name,
                saves.string(), package.string());
    return;
  }
  std::vector<fs::path> files;
  bool dirs = false;
  for (const auto& e : fs::directory_iterator(package, ec)) {
    if (e.is_directory()) {
      dirs = true;
    } else if (e.path().filename() == "__thumbnail.png") {
      fs::rename(e.path(), info / (name + ".png"), ec);
    } else {
      files.push_back(e.path());
    }
  }
  if (files.size() == 1 && !dirs) {
    fs::rename(files[0], saves / name, ec);
    if (ec) {
      REXLOG_WARN("[svr2011] saves: could not move {} ({})", files[0].string(), ec.message());
      return;
    }
    const std::string inner = files[0].filename().string();
    if (inner != "SaveData.Dat") {
      if (FILE* f = std::fopen((info / (name + ".file")).string().c_str(), "wb")) {
        std::fwrite(inner.data(), 1, inner.size(), f);
        std::fclose(f);
      }
    }
    fs::remove(package, ec);
  } else {
    fs::rename(package, saves / name, ec);
    if (ec) {
      REXLOG_WARN("[svr2011] saves: could not move {} ({})", package.string(), ec.message());
      return;
    }
  }
  if (fs::exists(header)) fs::rename(header, info / (name + ".header"), ec);
  REXLOG_INFO("[svr2011] saves: moved {} to {}", name, saves.string());
}

// The display name the game gives a save file ("00CreateSuperStar.cas" ->
// "01.CREATED SUPERSTAR"). Replays and highlight reels are named by the
// player; a copy that lost theirs gets a numbered one.
std::string DisplayName(const std::string& file) {
  if (file == "SaveData.dat") return "WWE SmackDown vs. RAW 2011";
  static const struct {
    const char* suffix;
    const char* name;
  } kKinds[] = {{"CreateSuperStar.cas", "CREATED SUPERSTAR"},
                {"PaintTool.pt", "PAINT TOOL"},
                {"RecordingDat.rec", "REPLAY"},
                {"SceneDat.scn", "HIGHLIGHT REEL"}};
  for (const auto& k : kKinds) {
    const std::string suffix = k.suffix;
    if (file.size() == suffix.size() + 2 && file.compare(2, std::string::npos, suffix) == 0 &&
        std::isdigit(static_cast<unsigned char>(file[0])) &&
        std::isdigit(static_cast<unsigned char>(file[1]))) {
      char name[64];
      std::snprintf(name, sizeof(name), "%02d.%s", std::stoi(file.substr(0, 2)) + 1, k.name);
      return name;
    }
  }
  return file;
}

// Saves copied without their .info headers (copy tools that skip hidden or
// dot folders, e.g. to a Steam Deck): the game then reports the Created
// Superstar data as damaged, as it finds them by their display names. The
// headers are rebuilt (XCONTENT_AGGREGATE_DATA, as the runtime writes them).
void RestoreHeaders(const fs::path& saves) {
  std::error_code ec;
  const fs::path info = saves / ".info";
  fs::create_directories(info, ec);
  for (const auto& e : fs::directory_iterator(saves, ec)) {
    const std::string file = e.path().filename().string();
    if (file.empty() || file[0] == '.') continue;
    const fs::path header = info / (file + ".header");
    if (fs::exists(header)) continue;
    uint8_t h[328] = {};
    h[3] = 1;  // device_id
    h[7] = 1;  // content_type: saved game
    const std::string name = DisplayName(file);
    for (size_t i = 0; i < name.size() && i < 127; ++i) h[8 + i * 2 + 1] = uint8_t(name[i]);
    for (size_t i = 0; i < file.size() && i < 41; ++i) h[264 + i] = uint8_t(file[i]);
    const uint8_t title[4] = {0x54, 0x51, 0x08, 0x5D};  // xuid (312) 0, title_id (320)
    std::memcpy(h + 320, title, 4);
    if (FILE* f = std::fopen(header.string().c_str(), "wb")) {
      std::fwrite(h, 1, sizeof(h), f);
      std::fclose(f);
      REXLOG_INFO("[svr2011] saves: rebuilt the missing header of {} (\"{}\")", file, name);
    }
  }
}

}  // namespace

void UseFlatSaves(rex::system::KernelState* kernel_state, const fs::path& user_data,
                  const fs::path& saves) {
  std::error_code ec;
  fs::create_directories(saves / ".info", ec);
  for (const auto& profile : fs::directory_iterator(user_data, ec)) {
    if (!profile.is_directory() || !IsProfileDir(profile.path())) continue;
    const fs::path packages = profile.path() / kTitleDir / kSavedGameDir;
    const fs::path headers = profile.path() / kTitleDir / "Headers" / kSavedGameDir;
    std::vector<fs::path> list;
    for (const auto& p : fs::directory_iterator(packages, ec))
      if (p.is_directory()) list.push_back(p.path());
    for (const auto& p : list) MovePackage(p, headers / (p.filename().string() + ".header"), saves);
  }
  RestoreHeaders(saves);
  // A save the game was ended in the middle of (save_safe.h): a part of a file left in .mount is put aside before
  // the runtime would move it over the save; then the set is checked and its last whole copy kept.
  const auto log = [](int level, const std::string& text) {
    if (level == 0)
      REXLOG_INFO("{}", text);
    else if (level == 1)
      REXLOG_WARN("{}", text);
    else
      REXLOG_ERROR("{}", text);
  };
  const auto t0 = std::chrono::steady_clock::now();
  g_saves_dir = saves;
  g_user_data_dir = user_data;
  try {  // (a copy of a save the game didn't load, cut short: sub_827237B0 below)
    save_safe::TidyNotLoaded(saves, log);
  } catch (...) {
    log(2, "[svr2011] saves: tidying copies of saves the game didn't load failed (an error while reading .aside)");
  }
  save_safe::CheckLeftovers(saves, log);
  if (kernel_state && kernel_state->content_manager()) {
    kernel_state->content_manager()->SetFlatSavesRoot(saves);
    REXLOG_INFO("[svr2011] saves: {}", saves.string());
  }
  const save_safe::SetResult kept = save_safe::KeepSet(saves, log);
  REXLOG_INFO("[svr2011] saves: checked in {} ms{}",
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(),
              kept.snapshot ? " - previous copy updated (" + std::to_string(kept.copied) + " files copied)" : "");
  if (kept.restored)
    ShowNotice("Your save was damaged, so the game brought back the copy from before your last session.", 40.0f);
}

// -- A save the game didn't load ---------------------------------------------------------------------------
//
// sub_827237B0 checks a SaveData.dat the game has read (r3: the reader, +68 the file's bytes): its head and
// checksum, then the DLC it was saved with (u32 at 0x7DC60, bit n = the package with number n) against the
// packages mounted now (sub_8259C760 -> sub_82589C58 / sub_82589B18: the list at *0x82EC2038 + 208, 32 objects,
// each one's number at +160). 0: loaded (sub_8257A218). 1: head or checksum off. 3: a package missing - the
// game says "Some save data cannot be used as Downloadable Content appears to be missing or damaged", goes on
// with a new game, and its first save writes over the file. The hook only looks at the answer: the save set is
// kept first (save_safe::KeepNotLoaded, not on Switch until its save storage is read) and the player told.

namespace {

uint32_t GuestBe32(const uint8_t* base, uint32_t address) {
  const uint8_t* p = base + address;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

void SaveLog(int level, const std::string& text) {
  if (level == 0)
    REXLOG_INFO("{}", text);
  else if (level == 1)
    REXLOG_WARN("{}", text);
  else
    REXLOG_ERROR("{}", text);
}

void SaveNotLoaded(const uint8_t* base, uint32_t reader, uint32_t answer, uint32_t lr) {
  // (nothing may leave this: on the game thread an exception is a crash at the title screen)
  try {
    std::error_code ec;
    if (g_saves_dir.empty() || !fs::is_regular_file(g_saves_dir / "SaveData.dat", ec)) {
      // (no file on disk - a first start, or nothing that could be lost: nothing kept, nothing said)
      SaveLog(0, "[svr2011] saves: the game's save check answered " + std::to_string(answer) +
                     " with no SaveData.dat on disk - nothing to keep");
      return;
    }
    char from[48];
    std::snprintf(from, sizeof(from), " (check called from %08X)", lr);
    std::string names, short_names;  // ("Vol02 (Lex Luger, ...)" in the notice, "Vol02" in the folder's name)
    if (answer == 3) {
      const uint32_t data = reader ? GuestBe32(base, reader + 68) : 0;
      const uint32_t in_save = data ? GuestBe32(base, data + 0x7DC60) : 0;
      uint32_t mounted = 0;
      if (const uint32_t list = GuestBe32(base, 0x82EC2038)) {
        for (uint32_t i = 0; i < 32; ++i) {
          const uint32_t dlc = GuestBe32(base, list + 208 + 4 * i);
          const uint32_t number = dlc ? GuestBe32(base, dlc + 160) : 32;
          if (number < 32) mounted |= 1u << number;
        }
      }
      const uint32_t missing = in_save & ~mounted;
      for (const std::string& n : save_safe::DlcNames(g_user_data_dir / "0000000000000000" / kTitleDir / "00000002",
                                                      missing)) {
        names += (names.empty() ? "" : ", ") + n;
        short_names += (short_names.empty() ? "" : ", ") + n.substr(0, n.find(" ("));
      }
      if (names.empty()) names = "unknown";
      char masks[96];
      std::snprintf(masks, sizeof(masks), " (DLC in the save %08X, installed now %08X)", in_save, mounted);
      SaveLog(1, "[svr2011] saves: the game didn't load SaveData.dat - it was saved with DLC that isn't installed: " +
                     names + masks + from);
    } else {
      SaveLog(1, std::string("[svr2011] saves: the game didn't load SaveData.dat - its head or checksum is off") + from);
    }
    // (the folder: "<date> not loaded - Vol02, Vol03 missing" / "... - DLC 5 missing" / "... - damaged")
    const std::string why = answer == 3 ? (short_names.empty() ? names : short_names) + " missing" : "damaged";
    save_safe::NotLoaded::What what = save_safe::NotLoaded::What::kFailed;
#if defined(__SWITCH__)
    SaveLog(1, "[svr2011] saves: no copy kept on Switch (its save storage isn't read yet)");
#else
    what = save_safe::KeepNotLoaded(g_saves_dir, why, &SaveLog).what;
#endif
    const std::string notice = save_safe::NotLoadedNotice(int(answer), names, what);
    if (!notice.empty()) ShowNotice(notice, 40.0f);
  } catch (const std::exception& e) {
    SaveLog(2, std::string("[svr2011] saves: keeping a save the game didn't load failed: ") + e.what());
  } catch (...) {
    SaveLog(2, "[svr2011] saves: keeping a save the game didn't load failed");
  }
}

}  // namespace

}  // namespace svr2011

REX_EXTERN(__imp__sub_827237B0);
REX_HOOK_RAW(sub_827237B0) {
  const uint32_t reader = ctx.r3.u32, lr = uint32_t(ctx.lr);  // (the caller, for the log)
  __imp__sub_827237B0(ctx, base);
  const auto answer = ctx.r3.u64;
  if (answer == 1 || answer == 3) svr2011::SaveNotLoaded(base, reader, uint32_t(answer), lr);
  ctx.r3.u64 = answer;
}
