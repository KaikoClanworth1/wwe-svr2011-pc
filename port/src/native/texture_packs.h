// WWE SmackDown vs. Raw 2011 - texture dumps and texture packs (as Dolphin
// has them), for the native renderer's texture cache (textures.cpp).
//
// A texture is known by its content hash: XXH3 of its top level's blocks,
// untiled, as the GPU reads them (textures.cpp ContentHash). For DXT and
// A8R8G8B8 that is the top level of the PC DDS in the game's pac files, so
// the same texture hashes the same on every run, version and machine.
//
// Dumps (native_dump_textures, a launcher switch for pack makers): every
// texture shown is written once to "Texture Dumps\<owner>\" as a PNG named
// <owner>_<name>_<hash16>.png - the owner (pac file: ch118_a1, bg17,
// menuHD...) and the game's own texture name from its pac texture bundle,
// found by an index of the pac files built on a thread the first time and
// cached (UserData\cache\texture_names.txt). Loose DDS without a name in the
// pac get <owner>_e<entry id>; textures not in the files (made at run time)
// tex_<w>x<h>_<format>_<hash16>. Written before the index is ready, a file
// is renamed once it is.
//
// Packs (native_texture_packs, the launchers' Texture packs lists): folders
// in "Texture Packs\"; any file (any subfolder) whose name ends with _<hash16>
// (or is <hash16>) .png or .dds replaces that texture, at any resolution. The
// first enabled pack that has a hash wins. Files are read and decoded on a
// thread when the texture is first shown (it shows the game's own until
// then). PNGs get a box-filtered mip chain; a DDS (DXT1/3/5 or 32-bit
// uncompressed) keeps its own mips.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace svr2011::native::texture_packs {

enum class Format : uint8_t { kRGBA8, kBC1, kBC2, kBC3 };

struct Replacement {
  uint32_t width = 0, height = 0;
  Format format = Format::kRGBA8;
  // Each level tightly packed: rows of pixels (RGBA8) or of 4x4 blocks (BC).
  std::vector<std::vector<uint8_t>> levels;
};

// Reads the settings, indexes the enabled packs and starts the threads
// (once; the texture cache calls it). Not with g_mutex held.
void Start();
// Content hashes needed: packs with files enabled, or dumping.
bool Active();
bool Dumping();

enum class Lookup { kNone, kPending, kReady };
// kNone: no enabled pack has it (or its file can't be read); kPending: being
// read (asked for now if not yet); kReady: *out holds it (handed over once;
// asked again later it is read again).
// (overrides_only: a run-time override alone, never a pack - the pad pictures' sizes)
Lookup Find(uint64_t hash, std::shared_ptr<const Replacement>* out, bool overrides_only = false);

// A texture shown (once per hash; later calls are ignored): its top level as
// RGBA8 rows, as it looks (the fetch constant's swizzle applied). `format`:
// a short tag for unnamed files (dxt1, dxt5, rgba...).
bool WantDump(uint64_t hash);  // not dumped yet (call before converting)
void Dump(uint64_t hash, uint32_t width, uint32_t height, std::vector<uint8_t> rgba, const char* format);

// Run-time overrides (Extra Universe Mode: a custom show's logo and loading picture on its day only). A file
// replaces the texture with this content hash until cleared - before any pack; the texture cache uploads the
// texture again when its override is set, changed or cleared (textures.cpp). Nothing here does anything until
// KeepSize or SetOverride is called.
//   KeepSize(width, height): from now on textures of exactly this size get their content hash even with no pack
//   enabled, so one shown before an override is set can still be found by it. Exact sizes only (a logo, a panel),
//   a short list: hashing every texture is a pack's cost, not paid for this (phones).
//   HashFor: whether a texture of that size gets its hash - a pack or the dumps are on, or KeepSize has the size.
void KeepSize(uint32_t width, uint32_t height);
bool HashFor(uint32_t width, uint32_t height);
void SetOverride(uint64_t hash, const std::filesystem::path& file);
void ClearOverride(uint64_t hash);
// A counter that goes up with every SetOverride / ClearOverride that changed something, and one per hash (0: never
// overridden) - the texture cache's cheap check.
uint32_t OverrideGeneration();
uint32_t OverrideStamp(uint64_t hash);

// Copies (Extra Universe Mode's LOOK: a stock show's look - EXTRA_UNIVERSE.md 33.4): the first time a texture with a
// wanted content hash is uploaded, its top level is written as a PNG to the file given - on the player's machine, from
// their own game. A hash leaves the list once its file is written (or exists at KeepCopy). Nothing is checked while
// nothing is wanted (an atomic count); while a hash is wanted, each hashed upload takes the lock once to look. The writes have their own low-priority thread, started by the first KeepCopy.
//   WantCopy: call before decoding (cheap); Copy: the decoded top level (RGBA8 rows, the swizzle applied - DumpPixels).
void KeepCopy(uint64_t hash, const std::filesystem::path& file);
bool WantCopy(uint64_t hash);
void Copy(uint64_t hash, uint32_t width, uint32_t height, std::vector<uint8_t> rgba);

// PNG (8-bit RGBA, deflate) - the dumps' writer.
std::vector<uint8_t> EncodePng(const uint8_t* rgba, uint32_t width, uint32_t height);

}  // namespace svr2011::native::texture_packs
