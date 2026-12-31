// WWE SmackDown vs. Raw 2011 - native renderer (see native_renderer.h).
//
// Every draw is made with the game's own (converted) shaders, vertex/index data,
// constants and render state, into host render targets standing in for the
// EDRAM surfaces; resolves copy them into the textures the game samples
// (textures.cpp loads the rest from guest memory), and the front buffer is
// shown at Present.

#include "android_perf.h"
#include "frame_rate.h"
#include "display_modes.h"
#include "png_write.h"
#include "native/native_renderer.h"

#include <algorithm>
#include <array>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
#include <cctype>
#include <cmath>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <sstream>
#include <fstream>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#include <dxgi.h>  // (VideoMemoryBytes)
#else
#include <sys/resource.h>
#endif

#include <fmt/format.h>

#if defined(__x86_64__) || defined(_M_X64)
#include <tmmintrin.h>
#else
// (ARM: the SSSE3 shuffle through SIMDe, as the recompiled code does)
#define SIMDE_ENABLE_NATIVE_ALIASES
#include <simde/x86/ssse3.h>
#endif

#include <plume_render_interface.h>
#if defined(_WIN32)
#include <plume_d3d11.h>  // (slot tables: a view's swizzle)
#endif

namespace svr2011 { bool GuestReadable(uint32_t address); }  // (frame_rate.cpp)
namespace svr2011 { std::string DrawMakerChain(); }  // (frame_rate.cpp: test aid, the census)
namespace svr2011 {  // (frame_rate.cpp: LIGHT BEAMS off - what the running command's draw is; objects left out)
void BeamDrawSeen(bool beam, bool in_match);
uint32_t BeamObjectsCutTake();
}

#include <rex/cvar.h>
#include <rex/external_frame.h>
#include <rex/filesystem.h>
#include <rex/hash.h>
#include <rex/logging.h>
#include <rex/graphics/pipeline/texture/util.h>
#include <rex/ppc.h>
#include <rex/system/xmemory.h>
#include <rex/thread.h>
#include <rex/ui/presenter.h>

#include "crash_report.h"
#include <SDL3/SDL_messagebox.h>     // (OnHostGpuLost's notice)
#include <rex/system/gpu_plugin.h>  // (SetHostGpuLossHandler)
#include "native/gpu.h"
#include "native/recording_list.h"
#if SVR2011_FSR2
#include "native/fsr2.h"
#if SVR2011_DLSS
#include "native/dlss.h"
#endif
#endif
#include "native/guest_d3d.h"
#include "native/textures.h"
#include "free_cam.h"
#include "gpu_probe.h"
#include "../util.h"
#include "../free_cam.h"
#if SVR2011_DEBUG_SUITE
#include "debug_suite/debug_suite.h"
#endif

// Default "main" (as the launcher): settings files without the key use it.
#if defined(__ANDROID__)
constexpr bool kScaleEffectsDefault = false;  // (phones: shadows and effects at the console's size)
#else
constexpr bool kScaleEffectsDefault = true;
#endif
REXCVAR_DEFINE_BOOL(native_scale_effects, kScaleEffectsDefault, "GPU",
                    "Native renderer: render shadows, reflections and glow at the render scale too "
                    "(false: at the Xbox 360's size, faster on weak GPUs)");

REXCVAR_DEFINE_DOUBLE(native_shadow_size, 1.0, "GPU",
                      "Native renderer: the shadow map's size, a share of its full size (1, 0.5, 0.25: SHADOW QUALITY "
                      "HIGH, MEDIUM, LOW) - smaller is cheaper and blurrier.");
REXCVAR_DEFINE_BOOL(native_light_beams, true, "GPU",
                    "Native renderer: the arena's light beams in matches - spotlight cones, lamp flares, banner glow "
                    "(false: left out - about a quarter fewer draws, for phones whose render thread is per-draw "
                    "bound). Applies at once.");
REXCVAR_DEFINE_BOOL(native_lazy_clear, true, "GPU",
                    "Native renderer: a render target cleared again with nothing drawn into it since its last clear "
                    "is left as it is (each such clear was a render pass of its own; false: every clear runs)");
REXCVAR_DEFINE_BOOL(native_shadows, true, "GPU",
                    "Native renderer: the characters' and the arena's real-time shadows (false: nothing "
                    "is drawn into the shadow map - no shadows, fewer draws). Applies at once.");

// On by default only on phones, where the driver's command recording is a
// large part of the render thread; on a PC (D3D12, Batista's entrance at
// 5,400 draws) handing the commands over cost more than recording them.
#if defined(__ANDROID__)
constexpr bool kRecordThreadDefault = true;
#else
constexpr bool kRecordThreadDefault = false;
#endif
REXCVAR_DEFINE_BOOL(native_record_thread, kRecordThreadDefault, "GPU",
                    "Native renderer: record the GPU commands on a second thread (recording_list.h), "
                    "off the game's render thread");

// Test aid (frames above 60: is there room on the GPU for a second frame?): every frame's GPU time from a timestamp
// pair at its start and end, as "native perf: gpu ..." in the 5 s log. The figures arrive kFrames later (no wait).
// Not with in-between frames on (they replay the frame's list) or a frame submitted in parts (the last part only).
REXCVAR_DEFINE_BOOL(native_gpu_time, false, "GPU", "Native renderer test aid: log each frame's GPU time (timestamps)");
REXCVAR_DECLARE(bool, vsync);      // (the SDK presenter's: InterpScreenFits)
REXCVAR_DECLARE(bool, vsync_vrr);  // (VSync on: one present per refresh - off: the newest frame at each refresh)
REXCVAR_DEFINE_INT32(native_frame_interp, 0, "GPU",
                     "Native renderer, in testing (Direct3D 12, Vulkan): in-between frames drawn and shown between every two "
                     "of the game's 60 (the world stays at 60 Hz) - 2: one (120 shown), 3: two (180), 4: three (240); "
                     "1: as many as stay under the screen's refresh rate (240 Hz: 180, 144 / 165 Hz: 120; under 123 "
                     "Hz: none) - for variable refresh screens; 0 - off");

REXCVAR_DEFINE_BOOL(native_widescreen, true, "GPU",
                    "Native renderer: matches as wide as a wider-than-16:9 window (the HUD and "
                    "menus stay 16:9)");

REXCVAR_DEFINE_BOOL(native_prepare_pipelines, true, "GPU",
                    "Native renderer: build the known pipelines in the background while in the menus, "
                    "so scenes don't stutter compiling them");

REXCVAR_DEFINE_BOOL(native_resolve_write_back, true, "GPU",
                    "Native renderer: copy one-off render-to-texture results back to the game's memory "
                    "(Superstar Threads attire baking reads them)");

REXCVAR_DEFINE_BOOL(native_constant_check, false, "GPU",
                    "Debug: also hash the shader constants and log when a reused upload was "
                    "stale (checks the D3D dirty tracking the native renderer relies on)");

REXCVAR_DEFINE_INT32(native_aa, 0, "GPU",
                     "Native renderer anti-aliasing (supersampling): 1 off, 2 / 3 / 4 = that many times the "
                     "screen's resolution per side (4 / 9 / 16 samples a pixel, within native_max_scale); "
                     "0: native_2x_msaa decides (on = 2)");

REXCVAR_DEFINE_DOUBLE(native_render_scale, 1.0, "GPU",
                      "Native renderer: the scene's resolution below the Xbox 360's 720p for weak GPUs "
                      "(0.5 = 640 x 360, scaled up to the screen; 0.25 - 1). The HUD and menus' 2D art "
                      "are drawn into the same scene, so they get softer too.");

#if defined(__SWITCH__)
#define SVR_DYNAMIC_SCALE_DEFAULT true
#else
#define SVR_DYNAMIC_SCALE_DEFAULT false
#endif
REXCVAR_DEFINE_BOOL(native_dynamic_scale, SVR_DYNAMIC_SCALE_DEFAULT, "GPU",
                    "Native renderer, Switch: the scene's resolution follows the GPU's time a frame - lowered in steps "
                    "(85%, 75%, 480p) while a frame takes the GPU longer than the frame rate allows, raised again when "
                    "there is room. native_render_scale is the most it goes to.");
REXCVAR_DEFINE_DOUBLE(native_dynamic_scale_min, 2.0 / 3.0, "GPU",
                      "Native renderer, Switch: the least native_dynamic_scale goes to (0.667 = 480p; 0.5 - 1)");

REXCVAR_DEFINE_INT32(native_scene_height, 0, "GPU",
                     "Native renderer: the scene's height in pixels, between the 720p steps (900 / 1080: "
                     "2x scaled down to it). 0: native_max_scale and native_render_scale decide.");

REXCVAR_DEFINE_STRING(native_upscale, "off", "GPU",
                      "Native renderer upscaling: off (the scene at the window's resolution or above, averaged "
                      "down), fsr1 (AMD FSR 1: the scene rendered smaller - native_upscale_quality - and "
                      "scaled up to the window edge-adaptively, then sharpened; the HUD scaled with it) or fsr2 "
                      "(experimental, Direct3D 12 / Vulkan: AMD FSR 2 - the match scene gathered over frames from "
                      "its depth, motion and native_jitter; FSR 1 where it can't run).");

REXCVAR_DEFINE_BOOL(native_jitter, false, "GPU",
                    "Native renderer (temporal upscaling groundwork, experimental): the match scene's 3D draws "
                    "moved by a sub-pixel offset each frame (Halton 2,3; 8 frames). On its own it only shakes "
                    "the picture by under a pixel - for a temporal upscaler (FSR 2 / DLSS) to gather.");

REXCVAR_DEFINE_INT32(native_upscale_quality, 1, "GPU",
                     "FSR 1's render size: 0 Ultra Quality (77% of the window's height), 1 Quality (67%), "
                     "2 Balanced (59%), 3 Performance (50%)");

REXCVAR_DEFINE_DOUBLE(native_upscale_sharpness, 0.8, "GPU", "FSR 1's sharpening, 0 (none) - 1 (the most)");

REXCVAR_DEFINE_INT32(native_max_scale, 8, "GPU",
                     "Native renderer: the largest render scale (1 = the Xbox 360's 720p, up to 8 = 5760 lines; "
                     "4, AUTO before 8K, counts as 8). The scale follows the window; phones start at 1.");

REXCVAR_DEFINE_STRING(native_texture_quality, "high", "GPU",
                      "Native renderer texture quality: high - as the game has them; medium / low - big "
                      "mipmapped textures start at the game's own half / quarter size mipmap (a quarter / "
                      "a sixteenth of the memory and upload); menus, fonts and pictures stay sharp")
    .allowed({"high", "medium", "low"});

REXCVAR_DEFINE_STRING(native_renderer, "main", "GPU",
                      "Native renderer: main - the game always draws with it (the emulator only "
                      "runs the GPU command stream). (off and shadow are old values: they mean main.)")
    .allowed({"off", "main", "shadow"})
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace texture_util = rex::graphics::texture_util;

#if defined(__SWITCH__)
#include <plume_vulkan.h>  // (the GPU time per pass)
#endif
namespace plume {
extern std::atomic<uint32_t> g_svr_render_passes;  // (plume_vulkan.cpp: render passes begun)
extern std::atomic<uint64_t> g_svr_render_pass_pixels;
}  // namespace plume

namespace svr2011::native {

using plume::RenderFormat;
using plume::RenderTextureLayout;
namespace RenderBarrierStage = plume::RenderBarrierStage;

namespace {

// ---------------------------------------------------------------------------
// constants and small helpers

constexpr uint32_t kWidth = 1280;
constexpr uint32_t kHeight = 720;
constexpr uint32_t kFrames = 3;                   // frames in flight
// Frames are drawn into these and handed to the emulator's presentation;
// enough that one is never redrawn while the emulator's queue may still
// read it.
constexpr uint32_t kOutputs = 6;
// The per-frame upload ring's size: 64 MB. (Test aid SVR2011_TEST_RING_MB=<MB>: another size - is a fault a full or
// overwritten ring?)
const uint64_t kRingSize = [] {
  const char* v = std::getenv("SVR2011_TEST_RING_MB");
  const uint64_t mb = v ? std::strtoull(v, nullptr, 10) : 0;
  return (mb >= 16 && mb <= 1024 ? mb : 64) << 20;
}();
uint64_t g_ring_peak = 0;     // (the most of a frame's ring used, since the last 5 s line)
uint32_t g_ring_refused = 0;  // (allocations that didn't fit, since then)
// Mapped past the ring's end: shaders indexing constants may read up to a
// constant buffer view's 64 KB past an allocation near the end.
constexpr uint64_t kRingSlack = 64ull << 10;
constexpr uint32_t kSrvHeapSize = 16384;   // per texture table: 0-2 placeholders, then textures
constexpr uint32_t kSamplerHeapSize = 2000;  // 0 default linear wrap, then per fetch state
constexpr uint32_t kMaxColorTargets = 256;
constexpr uint32_t kMaxDepthTargets = 64;
constexpr uint32_t kGpuTimeoutMs = 3000;

// Shader constant sizes (XenosRecomp contract).
constexpr uint32_t kVertexConstantsBytes = 256 * 16;
constexpr uint32_t kPixelConstantsBytes = 256 * 16;  // all 256 (the skin shaders use c224+)
constexpr uint32_t kSharedConstantsBytes = 34 * 16;

inline uint32_t Be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
inline uint16_t Be16(const uint8_t* p) { return uint16_t((p[0] << 8) | p[1]); }
inline float BeFloat(const uint8_t* p) {
  const uint32_t u = Be32(p);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

// Byte-swapped copies of 32-bit / 16-bit words, 16 bytes at a time (NEON's
// vrev on ARM - SIMDe's emulated SSSE3 shuffle cost ~3% of the phone's render
// thread - and SSSE3 on x86). Whole 16-byte stores also suit the upload
// ring, which on phones is uncached memory.
void Swap32(uint8_t* dst, const uint8_t* src, size_t bytes) {
  size_t i = 0;
#if defined(__aarch64__)
  for (; i + 16 <= bytes; i += 16) vst1q_u8(dst + i, vrev32q_u8(vld1q_u8(src + i)));
#else
  const __m128i swap = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
  for (; i + 16 <= bytes; i += 16) {
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_shuffle_epi8(v, swap));
  }
#endif
  for (; i + 4 <= bytes; i += 4) {
    uint32_t w;
    std::memcpy(&w, src + i, 4);
    w = _byteswap_ulong(w);
    std::memcpy(dst + i, &w, 4);
  }
}

void Swap16(uint8_t* dst, const uint8_t* src, size_t bytes) {
  size_t i = 0;
#if defined(__aarch64__)
  for (; i + 16 <= bytes; i += 16) vst1q_u8(dst + i, vrev16q_u8(vld1q_u8(src + i)));
#else
  const __m128i swap = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
  for (; i + 16 <= bytes; i += 16) {
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), _mm_shuffle_epi8(v, swap));
  }
#endif
  for (; i + 2 <= bytes; i += 2) {
    dst[i] = src[i + 1];
    dst[i + 1] = src[i];
  }
}

uint64_t Fnv1a(const uint8_t* p, size_t n) {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
  return h;
}

// ---------------------------------------------------------------------------
// guest memory

rex::memory::Memory* g_memory = nullptr;
// TranslateVirtual without its out-of-line heap lookup (~3% of a phone's
// render thread in heavy entrances): the host offset of each 1 MB of the
// guest address space (the heaps' bounds are 1 MB multiples), set at Attach.
uint8_t* g_virtual_base = nullptr;
uint32_t g_virtual_offset[4096];

inline const uint8_t* Virtual(uint32_t address) {
  return g_virtual_base + address + g_virtual_offset[address >> 20];
}
const uint8_t* Physical(uint32_t address) { return g_memory->TranslatePhysical(address); }
// Addresses stored in the game's D3D objects (vertex/index buffers, textures)
// are guest *virtual* (0xA0000000+ / 0xE0000000+ physical-memory views); the
// 0xE... view is offset by a page on the host, so they must be translated as
// virtual. The fetch constants in the device's register mirror hold true
// physical addresses instead (Physical()).
const uint8_t* ObjectData(uint32_t address) { return Virtual(address); }
const uint8_t* Device() { return Virtual(guest::kDeviceAddress); }
uint32_t Reg(uint32_t reg) { return Be32(Device() + guest::RegisterOffset(reg)); }
float RegFloat(uint32_t reg) { return BeFloat(Device() + guest::RegisterOffset(reg)); }

// Xenos register numbers used here.
enum : uint32_t {
  RB_SURFACE_INFO = 0x2000,
  PA_SC_WINDOW_SCISSOR_TL = 0x2011,  // (D3D's mirror slots; see Draw)
  PA_SC_WINDOW_SCISSOR_BR = 0x2012,
  RB_COLOR_INFO = 0x2001,
  RB_DEPTH_INFO = 0x2002,
  RB_COLOR_MASK = 0x2104,
  RB_BLEND_RED = 0x2105,
  RB_STENCILREFMASK = 0x210D,
  RB_ALPHA_REF = 0x210E,
  PA_CL_VPORT_XSCALE = 0x210F,
  PA_CL_VPORT_XOFFSET = 0x2110,
  PA_CL_VPORT_YSCALE = 0x2111,
  PA_CL_VPORT_YOFFSET = 0x2112,
  PA_CL_VPORT_ZSCALE = 0x2113,
  PA_CL_VPORT_ZOFFSET = 0x2114,
  RB_DEPTHCONTROL = 0x2200,
  RB_BLENDCONTROL0 = 0x2201,
  RB_COLORCONTROL = 0x2202,
  PA_SU_SC_MODE_CNTL = 0x2205,
  PA_CL_VTE_CNTL = 0x2206,
  PA_SU_VTX_CNTL = 0x2302,
  PA_SU_POLY_OFFSET_FRONT_SCALE = 0x2380,  // then FRONT_OFFSET, BACK_SCALE, BACK_OFFSET
  RB_DEPTH_CLEAR = 0x231D,
  RB_COLOR_CLEAR = 0x231E,
};

// ---------------------------------------------------------------------------
// shaders

struct ShaderInput {
  std::string semantic;
  uint32_t index;
  bool is_uint;
  int location;  // Vulkan input location (-1: in declaration order)
};

struct Shader {
  uint64_t hash = 0;
  bool pixel = false;
  bool loaded = false;
  bool missing = false;
  std::vector<uint8_t> code[3];  // [0] base, [1] packed normals (vs), [2] alpha test (ps)
  std::unique_ptr<plume::RenderShader> compiled[3];
  std::vector<ShaderInput> inputs;
  std::vector<std::pair<uint32_t, uint32_t>> textures;  // (fetch slot, 0 2D / 1 3D / 2 cube)
};

std::mutex g_shader_mutex;
std::unordered_map<uint32_t, Shader> g_shaders;  // guest shader object -> shader

std::filesystem::path ShaderDirectory() {
  char* v = nullptr;
  size_t n = 0;
  std::filesystem::path dir;
  if (_dupenv_s(&v, &n, "SVR2011_NATIVE_SHADERS") == 0 && v) {
    dir = v;
    free(v);
  } else {
    dir = rex::filesystem::GetExecutableFolder() / "native_shaders";
  }
  return dir;
}

std::vector<uint8_t> ReadFile(const std::filesystem::path& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// A converted shader: "<name><backend extension>". Installed, the DXIL and
// SPIR-V files share native_shaders\; in the converter's output (a dev
// SVR2011_NATIVE_SHADERS pointing at .../dxil) SPIR-V is in ../spirv.
std::filesystem::path ShaderFile(const std::string& name) {
  static const std::filesystem::path dir = ShaderDirectory();
  const std::string file = name + backend::ShaderExtension();
  std::error_code ec;
  if (!std::filesystem::exists(dir / file, ec) && dir.filename() == "dxil")
    return dir.parent_path() / "spirv" / file;
  return dir / file;
}

// The shaders' folder packed in one file (tools/pack_shaders.py):
// native_shaders\shaders<extension>.pak - read once at start instead of a
// thousand small files (on a hard disk each one is a seek: a new scene's
// shaders froze it for hundreds of ms). "SVRPAK1\0", u32 count, then per
// file u16 name length, name, u32 offset, u32 size; then the files.
// Without one (a dev shader folder), the loose files.
struct ShaderPack {
  std::vector<uint8_t> data;
  std::unordered_map<std::string, std::pair<uint32_t, uint32_t>> files;  // name -> offset, size
};

const ShaderPack& Pack() {
  static const ShaderPack pack = [] {
    ShaderPack p;
    const std::filesystem::path path =
        ShaderDirectory() / (std::string("shaders") + backend::ShaderExtension() + ".pak");
    p.data = ReadFile(path);
    if (p.data.empty()) return p;
    auto u16 = [&](size_t at) { return uint32_t(p.data[at]) | uint32_t(p.data[at + 1]) << 8; };
    auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
    bool ok = p.data.size() >= 12 && std::memcmp(p.data.data(), "SVRPAK1", 8) == 0;
    size_t at = 12;
    for (uint32_t i = 0, n = ok ? u32(8) : 0; ok && i < n; ++i) {
      if (at + 2 > p.data.size()) { ok = false; break; }
      const uint32_t len = u16(at);
      if (at + 2 + len + 8 > p.data.size()) { ok = false; break; }
      std::string name(reinterpret_cast<const char*>(&p.data[at + 2]), len);
      const uint32_t offset = u32(at + 2 + len), size = u32(at + 6 + len);
      if (uint64_t(offset) + size > p.data.size()) { ok = false; break; }
      p.files.emplace(std::move(name), std::make_pair(offset, size));
      at += 2 + len + 8;
    }
    if (!ok) {
      REXLOG_WARN("native renderer: {} is damaged - using the loose shader files", path.string());
      p.files.clear();
      p.data.clear();
    } else {
      REXLOG_INFO("native renderer: shader pack {} ({} files, {} KB)", path.filename().string(), p.files.size(),
                  p.data.size() / 1024);
    }
    return p;
  }();
  return pack;
}

// A file of the shaders' folder by name ("<hash>.vs.inputs").
std::vector<uint8_t> ShaderFolderFile(const std::string& file) {
  const ShaderPack& pack = Pack();
  if (auto it = pack.files.find(file); it != pack.files.end()) {
    const uint8_t* b = pack.data.data() + it->second.first;
    return std::vector<uint8_t>(b, b + it->second.second);
  }
  static const std::filesystem::path dir = ShaderDirectory();
  return ReadFile(dir / file);
}

// A converted shader ("<name>" + the backend's extension).
std::vector<uint8_t> ReadShader(const std::string& name) {
  const ShaderPack& pack = Pack();
  if (auto it = pack.files.find(name + backend::ShaderExtension()); it != pack.files.end()) {
    const uint8_t* b = pack.data.data() + it->second.first;
    return std::vector<uint8_t>(b, b + it->second.second);
  }
  return ReadFile(ShaderFile(name));
}

bool ShaderExists(const std::string& name) {
  if (Pack().files.count(name + backend::ShaderExtension())) return true;
  std::error_code ec;
  return std::filesystem::exists(ShaderFile(name), ec);
}

void LoadShader(Shader& s) {
  if (s.loaded) return;
  s.loaded = true;
  char name[64];
  std::snprintf(name, sizeof(name), "%016llX.%s", static_cast<unsigned long long>(s.hash),
                s.pixel ? "ps" : "vs");
  const std::string ext = backend::ShaderExtension();
  s.code[0] = ReadShader(name);
  s.code[s.pixel ? 2 : 1] = ReadShader(std::string(name) + (s.pixel ? ".s2" : ".s1"));
  auto text = [](const std::vector<uint8_t>& b) { return std::string(b.begin(), b.end()); };
  if (!s.pixel) {
    // SEMANTIC INDEX TYPE [LOCATION]
    std::istringstream in(text(ShaderFolderFile(std::string(name) + ".inputs")));
    std::string line, type;
    while (std::getline(in, line)) {
      std::istringstream fields(line);
      ShaderInput i;
      if (!(fields >> i.semantic >> i.index >> type)) continue;
      i.is_uint = type == "uint4";
      if (!(fields >> i.location)) i.location = -1;
      s.inputs.push_back(i);
    }
  }
  {
    std::istringstream in(text(ShaderFolderFile(std::string(name) + ".textures")));
    uint32_t slot, dimension;
    while (in >> slot >> dimension) {
      if (slot < 32 && dimension < 3) s.textures.emplace_back(slot, dimension);
    }
  }
  s.missing = s.code[0].empty();
  if (s.missing) REXLOG_WARN("native renderer: no converted shader {}{}", name, ext);
}

Shader* FindShader(uint32_t object) {
  std::lock_guard lock(g_shader_mutex);
  auto it = g_shaders.find(object);
  if (it == g_shaders.end()) return nullptr;
  LoadShader(it->second);
  return it->second.missing ? nullptr : &it->second;
}

// ---------------------------------------------------------------------------
// renderer state

using plume::RenderBufferReference;

struct UploadRing {
  std::unique_ptr<plume::RenderBuffer> buffer;
  uint8_t* cpu = nullptr;
  uint64_t offset = 0;
};

struct CachedBuffer {
  std::shared_ptr<plume::RenderBuffer> resource;
  uint64_t hash = 0;
  uint64_t checked_frame = ~0ull;
  uint32_t size = 0;
  uint32_t changes = 0;  // times the contents changed
  bool dynamic = false;  // changes often: converted into the ring when changed
  // The dynamic buffer's latest conversion in this frame's ring.
  uint64_t ring_frame = ~0ull, ring_hash = 0;
  bool ring_hashed = false;  // (ring_hash known: only when used again, below)
  RenderBufferReference ring_ref;
  // Its uses in this frame and the last: a buffer drawn once a frame is just
  // converted (hashing it to spot a repeat would be wasted).
  uint64_t use_frame = ~0ull;
  uint32_t uses = 0, last_uses = 0;
  // Buffers drawn many times a frame (Batista's pyro: dozens of 3 KB
  // particle buffers, ~90 draws each) that the game only rewrites between
  // frames are checked once a frame - and at every use every 8th frame; a
  // change seen within a frame puts them back to checks at every use.
  bool changed_in_frame = false;
  bool per_frame = false;
  uint16_t stable_frames = 0;  // frames in a row without a change within them
  uint8_t demotions = 0;       // (twice: always checked at every use)
};

struct Stream {
  uint32_t buffer = 0;  // guest vertex buffer object
  uint32_t offset = 0;
  uint32_t stride = 0;
};

struct Stats {
  uint32_t draws = 0, drawn = 0, skipped_target = 0, skipped_shader = 0, skipped_prim = 0;
  uint32_t targets = 0, resolves = 0;
  uint32_t wide_3d = 0;  // depth-tested draws into wide targets (none: a 2D screen)
};

// A render target: the host image of one EDRAM colour surface
// (base tile, pitch, format, height) - EDRAM itself isn't emulated.
struct DepthTarget;

struct ColorTarget {
  std::shared_ptr<plume::RenderTexture> resource;  // typeless family of `format`
  std::unique_ptr<plume::RenderTextureView> rtv;
  RenderTextureLayout layout = RenderTextureLayout::UNKNOWN;
  // With each depth target (or none) it was drawn with.
  std::unordered_map<const DepthTarget*, std::unique_ptr<plume::RenderFramebuffer>> framebuffers;
  RenderFormat resource_format = RenderFormat::UNKNOWN;
  RenderFormat format = RenderFormat::UNKNOWN;  // the render target view format
  RenderFormat view_format = RenderFormat::UNKNOWN, view_gamma_format = RenderFormat::UNKNOWN;
  uint32_t components = 4;
  uint32_t width = 0, height = 0;
  uint32_t scale = 1;  // its host pixels per guest pixel (TargetScale)
  uint32_t host_w = 0;  // its host width (wider than width * scale on wide screens: HostWidth)
  uint32_t host_h = 0;  // and height (taller on screens narrower than 16:9: HostHeight)
  uint64_t used_frame = 0;
  // native_lazy_clear (OnClear): bound for drawing since its last clear, and that clear's colour.
  bool dirty = true;
  float clear_colour[4] = {};
};

struct DepthTarget {
  std::shared_ptr<plume::RenderTexture> resource;
  RenderTextureLayout layout = RenderTextureLayout::UNKNOWN;
  uint32_t width = 0, height = 0;
  uint32_t scale = 1;
  uint32_t host_w = 0, host_h = 0;
  // native_lazy_clear (OnClear): bound for drawing since its last clear, and what that clear left in it.
  bool dirty = true;
  bool cleared_z = false, cleared_stencil = false;
  float clear_z = 0;
  uint8_t clear_stencil = 0;
};

// The copy a resolve made of a target (what the game samples as a texture).
struct ResolvedTexture {
  std::shared_ptr<plume::RenderTexture> resource;
  uint64_t last_frame = ~0ull;  // the frame it was last resolved in (WriteBackResolve)
  uint32_t streak = 0;          // consecutive frames it was resolved in
  uint32_t host_w = 0, host_h = 0;  // (larger than the guest size * scale when copied from a wide / tall target)
  RenderTextureLayout layout = RenderTextureLayout::UNKNOWN;
  RenderFormat format = RenderFormat::UNKNOWN;
  uint32_t width = 0, height = 0;
  uint32_t scale = 1;  // (the resolved target's)
  bool swap_rb = false;  // (red and blue swapped in the copy: its texture view swaps them back)
  RenderFormat view_format = RenderFormat::UNKNOWN;  // (colour: the format it is read as - `format` is typeless)
};

// A DrawVerticesUP waiting for its vertices (the game writes them into the
// space the call returns, then calls EndVertices).
struct PendingUP {
  bool active = false;
  uint32_t primitive = 0, count = 0, stride = 0, data = 0;
};

struct Renderer {
  std::unique_ptr<plume::RenderInterface> api;
  std::unique_ptr<plume::RenderDevice> device;
  std::unique_ptr<plume::RenderCommandQueue> queue;
  std::unique_ptr<plume::RenderCommandList> lists[kFrames];
  std::unique_ptr<plume::RenderCommandFence> fences[kFrames];
  std::unique_ptr<plume::RenderQueryPool> gpu_queries[kFrames];  // (native_gpu_time: start and end of the slot's frame)
  bool gpu_timed[kFrames] = {};
  bool submitted[kFrames] = {};  // the slot's fence has a submission to wait for
  // In-between frames (native_frame_interp, InterpWanted): the frame's commands are recorded (recorder, deferred) and
  // replayed twice - with each draw's blended vertex rows into interp_outputs, shown first, then as they are.
  std::unique_ptr<plume::RenderCommandList> interp_lists[3][kFrames];  // (per in-between step, 1-3 of them)
  std::unique_ptr<plume::RenderCommandFence> interp_fences[3][kFrames];
  int interp_steps = 0;       // (in-between frames a game frame: native_frame_interp - 1)
  bool interp = false;        // (set up: the recorder is deferred)
  bool recording = false;     // (this frame goes through the recorder: always without interp; with it only in the
                              // frames in-between frames are made for - else straight onto the frame's list)
  bool interp_flushed = false;  // (this frame was submitted in parts - a resolve read back: no in-between frame)
  plume::RenderCommandList* list = nullptr;  // this frame's
  std::unique_ptr<plume::RenderPipelineLayout> layout;
  // The shaders' texture tables (2D, 3D, cube) and samplers. Vulkan: the
  // three tables are one set (texture_sets[0], bindings 0-2 - with the
  // samplers and the constants three sets, within the four every GPU has);
  // texture_set(i) / texture_base[i] address a table either way.
  std::unique_ptr<plume::RenderDescriptorSet> texture_sets[3], sampler_set;
  plume::RenderDescriptorSet* texture_set[3] = {};
  uint32_t texture_base[3] = {};
  // Vulkan: each upload ring bound as the shaders' constant buffer (set 2):
  // the push constants hold the offsets of the draw's constants in it - no
  // buffer addresses or 64-bit integers in the shaders (shader_common.h).
  std::unique_ptr<plume::RenderDescriptorSet> constant_sets[kFrames];
  // Compact tables (backend::CompactTables(): Vulkan GPUs without descriptor
  // indexing): texture_sets[0] and sampler_set only record what each index
  // holds (TableRecord), and each draw binds two small sets of its own
  // textures and samplers (draw_sets), made once per contents and kept while
  // used (CompactSet).
  struct CompactSet {
    std::unique_ptr<plume::RenderDescriptorSet> set;
    uint64_t used = 0;  // (frame)
  };
  // (keyed by the places' stamps - no allocation or string hash per draw;
  // 16 places, or 64 with slot tables)
  struct CompactKey {
    std::array<uint32_t, 64> stamps;
    bool operator==(const CompactKey& o) const { return stamps == o.stamps; }
  };
  struct CompactKeyHash {
    size_t operator()(const CompactKey& k) const {
      uint64_t h = 1469598103934665603ull;
      for (uint32_t v : k.stamps) h = (h ^ v) * 1099511628211ull;
      return size_t(h ^ (h >> 32));
    }
  };
  std::unordered_map<CompactKey, CompactSet, CompactKeyHash> compact_sets[2];  // textures, samplers
  // The last draw's places and set (CompactSet's fast path).
  struct LastCompact {
    uint32_t indices[64] = {};
    uint32_t table_stamps = 0;
    CompactSet* entry = nullptr;
  };
  LastCompact last_compact[2];
  plume::RenderDescriptorSet* draw_sets[2] = {};
  plume::RenderDescriptorSet* default_sets[2] = {};  // (placeholders only)
  uint64_t compact_swept = 0;
  std::unique_ptr<plume::RenderSampler> default_sampler;
  std::shared_ptr<plume::RenderTexture> outputs[kOutputs];
  std::unique_ptr<plume::RenderFramebuffer> output_framebuffers[kOutputs];
  std::shared_ptr<plume::RenderTexture> interp_outputs[3][kOutputs];  // (the in-between frames' images, per step)
  std::unique_ptr<plume::RenderFramebuffer> interp_output_framebuffers[3][kOutputs];
  // FSR 1's intermediate (the frame's size: EASU's result, RCAS's source), in the 2D table at kFsrSrv.
  std::shared_ptr<plume::RenderTexture> fsr_image;
  std::unique_ptr<plume::RenderTextureView> fsr_view;
  std::unique_ptr<plume::RenderFramebuffer> fsr_framebuffer;
  bool fsr_image_fresh = true;  // (not drawn into since it was made)
#if SVR2011_FSR2
  // FSR 2 (experimental): its backend (made at the first use, again when the sizes change), the scene depth copied
  // at the scene's resolve (fsr2_depth_frame: the frame it was), the motion vectors (zero: the camera's come with
  // step 4).
  std::unique_ptr<svr2011::fsr2::Upscaler> fsr2;
  bool fsr2_failed = false;
  std::shared_ptr<plume::RenderTexture> fsr2_depth, fsr2_motion;
  std::shared_ptr<plume::RenderTexture> fsr2_depth32;  // (the depth as R32_FLOAT, from the motion pass: DLSS's)
#if SVR2011_DLSS
  // DLSS (native_upscale dlss, experimental): FSR 2's inputs into NVIDIA's upscaler instead of FSR 2's.
  std::unique_ptr<svr2011::dlss::Upscaler> dlss;
  bool dlss_failed = false;
#endif
  RenderTextureLayout fsr2_depth_layout = RenderTextureLayout::UNKNOWN, fsr2_motion_layout = RenderTextureLayout::UNKNOWN;
  uint32_t fsr2_depth_w = 0, fsr2_depth_h = 0;
  uint64_t fsr2_depth_frame = ~0ull, fsr2_last_frame = ~0ull;
  // (the scene camera's view x projection at the scene's resolve: this frame's [0], the one before [1])
  float fsr2_vp[2][16] = {};
  uint64_t fsr2_vp_frame[2] = {~0ull, ~0ull};
  // (test aid SVR2011_TEST_FSR2_DUMP: FSR 2's inputs read back this frame, written once it is done)
  struct Fsr2Dump {
    std::shared_ptr<plume::RenderBuffer> buffer;
    std::string file;
    uint32_t w = 0, h = 0, row = 0, bytes = 4;  // (row: pixels, `bytes` each)
  };
  std::vector<Fsr2Dump> fsr2_dumps;
  // FSR 2's masks: the scene draws that move without motion vectors or blend over others (the wrestlers, the
  // blended crowd / particles, the HUD) noted as drawn and drawn again at the scene's resolve, depth tested, into
  // the reactive (R8: trust the history less) and transparency / composition (R8) targets - fsr2_mask.ps.
  struct Fsr2MaskDraw {
    const plume::RenderPipeline* pso = nullptr;
    RenderBufferReference constants[4];
    plume::RenderVertexBufferView views[16] = {};
    plume::RenderInputSlot slots[16] = {};
    uint32_t view_count = 0;
    plume::RenderIndexBufferView ibv = {};
    bool indexed = false;
    uint32_t count = 0, start = 0;
    int32_t base = 0;
    plume::RenderViewport viewport;
    plume::RenderRect scissor;
    uint32_t stencil_ref = 0;
    bool hud = false;  // (no depth test: kept only after the frame's last 3D draw - not a background)
    // (a skinned draw: its own motion too - fsr2_skin: its key across frames, its bones a vertex, its NDC scale /
    // offset as drawn; 0: none)
    uint64_t skin_key = 0;
    uint32_t skin_bones = 0;
    float skin_ndc[4] = {};
    const plume::RenderPipeline* skin_pso = nullptr;
  };
  std::vector<Fsr2MaskDraw> fsr2_mask_draws;
  size_t fsr2_mask_after_3d = 0;  // (the noted draws before the frame's last 3D scene draw)
  uint64_t fsr2_mask_draws_frame = ~0ull, fsr2_mask_frame = ~0ull;  // (noted in / drawn in)
  std::shared_ptr<plume::RenderTexture> fsr2_reactive, fsr2_composition;
  RenderTextureLayout fsr2_reactive_layout = RenderTextureLayout::UNKNOWN,
                      fsr2_composition_layout = RenderTextureLayout::UNKNOWN;
  uint32_t fsr2_mask_w = 0, fsr2_mask_h = 0;
  struct Fsr2MaskFramebuffer {
    std::shared_ptr<plume::RenderTexture> depth;  // (kept: the key)
    std::unique_ptr<plume::RenderFramebuffer> framebuffer;
  };
  std::vector<Fsr2MaskFramebuffer> fsr2_mask_framebuffers;
  std::unordered_map<uint64_t, std::unique_ptr<plume::RenderPipeline>> fsr2_mask_pipelines;
  std::vector<uint8_t> fsr2_mask_code;
  std::unique_ptr<plume::RenderShader> fsr2_mask_ps;
  // FSR 2 / DLSS: the skinned draws' own motion (fsr2_skin.vs / .ps): each one's view x projection and bones
  // (c54-c57, c74-c137) this frame and the last, by draw key.
  struct SkinRows {
    float rows[(4 + 64) * 4];
  };
  std::unordered_map<uint64_t, SkinRows> fsr2_skin_now, fsr2_skin_prev;
  uint64_t fsr2_skin_frame = ~0ull;
  std::vector<uint8_t> fsr2_skin_vs_code, fsr2_skin_ps_code;
  std::unique_ptr<plume::RenderShader> fsr2_skin_vs, fsr2_skin_ps;
  std::unordered_map<uint64_t, std::unique_ptr<plume::RenderPipeline>> fsr2_skin_pipelines;
  std::vector<Fsr2MaskFramebuffer> fsr2_skin_framebuffers;
  bool fsr2_skin_off = false;
  RenderTextureLayout fsr_image_layout = RenderTextureLayout::UNKNOWN;
#endif
  uint32_t output_index = 0;
  std::unordered_map<uint64_t, ColorTarget> color_targets;
  std::unordered_map<uint64_t, DepthTarget> depth_targets;
  std::unordered_map<uint32_t, ResolvedTexture> resolved;  // destination base address ->
  uint32_t present_source = 0;  // the last full-screen colour resolve (the front buffer)
  ColorTarget* main_target = nullptr;  // the 1280-pitch target at tile 0
  PendingUP pending_up;
  UploadRing rings[kFrames];
  std::shared_ptr<plume::RenderTexture> null_2d, null_3d, null_cube;  // (0, 0, 0, 0) placeholders
  std::vector<std::shared_ptr<void>> null_views;
  std::unique_ptr<plume::RenderBuffer> zero_buffer;  // for vertex inputs the declaration lacks

  std::unordered_map<uint64_t, std::unique_ptr<plume::RenderPipeline>> pipelines;
  std::unordered_map<uint64_t, CachedBuffer> vertex_buffers;  // (address << 32 | size)
  std::unordered_map<uint64_t, CachedBuffer> index_buffers;   // (address << 32 | size)
  // The last buffers looked up, by key: a draw asks for the buffers the draws before it used, and the maps' own
  // look-up (a hash, a bucket walk) was 3-4% of the render thread in a 5,000-draw entrance. Entries are never
  // erased from the maps and their addresses don't change, so a remembered pointer stays good.
  struct BufferMemo {
    uint64_t key = 0;
    CachedBuffer* buffer = nullptr;
  };
  BufferMemo vertex_memo[1024], index_memo[1024];
  std::deque<std::pair<uint64_t, std::shared_ptr<void>>> garbage;  // (frame, object)

  bool frame_open = false;
  bool hidden_frame = false;  // (30 fps at 60 Hz: SetHalfFrames - this frame isn't shown, its draws are skipped)
  uint32_t back_index = 0;  // frame slot (frames % kFrames)
  uint64_t frames = 0;

  std::chrono::steady_clock::time_point stat_start = std::chrono::steady_clock::now();
  uint32_t stat_frames = 0;
  Stats frame_stats, window_stats;
  // Performance log (every 5 s): time in the renderer's draw translation,
  // waiting for the GPU (frames in flight), and frame span.
  double perf_draw_ms = 0, perf_wait_ms = 0, perf_span_ms = 0, perf_submit_ms = 0;
  double perf_gpu_ms = 0, perf_gpu_max = 0;  // (native_gpu_time)
  uint32_t perf_gpu_frames = 0, perf_gpu_over = 0;  // (frames timed; over 8.3 ms: no room for a second one at 120)
  uint64_t perf_draws = 0, perf_drawn = 0;
  uint32_t perf_frames = 0;
  std::chrono::steady_clock::time_point perf_start = std::chrono::steady_clock::now();
  std::chrono::steady_clock::time_point frame_begin;
  // The command list's state as Draw last set it, so unchanged state is not
  // recorded again (reset at every frame and by the other code that sets it).
  struct ListState {
    bool bound = false;  // pipeline layout and descriptor sets
    const plume::RenderPipeline* pso = nullptr;
    const plume::RenderFramebuffer* framebuffer = nullptr;
    uint32_t stencil_ref = UINT32_MAX;
    float blend[4] = {-1, -1, -1, -1};
    plume::RenderViewport viewport = {-1, -1, -1, -1, -1, -1};
    plume::RenderRect scissor = {-1, -1, -1, -1};
    plume::RenderIndexBufferView ibv = {};
    // The vertex buffers bound (consecutive draws of a mesh share them).
    plume::RenderVertexBufferView views[16] = {};
    plume::RenderInputSlot slots[16] = {};
    uint32_t view_count = 0;
    const plume::RenderDescriptorSet* compact[2] = {};  // (compact tables: the bound sets 0, 1)
  } list_state;
  // native_record_thread: stands in for the frame's list (r->list), replaying
  // onto it on its own thread.
  std::unique_ptr<RecordingList> recorder;
  textures::Context texture_context;  // this frame's (BeginFrame)
  // The last upload of each constant range (vertex, pixel): reused while the
  // mirror's range is unchanged (consecutive draws of a model share them).
  struct ConstantUpload {
    uint64_t hash = 0;
    RenderBufferReference ref;
  } constant_uploads[2];
  uint64_t perf_const_uploads = 0, perf_const_reused = 0;
};

// Keeps `object` alive until the GPU has finished the frame being recorded.
void Retire(Renderer* r, std::shared_ptr<void> object) {
  if (object) r->garbage.emplace_back(r->frames, std::move(object));
}

// Accumulates the scope's duration (milliseconds) into `ms`.
struct ScopeTimer {
  double& ms;
  std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
  explicit ScopeTimer(double& m) : ms(m) {}
  ~ScopeTimer() {
    ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }
};

// Test aid SVR2011_TEST_DRAW_TIMES=1: Draw's own time split into its stages (laps) on the native perf line - which
// part of a draw's recording costs what (phones are per-draw bound on the render thread).
const bool g_draw_times = std::getenv("SVR2011_TEST_DRAW_TIMES") != nullptr;
// The same for a scope that runs hundreds of times a frame (a draw): one run in 64 is timed and counted 64 times.
// Two clock reads a draw were 30% of the render thread on a Galaxy A51, where each read is a kernel call
// (coarse_clock.h). SVR2011_TEST_DRAW_TIMES: every run, as before.
struct SampledTimer {
  static constexpr uint32_t kEvery = 64;
  double& ms;
  const bool on;
  std::chrono::steady_clock::time_point t0;
  SampledTimer(double& m, uint32_t& runs) : ms(m), on(g_draw_times || (++runs % kEvery) == 0) {
    if (on) t0 = std::chrono::steady_clock::now();
  }
  ~SampledTimer() {
    if (on)
      ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() *
            (g_draw_times ? 1 : kEvery);
  }
};
constexpr int kDrawLaps = 8;
const char* const kDrawLapNames[kDrawLaps] = {"start", "pipeline", "vertices", "indices", "state", "constants", "bind", "call"};
double g_draw_lap_ms[kDrawLaps] = {};
struct DrawLaps {
  std::chrono::steady_clock::time_point t = g_draw_times ? std::chrono::steady_clock::now()
                                                         : std::chrono::steady_clock::time_point{};
  void Lap(int i) {
    if (!g_draw_times) return;
    const auto now = std::chrono::steady_clock::now();
    g_draw_lap_ms[i] += std::chrono::duration<double, std::milli>(now - t).count();
    t = now;
  }
};

Renderer* g_r = nullptr;
Stream g_streams[16];

// The GPU's ALU constant file as the game programs it: float4 0-255 vertex,
// 256-511 pixel (little-endian floats), plus dirty flags for mirror ranges.
float g_gpu_constants[512][4];
bool g_constants_loaded[512];
// Constants loaded from memory since the last draw (OnLoadShaderConstants),
// and those of the draw in progress (taken at its start).
uint16_t g_loaded_pending[512], g_loaded_draw[512];
uint32_t g_loaded_pending_count = 0, g_loaded_draw_count = 0;  // loaded from memory for the draw in progress  // set by SetStreamSource (also before the first frame)
std::once_flag g_init_once;
bool g_failed = false;
// Main mode, switched to the emulated renderer from the GRAPHICS page: the
// hooks do nothing and the emulator draws and presents again.
std::atomic<bool> g_suspended{false};
std::recursive_mutex g_mutex;
// native_renderer=main: frames go to the main window through the emulator's
// presentation (rex/external_frame.h) instead of this renderer's own window.
bool g_main = false;
// Main mode: every target (see TargetScale), resolve copy and frame image has g_scale x g_scale
// times the guest's pixels (the emulator's resolution_scale setting); sizes the
// game sees and computes with stay the guest's.
uint32_t g_scale = 1;
// [svr2011] The render scale's ceiling after memory ran out (OutOfVideoMemory): a step lower each time a target or
// the frame images can't be made above 1x.
uint32_t g_memory_scale_cap = UINT32_MAX;
// native_scale_effects off: only the main scene's targets (and their resolves
// and the frame images) are scaled; the effect buffers (the 1120 x 1120 shadow
// map, reflections, glow and blur chains) keep the guest's size.
bool g_scale_effects = true;
// native_shadows off: draws into the shadow map (the 1120 x 1120 32-bit float
// target) are skipped; its clear stays, so nothing reads as shadowed.
bool g_shadows = true;
// native_light_beams off: the match scene's additive light draws (blend 0x01060106, depth tested - the arena's
// spotlight cones, lamp flares and banner glow: ~160 of a 1v1's ~650 draws, 3% of its vertices) are skipped.
bool g_light_beams = true;
// native_shadow_size: the shadow map's host size as a share of its scaled size (SHADOW QUALITY: 1, 0.5, 0.25).
float g_shadow_size = 1.0f;
bool ShadowMap(uint32_t width, uint32_t height) { return width == 1120 && height == 1120; }

// native_render_scale: the main scene's targets (and their resolves and the
// frame images) have this fraction of the scale's pixels per side - weak GPUs.
float g_res = 1.0f;
// native_upscale fsr1, while the scene is smaller than the window: Present scales it up with FSR 1 (EASU into the
// frame-size intermediate, RCAS into the frame image) - g_fsr_sharpness RCAS's strength (0-1).
bool g_fsr = false;
float g_fsr_sharpness = 0.8f;
// native_jitter: this frame's sub-pixel offset of the match scene's 3D draws (scene pixels, -0.5 to 0.5; y down)
// - what a temporal upscaler needs to undo; zero when off.
float g_jitter[2] = {0.0f, 0.0f};
// native_upscale fsr2 (experimental): FSR 2 wanted - Present uses it in frames whose scene depth was caught at the
// scene's resolve (fsr2_depth_frame), FSR 1 otherwise; the jitter on while it is.
bool g_fsr2 = false;
// native_upscale dlss (experimental): FSR 2's path with DLSS's upscaler (g_fsr2 on with it).
bool g_dlss = false;
int g_interp_n = 2;  // (in-between frames: frames shown a game frame - native_frame_interp, 2-4)
bool g_interp_auto = false;  // (native_frame_interp 1: g_interp_n follows the screen - InterpScreenFits)
// (the APIs in-between frames run on: Direct3D 12 and Vulkan)
inline bool InterpApi() {
  return backend::ActiveApi() == backend::Api::kD3D12 || backend::ActiveApi() == backend::Api::kVulkan;
}
int g_interp_shots_taken = 0;  // (the frame shots taken so far: PresentFrontBuffer's count)
// (the "[interp log]" lines are for the frames shots are taken of: after the last shot they went on for the rest of
// the match - half a million lines, and the log's rotation dropped the shot frames' own)
int EnvInt(const char* name, int fallback);
inline bool InterpShotLog() {
  static const int total = EnvInt("SVR2011_TEST_FRAME_SHOTS", 1);
  return g_interp_shots_taken > 0 && g_interp_shots_taken < total;
}
// (the in-between frames made a game frame now: the screen may ask for fewer than there is room for)
inline int InterpSteps(const Renderer* r) { return std::min(r->interp_steps, g_interp_n - 1); }
// The intermediate's place in the 2D texture table: after the three placeholders, before the texture cache's.
constexpr uint32_t kFsrSrv = 3;

#if defined(__SWITCH__)
// The log's "gpu passes" line: one frame's passes on the GPU - size, draws, ms (+ms since the pass before).
void LogGpuFrame() {
  const auto& gpu = plume::g_svr_gpu_frame;
  std::string line;
  double busy = 0;
  for (uint32_t i = 0; i < gpu.count; i++) {
    const auto& p = gpu.passes[i];
    busy += p.ms;
    line += fmt::format(" {}x{}/{}:{:.2f}", p.width, p.height, p.draws, p.ms);
    if (p.gap_ms >= 0.05) line += fmt::format("(+{:.2f})", p.gap_ms);
  }
  REXLOG_INFO("native perf: gpu passes: {:.2f} ms first to last, {:.2f} in {} passes (driver tick {} ns):{}", gpu.total_ms, busy,
              gpu.count, gpu.period, line);
}

// native_dynamic_scale: the share of native_render_scale the scene is drawn at now. The GPU's own time for a frame
// decides (the driver's timers, a frame in about fifteen), not the frame rate: a frame the CPU holds up isn't made
// faster by fewer pixels. Down a step after two timed frames in a row over the frame's budget; up a step after ten
// seconds in which the step above would have fitted. Steps are few and far apart, because each one remakes the
// scene's targets (a long frame).
std::atomic<bool> g_gpu_log_wanted{false};
float DynamicSceneScale(bool on, float least, uint64_t frame) {
  constexpr float kSteps[] = {1.0f, 0.85f, 0.75f, 2.0f / 3.0f};
  constexpr int kNumSteps = int(std::size(kSteps));
  static int step = 0, over = 0, room = 0;
  static uint64_t settle_until = 0;
  plume::g_svr_gpu_interval.store(on ? 6 : 300, std::memory_order_relaxed);
  // (every other frame hidden - SetHalfFrames: one not shown has a pass or two of its own at most; the timer takes the next)
  plume::g_svr_gpu_min_draws.store(HalfFrames() ? 40 : 0, std::memory_order_relaxed);
  if (!plume::g_svr_gpu_frame.ready.load(std::memory_order_acquire)) return on ? kSteps[step] : 1.0f;
  const double gpu_ms = plume::g_svr_gpu_frame.total_ms;
  if (!on || g_gpu_log_wanted.exchange(false)) LogGpuFrame();
  plume::g_svr_gpu_frame.ready.store(false, std::memory_order_release);
  if (!on) {
    step = over = room = 0;
    return 1.0f;
  }
  if (frame < settle_until) return kSteps[step];
  const double frame_ms = 1000.0 / double(std::max(svr2011::FrameRateNow(), 1));
  const double budget = frame_ms * 0.87;  // (the rest: the frame's hand-over, and frames that differ)
  int next = step;
  if (gpu_ms > budget) {
    room = 0;
    if (++over >= 2 && step + 1 < kNumSteps && kSteps[step + 1] >= least - 0.001f) next = step + 1;
  } else {
    over = 0;
    // (as if every millisecond were the scene's pixels: the cautious guess)
    const double up = step > 0 ? gpu_ms * double(kSteps[step - 1] * kSteps[step - 1]) / double(kSteps[step] * kSteps[step]) : 0;
    room = step > 0 && up < frame_ms * 0.80 ? room + 1 : 0;
    if (room >= 20) next = step - 1;
  }
  if (next != step) {
    REXLOG_INFO("native renderer: scene scale {:.0f}% -> {:.0f}% (the GPU took {:.1f} ms of a {:.1f} ms frame)",
                kSteps[step] * 100.0f, kSteps[next] * 100.0f, gpu_ms, frame_ms);
    step = next;
    over = room = 0;
    settle_until = frame + 45;
  }
  return kSteps[step];
}
#endif

// Whether a target of this guest size is the main scene (1280 x 720). Not Superstar Threads' attire bake
// (2080 x 1024, read back by the game's CPU: WriteBackResolve): sized as the scene - native_render_scale /
// native_scene_height's fraction, the wide factor, the upscalers' jitter - its write-back took the wrong host pixels
// and every Threads attire came out with another superstar's face and parts (2.1.8 report b43b9e: render scale 2x,
// scene at 87%).
bool SceneTarget(uint32_t width, uint32_t height) {
  return width >= 1152 && height >= 640 && !(width == 2080 && height == 1024);
}

// Whether a target of this guest size is one the game's CPU reads once (CpuReadsResolve: Superstar Threads' attire, a
// Created Superstar's portrait, a highlight reel's cover): drawn in a frame not shown too (SetHalfFrames).
bool BakeTarget(uint32_t width, uint32_t height) {
  return (width == 2080 && height == 1024) || height == 1280 || (width == 160 && height == 128);
}

// Host pixels per guest pixel for a target of this guest size.
uint32_t TargetScale(uint32_t width, uint32_t height) {
  if (g_scale_effects) return g_scale;
  return width >= 1152 && height >= 640 ? g_scale : 1;  // (the scene: 1280 x 720)
}

// Wide screens (native_widescreen): in matches the scene is as wide as the
// window (up to 32:9). The camera's aspect ratio is patched to match - a
// 16:9 constant only the projection (sub_825818B8) reads, so the game also
// culls for the wider view - and the full-screen targets (and their resolves)
// get g_wide times the width. Screen-space passes follow on their own; the
// 2D HUD's sprites are drawn into the 16:9 middle (Draw). Menus stay 16:9.
float g_wide = 1.0f;
// Screens narrower than 16:9 (a foldable's inner screen, 16:10): the same
// the other way - g_tall times the height, the camera shows more above and
// below (its vertical field of view widened: CameraFovScale), the HUD in
// the vertical middle.
float g_tall = 1.0f;
std::atomic<float> g_fov_scale{1.0f};
std::atomic<bool> g_match_scene{false};
std::atomic<bool> g_capture_wanted{false};  // (RequestFrameCapture: the next shown frame into g_capture)
std::atomic<int> g_capture_output{-1};      // (... or this frame image: the one shown before - previous)
std::atomic<int> g_last_shown_output{-1};   // (the frame image last shown)
std::mutex g_capture_mutex;
std::vector<uint8_t> g_capture;  // (RGB)
uint32_t g_capture_w = 0, g_capture_h = 0;
// The last frame drew nothing in 3D (a pause menu, a loading or transition
// screen): 2D art filling the screen - all of it goes in the 16:9 middle,
// with black sides.
bool g_frame_2d = false;
bool g_flat_frame_seen = false;  // (a match frame without the scene came: SVR2011_TEST_FRAME_SHOT_ON_2D)
constexpr uint32_t kAspectConstant = 0x82007724;
constexpr float kAspect16x9 = 16.0f / 9.0f;
constexpr float kMaxWide = 2.0f;  // (32:9)

// The host width of a target of this guest size.
uint32_t HostWidth(uint32_t width, uint32_t height, uint32_t scale) {
  const uint32_t w = width * scale;
  if (ShadowMap(width, height) && g_shadow_size < 1.0f) return std::max(64u, uint32_t(std::lround(float(w) * g_shadow_size)));
  const float f = SceneTarget(width, height) ? std::max(g_wide, 1.0f) * g_res : 1.0f;
  if (f == 1.0f) return w;
  return (uint32_t(std::lround(float(w) * f)) + 1) & ~1u;
}

// The host height of a target of this guest size.
uint32_t HostHeight(uint32_t width, uint32_t height, uint32_t scale) {
  const uint32_t h = height * scale;
  if (ShadowMap(width, height) && g_shadow_size < 1.0f) return std::max(64u, uint32_t(std::lround(float(h) * g_shadow_size)));
  const float f = SceneTarget(width, height) ? std::max(g_tall, 1.0f) * g_res : 1.0f;
  if (f == 1.0f) return h;
  return (uint32_t(std::lround(float(h) * f)) + 1) & ~1u;
}

void SetCameraAspect(float aspect) {
  if (!g_memory) return;
  uint8_t* p = const_cast<uint8_t*>(g_memory->TranslateVirtual(kAspectConstant));
  uint32_t bits;
  std::memcpy(&bits, &aspect, 4);
  const uint8_t be[4] = {uint8_t(bits >> 24), uint8_t(bits >> 16), uint8_t(bits >> 8), uint8_t(bits)};
  if (std::memcmp(p, be, 4)) std::memcpy(p, be, 4);
}
// Main mode: the frame images' size - the window's 16:9 area, so the
// emulator's presentation shows them 1:1 (Present averages the scaled image
// down to it). Both follow the window and the anti-aliasing setting live
// (ApplyOutputSettings).
uint32_t g_out_w = kWidth, g_out_h = kHeight;
std::function<std::pair<uint32_t, uint32_t>()> g_window_size;

// The native renderer couldn't start or stopped working. The game draws only
// with it - no emulated fallback: the screen stays black with the reason on
// it (FailureReason, fps_overlay.cpp), and on Android the launcher shows it
// next time (native_failed.txt in the app's cache).
std::mutex g_fail_mutex;
std::string g_fail_reason;

void Fail(const char* reason = "it stopped working") {
  g_failed = true;
  {
    std::lock_guard lock(g_fail_mutex);
    if (g_fail_reason.empty()) g_fail_reason = reason;
  }
  REXLOG_ERROR("native renderer: can't draw the game - {} (no emulated fallback)", reason);
#if defined(__ANDROID__)
  if (const char* cache = std::getenv("SVR2011_CACHE_DIR")) {
    if (FILE* f = std::fopen((std::string(cache) + "/native_failed.txt").c_str(), "w")) {
      std::fprintf(f, "%s\n", reason);
      std::fclose(f);
    }
  }
#endif
}

using svr2011::EnvFlag;

// The host GPU lost for good (rex::system::SetHostGpuLossHandler, set at the device's creation): the graphics system
// calls this instead of abort(). Report 101f23 (2.2.4, GTX 1660 Ti, Direct3D 12 at render scale 4x with 4x
// anti-aliasing): "DEVICE_HUNG (TDR)" twice in 15 minutes, each an abort with no word to the player. Now the log says
// what the renderer asked of the GPU, a notice tells the player what to lower, and the game ends (no crash report: the
// log keeps the device-removed lines). No notice in test games (SVR2011_TEST_NO_DIALOGS / SVR2011_WINDOW_HIDDEN).
void OnHostGpuLost() {
  // The renderer's own report of the removal (DRED: the command list and op that stopped, the faulting allocation)
  // runs on its thread and ends with Fail(): waited for, up to 3 s - the abort cut it off in 101f23's logs.
  std::string why;
  for (int i = 0; i < 30 && why.empty(); ++i) {
    {
      std::lock_guard lock(g_fail_mutex);
      why = g_fail_reason;
    }
    if (why.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  const int32_t aa_cvar = REXCVAR_GET(native_aa);
  const uint32_t aa = aa_cvar > 0 ? uint32_t(std::clamp<int32_t>(aa_cvar, 1, 4))
                                  : (rex::cvar::Query<bool>("native_2x_msaa") ? 2u : 1u);
  const uint32_t scale = g_scale;
  REXLOG_ERROR("native renderer: the GPU was lost for good ({}; render scale {}x, anti-aliasing {}x) - the game "
               "ends with a notice",
               why.empty() ? "device lost" : why, scale, aa);
  rex::FlushLogging();
  if (!EnvFlag("SVR2011_TEST_NO_DIALOGS") && !EnvFlag("SVR2011_WINDOW_HIDDEN")) {
    std::string text = "The graphics card stopped responding and was reset, so the game has to close.\n\n";
    if (scale > 1 || aa > 1) {
      text += fmt::format("The game was drawing at render scale {}x with {}x anti-aliasing - a lot for this "
                          "graphics card. ",
                          scale, aa);
#if defined(__ANDROID__)
      text += "In the launcher's Quality settings, lower Render resolution or turn Anti-aliasing off, then play "
              "again.";
#else
      text += "Lower ANTI-ALIASING (2X or OFF) and RENDER RESOLUTION (AUTO or less) in the launcher's or the "
              "game's GRAPHICS settings, then play again.";
#endif
    } else {
      text += "Updating the graphics driver can help.";
    }
    if (why.find("restart the game") != std::string::npos) text += "\n\n" + why.substr(why.find("restart the game"));
    text += "\n\nIf it keeps happening, send a problem report from the launcher (it includes the game's log).";
#if defined(__SWITCH__)  // no SDL message box on the console: the notice goes to the log
    REXLOG_ERROR("native renderer: {}", text);
    rex::FlushLogging();
#else
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SvR 2011 - the graphics card stopped responding", text.c_str(),
                             nullptr);
#endif
  }
  std::_Exit(5);
}

int EnvInt(const char* name, int fallback) {
  char* v = nullptr;
  size_t n = 0;
  int value = fallback;
  if (_dupenv_s(&v, &n, name) == 0 && v) {
    value = std::atoi(v);
    free(v);
  }
  return value;
}

// Debug: SVR2011_NATIVE_NOCACHE=1 - buffers and textures re-checked at every use.
bool NoCache() {
  static const bool on = EnvFlag("SVR2011_NATIVE_NOCACHE");
  return on;
}

// Debug aids (environment): SVR2011_NATIVE_STOP_AT_RESOLVE=1 draws
// only up to the first Resolve of each frame (shows the scene before
// post-processing).
bool g_stop_at_resolve = false;
bool g_resolved_this_frame = false;
// SVR2011_NATIVE_DEBUG_SOLID=1: every draw with a flat per-draw colour, no
// depth test, no culling (checks geometry independently of pixel shading).
bool g_debug_solid = false;
bool g_debug_solid_state = false;  // (=2: the shader only - depth, culling and blending as the game set them)
bool g_no_depth = false;  // SVR2011_NATIVE_NO_DEPTH=1
double g_pipeline_ms = 0;  // pipeline builds since the last perf line
// Bytes hashed since the last perf line: static / dynamic vertex buffers, constants.
uint64_t g_hash_vb_static = 0, g_hash_vb_dynamic = 0, g_hash_const = 0;
// Test aid SVR2011_TEST_CONST_TIMES=1: the constants path's time a frame on the native perf line - SharedConstants
// (its texture lookups, its sets), GpuConstants - and the textures looked up a draw.
const bool g_const_times = std::getenv("SVR2011_TEST_CONST_TIMES") != nullptr;
uint64_t g_ct_shared_ns = 0, g_ct_tex_ns = 0, g_ct_sets_ns = 0, g_ct_gpu_ns = 0, g_ct_textures = 0, g_ct_draws = 0;
uint64_t g_ct_tex_same = 0, g_ct_memo_hits = 0;  // (a slot's fetch as its last draw's; SharedConstants' kept answers)
uint32_t g_ct_last_fetch[2][32][6] = {};
struct ConstTimer {
  uint64_t& sum;
  std::chrono::steady_clock::time_point t0;
  explicit ConstTimer(uint64_t& s) : sum(s) {
    if (g_const_times) t0 = std::chrono::steady_clock::now();
  }
  ~ConstTimer() {
    if (g_const_times)
      sum += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
  }
};
uint32_t g_vb_demotions = 0;
uint64_t g_repeat_same = 0, g_repeat_changed = 0;  // (total) dynamic buffers seen changing within a frame after trusting them
// Debug (SVR2011_NATIVE_VB_STATS=1): hashed uses per dynamic buffer (address << 32 | size).
std::unordered_map<uint64_t, uint32_t> g_vb_stats;
// Vertex / pixel constant blocks written since their last upload: D3D's
// constant flush (sub_829251D8) reports which 4-constant blocks it sends at
// each draw (bit 63 - n = block n, its order). A draw compares only those
// blocks with the last upload's copy (g_const_shadow, as in the mirror) and
// reuses the upload when they're unchanged - instead of hashing both 4 KB
// constant files every draw (~17-26 MB a frame in entrances: the render
// thread's largest cost on phones).
uint64_t g_const_dirty[2] = {~0ull, ~0ull};
bool g_const_force[2] = {true, true};  // (the last upload had loaded constants)
alignas(16) uint8_t g_const_shadow[2][256 * 16];
uint32_t g_const_stale = 0;  // (native_constant_check: reuses found stale)
// Pipelines built since the pipeline cache was saved, and when the last was.
std::atomic<bool> g_pipeline_cache_dirty{false};
std::atomic<int64_t> g_last_pipeline_build{0};  // (steady_clock ticks)

// The pipeline cache (gpu.h): the user data's cache folder, one per API.
std::filesystem::path PipelineCacheFile() {
  std::filesystem::path dir = rex::filesystem::GetExecutableFolder() / "UserData";
  char* v = nullptr;
  size_t n = 0;
  if (_dupenv_s(&v, &n, "SVR2011_USER_DATA") == 0 && v) {  // (tests)
    if (*v) dir = v;
    free(v);
  }
  return dir / "cache" /
         (backend::ActiveApi() == backend::Api::kVulkan ? "native_vulkan_pipelines.bin" : "native_d3d12_pipelines.bin");
}
#if SVR2011_DLSS
svr2011::dlss::Host DlssHost(Renderer* r) {
  svr2011::dlss::Host h;
  h.device = r->device.get();
  h.vulkan = backend::ActiveApi() == backend::Api::kVulkan;
  h.dll_dir = rex::filesystem::GetExecutableFolder().wstring();
  h.data_path = (PipelineCacheFile().parent_path()).wstring();
  return h;
}
#endif
bool g_no_blend = false;  // SVR2011_NATIVE_NO_BLEND=1
// SVR2011_NATIVE_DUMP_FRAME=<frame>: describe the first 40 draws of that
// native frame in native_draws.txt (next to the log).
uint64_t g_dump_frame = ~0ull;
uint32_t g_dump_first = 0, g_dump_count = 40;  // SVR2011_NATIVE_DUMP_FIRST / _COUNT
FILE* g_dump = nullptr;
// Debug: SVR2011_DRAWLOG=<file>: when <file>.go appears, one line per draw of
// the next frame goes to <file> (screen-space or not, depth, textures, the
// positions' extent) - for telling the HUD from the scene.
uint64_t g_drawlog_frame = ~0ull, g_drawlog_end = 0;  // (SVR2011_DRAWLOG_FRAMES: frames logged)
FILE* g_drawlog = nullptr;
std::vector<uint8_t> g_debug_ps;

// ---------------------------------------------------------------------------
// resources

// An upload-heap buffer (vertex / index / constant data written by the CPU).
std::shared_ptr<plume::RenderBuffer> CreateBuffer(Renderer* r, uint64_t size) {
  std::shared_ptr<plume::RenderBuffer> b = r->device->createBuffer(plume::RenderBufferDesc::UploadBuffer(
      size, plume::RenderBufferFlag::VERTEX | plume::RenderBufferFlag::INDEX | plume::RenderBufferFlag::CONSTANT));
  if (!backend::BufferCreated(b.get())) {  // (out of memory: the draw is skipped, not a crash at map())
    static std::atomic<uint32_t> logged{0};
    if (logged.fetch_add(1) < 8) REXLOG_WARN("native renderer: could not create a {} byte buffer (out of memory?)", size);
    return nullptr;
  }
  backend::LogBuffer(b.get(), size);
  return b;
}

#if defined(_WIN32)
void WarmUploadRings(Renderer* r);  // (with Allocate, below)
#endif
// An upload buffer for start-up: GPU / memory pressure (another game
// starting, a big build linking) can fail one allocation - a 1-in-40 crash at
// map() before. Tried again a few times, then nullptr (the caller fails
// cleanly with a log line).
std::unique_ptr<plume::RenderBuffer> CreateStartupBuffer(Renderer* r, const plume::RenderBufferDesc& desc,
                                                         const char* what) {
  // Test aid: SVR2011_TEST_FAIL_BUFFERS=N - the first N tries count as failed (5 or more: start-up fails cleanly).
  static std::atomic<int> test_fails{[] {
    const char* v = std::getenv("SVR2011_TEST_FAIL_BUFFERS");
    return v ? std::atoi(v) : 0;
  }()};
  for (uint32_t attempt = 1;; ++attempt) {
    std::unique_ptr<plume::RenderBuffer> b = r->device->createBuffer(desc);
    if (test_fails.load() > 0 && test_fails.fetch_sub(1) > 0) b.reset();
    if (backend::BufferCreated(b.get())) {
      if (attempt > 1) REXLOG_WARN("native renderer: the {} was created on try {}", what, attempt);
      return b;
    }
    REXLOG_WARN("native renderer: could not create the {} ({} MB) on try {} - out of GPU or system memory?", what,
                (desc.size + (1 << 20) - 1) >> 20, attempt);
    if (attempt == 5) {  // (the reason players see - Get()'s generic one would blame the GPU's features)
      Fail(fmt::format("out of video or system memory at start (the {}) - close other games and GPU programs, "
                       "then start the game again",
                       what)
               .c_str());
      return nullptr;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200 * attempt));
  }
}

// A 1x1 transparent black texture in texture table `dimension` (0 2D, 1 3D,
// 2 cube) at index `dimension`: what Xenia (and so the reference) samples for
// unbound / invalid fetch constants and unsupported textures.
std::shared_ptr<plume::RenderTexture> CreatePlaceholder(Renderer* r, uint32_t dimension) {
  const uint32_t array = dimension == 2 ? 6 : 1;
  const plume::RenderTextureDesc desc =
      dimension == 1 ? plume::RenderTextureDesc::Texture3D(1, 1, 1, 1, RenderFormat::R8G8B8A8_UNORM)
                     : plume::RenderTextureDesc::Texture(plume::RenderTextureDimension::TEXTURE_2D, 1, 1, 1, 1,
                                                         array, RenderFormat::R8G8B8A8_UNORM,
                                                         dimension == 2 ? plume::RenderTextureFlag::CUBE
                                                                        : plume::RenderTextureFlag::NONE);
  std::shared_ptr<plume::RenderTexture> tex = r->device->createTexture(desc);
  // Upload the texels through a temporary buffer.
  std::shared_ptr<plume::RenderBuffer> upload =
      CreateStartupBuffer(r, plume::RenderBufferDesc::UploadBuffer(512ull * array), "placeholder upload");
  if (!tex || !upload) return nullptr;
  std::memset(upload->map(), 0x00, 512 * array);
  upload->unmap();
  r->list->barriers(RenderBarrierStage::COPY, plume::RenderTextureBarrier(tex.get(), RenderTextureLayout::COPY_DEST));
  for (uint32_t i = 0; i < array; ++i) {
    r->list->copyTextureRegion(
        plume::RenderTextureCopyLocation::Subresource(tex.get(), 0, i),
        plume::RenderTextureCopyLocation::PlacedFootprint(upload.get(), RenderFormat::R8G8B8A8_UNORM, 1, 1, 1,
                                                          64, 512ull * i));  // (256-byte rows)
  }
  r->list->barriers(RenderBarrierStage::GRAPHICS_AND_COMPUTE,
                    plume::RenderTextureBarrier(tex.get(), RenderTextureLayout::SHADER_READ));
  Retire(r, upload);
  plume::RenderTextureViewDesc vd;
  vd.format = RenderFormat::R8G8B8A8_UNORM;
  vd.dimension = dimension == 1 ? plume::RenderTextureViewDimension::TEXTURE_3D
                 : dimension == 2 ? plume::RenderTextureViewDimension::TEXTURE_CUBE
                                  : plume::RenderTextureViewDimension::TEXTURE_2D;
  vd.mipLevels = 1;
  std::shared_ptr<plume::RenderTextureView> view = tex->createTextureView(vd);
  r->texture_set[dimension]->setTexture(r->texture_base[dimension] + dimension, tex.get(),
                                        RenderTextureLayout::SHADER_READ, view.get());
  r->null_views.push_back(view);
  return tex;
}

// The texture tables' layout (register spaces 0-3) - the same for the
// pipeline layout and the tables themselves.
plume::RenderDescriptorRange g_table_ranges[4];
plume::RenderDescriptorSetDesc g_table_descs[4];

// Vulkan: textures (set 0: 2D, 3D, cube - bindings 0-2), samplers (set 1)
// and this frame's upload ring as the constant buffer (set 2).
plume::RenderDescriptorRange g_vk_texture_ranges[3], g_vk_sampler_range, g_vk_constant_range;
plume::RenderDescriptorSetDesc g_vk_set_descs[3];

// Compact tables (backend::CompactTables()): set 0 is 13 2D textures, one 3D
// and two cube (bindings 0-2, 16 in all - old Mali drivers allow 16 a stage),
// set 1 16 samplers; the shaders' indices are places in them (.spvc shaders,
// shader_common.h). The game's shaders use at most 12 textures a draw.
constexpr uint32_t kCompactPlaces[3] = {13, 1, 2}, kCompactFirst[3] = {0, 13, 14};
constexpr uint32_t kCompactSamplers = 16;
plume::RenderDescriptorRange g_compact_texture_ranges[3], g_compact_sampler_range;
// Compact tables' constants (set 2): the upload ring as a storage buffer (the
// renderer's own shaders), and the vertex, pixel and shared constants as
// uniform buffers on it, at the draw's offsets (dynamic) - old Mali drivers
// read uniform buffers much faster than storage buffers (shader_common.h).
plume::RenderDescriptorRange g_compact_constant_ranges[4];
plume::RenderDescriptorSetDesc g_compact_descs[2];

// Slot tables (Direct3D 11, SlotTables()): no descriptor tables in the
// shaders - each fetch slot has its own register (shader_common.h, SVR_D3D11):
// set 0 is 64 textures (2D slots 0-31, 3D 0-15, cube 0-15), set 1 16 samplers
// (slots 0-15; the vertex shaders' 16 / 17 in 14 / 15), made per draw like
// the compact tables'. The constants are root constant buffers b0-b3.
constexpr uint32_t kSlotTextures = 64, kSlotSamplers = 16;
constexpr uint32_t kSlotFirst[3] = {0, 32, 48}, kSlotCount[3] = {32, 16, 16};
plume::RenderDescriptorRange g_slot_ranges[2];
plume::RenderDescriptorSetDesc g_slot_descs[2];

bool SlotTables() { return backend::ActiveApi() == backend::Api::kD3D11; }

// The sampler register of a fetch slot (slot tables).
uint32_t SlotSampler(uint32_t slot) { return slot >= 16 ? slot - 2 : slot; }

// Compact tables: stands in for the big tables - remembers what each index
// holds (and a stamp, new at every write), for the draws' own sets.
class TableRecord final : public plume::RenderDescriptorSet {
 public:
  struct Entry {
    const plume::RenderTexture* texture = nullptr;
    plume::RenderTextureLayout layout = plume::RenderTextureLayout::SHADER_READ;
    const plume::RenderTextureView* view = nullptr;
    const plume::RenderSampler* sampler = nullptr;
    uint32_t stamp = 0;
  };
  explicit TableRecord(uint32_t size) : entries(size) {}
  void setBuffer(uint32_t, const plume::RenderBuffer*, uint64_t, const plume::RenderBufferStructuredView*,
                 const plume::RenderBufferFormattedView*) override {}
  void setTexture(uint32_t index, const plume::RenderTexture* texture, plume::RenderTextureLayout layout,
                  const plume::RenderTextureView* view) override {
    if (index >= entries.size() || !texture) return;
    Entry& e = entries[index];
    e.texture = texture;
    e.layout = layout;
    e.view = view;
    e.stamp = ++stamps;
  }
  void setSampler(uint32_t index, const plume::RenderSampler* sampler) override {
    if (index >= entries.size() || !sampler) return;
    entries[index].sampler = sampler;
    entries[index].stamp = ++stamps;
  }
  void setAccelerationStructure(uint32_t, const plume::RenderAccelerationStructure*) override {}
  std::vector<Entry> entries;
  uint32_t stamps = 0;
};

// Compact tables: the set holding these table indices (16 places, slot
// tables 64 textures / 16 samplers; UINT32_MAX: a placeholder) - made the
// first time, then reused. Sets not used for a while are dropped (well after
// the GPU is done with them).
plume::RenderDescriptorSet* CompactSet(Renderer* r, int samplers, const uint32_t* indices) {
  auto* table = static_cast<TableRecord*>(samplers ? r->sampler_set.get() : r->texture_sets[0].get());
  const uint32_t places = SlotTables() && !samplers ? kSlotTextures : 16;
  // The same places as the last draw's, and the table unchanged since: its set
  // (most draws - no key to build and look up).
  Renderer::LastCompact& last = r->last_compact[samplers];
  if (last.entry && last.table_stamps == table->stamps &&
      std::memcmp(last.indices, indices, places * sizeof(uint32_t)) == 0) {
    last.entry->used = r->frames;
    return last.entry->set.get();
  }
  Renderer::CompactKey key{};
  for (uint32_t i = 0; i < places; ++i)
    key.stamps[size_t(i)] = indices[i] < table->entries.size() ? table->entries[indices[i]].stamp : 0;
  auto& cache = r->compact_sets[samplers];
  if (r->frames - r->compact_swept > 600) {
    r->compact_swept = r->frames;
    r->last_compact[0].entry = r->last_compact[1].entry = nullptr;
    for (int k = 0; k < 2; ++k)
      for (auto it = r->compact_sets[k].begin(); it != r->compact_sets[k].end();) {
        const bool keep = it->second.used + 2 * kFrames + 4 >= r->frames ||
                          it->second.set.get() == r->default_sets[0] || it->second.set.get() == r->default_sets[1];
        it = keep ? std::next(it) : r->compact_sets[k].erase(it);
      }
  }
  Renderer::CompactSet& c = cache[key];
  c.used = r->frames;
  last.entry = &c;  // (map elements stay put until erased)
  last.table_stamps = table->stamps;
  std::memcpy(last.indices, indices, places * sizeof(uint32_t));
  if (c.set) return c.set.get();
  c.set = r->device->createDescriptorSet(SlotTables() ? g_slot_descs[samplers] : g_compact_descs[samplers]);
  if (!c.set) return nullptr;
  for (uint32_t i = 0; i < places; ++i) {
    if (samplers) {
      const uint32_t index = indices[i] < table->entries.size() ? indices[i] : 0;  // (0: linear wrap)
      c.set->setSampler(i, table->entries[index].sampler);
      continue;
    }
    const uint32_t dimension = SlotTables() ? (i < kSlotFirst[1] ? 0 : i < kSlotFirst[2] ? 1 : 2)
                               : i < kCompactFirst[1]          ? 0
                               : i < kCompactFirst[2]          ? 1
                                                               : 2;
    const uint32_t index =
        indices[i] < table->entries.size() ? indices[i] : r->texture_base[dimension] + dimension;
    const TableRecord::Entry& e = table->entries[index];
    c.set->setTexture(i, e.texture, e.layout, e.view);
  }
  return c.set.get();
}

// Compact tables: binds the draw's sets (r->draw_sets) where they changed.
void BindCompactSets(Renderer* r, plume::RenderCommandList* list) {
  auto& ls = r->list_state;
  for (uint32_t k = 0; k < 2; ++k) {
    plume::RenderDescriptorSet* set = r->draw_sets[k] ? r->draw_sets[k] : r->default_sets[k];
    if (set && ls.compact[k] != set) {
      list->setGraphicsDescriptorSet(set, k);
      ls.compact[k] = set;
    }
  }
}

bool CreateVulkanCompactLayout(Renderer* r) {
  for (uint32_t i = 0; i < 3; ++i)
    g_compact_texture_ranges[i] =
        plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::TEXTURE, i, kCompactPlaces[i]);
  g_compact_sampler_range =
      plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::SAMPLER, 0, kCompactSamplers);
  g_compact_constant_ranges[0] =
      plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::BYTE_ADDRESS_BUFFER, 0, 1);
  for (uint32_t i = 1; i < 4; ++i)
    g_compact_constant_ranges[i] =
        plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::CONSTANT_BUFFER_DYNAMIC, i, 1);
  g_compact_descs[0] = plume::RenderDescriptorSetDesc(g_compact_texture_ranges, 3);
  g_compact_descs[1] = plume::RenderDescriptorSetDesc(&g_compact_sampler_range, 1);
  g_vk_set_descs[0] = g_compact_descs[0];
  g_vk_set_descs[1] = g_compact_descs[1];
  g_vk_set_descs[2] = plume::RenderDescriptorSetDesc(g_compact_constant_ranges, 4);
  const plume::RenderPushConstantRange push(0, 0, 0, 4 * sizeof(uint32_t),
                                            plume::RenderShaderStageFlag::VERTEX |
                                                plume::RenderShaderStageFlag::PIXEL);
  plume::RenderPipelineLayoutDesc desc;
  desc.descriptorSetDescs = g_vk_set_descs;
  desc.descriptorSetDescsCount = 3;
  desc.pushConstantRanges = &push;
  desc.pushConstantRangesCount = 1;
  desc.allowInputLayout = true;
  r->layout = r->device->createPipelineLayout(desc);
  if (!r->layout) {
    REXLOG_ERROR("native renderer: could not create the pipeline layout (compact tables)");
    return false;
  }
  r->texture_sets[0] = std::make_unique<TableRecord>(3 * kSrvHeapSize);
  r->sampler_set = std::make_unique<TableRecord>(kSamplerHeapSize);
  for (uint32_t i = 0; i < 3; ++i) {
    r->texture_set[i] = r->texture_sets[0].get();
    r->texture_base[i] = i * kSrvHeapSize;
  }
  for (uint32_t i = 0; i < kFrames; ++i) {
    r->constant_sets[i] = r->device->createDescriptorSet(g_vk_set_descs[2]);
    if (!r->constant_sets[i] || !r->rings[i].buffer) return false;
    r->constant_sets[i]->setBuffer(0, r->rings[i].buffer.get(), kRingSize + kRingSlack);
    r->constant_sets[i]->setBuffer(1, r->rings[i].buffer.get(), kVertexConstantsBytes);
    r->constant_sets[i]->setBuffer(2, r->rings[i].buffer.get(), kPixelConstantsBytes);
    r->constant_sets[i]->setBuffer(3, r->rings[i].buffer.get(), kSharedConstantsBytes);
  }
  REXLOG_INFO("native renderer: compact tables ({} 2D / {} 3D / {} cube textures and {} samplers a draw)",
              kCompactPlaces[0], kCompactPlaces[1], kCompactPlaces[2], kCompactSamplers);
  return true;
}

bool CreateVulkanPipelineLayout(Renderer* r) {
  if (backend::CompactTables()) return CreateVulkanCompactLayout(r);
  for (uint32_t i = 0; i < 3; ++i)
    g_vk_texture_ranges[i] = plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::TEXTURE, i, kSrvHeapSize);
  g_vk_sampler_range = plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::SAMPLER, 0, kSamplerHeapSize);
  g_vk_constant_range = plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::BYTE_ADDRESS_BUFFER, 0, 1);
  g_vk_set_descs[0] = plume::RenderDescriptorSetDesc(g_vk_texture_ranges, 3, true, kSrvHeapSize);
  g_vk_set_descs[1] = plume::RenderDescriptorSetDesc(&g_vk_sampler_range, 1, true, kSamplerHeapSize);
  g_vk_set_descs[2] = plume::RenderDescriptorSetDesc(&g_vk_constant_range, 1);
  const plume::RenderPushConstantRange push(0, 0, 0, 4 * sizeof(uint32_t),
                                            plume::RenderShaderStageFlag::VERTEX |
                                                plume::RenderShaderStageFlag::PIXEL);
  plume::RenderPipelineLayoutDesc desc;
  desc.descriptorSetDescs = g_vk_set_descs;
  desc.descriptorSetDescsCount = 3;
  desc.pushConstantRanges = &push;
  desc.pushConstantRangesCount = 1;
  desc.allowInputLayout = true;
  r->layout = r->device->createPipelineLayout(desc);
  if (!r->layout) {
    REXLOG_ERROR("native renderer: could not create the pipeline layout");
    return false;
  }
  r->texture_sets[0] = r->device->createDescriptorSet(g_vk_set_descs[0]);
  r->sampler_set = r->device->createDescriptorSet(g_vk_set_descs[1]);
  for (uint32_t i = 0; i < 3; ++i) {
    r->texture_set[i] = r->texture_sets[0].get();
    r->texture_base[i] = i * kSrvHeapSize;
  }
  for (uint32_t i = 0; i < kFrames; ++i) {
    r->constant_sets[i] = r->device->createDescriptorSet(g_vk_set_descs[2]);
    if (!r->constant_sets[i] || !r->rings[i].buffer) return false;
    r->constant_sets[i]->setBuffer(0, r->rings[i].buffer.get(), kRingSize + kRingSlack);
  }
  return r->texture_sets[0] && r->sampler_set;
}

// Binds the texture tables, samplers and (Vulkan) this frame's constant buffer.
void BindTables(Renderer* r, plume::RenderCommandList* list) {
  if (backend::CompactTables() || SlotTables()) {
    // (the placeholders' sets until a draw binds its own)
    if (!r->default_sets[0]) {
      uint32_t none[kSlotTextures];
      std::fill(std::begin(none), std::end(none), UINT32_MAX);
      for (int k = 0; k < 2; ++k) r->default_sets[k] = CompactSet(r, k, none);
    }
    r->list_state.compact[0] = r->list_state.compact[1] = nullptr;
    r->draw_sets[0] = r->draw_sets[1] = nullptr;
    BindCompactSets(r, list);
    if (SlotTables()) return;  // (constants: root constant buffers, BindConstants)
    const uint32_t zero[3] = {};
    list->setGraphicsDescriptorSetDynamic(r->constant_sets[r->back_index].get(), 2, zero, 3);
    return;
  }
  if (backend::ActiveApi() == backend::Api::kVulkan) {
    list->setGraphicsDescriptorSet(r->texture_sets[0].get(), 0);
    list->setGraphicsDescriptorSet(r->sampler_set.get(), 1);
    list->setGraphicsDescriptorSet(r->constant_sets[r->back_index].get(), 2);
    return;
  }
  for (uint32_t i = 0; i < 3; ++i) list->setGraphicsDescriptorSet(r->texture_sets[i].get(), i);
  list->setGraphicsDescriptorSet(r->sampler_set.get(), 3);
}

// Slot tables (Direct3D 11): see g_slot_descs.
bool CreateSlotPipelineLayout(Renderer* r) {
  g_slot_ranges[0] = plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::TEXTURE, 0, kSlotTextures);
  g_slot_ranges[1] = plume::RenderDescriptorRange(plume::RenderDescriptorRangeType::SAMPLER, 0, kSlotSamplers);
  g_slot_descs[0] = plume::RenderDescriptorSetDesc(&g_slot_ranges[0], 1);
  g_slot_descs[1] = plume::RenderDescriptorSetDesc(&g_slot_ranges[1], 1);
  plume::RenderRootDescriptorDesc roots[4];
  for (uint32_t i = 0; i < 4; ++i)
    roots[i] = plume::RenderRootDescriptorDesc(i, 0, plume::RenderRootDescriptorType::CONSTANT_BUFFER);
  plume::RenderPipelineLayoutDesc desc;
  desc.descriptorSetDescs = g_slot_descs;
  desc.descriptorSetDescsCount = 2;
  desc.rootDescriptorDescs = roots;
  desc.rootDescriptorDescsCount = 4;
  desc.allowInputLayout = true;
  r->layout = r->device->createPipelineLayout(desc);
  if (!r->layout) {
    REXLOG_ERROR("native renderer: could not create the pipeline layout (slot tables)");
    return false;
  }
  r->texture_sets[0] = std::make_unique<TableRecord>(3 * kSrvHeapSize);
  r->sampler_set = std::make_unique<TableRecord>(kSamplerHeapSize);
  for (uint32_t i = 0; i < 3; ++i) {
    r->texture_set[i] = r->texture_sets[0].get();
    r->texture_base[i] = i * kSrvHeapSize;
  }
  REXLOG_INFO("native renderer: slot tables ({} textures, {} samplers a draw, each fetch slot its own register)",
              kSlotTextures, kSlotSamplers);
  return true;
}

bool CreatePipelineLayout(Renderer* r) {
  if (backend::ActiveApi() == backend::Api::kVulkan) return CreateVulkanPipelineLayout(r);
  if (SlotTables()) return CreateSlotPipelineLayout(r);
  for (int i = 0; i < 4; ++i) {
    // (the count: Vulkan's upper bound for the table; D3D12 ignores it)
    g_table_ranges[i] = plume::RenderDescriptorRange(
        i == 3 ? plume::RenderDescriptorRangeType::SAMPLER : plume::RenderDescriptorRangeType::TEXTURE, 0,
        i == 3 ? kSamplerHeapSize : kSrvHeapSize);
    g_table_descs[i] = plume::RenderDescriptorSetDesc(&g_table_ranges[i], 1, true,
                                                      i == 3 ? kSamplerHeapSize : kSrvHeapSize);
  }
  // The constants: vertex, pixel, shared, the renderer's own (debug / present).
  // D3D12: root CBVs b0-b3 space4. Vulkan: their buffer addresses in the
  // push constants (shader_common.h, shaders/own_constants.hlsli).
  plume::RenderRootDescriptorDesc roots[4];
  for (uint32_t i = 0; i < 4; ++i)
    roots[i] = plume::RenderRootDescriptorDesc(i, 4, plume::RenderRootDescriptorType::CONSTANT_BUFFER);
  const plume::RenderPushConstantRange push(0, 0, 0, 4 * sizeof(uint64_t),
                                            plume::RenderShaderStageFlag::VERTEX |
                                                plume::RenderShaderStageFlag::PIXEL);
  plume::RenderPipelineLayoutDesc desc;
  desc.descriptorSetDescs = g_table_descs;
  desc.descriptorSetDescsCount = 4;
  if (backend::ActiveApi() == backend::Api::kVulkan) {
    desc.pushConstantRanges = &push;
    desc.pushConstantRangesCount = 1;
  } else {
    desc.rootDescriptorDescs = roots;
    desc.rootDescriptorDescsCount = 4;
  }
  desc.allowInputLayout = true;
  r->layout = r->device->createPipelineLayout(desc);
  if (!r->layout) {
    REXLOG_ERROR("native renderer: could not create the pipeline layout");
    return false;
  }
  for (int i = 0; i < 3; ++i) {
    r->texture_sets[i] = r->device->createDescriptorSet(g_table_descs[i]);
    r->texture_set[i] = r->texture_sets[i].get();
  }
  r->sampler_set = r->device->createDescriptorSet(g_table_descs[3]);
  return r->texture_sets[0] && r->texture_sets[1] && r->texture_sets[2] && r->sampler_set;
}

// A target that can't be made is asked for again at each draw: the first 16 logged, then every 1000th (the GT 710
// report's log would have been all of them - the start rotated away).
bool TargetFailureLogged() {
  static std::atomic<uint64_t> n{0};
  const uint64_t i = n++;
  return i < 16 || i % 1000 == 0;
}

// createTexture, with a C++ out-of-memory as no texture: Direct3D 11 fills a new target from a buffer of zeros
// (plume) - a 2.1.8 report (GeForce GT 710, the PC's memory full) crashed there making a 2x depth target.
// (test: SVR2011_TEST_TEXTURE_LIMIT=<pixels> - a target or frame image bigger fails as out of memory)
std::unique_ptr<plume::RenderTexture> TryCreateTexture(Renderer* r, const plume::RenderTextureDesc& d) {
  static const uint64_t test_limit = uint64_t(EnvInt("SVR2011_TEST_TEXTURE_LIMIT", 0));
  if (test_limit && uint64_t(d.width) * d.height > test_limit) {
    if (TargetFailureLogged()) REXLOG_WARN("native renderer: test texture limit - {}x{} not made", d.width, d.height);
    return nullptr;
  }
  try {
    return r->device->createTexture(d);
  } catch (const std::bad_alloc&) {
    REXLOG_ERROR("native renderer: out of memory making a {}x{} texture", d.width, d.height);
    return nullptr;
  }
}

void OutOfVideoMemory(Renderer* r, const char* what);

// The frame images, g_out_w x g_out_h, handed to the emulator's presentation
// (committed, so the reference the presentation holds keeps one alive).
// False (out of memory): none are left - BeginFrame draws nothing until they're made.
bool CreateOutputs(Renderer* r) {
  for (uint32_t i = 0; i < kOutputs; ++i) {
    plume::RenderTextureDesc d = plume::RenderTextureDesc::Texture2D(
        g_out_w, g_out_h, 1, RenderFormat::R8G8B8A8_UNORM, plume::RenderTextureFlag::RENDER_TARGET);
    d.committed = true;
    r->output_framebuffers[i].reset();
    r->outputs[i] = TryCreateTexture(r, d);
    if (!r->outputs[i]) {
      REXLOG_ERROR("native renderer: could not create the frame images ({}x{})", g_out_w, g_out_h);
      for (uint32_t j = 0; j < kOutputs; ++j) r->output_framebuffers[j].reset(), r->outputs[j].reset();
      return false;
    }
    r->outputs[i]->setName(fmt::format("frame image {}", i));
    const plume::RenderTexture* color = r->outputs[i].get();
    r->output_framebuffers[i] = r->device->createFramebuffer(plume::RenderFramebufferDesc(&color, 1));
    for (int k = 0; k < 3; ++k) {
      r->interp_output_framebuffers[k][i].reset();
      r->interp_outputs[k][i].reset();
      if (k >= r->interp_steps) continue;  // (native_frame_interp: none made = no in-between frames, the game goes on)
      r->interp_outputs[k][i] = TryCreateTexture(r, d);
      if (r->interp_outputs[k][i]) {
        r->interp_outputs[k][i]->setName(fmt::format("in-between frame image {}.{}", k + 1, i));
        const plume::RenderTexture* between = r->interp_outputs[k][i].get();
        r->interp_output_framebuffers[k][i] =
            r->device->createFramebuffer(plume::RenderFramebufferDesc(&between, 1));
      }
    }
  }
  // FSR 1's intermediate, the frames' size (made with them: the GPU is idle), sampled from the 2D table at kFsrSrv.
  r->fsr_framebuffer.reset();
  r->fsr_view.reset();
  // (FSR 2 writes it too: a storage texture where there is compute - not Direct3D 11)
  r->fsr_image = TryCreateTexture(r, plume::RenderTextureDesc::Texture2D(
      g_out_w, g_out_h, 1, RenderFormat::R8G8B8A8_UNORM,
      plume::RenderTextureFlag::RENDER_TARGET |
          (SlotTables() ? 0u : plume::RenderTextureFlag::STORAGE | plume::RenderTextureFlag::UNORDERED_ACCESS)));
  r->fsr_image_fresh = true;
#if SVR2011_FSR2
  r->fsr_image_layout = RenderTextureLayout::UNKNOWN;
  r->fsr2.reset();  // (its output size changed)
#endif
  if (r->fsr_image) {
    r->fsr_image->setName("FSR 1 intermediate");
    const plume::RenderTexture* color = r->fsr_image.get();
    r->fsr_framebuffer = r->device->createFramebuffer(plume::RenderFramebufferDesc(&color, 1));
    plume::RenderTextureViewDesc vd;
    vd.format = RenderFormat::R8G8B8A8_UNORM;
    vd.dimension = plume::RenderTextureViewDimension::TEXTURE_2D;
    vd.mipLevels = 1;
    r->fsr_view = r->fsr_image->createTextureView(vd);
    if (r->fsr_view)
      r->texture_set[0]->setTexture(r->texture_base[0] + kFsrSrv, r->fsr_image.get(), RenderTextureLayout::SHADER_READ,
                                    r->fsr_view.get());
  }
  return true;
}

void ReportDeviceRemoved(Renderer* r);
void StartPrebuildingPipelines(Renderer* r);
uint64_t VideoMemoryBytes();

bool Initialize() {
  if (!g_memory) {
    REXLOG_ERROR("native renderer: guest memory not attached");
    return false;
  }
  auto* r = new Renderer();
  g_stop_at_resolve = EnvFlag("SVR2011_NATIVE_STOP_AT_RESOLVE");
  g_debug_solid = EnvFlag("SVR2011_NATIVE_DEBUG_SOLID");
  if (const char* v = std::getenv("SVR2011_NATIVE_DEBUG_SOLID")) g_debug_solid_state = g_debug_solid && std::strcmp(v, "2") != 0;
  g_no_depth = EnvFlag("SVR2011_NATIVE_NO_DEPTH");
  g_no_blend = EnvFlag("SVR2011_NATIVE_NO_BLEND");
  {
    char* v = nullptr;
    size_t n = 0;
    if (_dupenv_s(&v, &n, "SVR2011_NATIVE_DUMP_FRAME") == 0 && v) {
      g_dump_frame = std::strtoull(v, nullptr, 10);
      free(v);
    }
    if (_dupenv_s(&v, &n, "SVR2011_NATIVE_DUMP_FIRST") == 0 && v) {
      g_dump_first = std::strtoul(v, nullptr, 10);
      free(v);
    }
    if (_dupenv_s(&v, &n, "SVR2011_NATIVE_DUMP_COUNT") == 0 && v) {
      g_dump_count = std::strtoul(v, nullptr, 10);
      free(v);
    }
  }
  std::string device_name;
  r->api = backend::CreateInterface(&device_name);
  if (!r->api) {
    REXLOG_ERROR("native renderer: no graphics API");
    return false;
  }
  r->device = r->api->createDevice(device_name);
  if (!r->device) {
    REXLOG_ERROR("native renderer: could not create the device");
    return false;
  }
  REXLOG_INFO("native renderer: GPU {}", r->device->getDescription().name);
  rex::system::SetHostGpuLossHandler(&OnHostGpuLost);  // (a device lost for good: a notice, not abort())
#if defined(_WIN32)
  {  // (for reports: what a GPU that runs out of memory had)
    MEMORYSTATUSEX m = {sizeof(m)};
    GlobalMemoryStatusEx(&m);
    REXLOG_INFO("native renderer: video memory {} MB; system memory {} MB free of {} MB, page file {} MB free of {} MB",
                VideoMemoryBytes() >> 20, m.ullAvailPhys >> 20, m.ullTotalPhys >> 20, m.ullAvailPageFile >> 20,
                m.ullTotalPageFile >> 20);
  }
#endif
  backend::LoadPipelineCache(r->device.get(), PipelineCacheFile());
  if (g_debug_solid) g_debug_ps = ReadShader("debug_solid.ps");
  r->queue = r->device->createCommandQueue(plume::RenderCommandListType::DIRECT);
  for (uint32_t i = 0; i < kFrames; ++i) {
    r->lists[i] = r->queue->createCommandList();
    r->fences[i] = r->device->createCommandFence();
    if (REXCVAR_GET(native_frame_interp) >= 1 && InterpApi()) {
      // (1 - by the screen: room for all three, InterpScreenFits picks how many)
      r->interp_steps =
          REXCVAR_GET(native_frame_interp) == 1 ? 3 : std::clamp(int(REXCVAR_GET(native_frame_interp)), 2, 4) - 1;
      for (int k = 0; k < r->interp_steps; ++k) {
        r->interp_lists[k][i] = r->queue->createCommandList();
        r->interp_fences[k][i] = r->device->createCommandFence();
      }
    }
    r->rings[i].buffer = CreateStartupBuffer(
        r,
        plume::RenderBufferDesc::UploadBuffer(kRingSize + kRingSlack, plume::RenderBufferFlag::VERTEX |
                                                                          plume::RenderBufferFlag::INDEX |
                                                                          plume::RenderBufferFlag::CONSTANT |
                                                                          plume::RenderBufferFlag::STORAGE),
        "upload ring");
    if (!r->lists[i] || !r->fences[i] || !r->rings[i].buffer) {
      REXLOG_ERROR("native renderer: could not create the frame resources");
      return false;
    }
    r->rings[i].cpu = static_cast<uint8_t*>(r->rings[i].buffer->map());
    r->rings[i].buffer->setName(fmt::format("upload ring {}", i));
    backend::LogBuffer(r->rings[i].buffer.get(), kRingSize + kRingSlack);
  }
  if (!CreatePipelineLayout(r)) return false;
  if (!CreateOutputs(r)) return false;
  // Sampler 0: linear wrap (for fetch slots without a texture).
  r->default_sampler = r->device->createSampler(plume::RenderSamplerDesc());
  r->sampler_set->setSampler(0, r->default_sampler.get());

  // The setup work (placeholder uploads), submitted and waited for.
  r->list = r->lists[0].get();
  r->list->begin();
  r->null_2d = CreatePlaceholder(r, 0);
  r->null_3d = CreatePlaceholder(r, 1);
  r->null_cube = CreatePlaceholder(r, 2);
  r->list->end();
  if (!r->null_2d || !r->null_3d || !r->null_cube) {
    REXLOG_ERROR("native renderer: could not create the placeholder textures");
    return false;
  }
  r->queue->executeCommandLists(r->list, r->fences[0].get());
  r->queue->waitForCommandFence(r->fences[0].get());
  r->garbage.clear();
  r->zero_buffer =
      CreateStartupBuffer(r, plume::RenderBufferDesc::UploadBuffer(256, plume::RenderBufferFlag::VERTEX), "zero buffer");
  if (!r->zero_buffer) return false;
  std::memset(r->zero_buffer->map(), 0, 256);
  r->zero_buffer->unmap();

  // (the texture cache's places: after the three placeholders and FSR 1's intermediate - kFsrSrv)
  textures::Initialize(g_memory, kFsrSrv + 1, kSrvHeapSize - (kFsrSrv + 1), 1, kSamplerHeapSize - 1);
#if defined(_WIN32)
  if (backend::ActiveApi() == backend::Api::kD3D12 || backend::ActiveApi() == backend::Api::kVulkan) WarmUploadRings(r);
#endif
  g_r = r;
#if SVR2011_DLSS
  // (DLSS where it can run: NGX started on this device once - the GRAPHICS page asks UpscalerAvailable)
  if (backend::ActiveApi() == backend::Api::kD3D12 || backend::ActiveApi() == backend::Api::kVulkan)
    svr2011::dlss::Probe(DlssHost(r), nullptr);
#endif
  if (REXCVAR_GET(native_frame_interp) >= 1 && InterpApi() && g_main &&
      r->interp_steps > 0 && r->interp_lists[0][0] && r->interp_fences[0][0]) {
    r->recorder = std::make_unique<RecordingList>();
    r->recorder->SetDeferred(true);
    r->interp = true;
    g_interp_auto = REXCVAR_GET(native_frame_interp) == 1;
    g_interp_n = r->interp_steps + 1;
    REXLOG_INFO("native renderer: in-between frames on (native_frame_interp {}): the game's 60 frames a second shown "
                "as {}", REXCVAR_GET(native_frame_interp),
                g_interp_auto ? std::string("many as stay under the screen's refresh rate") : std::to_string(60 * g_interp_n));
  } else if (REXCVAR_GET(native_record_thread) && !backend::VulkanSingleThread()) {
    r->recorder = std::make_unique<RecordingList>();
    REXLOG_INFO("native renderer: GPU commands recorded on a second thread");
  }
  REXLOG_INFO("native renderer: ready; shaders from {}", ShaderDirectory().string());
  StartPrebuildingPipelines(r);
  // Without its converted shaders (native_shaders\ beside the exe, installed
  // by the launcher) nothing could be drawn: a black screen. Let the emulated
  // renderer draw instead.
  {
    std::error_code ec;
    if (!ShaderExists("present.vs")) {
      // (what is there: a missing folder, an empty one or one without the pack tells copying apart from
      // something removing files - a 2.1.3 player had the game in Pictures and no pack)
      auto utf8 = [](const std::filesystem::path& p) {  // (string() throws on names outside the code page)
        const auto u = p.u8string();
        return std::string(u.begin(), u.end());
      };
      const std::filesystem::path dir = ShaderDirectory();
      const std::filesystem::path pack = dir / (std::string("shaders") + backend::ShaderExtension() + ".pak");
      uint32_t files = 0;
      for (const auto& e : std::filesystem::directory_iterator(dir, ec)) files += e.is_regular_file() ? 1 : 0;
      const bool pack_there = std::filesystem::exists(pack, ec);
      REXLOG_ERROR("native renderer: its shaders are missing ({} has no present.vs{}; folder {}, {} files, {} {}) - "
                   "reinstall with the launcher to get the native_shaders folder",
                   utf8(dir), backend::ShaderExtension(), std::filesystem::exists(dir, ec) ? "there" : "missing",
                   files, utf8(pack.filename()),
                   pack_there ? std::to_string(std::filesystem::file_size(pack, ec)) + " bytes (unreadable)"
                              : std::string("missing"));
      std::string reason = "its shaders are missing (" + utf8(dir) + ")";
#ifdef _WIN32
      // A game folder in the user's Pictures / Documents / Desktop or OneDrive: Windows Controlled folder access
      // blocks programs writing there and OneDrive can keep files online-only or move them.
      std::string lower = utf8(rex::filesystem::GetExecutableFolder());
      for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
      for (const char* place : {"\\pictures", "\\documents", "\\desktop", "\\onedrive"}) {
        if (lower.find(place) != std::string::npos) {
          reason += " - the game is in " + utf8(rex::filesystem::GetExecutableFolder()) +
                    ", where Windows Controlled folder access or OneDrive can block or remove its files";
          break;
        }
      }
#endif
      Fail(reason.c_str());
    }
  }
  return true;
}

// The device lost: in the first minute on the API gpu_backend "any" picked (a 2.1.8 report: GeForce GT 710, driver
// 456.71, Direct3D 12 removed - DXGI_ERROR_DRIVER_INTERNAL_ERROR - before the first frame, every start), the next
// start uses the next one (gpu_probe.h), and the message says so.
std::string DeviceLostReason(Renderer* r) {
  std::string reason = "the GPU stopped (device lost)";
  if (r->frames < 3600) {
    if (const std::string next = svr2011::AvoidPickedGraphicsApi(fmt::format("device lost at frame {}", r->frames));
        !next.empty()) {
      reason += " - restart the game: it will use " + next + " on this GPU; updating the graphics driver can also help";
      REXLOG_WARN("native renderer: the next start uses {} (gpu_backend any)", next);
    }
  }
  return reason;
}

// The GPU faulted (device removed): logs why (and the faulting allocation,
// when the driver tells) and turns the native renderer off for the rest of
// the run.
void ReportDeviceRemoved(Renderer* r) {
  backend::ReportDeviceLost(r->device.get());
  Fail(DeviceLostReason(r).c_str());
}

// Waits (CPU) for frame slot `slot`'s last submission. A GPU that stops
// answering must not hang the game: under Proton (vkd3d-proton) a stuck GPU
// job can leave the fence short for good, where Windows would remove the
// device. After kGpuTimeoutMs the native renderer gives up - the emulated
// renderer takes over, and the fence is set from the CPU so the emulator's
// queue, which waits on it for the frame, runs on.
bool WaitForFrame(Renderer* r, uint32_t slot, const char* what) {
  if (!r->submitted[slot]) return true;
  // The wait can come back early without the fence: on a Galaxy A51 (Mali-G72) a signal to the waiting thread
  // ends the driver's wait (seen with the sampling profiler, which interrupts every thread 200 times a second:
  // "did not finish in 3000 ms" 50 ms after a frame that ran normally - twice in three profiled runs, never in
  // about eighty runs without it). An early return was taken for the 3 s timeout and the renderer gave up for
  // the rest of the run. The time is measured here, and the wait goes on for what is left of it unless the
  // device is really lost.
  const auto wait_start = std::chrono::steady_clock::now();
  uint32_t left = kGpuTimeoutMs, early = 0;
  bool lost = false;
  for (;;) {
    const auto call_start = std::chrono::steady_clock::now();
    if (r->queue->waitForCommandFenceTimeout(r->fences[slot].get(), left)) {
      r->submitted[slot] = false;
      if (early) {
        static uint32_t logged = 0;
        if (logged++ < 8)
          REXLOG_WARN("native renderer: the wait for the GPU ({}) came back early {} time(s) and was taken up again - "
                      "done after {} ms", what, early,
                      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - wait_start)
                          .count());
      }
      return true;
    }
    lost = backend::DeviceLost(r->device.get());
    const auto now = std::chrono::steady_clock::now();
    const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(now - wait_start).count();
    if (lost || waited >= int64_t(kGpuTimeoutMs)) break;
    ++early;
    left = uint32_t(int64_t(kGpuTimeoutMs) - waited);
    // (a wait that fails at once each time - an error the backend doesn't report as a lost device - must not spin)
    if (now - call_start < std::chrono::milliseconds(1)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  REXLOG_ERROR("native renderer: GPU did not finish ({}) in {} ms{}{}", what, kGpuTimeoutMs,
               lost ? " - device lost" : "",
               early ? fmt::format(" (the wait came back early {} time(s))", early) : std::string());
  if (lost) backend::ReportDeviceLost(r->device.get());
  Fail(lost ? DeviceLostReason(r).c_str() : "the GPU stopped answering");
  // Releases the emulator's waits for the frames in flight (each slot's).
  for (auto& fence : r->fences) backend::ReleaseFence(fence.get());
  return false;
}

// Waits for every frame in flight.
bool WaitIdle(Renderer* r, const char* what) {
  for (uint32_t i = 0; i < kFrames; ++i)
    if (!WaitForFrame(r, i, what)) return false;
  return true;
}

Renderer* Get() {
  std::call_once(g_init_once, [] {
    if (!Initialize()) {
      const std::string reason = backend::FailReason();
      Fail(!reason.empty() ? reason.c_str()
                           : "the GPU or its graphics driver lacks what it needs (the log's GPU report says what)");
    }
  });
  return g_failed ? nullptr : g_r;
}

void Barrier(Renderer* r, plume::RenderTexture* texture, RenderTextureLayout layout) {
  const RenderBarrierStage::Bits stages =
      layout == RenderTextureLayout::SHADER_READ ? RenderBarrierStage::GRAPHICS_AND_COMPUTE
      : layout == RenderTextureLayout::COPY_SOURCE || layout == RenderTextureLayout::COPY_DEST
          ? RenderBarrierStage::COPY
          : RenderBarrierStage::GRAPHICS;
  r->list->barriers(stages, plume::RenderTextureBarrier(texture, layout));
}

#if defined(_WIN32)
// The upload rings' pages, touched ahead of their first use on a PC where that is slow (report 7d661d, RTX 5070 Ti,
// Direct3D 12 and Vulkan alike: 262 ms for the first 512 KB of a ring, 131 for 256 - 2.05 ms per 4 KB page, nothing the
// second time; so every new peak of a frame's uploads stood for 0.1 to 0.6 s). 64 pages of each ring are timed at the
// start, before anything is written there; elsewhere (a microsecond or so a page) it ends with that. Each ring to 16 MB
// (that player's came to 4 to 5). No write where the renderer may be writing: the rings can lie in the card's own memory,
// where even a locked exchange of a word with itself may lose one. So a thread only reads, if a read is enough for the
// write after it to be quick; else the renderer itself writes a few pages of its ring at the frame's start (WarmRing).
// (SVR2011_TEST_WARM_RINGS=1: the thread on any PC, =2: the writes.) The rings live as long as the program.
constexpr uint64_t kPage = 4096, kWarmTimed = 64 * kPage;
const uint64_t kWarmEnd = std::min<uint64_t>(kRingSize, 16ull << 20);
uint64_t g_warm_from[kFrames] = {};  // (the renderer's writes: the next page of each ring; 0: none)

void WarmUploadRings(Renderer* r) {
  const auto touch = [r](uint64_t first, uint64_t step, bool write) {  // (ms a page)
    const auto t0 = std::chrono::steady_clock::now();
    uint32_t pages = 0;
    for (UploadRing& ring : r->rings)
      for (uint64_t p = first; p < kWarmTimed; p += step, ++pages) {
        volatile uint32_t* word = reinterpret_cast<uint32_t*>(ring.cpu + p);
        if (write) *word = 0;
        else (void)*word;
      }
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / pages;
  };
  // (every other page read and then written, the ones between only written)
  const double read = touch(0, 2 * kPage, false), after = touch(0, 2 * kPage, true), write = touch(kPage, 2 * kPage, true);
  constexpr double kSlow = 0.1;
  static const int test = [] { const char* v = std::getenv("SVR2011_TEST_WARM_RINGS"); return v ? std::atoi(v) : 0; }();
  const bool slow = std::max(write, after) >= kSlow;
  const bool by_read = test ? test != 2 : after < kSlow;
  REXLOG_INFO("native renderer: upload memory, the first touch of a page - read {:.4f} ms, written after it {:.4f}, written "
              "at once {:.4f}: {}", read, after, write,
              !slow && !test ? "quick, nothing to do" : by_read ? "the rest is read ahead by a thread"
                                                                : "the rest is written ahead at the frames' starts");
  if (!slow && !test) return;
  if (!by_read) {
    for (uint64_t& from : g_warm_from) from = kWarmTimed;
    return;
  }
  std::thread([r] {
    const auto t0 = std::chrono::steady_clock::now();
    constexpr uint64_t kStep = 64 << 10;
    for (uint64_t at = kWarmTimed; at < kWarmEnd; at += kStep)
      for (UploadRing& ring : r->rings)
        for (uint64_t p = at; p < at + kStep; p += kPage) (void)*reinterpret_cast<volatile uint32_t*>(ring.cpu + p);
    REXLOG_INFO("native renderer: upload memory - {} pages read ahead in {:.0f} ms", (kWarmEnd - kWarmTimed) / kPage * kFrames,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
  }).detach();
}

// At a frame's start, on the renderer's own thread: the ring is empty and the GPU through with it. For 3 ms and a page at most.
void WarmRing(Renderer* r) {
  uint64_t& from = g_warm_from[r->back_index];
  if (!from) return;
  const auto t0 = std::chrono::steady_clock::now();
  do {
    *reinterpret_cast<volatile uint32_t*>(r->rings[r->back_index].cpu + from) = 0;
    from += kPage;
  } while (from < kWarmEnd && std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(3));
  if (from < kWarmEnd) return;
  from = 0;
  REXLOG_INFO("native renderer: upload memory - ring {} written ahead", r->back_index);
}
#endif

// Allocates `size` bytes of this frame's upload ring.
std::pair<uint8_t*, RenderBufferReference> Allocate(Renderer* r, uint64_t size, uint64_t align = 256) {
  UploadRing& ring = r->rings[r->back_index];
  ring.offset = (ring.offset + align - 1) & ~(align - 1);
  if (ring.offset + size > kRingSize) {
    ++g_ring_refused;
    return {nullptr, {}};
  }
  auto result = std::make_pair(ring.cpu + ring.offset, ring.buffer->at(ring.offset));
  ring.offset += size;
  g_ring_peak = std::max(g_ring_peak, ring.offset);
  return result;
}

textures::Context TextureContext(Renderer* r) {
  textures::Context ctx;
  ctx.device = r->device.get();
  ctx.list = r->list;
  for (int i = 0; i < 3; ++i) {
    ctx.texture_sets[i] = r->texture_set[i];
    ctx.texture_base[i] = r->texture_base[i];
  }
  ctx.sampler_set = r->sampler_set.get();
  ctx.frame = r->frames;
  ctx.retire = [r](std::shared_ptr<void> object) { Retire(r, std::move(object)); };
  ctx.allocate = [r](uint64_t size, uint64_t align) -> textures::Context::UploadSpace {
    auto [cpu, ref] = Allocate(r, size, align);
    if (!cpu) return {nullptr, nullptr, 0};
    return {cpu, const_cast<plume::RenderBuffer*>(ref.ref), ref.offset};
  };
  return ctx;
}

// Main mode, at a frame's start: the frame images follow the window (its
// 16:9 area) and the render scale is the smallest that covers them - twice
// over with anti-aliasing (supersampling, averaged down by Present), at
// most 4x. A change rebuilds the scaled resources once the GPU is idle.
// [svr2011] Render scales above 4 (5K / 8K screens): the largest scaled
// target must stay within 16384 a side (D3D11 / D3D12 / Vulkan alike), and
// the scaled targets' memory within half the GPU's own memory.
constexpr uint32_t kMaxRenderScale = 8;
constexpr float kMaxTargetSide = 16384.0f;
// (bytes a scene pixel costs at a scale: the scene's colour and depth
// targets, their resolve copies and the frame images - measured: see the
// 8K commit)
constexpr uint64_t kBytesPerScenePixel = 48;

// The GPU's own memory (the largest hardware adapter's; 0: unknown - no guard).
uint64_t VideoMemoryBytes() {
#if defined(_WIN32)
  static const uint64_t bytes = [] {
    uint64_t best = 0;
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    using Create = HRESULT(WINAPI*)(REFIID, void**);
    auto create = dxgi ? reinterpret_cast<Create>(GetProcAddress(dxgi, "CreateDXGIFactory1")) : nullptr;
    IDXGIFactory1* factory = nullptr;
    if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) && factory) {
      IDXGIAdapter1* adapter = nullptr;
      for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc = {};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
          best = std::max<uint64_t>(best, desc.DedicatedVideoMemory);
        adapter->Release();
      }
      factory->Release();
    }
    return best;
  }();
  return bytes;
#elif defined(__ANDROID__)
  // (phones: the memory the driver gives the GPU - VK_EXT_memory_budget, shared with the game - at the start)
  static const uint64_t bytes = [] {
    uint64_t used = 0, budget = 0;
    return backend::VideoMemory(&used, &budget) ? budget : uint64_t(0);
  }();
  return bytes;
#else
  return 0;
#endif
}

// The highest scale up to `s` that fits (`why`: what lowered it).
// [svr2011] Phones (supersampling above the screen): the GPU's own image limit
// (Mali / Adreno: 8192-16384) and a quarter of the GPU memory budget - the
// game's own textures and buffers share it - from 2x up.
uint32_t FitRenderScale(uint32_t s, float wide, float tall, const char*& why) {
  const float tw = float(kWidth) * wide, th = float(kHeight) * tall;
  float side = kMaxTargetSide;
  if (const uint32_t gpu_side = backend::VulkanMaxImageSide()) side = std::min(side, float(gpu_side));
  while (s > 1 && (tw * float(s) > side || th * float(s) > side)) --s, why = "the GPU's texture size limit";
  if (s > g_memory_scale_cap) s = g_memory_scale_cap, why = "video memory full";
#if defined(__ANDROID__)
  constexpr uint32_t kMemoryFrom = 1, kShare = 4;
#else
  constexpr uint32_t kMemoryFrom = 4, kShare = 2;
#endif
  if (const uint64_t vram = VideoMemoryBytes())
    while (s > kMemoryFrom && uint64_t(tw * float(s)) * uint64_t(th * float(s)) * kBytesPerScenePixel > vram / kShare)
      --s, why = "video memory";
  return s;
}

// A target or the frame images couldn't be made (out of memory - a 2.1.8 report, GeForce GT 710: the 2x targets of
// a 1366x768 window, then a crash): above 1x the next frame lowers the render scale a step and makes them again; the
// frame images at 1x: nothing can be shown - the message says why instead of a crash.
void OutOfVideoMemory(Renderer* r, const char* what) {
  if (g_failed) return;
  if (g_scale > 1) {
    if (g_memory_scale_cap < g_scale) return;  // (lowered already: the next frame)
    g_memory_scale_cap = g_scale - 1;
    REXLOG_WARN("native renderer: {} could not be made at render scale {}x (out of memory; video memory {} MB) - "
                "lowered to {}x", what, g_scale, VideoMemoryBytes() >> 20, g_memory_scale_cap);
    return;
  }
  if (std::strcmp(what, "the frame images") != 0) return;  // (a target at 1x: its draws skipped, as before)
  Fail(fmt::format("not enough memory for the frame images on {} ({} MB video memory) - close other programs, play "
                   "in a smaller window, set texture quality to low or update the graphics driver",
                   r->device->getDescription().name, VideoMemoryBytes() >> 20)
           .c_str());
}

void ApplyOutputSettings(Renderer* r) {
  uint32_t win_w = kWidth, win_h = kHeight;
  if (g_window_size) {
    const auto [w, h] = g_window_size();
    if (w >= 64 && h >= 64) win_w = w, win_h = h;
  }
  // (test: SVR2011_TEST_OUTPUT_SIZE=7680x4320 - render for a window that size
  // on any screen: Windows keeps a window within about the desktop's size)
  static const std::pair<uint32_t, uint32_t> test_size = [] {
    unsigned w = 0, h = 0;
    const char* v = std::getenv("SVR2011_TEST_OUTPUT_SIZE");
    return v && std::sscanf(v, "%ux%u", &w, &h) == 2 && w >= 64 && h >= 64 ? std::pair<uint32_t, uint32_t>{w, h}
                                                                         : std::pair<uint32_t, uint32_t>{0, 0};
  }();
  if (test_size.first) win_w = test_size.first, win_h = test_size.second;
  static bool widescreen = REXCVAR_GET(native_widescreen);
  // A match on a window wider than 16:9: as wide as the window.
  float wide = 1.0f;
  float tall = 1.0f;
  if (widescreen && g_match_scene.load() && uint64_t(win_w) * 9 > uint64_t(win_h) * 16 + 16) {
    wide = std::min(float(win_w) / float(win_h) / kAspect16x9, kMaxWide);
  } else if (widescreen && g_match_scene.load() && uint64_t(win_w) * 9 + 16 < uint64_t(win_h) * 16) {
    tall = std::min(float(win_h) / float(win_w) * kAspect16x9, kMaxWide);  // (up to 8:9)
  }
  uint32_t out_w = win_w, out_h = win_w * 9 / 16;
  if (out_h > win_h) out_h = win_h, out_w = win_h * 16 / 9;
  if (wide > 1.0f) out_h = win_h, out_w = std::min(win_w, uint32_t(std::lround(win_h * kAspect16x9 * wide)));
  if (tall > 1.0f) out_w = win_w, out_h = std::min(win_h, uint32_t(std::lround(win_w / kAspect16x9 * tall)));
  // (the frame images too stay within 16384 a side: a bigger window - wider
  // than any screen - gets them that size, the same shape, scaled up)
  if (float(out_w) > kMaxTargetSide || float(out_h) > kMaxTargetSide) {
    const float k = kMaxTargetSide / float(std::max(out_w, out_h));
    out_w = uint32_t(float(out_w) * k), out_h = uint32_t(float(out_h) * k);
  }
  out_w = std::max(out_w & ~1u, 64u);
  out_h = std::max(out_h & ~1u, 36u);
  // Anti-aliasing: native_aa, else the older on / off setting (on = 2x).
  auto aa_level = [] {
    const int32_t level = REXCVAR_GET(native_aa);
    return level > 0 ? uint32_t(std::clamp<int32_t>(level, 1, 4))
                     : (rex::cvar::Query<bool>("native_2x_msaa") ? 2u : 1u);
  };
  static uint32_t aa = aa_level();
  static int32_t max_scale = REXCVAR_GET(native_max_scale);
  static bool effects = REXCVAR_GET(native_scale_effects);
  // (SHADOWS off: nothing is drawn into the map, but it was still cleared and resolved at full size - most of its cost)
  static float shadow_size =
      REXCVAR_GET(native_shadows) ? float(std::clamp(REXCVAR_GET(native_shadow_size), 0.125, 1.0)) : 0.0625f;
  static const bool shadows_once = (g_shadows = REXCVAR_GET(native_shadows));
  (void)shadows_once;
  static const bool beams_once = (g_light_beams = REXCVAR_GET(native_light_beams));
  (void)beams_once;
  static float user_res = float(REXCVAR_GET(native_render_scale));
  static bool dynamic = REXCVAR_GET(native_dynamic_scale);
  static float dynamic_min = float(REXCVAR_GET(native_dynamic_scale_min));
  float res = user_res;
  static int32_t scene_height = REXCVAR_GET(native_scene_height);
  static bool fsr = REXCVAR_GET(native_upscale) != "off";
  static bool fsr2 = REXCVAR_GET(native_upscale) == "fsr2" || REXCVAR_GET(native_upscale) == "dlss";
  static bool dlss = REXCVAR_GET(native_upscale) == "dlss";
  static int32_t fsr_quality = REXCVAR_GET(native_upscale_quality);
  static uint64_t aa_checked = 0;
  if (r->frames >= aa_checked + 30) {  // a cvar query isn't free: twice a second
    fsr = REXCVAR_GET(native_upscale) != "off";
    fsr2 = REXCVAR_GET(native_upscale) == "fsr2" || REXCVAR_GET(native_upscale) == "dlss";
    dlss = REXCVAR_GET(native_upscale) == "dlss";
    fsr_quality = REXCVAR_GET(native_upscale_quality);
    g_fsr_sharpness = float(std::clamp(REXCVAR_GET(native_upscale_sharpness), 0.0, 1.0));
    aa = aa_level();
    max_scale = REXCVAR_GET(native_max_scale);
    effects = REXCVAR_GET(native_scale_effects);
    shadow_size = REXCVAR_GET(native_shadows) ? float(std::clamp(REXCVAR_GET(native_shadow_size), 0.125, 1.0)) : 0.0625f;
    g_shadows = REXCVAR_GET(native_shadows);
    g_light_beams = REXCVAR_GET(native_light_beams);
    user_res = float(REXCVAR_GET(native_render_scale));
    dynamic = REXCVAR_GET(native_dynamic_scale);
    dynamic_min = float(std::clamp(REXCVAR_GET(native_dynamic_scale_min), 0.5, 1.0));
    res = user_res;
    scene_height = REXCVAR_GET(native_scene_height);
    widescreen = REXCVAR_GET(native_widescreen);
    aa_checked = r->frames;
  }
  // Enough guest pixels for every output pixel - for `aa` per axis with
  // anti-aliasing (2x2 supersampling at 1080p: 3x; up to native_max_scale).
  // Direct3D 11 (older GPUs): AUTO anti-aliasing (native_aa 0) means the
  // Xbox 360's own 720p - supersampling would sink them. Choosing 2x-4x still
  // raises it.
  const bool d3d11_auto = SlotTables() && REXCVAR_GET(native_aa) == 0;
  if (d3d11_auto) {
    aa = 1;
    static bool logged = false;
    if (!logged) {
      logged = true;
      REXLOG_INFO("native renderer: Direct3D 11 - render scale 1x (anti-aliasing AUTO; choose 2x-4x to raise it)");
    }
  }
  const uint32_t need = out_h * aa;
  // (4 was AUTO before 8K: the same now. Above 4 only for the window's own
  // lines - a 5K / 8K screen - never more supersampling than before.)
  const int32_t asked = max_scale == 4 ? int32_t(kMaxRenderScale) : max_scale;
  const uint32_t window_scale = (out_h + kHeight - 1) / kHeight;
  const uint32_t limit = d3d11_auto ? 1u
                                    : std::min<uint32_t>(uint32_t(std::clamp<int32_t>(asked, 1, int32_t(kMaxRenderScale))),
                                                         std::max<uint32_t>(4u, window_scale));
  uint32_t scale = std::clamp<uint32_t>((need + kHeight - 1) / kHeight, 1, limit);
  const bool wide_changed = std::fabs(wide - g_wide) > 0.002f || std::fabs(tall - g_tall) > 0.002f;
#if defined(__SWITCH__)
  res *= DynamicSceneScale(dynamic, dynamic_min, r->frames);
#endif
  res = std::clamp(res, 0.25f, 1.0f);
  if (scale > 1) res = 1.0f;  // (only below the Xbox 360's own resolution)
  // FSR 1: the scene at the quality's share of the window's height (the 720p step above it, scaled down to it), no
  // supersampling; Present scales it up (EASU) and sharpens it (RCAS).
  g_fsr = false;
  if (fsr) {
    constexpr float kShare[4] = {1.0f / 1.3f, 1.0f / 1.5f, 1.0f / 1.7f, 1.0f / 2.0f};
    const uint32_t h = std::clamp<uint32_t>(uint32_t(std::lround(float(out_h) * kShare[std::clamp(fsr_quality, 0, 3)])),
                                            kHeight / 4, kHeight * kMaxRenderScale);
    scale = std::min<uint32_t>((h + kHeight - 1) / kHeight, kMaxRenderScale);
    res = std::clamp(float(h) / float(kHeight * scale), 0.25f, 1.0f);
    g_fsr = h < out_h;
  } else if (scene_height > 0) {  // A chosen height (1080P): the 720p step above it, the scene scaled down to it.
    // (anti-aliasing multiplies the chosen height - 1080P at 2X draws 2160 lines and Present averages them down -
    // up to AUTO's most, 4x or the window's own; it used to be ignored here: 900P / 1080P / 2880P had no AA at all)
    // ... and never past native_max_scale: 900P / 1080P set it to 2, so with AA they draw 1440 lines, as 1440P does.
    // (Report 0d3fe5: a Mali phone on 1080P + AA drew 2160 lines - 3x, four times 1080P's pixels - at 15 fps.)
    const uint64_t with_aa = uint64_t(scene_height) * aa;
    // (limit: native_max_scale, at most AUTO's 4x or the window's own)
    const uint64_t cap = std::max<uint64_t>(uint64_t(kHeight) * limit, uint64_t(scene_height));
    const uint32_t h = uint32_t(std::clamp<uint64_t>(std::min(with_aa, cap), kHeight / 4, uint64_t(kHeight) * kMaxRenderScale));
    scale = (h + kHeight - 1) / kHeight;
    res = std::clamp(float(h) / float(kHeight * scale), 0.25f, 1.0f);
  }
  // Large scales (5K / 8K): what the GPU can hold; the window is filled by
  // scaling the scene up (or FSR, when it's on).
  const char* fit_why = nullptr;
  const uint32_t wanted_scale = scale;
  scale = FitRenderScale(scale, wide, tall, fit_why);
  if (scale != wanted_scale) res = 1.0f;  // (the whole of the lower scale)
  // (FSR 2: Direct3D 12 / Vulkan - compute; not with the commands recorded on a second thread)
#if SVR2011_FSR2
  g_fsr2 = fsr2 && g_fsr && !SlotTables() && !r->recorder && !r->fsr2_failed;
#if SVR2011_DLSS
  g_dlss = g_fsr2 && dlss && !r->dlss_failed;
#endif
#endif
  const bool res_changed = std::fabs(res - g_res) > 0.001f;
  if (scale == g_scale && effects == g_scale_effects && shadow_size == g_shadow_size && out_w == g_out_w && out_h == g_out_h &&
      !wide_changed && !res_changed && r->outputs[0]) {
    return;
  }

  // Idle: nothing in flight may still use what is replaced.
  if (!WaitIdle(r, "output change")) return;
  r->garbage.clear();
  if (scale != g_scale || effects != g_scale_effects || shadow_size != g_shadow_size || wide_changed || res_changed) {
    g_res = res;
    textures::ForgetResolved();
    r->color_targets.clear();
    r->depth_targets.clear();
    r->resolved.clear();
    r->main_target = nullptr;
    r->present_source = 0;
    g_scale = scale;
    g_scale_effects = effects;
    g_shadow_size = shadow_size;
    g_wide = wide;
    g_tall = tall;
    SetCameraAspect(kAspect16x9 * wide / tall);
    g_fov_scale = tall;
  }
  if (out_w != g_out_w || out_h != g_out_h || !r->outputs[0]) {
    g_out_w = out_w;
    g_out_h = out_h;
    if (!CreateOutputs(r)) OutOfVideoMemory(r, "the frame images");
  }
  r->list_state = {};
  if (fit_why)
    REXLOG_INFO("native renderer: render scale {} instead of {} for {}x{} ({}; video memory {} MB)", scale,
                wanted_scale, g_out_w, g_out_h, fit_why, VideoMemoryBytes() >> 20);
  REXLOG_INFO("native renderer: output {}x{}, render scale {}x{}{}{}{}{}", g_out_w, g_out_h, g_scale,
              g_res < 1.0f ? fmt::format(" (scene at {:.0f}%)", g_res * 100) : std::string(),
              g_fsr ? fmt::format(", FSR {} from {}p", g_fsr2 ? 2 : 1, uint32_t(std::lround(kHeight * g_scale * g_res)))
                    : std::string(),
              aa > 1 ? fmt::format(" (anti-aliasing {}x)", aa) : std::string(), g_scale_effects ? "" : ", effects unscaled",
              g_wide > 1.0f   ? fmt::format(", wide {:.3f} (aspect {:.3f})", g_wide, kAspect16x9 * g_wide)
              : g_tall > 1.0f ? fmt::format(", tall {:.3f} (aspect {:.3f})", g_tall, kAspect16x9 / g_tall)
                              : std::string());
}

// Texture quality (native_texture_quality, twice a second): a change waits
// for the GPU, then the textures are uploaded again as they're used.
void ApplyTextureQuality(Renderer* r) {
  static uint64_t checked = 0;
  static uint32_t applied = 0;
  if (r->frames && r->frames < checked + 30) return;
  checked = r->frames;
  const std::string q = REXCVAR_GET(native_texture_quality);
  const uint32_t skip = q == "low" ? 2 : q == "medium" ? 1 : 0;
  if (skip == applied) return;
  if (!WaitIdle(r, "texture quality change")) return;
  r->garbage.clear();
  textures::SetQuality(skip);
  applied = skip;
}

// False: the GPU stopped answering and the native renderer gave up.
// 30 fps with the world at 60 Hz (frame_rate.cpp): every other frame isn't
// shown and its draws and clears aren't made (the GPU work of the frames no
// one sees); resolves still run (copies of what the last shown frame drew).
std::atomic<bool> g_half_frames{false};
std::atomic<bool> g_half_suspended{false};  // (the PC can't keep 60 Hz: every frame shown - SetHalfSuspended)
std::atomic<bool> g_last_hidden{false};  // (OnPresent's frame wasn't shown)

// ---------------------------------------------------------------------------
// Test aid: SVR2011_TEST_SCENE=<file> - a repeatable scene for comparing settings. Hold a match first (the free
// camera's scripted keys: hotkey F6, hotkey F6, hotkey F7, hotkey F8 - the world stops, the same frame is drawn
// again and again), then write lines to <file>; the renderer takes one at a time and removes it:
//   set <cvar> <value>   a setting, at once (the renderer reads most of them every 30 frames: wait 40 after)
//   wait <frames>        nothing for that many frames
//   shot <file.ppm>      the next frame to a picture
//   gpu <frames> <label> the GPU's time for that many frames, logged as "scene gpu: <label> ..." - the whole frame
//                        and the shadow map's draws (the 1120 x 1120 target), each frame waited for (no overlap)
//   log <text>           a line in the log
//   key <F5|F6|F7|F8>    a free camera key (F8 lets the match run again, F5 F6 F8 holds it at a new moment)
//   a & b                several commands in the same frame
// The GPU times need the commands recorded on the render thread (native_record_thread false).
namespace {
constexpr uint32_t kProbeQueries = 64;
struct SceneProbe {
  std::unique_ptr<plume::RenderQueryPool> pool;
  uint32_t next = 0;        // timestamps written this frame
  bool active = false;      // this frame is measured
  bool in_shadow = false;   // drawing into the shadow map
  int frames_left = 0;      // frames still to measure
  int wait = 0;             // frames to wait before the next line
  std::string label;
  std::vector<double> frame_ms, shadow_ms;
  uint64_t draws = 0;
  uint64_t shadow_draws = 0;  // (draws meant for the shadow map: drawn, or skipped with SHADOWS off)
} g_probe;

void ProbeStamp(Renderer* r) {
  if (g_probe.next < kProbeQueries) r->list->writeTimestamp(g_probe.pool.get(), g_probe.next++);
}

void ProbeFrameBegin(Renderer* r) {
  if (g_probe.active || g_probe.frames_left <= 0) return;
  if (r->recorder) {
    REXLOG_WARN("scene gpu: {} not measured - set native_record_thread to false", g_probe.label);
    g_probe.frames_left = 0;
    return;
  }
  if (!g_probe.pool) g_probe.pool = r->device->createQueryPool(kProbeQueries);
  if (!g_probe.pool) {
    REXLOG_WARN("scene gpu: no timestamp queries on this GPU");
    g_probe.frames_left = 0;
    return;
  }
  r->list->resetQueryPool(g_probe.pool.get(), 0, kProbeQueries);
  g_probe.next = 0;
  g_probe.in_shadow = false;
  g_probe.active = true;
  ProbeStamp(r);
}

void ProbeTarget(Renderer* r, const ColorTarget* color) {
  if (!g_probe.active) return;
  const bool shadow = color->width == 1120 && color->height == 1120 && color->format == RenderFormat::R32_FLOAT;
  if (shadow != g_probe.in_shadow && g_probe.next + 2 < kProbeQueries) {
    ProbeStamp(r);
    g_probe.in_shadow = shadow;
  }
}

void ProbeFrameEnd(Renderer* r) {
  if (!g_probe.active) return;
  if (g_probe.in_shadow) ProbeStamp(r), g_probe.in_shadow = false;
  ProbeStamp(r);
  g_probe.draws += r->frame_stats.draws;
}

double Median(std::vector<double> v) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

void ProbeCollect(Renderer* r) {
  if (!g_probe.active) return;
  g_probe.active = false;
  if (!WaitForFrame(r, r->back_index, "scene gpu")) return;
  g_probe.pool->queryResults();
  const uint64_t* q = g_probe.pool->getResults();
  const uint32_t n = g_probe.next;
  if (n >= 2) {
    double shadow = 0.0;
    for (uint32_t i = 1; i + 2 < n; i += 2) shadow += double(q[i + 1] - q[i]) / 1e6;  // (pairs: in, out)
    g_probe.frame_ms.push_back(double(q[n - 1] - q[0]) / 1e6);
    g_probe.shadow_ms.push_back(shadow);
  }
  if (--g_probe.frames_left > 0) return;
  const size_t count = g_probe.frame_ms.size();
  REXLOG_INFO("scene gpu: {}: frame median {:.3f} ms (min {:.3f}), shadow map median {:.3f} ms, {} frames, draws {}, "
              "shadow map draws {}",
              g_probe.label, Median(g_probe.frame_ms),
              count ? *std::min_element(g_probe.frame_ms.begin(), g_probe.frame_ms.end()) : 0.0,
              Median(g_probe.shadow_ms), count, count ? g_probe.draws / count : 0,
              count ? g_probe.shadow_draws / count : 0);
  g_probe.frame_ms.clear();
  g_probe.shadow_ms.clear();
  g_probe.draws = 0;
  g_probe.shadow_draws = 0;
}

void SceneCommand(const std::string& line, std::string& shot);

// One line of SVR2011_TEST_SCENE per frame (none while measuring or waiting); `shot` names the picture to take.
void SceneCommands(std::string& shot) {
  static const std::string file = [] {
    const char* v = std::getenv("SVR2011_TEST_SCENE");
    return std::string(v ? v : "");
  }();
  if (file.empty() || g_probe.frames_left > 0) return;
  if (g_probe.wait > 0) {
    --g_probe.wait;
    return;
  }
  std::ifstream in(file);
  std::string line;
  if (!in || !std::getline(in, line)) return;
  std::string rest((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  in.close();
  std::ofstream(file, std::ios::trunc) << rest;
  while (!line.empty() && std::isspace(uint8_t(line.back()))) line.pop_back();
  // (" & " between commands: all in the same frame - e.g. "shot x.ppm & key F8": the picture and the hold together)
  std::vector<std::string> commands;
  for (size_t at = 0;;) {
    const size_t amp = line.find(" & ", at);
    commands.push_back(line.substr(at, amp == std::string::npos ? std::string::npos : amp - at));
    if (amp == std::string::npos) break;
    at = amp + 3;
  }
  for (const std::string& command : commands) SceneCommand(command, shot);
}

void SceneCommand(const std::string& line, std::string& shot) {
  std::istringstream words(line);
  std::string verb;
  words >> verb;
  if (verb == "set") {
    std::string name, value;
    words >> name >> value;
    rex::cvar::SetFlagByName(name, value);
    REXLOG_INFO("scene: {} = {}", name, value);
  } else if (verb == "wait") {
    words >> g_probe.wait;
  } else if (verb == "shot") {
    std::getline(words >> std::ws, shot);
    REXLOG_INFO("scene: shot {}", shot);
  } else if (verb == "gpu") {
    words >> g_probe.frames_left;
    std::getline(words >> std::ws, g_probe.label);
  } else if (verb == "key") {
    std::string name;
    words >> name;
    if (!svr2011::FreeCamScriptKey(name.c_str(), 100)) REXLOG_WARN("scene: unknown key '{}'", name);
  } else if (verb == "log") {
    std::string text;
    std::getline(words >> std::ws, text);
    REXLOG_INFO("scene: {}", text);
  } else if (!verb.empty()) {
    REXLOG_WARN("scene: unknown line '{}'", line);
  }
}
}  // namespace

// -- In-between frames (native_frame_interp, in testing) -------------------------------------------------------
// (Direct3D 12, and Vulkan - the phones' 120 Hz screens: the draws' constants are offsets into the frame's upload ring
// there, swapped per step by RecordingList::setConstantOffsetsAlt; the steps' lists signal no fence - a Vulkan fence is
// only reset by a wait, and the frame's own fence, later on the same queue, covers them)
// The game's world runs at 60 Hz and draws 60 frames; here each frame's GPU commands are recorded and replayed twice:
// first with every draw's vertex constant rows half-way between this frame's and the frame before's (the pose, the
// view, the lights' rows - a draw is matched to itself by its vertex data, range, shaders and target, the n-th use of
// the same in a frame with the n-th; a draw without a match gets its pass's view rows blended: the n-th different
// c50-c57 block of the frame), into its own image - shown at this swap - and then as recorded, shown half a frame
// later (rex::external_frame::RequestSwap). So 120 frames are shown, about half a frame later than without it.
// No in-between frame: when the view jumps (a camera cut), in a frame submitted in parts (a resolve read back), in
// the frame after one, or in a hidden frame (30 fps at 60 Hz).
struct InterpStore {
  std::vector<float> rows;                          // the draws' 256 vertex rows, as uploaded, one after another
  // A draw's key (its vertex data, range, shaders, target) -> the places in rows (in draws) of the frame's draws
  // with it: one for most; several for a mesh drawn more than once (arena pieces, chairs, two of the same model).
  std::unordered_map<uint64_t, std::vector<uint32_t>> groups;
  std::vector<uint8_t> claimed;  // (per place: taken as the partner of a draw of the frame after)
  std::vector<std::array<float, 32>> views;         // the frame's different c50-c57 blocks, in order
  // Per view block: the draws with it, its partner among the frame before's blocks (the nearest one, -1: none near
  // enough) and how much of itself it differs from that one.
  std::vector<uint32_t> view_draws;
  std::vector<int> view_partner;
  std::vector<float> view_change;
  bool complete = false;
  float main_change = -1.0f;  // (how far the scene's camera moved from its partner; -1: not met yet this frame)
  void clear() {
    rows.clear(), groups.clear(), claimed.clear(), views.clear(), complete = false, main_change = -1.0f;
    view_draws.clear(), view_partner.clear(), view_change.clear();
  }
};
struct InterpState {
  InterpStore now, prev;
  std::unordered_map<uint64_t, uint32_t> uses;
  std::vector<float> out;
  uint64_t frame = ~0ull;
  uint32_t matched = 0, view_only = 0, plain = 0, same = 0;  // (same: matched, no row differs - bound as it is)
  uint32_t jumped = 0;  // (matched, but moved too far: by its view only)
  float view_change = 0;  // (the largest relative change of a view x projection block from the frame before)
  float bone_jump = 0;    // (the largest change of a matched draw's world / bone row's 4th value: a teleport)
  // The last 5 s: frames, in-between frames drawn, cuts, frames without one for another reason, outside matches.
  uint32_t frames = 0, drawn = 0, cuts = 0, skipped = 0, menus = 0, still = 0;
  float calm_view = 0;    // (the largest view change of the frames not taken as cuts: the cut test's margin)
  float jump_max = 0;     // (the largest bone_jump of a frame)
  uint32_t jumps[4] = {};  // (frames with a bone_jump over 25 / 50 / 100 / 200)
  double rows_ms = 0, replay_ms = 0;  // (the render thread's time in InterpRows / the in-between replay)
  // Frames recorded that made no in-between frame (their replay's time), and frames not recorded at all (straight
  // onto the frame's list: nothing of this feature runs in them).
  uint32_t lone = 0, direct = 0;
  uint32_t bones_as_now = 0;  // (bones not blended because they turned too far - in the 5 s)
  uint32_t camera_refused = 0, effects = 0;  // (partners refused for another camera; effect draws - in the 5 s)
  uint32_t fades = 0, fades_paired = 0;  // (a faded model's second pass - see the draw's interp_effect; with a partner)
  uint32_t new_hidden = 0;  // (NEW_HIDE: blended draws new this frame, left out of the in-between frames - in the 5 s)
  uint32_t frame_fades = 0, frame_fades_paired = 0;  // (this frame's)
  // (this frame's models by their alpha, g_fMdlAlpha c213: the lowest, the draws under 1, the shader of the lowest)
  float frame_alpha_min = 2.0f;
  uint32_t frame_alpha_draws = 0, frame_alpha_vs = 0;
  double lone_ms = 0;
  // Too slow for them: the game's own frames come later than its rate with the in-between frames drawn - none then,
  // and no work for them, until `retry`; the wait doubles (2 s to 16 s) while each try ends the same way.
  bool overloaded = false;
  std::chrono::steady_clock::time_point retry{}, on_since{};
  double retry_s = 2.0;
  uint32_t draws = 0, overload_draws = 0;  // (the frame's draws; those of the frame it got too slow at)
  bool late[60] = {};  // (the last 60 frames with an in-between one: a quarter over the game's frame time)
  uint32_t late_at = 0, late_count = 0;
  uint32_t overloads = 0, off_frames = 0;
  std::chrono::steady_clock::time_point stats_at{}, last_publish{};
  uint64_t shown_at = 0, presents_at = 0, swaps_at = 0;
  double interval_ms = 16.667;  // (between the game's frames, smoothed)
  double frame_ms = 16.667;     // (the last one)
};
InterpState g_interp;
// The vertex rows of the latest upload (GpuConstants, while in-between frames are recorded): what the draw being
// made really has - an upload is reused while nothing was written, whatever the device's mirror holds by then.
alignas(16) float g_interp_vs_rows[1024];
// A view block changing by more than this share of itself: a cut. (Measured 30 Nov, matches and entrances: 0.2-2.5%
// at most between two frames of a moving camera, 57% and far more at the cuts.)
constexpr float kInterpCut = 0.15f;
// A world / bone row's place moving by more than this between two frames: the draw was moved, not animated - it gets
// its pass's view only. (Measured: under 25 in nearly every match frame; 100-660 where things are put somewhere.)
constexpr float kInterpJump = 100.0f;
// A mesh drawn more than once a frame: each draw's partner in the frame before is the nearest one not yet taken
// (its first world row block, c74-c76), and only when that near - else the draw is new to the picture (its pass's
// view only). (Pairing them by order of use drew arena pieces half-way to another copy's place whenever the copies in
// view changed: 30 Nov, a truss piece in front of the ring for one in-between frame.)
constexpr float kInterpPair = 30.0f;
// (a bone's turn - the first three values of its three rows - changing by more than this between two frames: about
// 30 degrees in a 60th of a second)
constexpr float kInterpBoneTurn = 0.5f;
constexpr float kInterpTurn = 0.25f;  // (a copy and its partner: their rows' first three values at most this apart)
constexpr float kInterpViewPair = 0.03f;  // (a view block other than the scene's camera and its partner: at most this apart)

// With VSync on a present waits for the screen's refresh: 120 of them a second only fit a screen of about that rate
// (110 Hz and up) - on a slower one the waits would hold the game's own frames back. Looked up every 2 s (the window
// may move to another screen); a rate Windows doesn't tell (0) counts as fitting. Test aid
// SVR2011_TEST_INTERP_REFRESH=<Hz>: that rate instead.
bool InterpScreenFits() {
  static std::chrono::steady_clock::time_point at{};
  static bool fits = true;
  const auto now = std::chrono::steady_clock::now();
  if (now - at < std::chrono::seconds(2)) return fits;
  at = now;
  static const int test_hz = EnvInt("SVR2011_TEST_INTERP_REFRESH", 0);
  const int hz = test_hz ? test_hz : svr2011::GameDisplayRefreshHz();
  const bool vsync = REXCVAR_GET(vsync);
  // (a present only waits for the refresh with VSync on and one present per refresh - vsync_vrr, the default; "the
  // newest frame at each refresh" never waits)
  const bool waits = vsync && REXCVAR_GET(vsync_vrr);
  bool now_fits;
  if (g_interp_auto) {
    // By the screen (for variable refresh: stay under its top rate, where it follows every present - 240 shown on a
    // 240 Hz screen sits at the ceiling): the most frames a game frame with 60 x n at least 3 Hz under the rate.
#if defined(__ANDROID__)
    // (a phone: its screen's highest mode, asked for while they're made - InterpDisplayRate; 90 Hz: none)
    const int n = hz > 0 ? std::min(hz / 60, 4) : 2;
#else
    const int n = hz > 0 ? std::min((hz - 3) / 60, 4) : 2;  // (a rate Windows doesn't tell: 120)
#endif
    now_fits = n >= 2;
    if (now_fits) g_interp_n = n;
  } else {
    now_fits = !waits || hz == 0 || hz >= 55 * g_interp_n;
  }
  static int told = -1;
  if (const int state = now_fits ? g_interp_n : 0; state != told) {
    told = state;
    REXLOG_INFO("frame interp: the screen is at {} Hz, VSync {}{} - in-between frames {}", hz, vsync ? "on" : "off",
                vsync ? (waits ? " (one present per refresh)" : " (the newest frame at each refresh)") : "",
                now_fits ? fmt::format("fit: {} shown", 60 * g_interp_n)
                         : std::string("don't fit (they need a screen of about the rate shown, or VSync off): none"));
  }
  return fits = now_fits;
}

#if defined(__ANDROID__)
// A phone's screen runs at 60 Hz for the game (GameActivity: 60 frames on a 120 Hz screen landed on 2 or 3 of its
// refreshes in turn); in a match at 60 frames a second - where in-between frames are made - it is asked for 60 x the
// frames shown (the mode nearest to that), and for 60 again outside - each change only after half a second the same.
// (Not by the frames recorded: until the screen has switched, the presents wait for a 60 Hz screen, the game's frames
// come late and the in-between ones stop as too slow - the screen would never be asked.)
void InterpDisplayRate() {
  static int asked = 60, want_before = 60, same = 0;
  const bool wanted = g_match_scene.load() && svr2011::FrameRateNow() >= 60 && InterpScreenFits();
  const int want = wanted ? 60 * g_interp_n : 60;
  same = want == want_before ? same + 1 : 0;
  want_before = want;
  if (want == asked || same < 30) return;
  asked = want;
  svr2011::AskDisplayRate(want);
  REXLOG_INFO("frame interp: the screen asked for {} Hz", want);
}
#endif

// Is this frame recorded for an in-between one? Matches and entrances only (menus, the title and loading screens
// stay plain frames), at 60 frames a second (at the 30 setting a frame already runs two world updates: the second
// replay on top made the world fall behind - measured 30 Nov), and not while it is too slow (below).
bool InterpRecordFrame() {
  // (only while the match's clock runs: entrances, cinematics and replays stay plain frames for now - an entrance's
  // stage lights jump from frame to frame and its in-between frames showed light where neither frame has it)
  static uint32_t last_clock = 0, stood = 1000;
  const uint32_t clock = Be32(Virtual(0x82E3CD0C));
  stood = clock != last_clock ? 0 : std::min(stood + 1, 1000u);
  last_clock = clock;
  static const bool everywhere = EnvInt("SVR2011_TEST_INTERP_ENTRANCES", 0) != 0;  // (test aid: entrances too)
  return g_match_scene.load() && (stood < 30 || everywhere) && svr2011::FrameRateNow() >= 60 &&
         !g_interp.overloaded && InterpScreenFits();
}

// (for the dump: the camera blocks of the frame that just ended - draws, partner, change, mirrored or not)
std::string g_interp_last_views;
void InterpBeginFrame(Renderer* r) {
  InterpState& s = g_interp;
  if (s.frame == r->frames) return;  // (the frame goes on after a part was submitted)
  // (test aid: in the frames a frame shot is taken of, the frame's second passes of faded models - a line a frame)
  static int fades_logged = 0;  // (one line per shot: the frames after the last shot keep its number)
  if (static const bool log = EnvInt("SVR2011_TEST_INTERP_LOG", 0) != 0; log && g_interp_shots_taken > fades_logged) {
    fades_logged = g_interp_shots_taken;
    REXLOG_INFO("[interp log] shot {} fades {} paired {} | model alpha lowest {:.3f} (vs {:08X}), {} model draws under 1",
                g_interp_shots_taken - 1, s.frame_fades, s.frame_fades_paired, s.frame_alpha_min, s.frame_alpha_vs,
                s.frame_alpha_draws);
  }
  s.frame_fades = s.frame_fades_paired = 0;
  s.frame_alpha_min = 2.0f, s.frame_alpha_draws = s.frame_alpha_vs = 0;
  if (g_interp_shots_taken > 0) {
    g_interp_last_views.clear();
    for (size_t v = 0; v < s.now.views.size(); ++v) {
      const float* x = s.now.views[v].data() + 16;
      const float* y = x + 4;
      const float* w = x + 12;
      const float det = x[0] * (y[1] * w[2] - y[2] * w[1]) - x[1] * (y[0] * w[2] - y[2] * w[0]) + x[2] * (y[0] * w[1] - y[1] * w[0]);
      g_interp_last_views += fmt::format(" [{}: {} draws, partner {}, change {:.1f}%{}]", v, s.now.view_draws[v],
                                         s.now.view_partner[v], std::min(s.now.view_change[v], 99.0f) * 100.0f,
                                         det < 0 ? ", mirrored" : "");
    }
  }
  // (stress aid SVR2011_TEST_INTERP_STALE=<k>: the frame before is replaced only every k-th frame, so most frames
  // are blended against one up to k - 1 frames older - every frame a big move, as a fast camera swing is)
  static const int stale = EnvInt("SVR2011_TEST_INTERP_STALE", 0);
  if (stale > 1 && s.prev.complete && r->frames % uint64_t(stale) != 0 && !r->interp_flushed && s.frame + 1 == r->frames) {
    s.frame = r->frames;
    s.now.clear();
  } else {
    s.now.complete = !r->interp_flushed && s.frame + 1 == r->frames;
    s.frame = r->frames;
    std::swap(s.now, s.prev);
    s.now.clear();
  }
  s.uses.clear();
  s.matched = s.view_only = s.plain = s.same = s.jumped = 0, s.view_change = 0, s.bone_jump = 0;
  s.prev.claimed.assign(s.prev.rows.size() / 1024, 0);
  r->interp_flushed = false;
}

// The draw's vertex rows for the in-between frames (256 x 4 floats for each step, one after another), or null: as
// they are.
const float* InterpRowsTimed(const uint64_t key_parts[8], bool effect, const float* uploaded);
// `effect`: a draw blended over the picture without writing depth (a camera flash, a light beam, sparks) - such a
// draw comes and goes from frame to frame, so it never takes the frame before's draw as its partner (a flash matched
// to the flash before it was drawn between the two seats): its pass's view only.
// `uploaded`: the draw's 256 vertex rows as they were uploaded for it (GpuConstants) - NOT read from the device's
// mirror again: an upload is reused while the mirror's written blocks say nothing changed, so the mirror can hold
// values the draw doesn't have (a flash that the frame itself doesn't show appeared in its in-between frames).
// Research aid SVR2011_TEST_INTERP_DUMP=<file>: in the frames a frame shot is taken of, one line per draw - its
// number in the frame, kind (rows blended or not), shader, size, target - and for each in-between step how far its
// rows are from the draw's own (the most any bone turns / moves, the camera rows, any other row). The frame the
// picture check names is then read draw by draw, step by step.
// (how InterpRowsTimed treated each of the draw's 256 rows, for the dump: 0 as it was in the partner too, 1 blended,
// 2 changed but taken as now - the step rule, 3 taken as now with its bone; 9 the draw had no partner)
uint8_t g_interp_dump_kind[256];
// (the draw's targets and depth state, for the dump's line: set by the draw before InterpRows)
struct InterpDumpDraw {
  const void* color = nullptr;
  const void* depth = nullptr;
  uint32_t depth_control = 0, blend = 0;
  float vp[4] = {};
} g_interp_dump_draw;
FILE* InterpDumpFile() {
  static FILE* const file = [] {
    const char* v = std::getenv("SVR2011_TEST_INTERP_DUMP");
    return v && *v ? std::fopen(v, "w") : nullptr;
  }();
  return file;
}
// (where the dump is: the shot and frame its lines belong to, and the number the next draw gets)
struct InterpDumpAt {
  int shot = -1, next = 0;
  uint64_t frame = ~0ull;
} g_interp_dump_at;
// A line in the dump for something that is not a draw - a resolve, the present - with its place among the frame's
// draws: "R <shot> after draw <n>: <text>" (after draw -1: before the frame's first draw). Asked by the stray
// flashes: is a draw made before or after the copy that becomes the frame's picture?
void InterpDumpNote(const std::string& text) {
  FILE* const file = InterpDumpFile();
  if (!file || g_interp_shots_taken <= 0 || g_interp_shots_taken >= EnvInt("SVR2011_TEST_FRAME_SHOTS", 1)) return;
  const bool in_frame = g_interp_dump_at.frame == g_interp.frame && g_interp_dump_at.shot == g_interp_shots_taken;
  std::fprintf(file, "R %d after draw %d: %s", g_interp_shots_taken, in_frame ? g_interp_dump_at.next - 1 : -1, text.c_str());
  std::fputc(10, file);
}
void InterpDump(const uint64_t key_parts[8], bool effect, const float* uploaded, const float* rows) {
  FILE* const file = InterpDumpFile();
  if (!file || g_interp_shots_taken <= 0) return;
  const auto det = [](const float* m) {  // (three rows of four: the 3 x 3 part)
    return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
  };
  // (one frame per shot: the frames after the last shot keep its number - 1.1 million lines, 225 MB, on 1 Dec)
  static int shot = -1, draw = 0;
  static uint64_t shot_frame = ~0ull;
  if (shot != g_interp_shots_taken) shot = g_interp_shots_taken, draw = 0, shot_frame = g_interp.frame;
  if (g_interp.frame != shot_frame) return;
  // (the rows themselves, binary, beside the text: <file>.rows - per draw a header of 8 uint32 {0x53574F52, shot,
  // draw, vs hash low, ps hash low, vertices, target w << 16 | h, steps with rows} then 1024 floats of the draw's
  // own rows and 1024 for each step; the test script keeps the worst frame's and its neighbours')
  static FILE* const bin = [] {
    const char* v = std::getenv("SVR2011_TEST_INTERP_DUMP");
    return v && *v ? std::fopen((std::string(v) + ".rows").c_str(), "wb") : nullptr;
  }();
  if (bin) {
    const uint32_t steps = rows ? uint32_t(g_interp_n - 1) : 0;
    const uint32_t head[8] = {0x53574F52u, uint32_t(shot), uint32_t(draw), uint32_t(key_parts[5]), uint32_t(key_parts[6]),
                              uint32_t(key_parts[3]), uint32_t((key_parts[7] >> 32) << 16 | (key_parts[7] & 0xFFFF)), steps};
    std::fwrite(head, sizeof(head), 1, bin);
    std::fwrite(uploaded, sizeof(float), 1024, bin);
    if (steps) std::fwrite(rows, sizeof(float), size_t(steps) * 1024, bin);
  }
  // (at a frame's first draw: the frame before's camera blocks - draws, partner, change)
  if (draw == 0) {
    std::fprintf(file, "F %d views of the frame before:%s", shot, g_interp_last_views.c_str());
    std::fputc(10, file);
  }
  g_interp_dump_at.shot = shot, g_interp_dump_at.next = draw + 1, g_interp_dump_at.frame = shot_frame;
  std::fprintf(file, "%d %d %s%s vs %08X ps %08X n %llu t %llux%llu", shot, draw++, rows ? "B" : "-", effect ? "e" : "",
               uint32_t(key_parts[5]), uint32_t(key_parts[6]), (unsigned long long)key_parts[3],
               (unsigned long long)(key_parts[7] >> 32), (unsigned long long)(key_parts[7] & 0xFFFFFFFF));
  std::fprintf(file, " c %p d %p dc %08X bl %08X vp %.0f,%.0f %.0fx%.0f", g_interp_dump_draw.color, g_interp_dump_draw.depth,
               g_interp_dump_draw.depth_control, g_interp_dump_draw.blend, g_interp_dump_draw.vp[0],
               g_interp_dump_draw.vp[1], g_interp_dump_draw.vp[2], g_interp_dump_draw.vp[3]);
  for (int st = 0; rows && st < g_interp_n - 1; ++st) {
    const float* o = rows + size_t(st) * 1024;
    float turn = 0, move = 0, view = 0, other = 0;
    int bad = 0, bad_own = 0;  // (values that are not numbers: in the step's rows, in the draw's own)
    for (int i = 0; i < 1024; ++i) bad += !std::isfinite(o[i]), bad_own += !std::isfinite(uploaded[i]);
    if (bad || bad_own) std::fprintf(file, " | s%d NOT FINITE %d (own %d)", st + 1, bad, bad_own);
    for (int i = 0; i < 1024; ++i) {
      const float d = std::fabs(o[i] - uploaded[i]);
      if (!(d > 0)) continue;
      const int row = i >> 2;
      if (row >= 50 && row <= 57) view = std::max(view, d);
      else if (row >= 74 && row <= 137) ((i & 3) == 3 ? move : turn) = std::max((i & 3) == 3 ? move : turn, d);
      else other = std::max(other, d);
    }
    std::fprintf(file, " | s%d turn %.3f move %.2f view %.3f other %.3f det %.3f", st + 1, turn, move, view, other,
                 det(o + 4 * 74));
  }
  // (where the draw's first world block is on the screen - its place, c74-c76's 4th values, through c54-c57 - with
  // its own rows and with each step's: what the rows come to, end to end; -1..1 across the picture)
  {
    const auto ndc = [](const float* m, float out[3]) {
      const float p[4] = {m[4 * 74 + 3], m[4 * 75 + 3], m[4 * 76 + 3], 1.0f};
      float c[4];
      for (int i = 0; i < 4; ++i)
        c[i] = m[4 * (54 + i)] * p[0] + m[4 * (54 + i) + 1] * p[1] + m[4 * (54 + i) + 2] * p[2] + m[4 * (54 + i) + 3] * p[3];
      out[0] = c[3] != 0 ? c[0] / c[3] : 0, out[1] = c[3] != 0 ? c[1] / c[3] : 0, out[2] = c[3];
    };
    float own[3];
    ndc(uploaded, own);
    std::fprintf(file, " | at %.3f,%.3f w %.1f", own[0], own[1], own[2]);
    for (int st = 0; rows && st < g_interp_n - 1; ++st) {
      float q[3];
      ndc(rows + size_t(st) * 1024, q);
      std::fprintf(file, " s%d %+.3f,%+.3f", st + 1, q[0] - own[0], q[1] - own[1]);
    }
  }
  // (the rows by how they were treated: "blend 50-57,74-76 now 60-63 bone 80-82", or "no partner")
  if (g_interp_dump_kind[0] == 9) {
    std::fprintf(file, " | no partner");
  } else {
    const char* names[4] = {nullptr, "blend", "now", "bone"};
    for (int kind = 1; kind <= 3; ++kind) {
      bool any = false;
      for (int row = 0; row < 256;) {
        if (g_interp_dump_kind[row] != kind) { ++row; continue; }
        int end = row;
        while (end + 1 < 256 && g_interp_dump_kind[end + 1] == kind) ++end;
        std::fprintf(file, "%s%d", any ? "," : (std::string(" | ") + names[kind] + " ").c_str(), row);
        if (end > row) std::fprintf(file, "-%d", end);
        any = true, row = end + 1;
      }
    }
  }
  // (the draw's own first world matrix: its determinant - a mirrored one is negative - and the camera's)
  std::fprintf(file, " | own det %.3f view det %.3g", det(uploaded + 4 * 74), det(uploaded + 4 * 50));
  std::fputc('\n', file);
  if (draw == 1) std::fflush(file);
}

const float* InterpRows(const uint64_t key_parts[8], bool effect, const float* uploaded) {
  const auto t0 = std::chrono::steady_clock::now();
  const float* rows = InterpRowsTimed(key_parts, effect, uploaded);
  InterpDump(key_parts, effect, uploaded, rows);
  g_interp.rows_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  return rows;
}
// The camera is c54-c57 alone (g_fm44ViewProj). No vertex shader of the game declares c50-c53 (read from the
// converted shaders' constant blocks, all 118): those rows hold whatever was written there last, and differ between
// draws that share one camera. Taking c50-c57 as "the view" split one camera's draws into several views, each
// paired on its own with the tighter limit for a view that is not the main one - on a big camera move the ring,
// crowd and referee lost their partner view or got another one while the wrestlers kept theirs (1 Dec, =4: all but
// the wrestlers gone from the middle in-between frame). (Test aid SVR2011_TEST_INTERP_VIEW8=1: c50-c57 as before.)
const int kInterpViewFirstHalf = EnvInt("SVR2011_TEST_INTERP_VIEW8", 0) != 0 ? 0 : 1;
// How much of itself a camera block differs from another (both given from c50; with VIEW8 each half on its own, the
// worse one counts).
float InterpViewShare(const float* before, const float* now) {
  float share = 0;
  for (int half = kInterpViewFirstHalf; half < 2; ++half) {
    float change = 0, size = 0;
    for (int i = 16 * half; i < 16 * half + 16; ++i) {
      const float a = before[i], b = now[i];
      if (std::isfinite(a) && std::isfinite(b)) change += std::fabs(b - a), size += std::fabs(b);
      else change += 1e9f;
    }
    share = std::max(share, size > 0 ? change / size : (change > 0 ? 1e9f : 0.0f));
  }
  return share;
}

// (set by the draw: blended without writing depth, but a model's shader - a faded model's second pass if the same
// mesh was already drawn this frame with the same rows)
bool g_interp_model_blend = false;
// (set by the draw: blended over the picture without writing depth, whatever its shader)
bool g_interp_blend_draw = false;
// The vertex shaders' constant blocks (interp_shader_blocks.inc, generated by port/tools/interp_shader_blocks.py from
// the converted shaders): which of the 256 rows a shader reads, and which of them belong together as a matrix.
struct InterpBlock {
  uint8_t first, rows, kind;  // (kind: 1 the camera, 2 the world / bone array, 3 another matrix, 0 vectors)
};
struct InterpShader {
  uint64_t vs;
  uint16_t first, count;
};
#include "interp_shader_blocks.inc"
// A shader's rows by what the in-between rows do with them: 0 not read by the shader (left as now), 1 a row of the
// camera or of a bone (blended; the bone rule decides per bone), 2 a vector (the step rule, row by row), 3 a row of
// another matrix (the step rule for the whole matrix: `block` says which). Null: a shader not in the table - the
// rows are then taken by their place alone, as before the table. (Test aid SVR2011_TEST_INTERP_NO_TABLE=1.)
struct InterpPlan {
  uint8_t kind[256] = {};
  uint8_t block[256] = {};
  int bones = 0;  // (matrices of three rows from c74)
};
const InterpPlan* InterpPlanFor(uint64_t vs) {
  static const bool off = EnvInt("SVR2011_TEST_INTERP_NO_TABLE", 0) != 0;
  if (off) return nullptr;
  static std::unordered_map<uint64_t, std::unique_ptr<InterpPlan>> plans;
  if (const auto it = plans.find(vs); it != plans.end()) return it->second.get();
  const InterpShader* end = std::end(kInterpShaders);
  const InterpShader* found =
      std::lower_bound(std::begin(kInterpShaders), end, vs, [](const InterpShader& a, uint64_t v) { return a.vs < v; });
  std::unique_ptr<InterpPlan> plan;
  if (found != end && found->vs == vs) {
    plan = std::make_unique<InterpPlan>();
    for (uint32_t i = 0; i < found->count; ++i) {
      const InterpBlock& b = kInterpBlocks[found->first + i];
      for (uint32_t row = b.first; row < uint32_t(b.first) + b.rows && row < 256; ++row) {
        plan->kind[row] = b.kind == 0 ? 2 : b.kind == 3 ? 3 : 1;
        plan->block[row] = uint8_t(i);
      }
      if (b.kind == 2 && b.first == 74) plan->bones = std::min(21, b.rows / 3);
    }
  }
  return plans.emplace(vs, std::move(plan)).first->second.get();
}

const float* InterpRowsTimed(const uint64_t key_parts[8], bool effect, const float* uploaded) {
  InterpState& s = g_interp;
  const uint32_t place = uint32_t(s.now.rows.size() / 1024);
  s.now.rows.resize(s.now.rows.size() + 1024);
  float* cur = s.now.rows.data() + size_t(place) * 1024;
  std::memcpy(cur, uploaded, 1024 * sizeof(float));
  const uint64_t base_key = XXH3_64bits(key_parts, 8 * sizeof(uint64_t));
  s.now.groups[base_key].push_back(place);
  size_t view = 0;
  for (; view < s.now.views.size(); ++view)
    if (!std::memcmp(s.now.views[view].data() + 16 * kInterpViewFirstHalf, cur + 4 * 50 + 16 * kInterpViewFirstHalf,
                     (32 - 16 * kInterpViewFirstHalf) * 4))
      break;
  if (view == s.now.views.size()) {
    s.now.views.emplace_back();
    std::memcpy(s.now.views.back().data(), cur + 4 * 50, 32 * 4);
    // Its partner: the frame before's block that differs least (all 32 values, as a share of this block's size).
    // (Pairing the blocks by their order in the frame gave a draw another pass's or another object's block whenever
    // the blocks of a frame changed: blocks that share c54-c57 and differ in c50-c53 went unnoticed by the cut test
    // and the draw left the picture for that frame - 30 Nov, the ring's apron.)
    int best = -1;
    float best_change = 1e9f;
    // (each half on its own - c50-c53 and c54-c57 - and the worse of the two counts: summed over all 32, a block
    // with the same big view x projection values but other c50-c53 looked near, and the crowd, drawn with it as
    // "its camera before", left the picture for a frame)
    // A camera's partner has its handedness. Arena 9 draws half of its stands mirrored: the same meshes with the
    // scene's camera, its first column negated (read from a captured frame: 276 draws with the camera, 33 with the
    // mirrored one). The two blocks differ by 2% of their summed size - the big values are the same - so each was a
    // near neighbour of the other; a draw blended between a camera and its mirror image is squashed flat half-way
    // and fills the picture. (The sign of the determinant of the x, y and w rows' first three values.)
    const auto handed = [](const float* v) {  // (v: from c50)
      const float* x = v + 16;
      const float* y = v + 20;
      const float* w = v + 28;
      return x[0] * (y[1] * w[2] - y[2] * w[1]) - x[1] * (y[0] * w[2] - y[2] * w[0]) + x[2] * (y[0] * w[1] - y[1] * w[0]) < 0;
    };
    static const bool hand_rule = EnvInt("SVR2011_TEST_INTERP_NO_HAND", 0) == 0;  // (test aid: =1 without the rule)
    for (size_t q = 0; q < s.prev.views.size(); ++q) {
      if (hand_rule && handed(s.prev.views[q].data()) != handed(cur + 4 * 50)) continue;
      float share = 0;
      for (int half = kInterpViewFirstHalf; half < 2; ++half) {
        float change = 0, size = 0;
        for (int i = 16 * half; i < 16 * half + 16; ++i) {
          const float a = s.prev.views[q][i], b = cur[4 * 50 + i];
          if (std::isfinite(a) && std::isfinite(b)) change += std::fabs(b - a), size += std::fabs(b);
          else change += 1e9f;
        }
        share = std::max(share, size > 0 ? change / size : (change > 0 ? 1e9f : 0.0f));
      }
      if (share < best_change) best_change = share, best = int(q);
    }
    s.now.view_draws.push_back(0);
    // (the scene's camera - the frame before's block with the most draws - may move up to the cut test's share;
    // any other block must be nearly the same: an effect's own block - a camera flash's - has no real partner, and
    // the nearest other block put it a third of the screen away in the in-between frames)
    size_t prev_main = 0;
    for (size_t q = 1; q < s.prev.view_draws.size(); ++q)
      if (s.prev.view_draws[q] > s.prev.view_draws[prev_main]) prev_main = q;
    // (and a block that is not the scene's camera may move as far as the scene's camera did, and half as far
    // again: the mirrored half of the arena follows the camera - with the tight limit alone it lost its partner on
    // every big camera move and was drawn as now among things drawn part of the way)
    if (best == int(prev_main) && best_change <= kInterpCut) s.now.main_change = best_change;
    static const bool follow_rule = EnvInt("SVR2011_TEST_INTERP_NO_HAND", 0) == 0;
    const float follow = follow_rule && s.now.main_change >= 0 ? std::min(kInterpCut, 1.5f * s.now.main_change + 0.01f) : 0.0f;
    const float limit = best == int(prev_main) ? kInterpCut : std::max(kInterpViewPair, follow);
    s.now.view_partner.push_back(best_change <= limit ? best : -1);
    s.now.view_change.push_back(best_change);
  }
  ++s.now.view_draws[view];
  std::memset(g_interp_dump_kind, 9, sizeof(g_interp_dump_kind));
  if (!s.prev.complete) return nullptr;
  // The draw's partner in the frame before: the only one with its key, or the nearest of several (kInterpPair).
  // A partner must have been drawn with the camera that is this draw's camera's partner (the very block). "Nearly
  // the same camera" (under the cut share) was not enough: arena 9 draws 11 pieces of its stands twice in some
  // frames, the second time with a camera whose block differs by 1.2 in a few values - a small share of the block.
  // In the frame those second draws stopped, each piece took the nearest copy, which was the second camera's, and
  // was drawn half-way to that camera: the stands' seats alone filled the whole in-between frame (1 Dec, 1-3 times
  // in 300 frames at 120).
  const int own_view_partner = s.now.view_partner[view];
  const auto same_camera = [&](const float* before) {
    return own_view_partner >= 0 &&
           !std::memcmp(before + 4 * 50 + 16 * kInterpViewFirstHalf,
                        s.prev.views[size_t(own_view_partner)].data() + 16 * kInterpViewFirstHalf,
                        (32 - 16 * kInterpViewFirstHalf) * 4);
  };
  int64_t partner = -1;
  bool repeated = false;
  // (a model's alpha, where its shader declares it: a faded figure has it under 1)
  if (const InterpPlan* const model = InterpPlanFor(key_parts[5]); model && model->bones >= 21 && model->kind[213] == 2) {
    const float alpha = cur[4 * 213];
    if (std::isfinite(alpha)) {
      if (alpha < s.frame_alpha_min) s.frame_alpha_min = alpha, s.frame_alpha_vs = uint32_t(key_parts[5]);
      s.frame_alpha_draws += alpha < 0.999f;
    }
  }
  bool fade = false;
  if (g_interp_model_blend && !effect) {
    for (const uint32_t q : s.now.groups[base_key])
      if (q != place && !std::memcmp(s.now.rows.data() + size_t(q) * 1024 + 4 * 74, cur + 4 * 74, 63 * 16)) fade = true;
    s.fades += fade, s.frame_fades += fade;
  }
  // A blended draw of a model's shader that does not write depth is a faded model's second pass only when the same
  // mesh was already drawn this frame with the same rows (its first pass). Without that twin it is an effect after
  // all: a crowd flash is a 27-vertex mesh with a model's shader (vs B5C0C6E3), one a frame at another seat - given
  // a partner it slid from the last flash's seat to its own through the in-between frames (1 Dec: a flash at the
  // seat of the frame before in the first in-between frame, none in the others).
  // (Test aid SVR2011_TEST_INTERP_NO_TWIN=1: every such draw of a model's shader pairs, as 0717c431 had it.)
  static const bool twin_rule = EnvInt("SVR2011_TEST_INTERP_NO_TWIN", 0) == 0;
  if (twin_rule && g_interp_model_blend && !fade) effect = true;
  s.effects += effect;
  if (const auto it = effect ? s.prev.groups.end() : s.prev.groups.find(base_key); it != s.prev.groups.end()) {
    const std::vector<uint32_t>& places = it->second;
    repeated = places.size() > 1;
    if (places.size() == 1 && !s.prev.claimed[places[0]] && s.now.groups[base_key].size() == 1) {
      partner = places[0];
    } else {
      // (near in place - the rows' 4th values, kInterpPair - AND in turn - their first three, kInterpTurn: copies of
      // one mesh that differ only in how they are turned, the ring's four apron sides, are all "near" in place; a
      // side whose own partner wasn't drawn the frame before took its neighbour's, and so on round the ring - each
      // drawn half-way turned for a frame: 1 Dec, an apron side and the steps gone from their place)
      float best = 1e9f;
      for (const uint32_t q : places) {
        if (s.prev.claimed[q]) continue;
        const float* before = s.prev.rows.data() + size_t(q) * 1024;
        float place = 0, turn = 0;
        for (int i = 4 * 74; i < 4 * 77; ++i) {
          const float a = before[i], b = cur[i];
          const float d = std::isfinite(a) && std::isfinite(b) ? std::fabs(b - a) : 1e9f;
          if ((i & 3) == 3) place = std::max(place, d);
          else turn = std::max(turn, d);
        }
        if (place > kInterpPair || turn > kInterpTurn) continue;
        // (and seen by nearly the same camera: the same model is drawn into several small targets a frame, each
        // from its own side - the crowd's pictures; a copy paired with another one's camera drew an empty picture
        // and the crowd was gone for that frame)
        if (!same_camera(before)) {
          ++s.camera_refused;
          continue;
        }
        const float d = place + 100.0f * turn;
        if (d < best) best = d, partner = q;
        if (d == 0) break;
      }
    }
    // (the only one of its kind: still not a partner when its camera is another one - a pass that changed its view)
    if (partner >= 0 && !repeated && !same_camera(s.prev.rows.data() + size_t(partner) * 1024))
      partner = -1, ++s.camera_refused;
    if (partner >= 0) s.prev.claimed[size_t(partner)] = 1;
    if (partner >= 0 && fade) ++s.fades_paired, ++s.frame_fades_paired;
    else if (static const bool log = EnvInt("SVR2011_TEST_INTERP_LOG", 0) != 0; log && InterpShotLog())
      REXLOG_INFO("[interp log] shot {} NO partner though the key was there ({} before, {} now) | buffer {:08X}+{} "
                  "start {} | vs {:08X} count {} target {}x{}", g_interp_shots_taken, places.size(),
                  s.now.groups[base_key].size(), uint32_t(key_parts[0]), key_parts[1], key_parts[2],
                  uint32_t(key_parts[5]), key_parts[3], key_parts[7] >> 32, key_parts[7] & 0xFFFFFFFF);
  }
  if (partner >= 0) {
    const float* before = s.prev.rows.data() + size_t(partner) * 1024;
    ++s.matched;
    if (!std::memcmp(before, cur, 1024 * sizeof(float))) {  // (nothing moved: bound as it is)
      ++s.same;
      return nullptr;
    }
    const int steps = g_interp_n - 1;
    s.out.resize(size_t(steps) * 1024);
    float jump = 0;
    // The step rule is decided for a whole block of four rows, not row by row: the rows outside the camera and bone
    // ranges hold matrices too (c58-c73: the light's view / view x projection / texture projection, in fours from
    // c50; c8-c11) - on a big camera move some rows of one stepped and others didn't, and a matrix with rows from
    // two frames is no matrix (1 Dec, =4: ring, crowd and referee gone from the middle in-between frame). Blocks: in
    // fours from c50 up to c73, aligned fours elsewhere. (Test aid SVR2011_TEST_INTERP_ROWRULE=1: row by row.)
    static const bool row_rule = EnvInt("SVR2011_TEST_INTERP_ROWRULE", 0) != 0;
    const auto block_of = [](size_t row) { return row >= 50 && row < 74 ? 64 + (row - 50) / 4 : row / 4; };
    bool block_now[72] = {};
    // (with the shader's own blocks - InterpPlanFor: a matrix is one block whatever its place and size)
    const InterpPlan* const plan = InterpPlanFor(key_parts[5]);
    bool plan_now[256] = {};
    for (size_t row = 0; row < 256 && !row_rule; ++row) {
      if (plan ? plan->kind[row] != 3
               : (row >= size_t(50 + 4 * kInterpViewFirstHalf) && row <= 57) || (row >= 74 && row <= 137))
        continue;
      const float* a = before + 4 * row;
      const float* b = cur + 4 * row;
      if (!std::memcmp(a, b, 16)) continue;
      float change = 0, size = 0;
      for (int k = 0; k < 4; ++k) {
        if (!std::isfinite(a[k]) || !std::isfinite(b[k])) continue;
        change = std::max(change, std::fabs(b[k] - a[k]));
        size = std::max(size, std::max(std::fabs(a[k]), std::fabs(b[k])));
      }
      if (change > 0.5f * size) (plan ? plan_now[plan->block[row]] : block_now[block_of(row)]) = true;
    }
    for (size_t row = 0; row < 256; ++row) {
      const float* a = before + 4 * row;
      const float* b = cur + 4 * row;
      // (a row that didn't change - or that changed by more than half its own size: a value that stepped, a light
      // switched or turned somewhere else, not a movement - is taken as it is now)
      // (not the camera rows c50-c57 nor the world / bone rows c74-c137: those are matrices - a row of one taken as
      // now beside rows that are blended tears what is drawn with it; the referee came apart for 17 frames, 1 Dec)
      bool as_now = !std::memcmp(a, b, 16) || (plan && plan->kind[row] == 0);
      g_interp_dump_kind[row] = as_now ? 0 : 1;
      const bool matrix_row = plan ? plan->kind[row] == 1
                                   : (row >= size_t(50 + 4 * kInterpViewFirstHalf) && row <= 57) || (row >= 74 && row <= 137);
      if (!as_now && !matrix_row) {
        float change = 0, size = 0;
        for (int k = 0; k < 4; ++k) {
          if (!std::isfinite(a[k]) || !std::isfinite(b[k])) continue;
          change = std::max(change, std::fabs(b[k] - a[k]));
          size = std::max(size, std::max(std::fabs(a[k]), std::fabs(b[k])));
        }
        as_now = row_rule || (plan && plan->kind[row] == 2) ? change > 0.5f * size
                 : plan ? plan_now[plan->block[row]] : block_now[block_of(row)];
        if (as_now) g_interp_dump_kind[row] = 2;
      }
      if (as_now) {
        for (int st = 0; st < steps; ++st) std::memcpy(s.out.data() + size_t(st) * 1024 + 4 * row, b, 16);
        continue;
      }
      for (int st = 0; st < steps; ++st) {
        const float t = float(st + 1) / float(g_interp_n);
        float* o = s.out.data() + size_t(st) * 1024 + 4 * row;
        for (int k = 0; k < 4; ++k)
          o[k] = !std::isfinite(a[k]) || !std::isfinite(b[k]) ? b[k] : a[k] + (b[k] - a[k]) * t;
      }
      // (c74-c137, the world / bone rows: their 4th value is the place)
      if (row >= 74 && row <= 137 && (!plan || plan->kind[row] == 1) && std::isfinite(a[3]) && std::isfinite(b[3]))
        jump = std::max(jump, std::fabs(b[3] - a[3]));
    }
    // A bone that turned far between the two frames is taken as it is now, all three of its rows together (c74 on:
    // 21 matrices of three rows). Part of the way between two very different turns is not a turn at all - the
    // matrix shrinks, and past half-way it comes out mirrored, which the back-face test then throws away: the
    // crowd's cut-outs are placed by such bones, and when their cheer starts over (every few seconds) every bone
    // jumps at once - the whole crowd was gone in the 2/3 in-between frame and smaller in the 1/3 one (1 Dec).
    for (int bone = 0; bone < (plan ? plan->bones : 21); ++bone) {
      const size_t base = 74 + size_t(bone) * 3;
      float turn = 0;
      for (size_t i = 4 * base; i < 4 * (base + 3); ++i)
        if ((i & 3) != 3 && std::isfinite(before[i]) && std::isfinite(cur[i]))
          turn = std::max(turn, std::fabs(cur[i] - before[i]));
      if (turn <= kInterpBoneTurn) continue;
      ++s.bones_as_now;
      g_interp_dump_kind[base] = g_interp_dump_kind[base + 1] = g_interp_dump_kind[base + 2] = 3;
      for (int st = 0; st < steps; ++st)
        std::memcpy(s.out.data() + size_t(st) * 1024 + 4 * base, cur + 4 * base, 3 * 16);
    }
    s.bone_jump = std::max(s.bone_jump, jump);
    // (research aid SVR2011_TEST_INTERP_LOG=1: in the frames a frame shot is taken of, every draw whose partner's
    // first world rows are turned or placed far from its own, or whose camera differs - with its kind and key)
    if (static const bool log = EnvInt("SVR2011_TEST_INTERP_LOG", 0) != 0; log && InterpShotLog()) {
      float turn = 0, place = 0;
      for (int i = 4 * 74; i < 4 * 77; ++i) {
        const float d = std::fabs(cur[i] - before[i]);
        if ((i & 3) == 3) place = std::max(place, d);
        else turn = std::max(turn, d);
      }
      const float share = InterpViewShare(before + 4 * 50, cur + 4 * 50);
      // (every world / bone row, not only the first three: the most any is turned or moved, and which row)
      float turn_all = 0, place_all = 0;
      int turn_row = 0, rows_differ = 0, other_rows = 0;
      for (int row = 0; row < 256; ++row) {
        if (!std::memcmp(before + 4 * row, cur + 4 * row, 16)) continue;
        if (row < 74 || row > 137) {
          other_rows += !(row >= 50 && row <= 57);
          continue;
        }
        ++rows_differ;
        for (int k = 0; k < 3; ++k)
          if (const float d = std::fabs(cur[4 * row + k] - before[4 * row + k]); d > turn_all) turn_all = d, turn_row = row;
        place_all = std::max(place_all, std::fabs(cur[4 * row + 3] - before[4 * row + 3]));
      }
      if (turn_all > 0.5f || place_all > 40.0f)
        REXLOG_INFO("[interp log] shot {} {} draw BONES: most turned {:.2f} (c{}), most moved {:.1f}, {} bone rows differ, "
                    "{} other rows | buffer {:08X}+{} start {} | vs {:08X} count {} target {}x{}", g_interp_shots_taken,
                    repeated ? "copy" : "single", turn_all, turn_row, place_all, rows_differ, other_rows,
                    uint32_t(key_parts[0]), key_parts[1], key_parts[2], uint32_t(key_parts[5]), key_parts[3],
                    key_parts[7] >> 32, key_parts[7] & 0xFFFFFFFF);
      if (turn > 0.15f || place > 40.0f || share > 0.03f)
        REXLOG_INFO("[interp log] shot {} {} draw: turn {:.2f} place {:.1f} camera {:.1f}% jump {:.1f} | buffer {:08X}+{} start {} | vs {:08X} count "
                    "{} target {}x{} copies {}/{}", g_interp_shots_taken, repeated ? "copy" : "single", turn, place,
                    share * 100.0f, jump, uint32_t(key_parts[0]), key_parts[1], key_parts[2], uint32_t(key_parts[5]),
                    key_parts[3], key_parts[7] >> 32,
                    key_parts[7] & 0xFFFFFFFF, s.now.groups[base_key].size(),
                    s.prev.groups.count(base_key) ? s.prev.groups[base_key].size() : 0);
    }
    // (test aid SVR2011_TEST_INTERP_OFF=<letters>: u - draws that are the only one of their kind, r - repeated
    // meshes, v - draws that only follow their view: bound as they are, to find which kind a wrong picture comes from)
    static const std::string off = [] { const char* v = std::getenv("SVR2011_TEST_INTERP_OFF"); return std::string(v ? v : ""); }();
    if (!off.empty() && off.find(s.now.groups[base_key].size() > 1 || repeated ? 'r' : 'u') != std::string::npos) return nullptr;
    if (jump <= kInterpJump) return s.out.data();
    ++s.jumped, --s.matched;  // (moved, not animated: by its pass's view, below)
  }
  // Experiment (SVR2011_TEST_INTERP_NEW_HIDE=1, off by default): a blended draw whose mesh was not drawn at all in
  // the frame before - a crowd flash's one-frame mesh (vs B5C0C6E3, 27 vertices) - is left out of the in-between
  // frames: they show times BEFORE the frame the draw first belongs to. (Its camera rows zeroed: nothing of it
  // reaches the picture.) Asked by the stray flashes: a flash seen in a frame's in-between pictures and not in the
  // frame itself.
  static const bool new_hide = EnvInt("SVR2011_TEST_INTERP_NEW_HIDE", 0) != 0;
  if (new_hide && g_interp_blend_draw && partner < 0 && s.prev.groups.find(base_key) == s.prev.groups.end()) {
    const int steps = g_interp_n - 1;
    s.out.resize(size_t(steps) * 1024);
    for (int st = 0; st < steps; ++st) {
      float* o = s.out.data() + size_t(st) * 1024;
      std::memcpy(o, cur, 1024 * sizeof(float));
      std::memset(o + 4 * 54, 0, 16 * sizeof(float));
    }
    ++s.new_hidden;
    return s.out.data();
  }
  static const bool views_off = [] { const char* v = std::getenv("SVR2011_TEST_INTERP_OFF"); return v && std::strchr(v, 'v'); }();
  if (const int partner_view = views_off ? -1 : s.now.view_partner[view]; partner_view >= 0) {
    const int steps = g_interp_n - 1;
    s.out.resize(size_t(steps) * 1024);
    for (int st = 0; st < steps; ++st) {
      float* o = s.out.data() + size_t(st) * 1024;
      std::memcpy(o, cur, 1024 * sizeof(float));
      const float t = float(st + 1) / float(g_interp_n);
      for (int i = 16 * kInterpViewFirstHalf; i < 32; ++i) {
        const float a = s.prev.views[size_t(partner_view)][i], b = cur[4 * 50 + i];
        if (std::isfinite(a) && std::isfinite(b)) o[4 * 50 + i] = a + (b - a) * t;
      }
    }
    if (static const bool log = EnvInt("SVR2011_TEST_INTERP_LOG", 0) != 0; log && InterpShotLog()) {
      const float share = InterpViewShare(s.prev.views[size_t(partner_view)].data(), cur + 4 * 50);
      if (share > 0.03f)
        REXLOG_INFO("[interp log] shot {} view-only draw: camera {:.1f}% (block {} with the frame before's {}) | buffer {:08X}+{} start {} | vs "
                    "{:08X} count {} target {}x{}", g_interp_shots_taken, share * 100.0f, view, partner_view,
                    uint32_t(key_parts[0]), key_parts[1], key_parts[2], uint32_t(key_parts[5]), key_parts[3],
                    key_parts[7] >> 32, key_parts[7] & 0xFFFFFFFF);
    }
    ++s.view_only;
    return s.out.data();
  }
  ++s.plain;
  return nullptr;
}

// At the frame's end: is this frame's in-between one to be drawn (replayed) and shown?
bool InterpFrameWanted(Renderer* r) {
  InterpState& s = g_interp;
  ++s.frames;
  const uint32_t o = r->output_index;
  s.draws = r->frame_stats.draws;
  if (s.overloaded) {
    ++s.off_frames;
    return false;
  }
  if (!r->recording) {  // (InterpRecordFrame: outside a match, or the 30 setting)
    ++s.menus;
    return false;
  }
  const bool usable = !r->interp_flushed && s.prev.complete && !r->hidden_frame && !g_fsr2 && !g_dlss &&
                      s.matched > 0 && [&] {
                        for (int k = 0; k < InterpSteps(r); ++k)
                          if (!r->interp_outputs[k][o] || !r->interp_output_framebuffers[k][o]) return false;
                        return true;
                      }();
  if (!usable) {
    ++s.skipped;
    return false;
  }
  // The cut test: the view block most of the frame's draws have (the scene's camera) against its partner.
  {
    size_t main_view = 0;
    for (size_t v = 1; v < s.now.view_draws.size(); ++v)
      if (s.now.view_draws[v] > s.now.view_draws[main_view]) main_view = v;
    s.view_change = s.now.view_change.empty() ? 0.0f : std::min(s.now.view_change[main_view], 1000.0f);
  }
  s.jump_max = std::max(s.jump_max, s.bone_jump);
  const float steps[4] = {25.0f, 50.0f, 100.0f, 200.0f};
  for (int i = 0; i < 4; ++i) s.jumps[i] += s.bone_jump > steps[i];
  if (s.view_change > kInterpCut) {
    static uint32_t told = 0;
    ++s.cuts;
    if (++told <= 40)
      REXLOG_INFO("frame interp: a cut - the view changed by {:.0f}% of itself; no in-between frame (match frame {})",
                  s.view_change * 100.0f, Be32(Virtual(0x82E3CD0C)));
    return false;
  }
  s.calm_view = std::max(s.calm_view, s.view_change);
  if (s.matched == s.same && s.view_only == 0) {  // (nothing moved - a held frame: the frame alone)
    ++s.still;
    return false;
  }
  ++s.drawn;
  return true;
}

// The pacer. The game's own swap comes at its vblank - most of a frame after the frame was published (the GPU
// thread waits there for it) - and shows the frame itself, when it always did. The in-between frame is shown half a
// frame before that: by one more swap asked for at (the game's last swap + one frame - half a frame), or at once
// when that time has passed. Too late - the next frame is already out: left out and counted.
struct InterpPacer {
  std::mutex mutex;
  std::condition_variable cv;
  std::chrono::steady_clock::time_point due{};  // (the first in-between frame's time)
  std::chrono::steady_clock::duration gap{};    // (to each next one)
  int steps = 0;                                 // (in-between frames to ask for)
  uint64_t serial = 0, due_serial = 0;  // (frames published; the one `due` is for, 0: none)
  std::atomic<uint32_t> asked{0}, dropped{0};
  bool started = false;
  void Run() {
    rex::thread::set_current_thread_name("frame interp pacer");
    std::unique_lock lock(mutex);
    for (;;) {
      cv.wait(lock, [&] { return due_serial != 0; });
      const auto first = due;
      const auto step_gap = gap;
      const int count = steps;
      const uint64_t mine = due_serial;
      for (int k = 0; k < count; ++k) {
        const auto when = first + step_gap * k;
        lock.unlock();
        std::this_thread::sleep_until(when - std::chrono::microseconds(1500));
        while (std::chrono::steady_clock::now() < when) std::this_thread::yield();
        lock.lock();
        if (due_serial != mine || serial != mine) {  // (a newer frame came before this one's time)
          dropped += uint32_t(count - k);
          break;
        }
        ++asked;
        rex::external_frame::RequestSwap();
      }
      if (due_serial == mine) due_serial = 0;
    }
  }
};
InterpPacer g_interp_pacer;
std::atomic<float> g_interp_shown_fps{0.0f};

void InterpPublished(int between) {  // (the in-between frames published with the frame, 0: none)
  InterpState& s = g_interp;
  InterpPacer& p = g_interp_pacer;
  const auto now = std::chrono::steady_clock::now();
  if (s.last_publish != std::chrono::steady_clock::time_point{}) {
    const double ms = std::chrono::duration<double, std::milli>(now - s.last_publish).count();
    s.frame_ms = ms;
    if (ms > 4.0 && ms < 100.0) s.interval_ms += (ms - s.interval_ms) * 0.1;
  }
  s.last_publish = now;
  // The game's frames against its rate (60, or 30 in a match set to it): over 5.5% late on average - too slow.
  {
    const double target_ms = 1000.0 / double(std::max(30, svr2011::FrameRateNow()));
    if (!s.overloaded) {
      if (between) {
        if (s.on_since == std::chrono::steady_clock::time_point{}) s.on_since = now;
        const bool is_late = s.frame_ms > target_ms * 1.25;
        s.late_count += int(is_late) - int(s.late[s.late_at]);
        s.late[s.late_at] = is_late, s.late_at = (s.late_at + 1) % 60;
      }
      static const bool no_slow = EnvInt("SVR2011_TEST_INTERP_NO_SLOW", 0) != 0;  // (test aid: frame shots stall)
      if (s.late_count >= 12 && !no_slow) {  // (a fifth of the last 60: the game's own frames don't keep their rate)
        // (held for 5 s before this: the wait starts again at 2 s)
        if (now - s.on_since > std::chrono::seconds(5)) s.retry_s = 2.0;
        s.overloaded = true, ++s.overloads;
        s.overload_draws = s.draws;
        s.retry = now + std::chrono::milliseconds(int64_t(s.retry_s * 1000.0));
        s.retry_s = std::min(8.0, s.retry_s * 2.0);
      }
    } else if (now >= s.retry &&
               // (tried again once the picture got lighter - under 3/4 of the draws it failed at - or after 20 s more)
               (s.draws * 4 < s.overload_draws * 3 || now >= s.retry + std::chrono::seconds(20))) {
      s.overloaded = false;
      std::fill(std::begin(s.late), std::end(s.late), false);
      s.late_count = 0, s.late_at = 0;
      s.on_since = {};
    }
  }
  {
    std::lock_guard lock(p.mutex);
    if (!p.started) p.started = true, std::thread([&p] { p.Run(); }).detach();
    ++p.serial;
    p.due_serial = between ? p.serial : 0;
    p.steps = between;
    // (the in-between frames spread evenly up to the game's own swap, expected a frame after its last: the first at
    // 1/n of a frame after that one - or now, when that has passed)
    const double interval = std::clamp(s.interval_ms, 8.0, 40.0);
    p.due = now;
    p.gap = std::chrono::microseconds(int64_t(interval * 1000.0 / double(between + 1)));
    if (const int64_t fetched = backend::LastFrameFetchNs(); fetched && between) {
      const auto last_swap = std::chrono::steady_clock::time_point(std::chrono::steady_clock::duration(fetched));
      const auto own = last_swap + std::chrono::microseconds(int64_t(interval * 1000.0));
      const auto want = last_swap + p.gap;
      if (want > now && want < now + std::chrono::milliseconds(40)) p.due = want;
      else if (own > now + std::chrono::milliseconds(1) && own < now + std::chrono::milliseconds(40))
        p.gap = (own - now) / (between + 1);
    }
  }
  if (between) p.cv.notify_one();
  // (the FPS counter's "frames shown": over the last half second, 0 while no in-between frames are made)
  {
    static std::chrono::steady_clock::time_point at{};
    static uint64_t shown_at = 0;
    static uint32_t made = 0;
    made += uint32_t(between);
    if (const double secs = std::chrono::duration<double>(now - at).count(); secs >= 0.5) {
      const uint64_t shown = rex::ui::HostNewGuestFramePresentCount();
      g_interp_shown_fps.store(made && secs < 2.0 ? float(double(shown - shown_at) / secs) : 0.0f,
                               std::memory_order_relaxed);
      at = now, shown_at = shown, made = 0;
    }
  }
  if (s.stats_at == std::chrono::steady_clock::time_point{})
    s.stats_at = now, s.shown_at = rex::ui::HostNewGuestFramePresentCount(), s.presents_at = rex::ui::HostPresentCount(),
    s.swaps_at = rex::external_frame::SwapCount();
  if (const double secs = std::chrono::duration<double>(now - s.stats_at).count(); secs >= 5.0) {
    const uint64_t shown = rex::ui::HostNewGuestFramePresentCount(), presents = rex::ui::HostPresentCount();
    const uint64_t swaps = rex::external_frame::SwapCount();
    REXLOG_INFO("frame interp: {:.1f} swaps/s on the GPU thread", double(swaps - s.swaps_at) / secs);
    s.swaps_at = swaps;
    REXLOG_INFO("frame interp: {:.1f} game frames/s, {:.1f} frames shown/s ({:.1f} presents/s); in {:.0f} s: {} "
                "game frames with in-between frames ({} drawn), {} extra swaps asked, {} dropped (late), {} cuts, {} frames without one "
                "(first / read-back / hidden), {} outside a match or at 30, {} still; last frame {} draws by match ({} of "
                "them unmoved), {} by view ({} moved too far), {} plain",
                s.frames / secs, double(shown - s.shown_at) / secs, double(presents - s.presents_at) / secs, secs,
                s.drawn, s.drawn * uint32_t(std::max(1, g_interp_n - 1)), p.asked.exchange(0), p.dropped.exchange(0),
                s.cuts, s.skipped, s.menus, s.still, s.matched,
                s.same, s.view_only, s.jumped, s.plain);
    REXLOG_INFO("frame interp: cost a game frame - rows {:.2f} ms, in-between replay {:.2f} ms; largest view change "
                "not taken as a cut {:.1f}% (cut: over {:.0f}%); largest bone move {:.1f}, frames with one over "
                "25 / 50 / 100 / 200: {} / {} / {} / {}",
                s.rows_ms / std::max(1u, s.frames), s.replay_ms / std::max(1u, s.frames), s.calm_view * 100.0f,
                kInterpCut * 100.0f, s.jump_max, s.jumps[0], s.jumps[1], s.jumps[2], s.jumps[3]);
    s.stats_at = now, s.shown_at = shown, s.presents_at = presents;
    if (s.overloads || s.off_frames)
      REXLOG_INFO("frame interp: too slow for in-between frames {} times in this time ({} frames without them); next "
                  "try after {:.0f} s", s.overloads, s.off_frames, s.retry_s);
    s.overloads = s.off_frames = 0;
    REXLOG_INFO("frame interp: {} frames not recorded at all (0 ms of record / replay); {} recorded without an "
                "in-between frame, their replay {:.2f} ms in all", s.direct, s.lone, s.lone_ms);
    REXLOG_INFO("frame interp: upload ring - {:.1f} MB of {} MB used at most in a frame, {} allocations that didn't fit",
                double(g_ring_peak) / 1048576.0, kRingSize >> 20, g_ring_refused);
    g_ring_peak = 0, g_ring_refused = 0;
    REXLOG_INFO("frame interp: {} partners refused for another camera, {} effect draws without a partner, {} bones "
                "taken as now (turned too far); {} second passes of a faded model, {} of them with a partner; {} "
                "new blended draws left out",
                s.camera_refused, s.effects, s.bones_as_now, s.fades, s.fades_paired, s.new_hidden);
    s.camera_refused = s.effects = 0, s.bones_as_now = 0, s.fades = s.fades_paired = 0, s.new_hidden = 0;
    s.lone = s.direct = 0, s.lone_ms = 0;
    s.frames = s.drawn = s.cuts = s.skipped = s.menus = s.still = 0;
    s.calm_view = s.jump_max = 0, s.rows_ms = s.replay_ms = 0;
    s.jumps[0] = s.jumps[1] = s.jumps[2] = s.jumps[3] = 0;
  }
}

// Test aid: SVR2011_TEST_GPU_MS=<ms> - a slow GPU, for this game alone (two test games share the real one): in a match
// each frame drawn takes it that long, one after the other, and the game waits for the frame kFrames back as it does for
// the real one. A frame not shown (SetHalfFrames) takes it nothing.
std::chrono::steady_clock::time_point g_test_gpu_done[kFrames], g_test_gpu_free;
int TestGpuMs() {
  static const int ms = std::max(0, EnvInt("SVR2011_TEST_GPU_MS", 0));
  return ms;
}

bool BeginFrame(Renderer* r) {
  if (r->frame_open) return true;
  if (g_main) ApplyTextureQuality(r);
  if (g_main) ApplyOutputSettings(r);
  if (g_failed || !r->outputs[0]) return false;  // (no frame images: out of memory - made again at the next frame)
  r->back_index = uint32_t(r->frames % kFrames);
  r->output_index = uint32_t(r->frames % kOutputs);
  r->frame_begin = std::chrono::steady_clock::now();
  if (TestGpuMs()) std::this_thread::sleep_until(g_test_gpu_done[r->back_index]);
  if (r->submitted[r->back_index]) {
    ScopeTimer wait(r->perf_wait_ms);
    if (!WaitForFrame(r, r->back_index, "previous frame")) return false;
  }
  if (r->gpu_timed[r->back_index]) {  // (native_gpu_time: that frame is done - its GPU time)
    r->gpu_timed[r->back_index] = false;
    auto& q = r->gpu_queries[r->back_index];
    q->queryResults();
    const uint64_t* t = q->getResults();
    if (t && t[1] > t[0] && t[1] - t[0] < 1000000000ull) {
      const double ms = double(t[1] - t[0]) / 1e6;
      r->perf_gpu_ms += ms, r->perf_gpu_max = std::max(r->perf_gpu_max, ms);
      ++r->perf_gpu_frames;
      if (ms > 1000.0 / 120.0) ++r->perf_gpu_over;
    }
  }
  // The frame kFrames back (this slot's last) has finished, and so have the
  // ones before it.
  while (!r->garbage.empty() && r->garbage.front().first + kFrames <= r->frames) {
    r->garbage.pop_front();
  }
  r->list = r->lists[r->back_index].get();
  r->recording = r->recorder && (!r->interp || InterpRecordFrame());
  if (r->recording) {
    r->recorder->SetTarget(r->list);
    r->list = r->recorder.get();
  }
  if (r->interp) InterpBeginFrame(r);
  r->list->begin();
  if (REXCVAR_GET(native_gpu_time) && !r->interp) {
    auto& q = r->gpu_queries[r->back_index];
    if (!q) {
      q = r->device->createQueryPool(2);
      if (!q) REXLOG_WARN("native_gpu_time: no timestamp queries on this GPU");
    }
    if (q) {
      r->list->resetQueryPool(q.get(), 0, 2);
      r->list->writeTimestamp(q.get(), 0);
    }
  }
  ProbeFrameBegin(r);  // (SVR2011_TEST_SCENE)
  r->list_state = {};
  r->constant_uploads[0] = r->constant_uploads[1] = {};
  r->rings[r->back_index].offset = 0;
#if defined(_WIN32)
  WarmRing(r);
#endif
  r->frame_open = true;
  r->hidden_frame = g_half_frames.load() && !g_half_suspended.load() && (r->frames & 1);
  r->frame_stats = {};
  r->texture_context = TextureContext(r);
  if (!r->hidden_frame) {
    textures::UploadChanging(r->texture_context);
    textures::EvictUnused(r->texture_context);
  }
  g_resolved_this_frame = false;
  return true;
}

uint32_t g_write_backs = 0, g_write_back_w = 0, g_write_back_h = 0;  // (native perf line)
double g_write_back_ms = 0;
std::mutex g_costs_mutex;  // (LastFrameCosts: the overlay's)
// Test aid SVR2011_NATIVE_CENSUS=1: draws per render target and per shader pair, by index count (< 96, < 600,
// < 3000, more), the busiest in the 5 s perf log - which draws a wide shot adds. (The render thread only.)
struct CensusRow {
  uint64_t draws = 0, indices = 0, by_size[4] = {};
};
const bool g_census_on = std::getenv("SVR2011_NATIVE_CENSUS") != nullptr;
std::unordered_map<uint64_t, CensusRow> g_census_targets, g_census_shaders;
// (report 207688: the match scene's 3D draws by blend and depth test - which the LIGHT BEAMS skip catches)
std::unordered_map<uint64_t, CensusRow> g_census_blends;
std::unordered_map<std::string, uint64_t> g_census_chains;
// The guest call chain: lr, then the saved LRs up the back chain (each word only from a readable page: a stack's top
// can be the end of its mapping - model_mem.cpp's walk).
std::string CensusChain(const PPCContext& ctx, int depth) {
  std::string s = fmt::format(" {:08X}", uint32_t(ctx.lr));
  uint32_t sp = ctx.r1.u32;
  const uint32_t top = sp + 0x40000;
  for (int k = 0; k < depth && sp >= 0x70000000 && sp < 0x80000000 && svr2011::GuestReadable(sp); ++k) {
    const uint32_t back = Be32(Virtual(sp));
    if (back <= sp || back >= top || !svr2011::GuestReadable(back - 8)) break;
    s += fmt::format(" < {:08X}", Be32(Virtual(back - 8)));
    sp = back;
  }
  return s;
}
void CensusAdd(std::unordered_map<uint64_t, CensusRow>& m, uint64_t key, uint32_t count) {
  CensusRow& c = m[key];
  ++c.draws;
  c.indices += count;
  ++c.by_size[count < 96 ? 0 : count < 600 ? 1 : count < 3000 ? 2 : 3];
}
void CensusLog(double frames) {
  for (int pass = 0; pass < 2; ++pass) {
    auto& m = pass ? g_census_shaders : g_census_targets;
    std::vector<std::pair<uint64_t, CensusRow>> rows(m.begin(), m.end());
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.draws > b.second.draws; });
    for (size_t i = 0; i < rows.size() && i < (pass ? 14u : 8u); ++i) {
      const auto& [k, c] = rows[i];
      const std::string what = pass ? fmt::format("vs {:08X} ps {:08X}", k >> 32, k & 0xFFFFFFFF)
                                    : fmt::format("target {}x{} format {}{}", k >> 40, (k >> 24) & 0xFFFF,
                                                  (k >> 8) & 0xFFFF, (k & 1) ? " depth" : "");
      REXLOG_INFO("native census: {}: {:.1f} draws a frame, {:.0f} indices; <96 {:.1f} / <600 {:.1f} / <3000 {:.1f} / "
                  "more {:.1f}",
                  what, c.draws / frames, c.indices / frames, c.by_size[0] / frames, c.by_size[1] / frames,
                  c.by_size[2] / frames, c.by_size[3] / frames);
    }
    m.clear();
  }
  {
    std::vector<std::pair<uint64_t, CensusRow>> rows(g_census_blends.begin(), g_census_blends.end());
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.draws > b.second.draws; });
    for (size_t i = 0; i < rows.size() && i < 10; ++i)
      REXLOG_INFO("native census: match 3D blend {:08X}{}: {:.1f} draws a frame, {:.0f} indices", rows[i].first >> 1,
                  (rows[i].first & 1) ? " depth" : "", rows[i].second.draws / frames, rows[i].second.indices / frames);
    g_census_blends.clear();
  }
  // (the crowd's shaders: who calls DrawIndexedVertices - the guest call chain, lr then the back chain's saved LRs)
  std::vector<std::pair<std::string, uint64_t>> chains(g_census_chains.begin(), g_census_chains.end());
  std::sort(chains.begin(), chains.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
  for (size_t i = 0; i < chains.size() && i < 14; ++i)
    REXLOG_INFO("native census: crowd / beam shader draw from {}: {:.1f} a frame", chains[i].first, chains[i].second / frames);
  g_census_chains.clear();
}

FrameCosts g_costs;
double g_resident_mb = 0;  // (the textures' host memory at the last 5 s perf log)

int BlankedSlot(Renderer* r);

std::atomic<uint32_t> g_last_draws{0};
std::atomic<uint64_t> g_frames_shown{0};

void UpdateTitle(Renderer* r) {
  g_last_draws = r->frame_stats.draws;
  ++g_frames_shown;
  ++r->stat_frames;
  ++r->perf_frames;
  r->perf_draws += r->frame_stats.draws;
  r->perf_drawn += r->frame_stats.drawn;
  r->perf_span_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                               r->frame_begin).count();
  Stats& w = r->window_stats;
  const Stats& f = r->frame_stats;
  w.draws += f.draws;
  w.drawn += f.drawn;
  w.skipped_target += f.skipped_target;
  w.skipped_shader += f.skipped_shader;
  w.skipped_prim += f.skipped_prim;
  const auto now = std::chrono::steady_clock::now();
  const double secs = std::chrono::duration<double>(now - r->stat_start).count();
  if (secs < 0.5) return;
  {  // (the overlay's per-frame costs: the deltas since the last half second, the 5 s totals still counting)
    static double last_draw = 0, last_wait = 0, last_submit = 0, last_draws = 0;
    static uint32_t last_frames = 0;
    if (r->perf_frames < last_frames) last_draw = last_wait = last_submit = last_draws = 0, last_frames = 0;  // (reset)
    if (const uint32_t n = r->perf_frames - last_frames) {
      FrameCosts c;
      c.draw_ms = (r->perf_draw_ms - last_draw) / n, c.gpu_wait_ms = (r->perf_wait_ms - last_wait) / n;
      c.submit_ms = (r->perf_submit_ms - last_submit) / n, c.draws = (double(r->perf_draws) - last_draws) / n;
      c.texture_mb = textures::ResidentBytes() / 1048576.0;
      c.textures = textures::ResidentCount();
      for (const auto& [k, t] : r->color_targets) c.targets_mb += double(t.host_w) * t.host_h * 4 / 1048576.0;
      for (const auto& [k, t] : r->depth_targets) c.targets_mb += double(t.host_w) * t.host_h * 4 / 1048576.0;
      std::lock_guard lock(g_costs_mutex);
      g_costs = c;
    }
    last_draw = r->perf_draw_ms, last_wait = r->perf_wait_ms, last_submit = r->perf_submit_ms;
    last_draws = double(r->perf_draws), last_frames = r->perf_frames;
  }
  const double psecs = std::chrono::duration<double>(now - r->perf_start).count();
  if (psecs >= 5.0 && r->perf_frames) {
    const double f = r->perf_frames;
    if (backend::ActiveApi() == backend::Api::kVulkan) {
      const uint32_t passes = plume::g_svr_render_passes.exchange(0);
      const uint64_t pixels = plume::g_svr_render_pass_pixels.exchange(0);
      REXLOG_INFO("native perf: render passes per frame {:.1f} ({:.1f} Mpixels loaded and stored)", passes / f,
                  pixels / f / 1e6);
#if defined(__SWITCH__)
      g_gpu_log_wanted = true;  // (DynamicSceneScale writes the next timed frame's line)
#endif
    }
#if defined(_WIN32)
    if (SlotTables()) {
      auto* d = static_cast<plume::D3D11Device*>(r->device.get());
      REXLOG_INFO("native perf: D3D11 per frame: uploads {:.2f} ms ({:.1f} MB), replay {:.2f} ms ({:.0f} draws), "
                  "context lock wait {:.2f} ms, flush {:.2f} ms; frame waits {} ({} without the context lock)",
                  d->statUploadNs.exchange(0) / f / 1e6, d->statUploadBytes.exchange(0) / f / 1e6,
                  d->statReplayNs.exchange(0) / f / 1e6, d->statDraws.exchange(0) / f,
                  d->statLockWaitNs.exchange(0) / f / 1e6, d->statFlushNs.exchange(0) / f / 1e6,
                  d->statFenceWaits.exchange(0), d->statFenceLockFree.exchange(0));
    }
#endif
    REXLOG_INFO("native perf: {:.1f} fps, per frame: draw {:.2f} ms, gpu wait {:.2f} ms, submit {:.2f} ms, "
                "span {:.2f} ms, draws {:.0f} (drawn {:.0f}), pipeline builds {:.0f} ms",
                f / psecs, r->perf_draw_ms / f, r->perf_wait_ms / f, r->perf_submit_ms / f, r->perf_span_ms / f,
                r->perf_draws / f, r->perf_drawn / f, g_pipeline_ms);
    if (r->perf_gpu_frames) {
      REXLOG_INFO("native perf: gpu {:.2f} ms a frame (most {:.2f}; {} of {} frames over 8.3 ms)",
                  r->perf_gpu_ms / r->perf_gpu_frames, r->perf_gpu_max, r->perf_gpu_over, r->perf_gpu_frames);
    }
    r->perf_gpu_ms = r->perf_gpu_max = 0;
    r->perf_gpu_frames = r->perf_gpu_over = 0;
    if (!g_light_beams && g_match_scene.load())
      REXLOG_INFO("native perf: light beams off: {:.1f} beam objects a frame not made", svr2011::BeamObjectsCutTake() / f);
    if (g_census_on) CensusLog(f);
    if (g_draw_times) {
      std::string laps;
      for (int i = 0; i < kDrawLaps; ++i) {
        laps += fmt::format(" {} {:.3f}", kDrawLapNames[i], g_draw_lap_ms[i] / f);
        g_draw_lap_ms[i] = 0;
      }
      REXLOG_INFO("native perf: draw stages per frame (ms):{}", laps);
    }
    if (g_write_backs) {
      REXLOG_INFO("native perf: {} resolves written back to guest memory ({:.0f} ms waiting; last {}x{})",
                  g_write_backs, g_write_back_ms, g_write_back_w, g_write_back_h);
      g_write_backs = 0;
      g_write_back_ms = 0;
    }
    {
      const textures::Stats ts = textures::TakePerf();
      g_resident_mb = ts.resident_bytes / 1048576.0;
      REXLOG_INFO("native perf: textures: {} uploads ({:.1f} MB, {:.1f} ms, converting {:.1f} ms) in {:.1f} s; "
                  "{} resident ({:.1f} MB, {} with mip levels left out); {} content hashes ({:.2f} ms)",
                  ts.uploads_total, ts.upload_bytes / 1048576.0, ts.upload_ms, ts.convert_ms, psecs,
                  ts.textures, ts.resident_bytes / 1048576.0, ts.reduced, ts.content_hashes, ts.content_ms);
      REXLOG_INFO("native perf: hashed per frame: vertex buffers {:.0f} KB static + {:.0f} KB dynamic, "
                  "constants compared {:.0f} KB ({:.0f}% reused), textures {:.0f} KB; "
                  "buffers back to checks at every use {}; repeat checks {:.0f} unchanged / {:.0f} changed",
                  g_hash_vb_static / f / 1024, g_hash_vb_dynamic / f / 1024, g_hash_const / f / 1024,
                  r->perf_const_uploads + r->perf_const_reused
                      ? 100.0 * r->perf_const_reused / double(r->perf_const_uploads + r->perf_const_reused)
                      : 0.0,
                  ts.hash_bytes / f / 1024, g_vb_demotions, g_repeat_same / f, g_repeat_changed / f);
      g_repeat_same = g_repeat_changed = 0;
      g_hash_vb_static = g_hash_vb_dynamic = g_hash_const = 0;
      if (!g_vb_stats.empty()) {
        std::vector<std::pair<uint64_t, uint32_t>> top(g_vb_stats.begin(), g_vb_stats.end());
        std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) {
          return uint64_t(a.second) * uint32_t(a.first) > uint64_t(b.second) * uint32_t(b.first);
        });
        for (size_t i = 0; i < top.size() && i < 6; ++i) {
          REXLOG_INFO("native perf: dynamic buffer {:08X} {} KB: {:.1f} hashed uses a frame",
                      uint32_t(top[i].first >> 32), uint32_t(top[i].first) / 1024, top[i].second / f);
        }
        g_vb_stats.clear();
      }
      r->perf_const_uploads = r->perf_const_reused = 0;
      if (g_const_times && g_ct_draws) {
        REXLOG_INFO("native perf: constants per frame: shared {:.3f} ms (texture lookups {:.3f}, sets {:.3f}), "
                    "gpu constants {:.3f} ms; {:.2f} textures a draw ({:.0f} draws); a slot's texture as its last "
                    "draw's {:.0f}%; kept answers {:.0f}%",
                    g_ct_shared_ns / f / 1e6, g_ct_tex_ns / f / 1e6, g_ct_sets_ns / f / 1e6, g_ct_gpu_ns / f / 1e6,
                    double(g_ct_textures) / double(g_ct_draws), g_ct_draws / f,
                    g_ct_textures ? 100.0 * g_ct_tex_same / g_ct_textures : 0.0,
                    g_ct_textures ? 100.0 * g_ct_memo_hits / g_ct_textures : 0.0);
      }
      g_ct_shared_ns = g_ct_tex_ns = g_ct_sets_ns = g_ct_gpu_ns = g_ct_textures = g_ct_draws = 0;
      g_ct_tex_same = g_ct_memo_hits = 0;
    }
    g_pipeline_ms = 0;
    r->perf_draw_ms = r->perf_wait_ms = r->perf_span_ms = r->perf_submit_ms = 0;
    r->perf_draws = r->perf_drawn = 0;
    r->perf_frames = 0;
    r->perf_start = now;
    // New pipelines, none for a few seconds (a scene loaded): keep them.
    if (g_pipeline_cache_dirty &&
        now - std::chrono::steady_clock::time_point(std::chrono::steady_clock::duration(g_last_pipeline_build.load())) >
            std::chrono::seconds(3)) {
      g_pipeline_cache_dirty = false;
      backend::SavePipelineCache(r->device.get(), PipelineCacheFile());
    }
  }
  r->stat_start = now;
  r->stat_frames = 0;
  r->window_stats = {};
}

// ---------------------------------------------------------------------------
// state translation

// ---------------------------------------------------------------------------
// render targets
//
// Each EDRAM colour surface the game renders to (base tile, pitch, format,
// height) gets a host render target, and each depth surface a D24S8 buffer
// (D32F S8 where the GPU has no D24S8: backend::DepthFormat);
// a Resolve copies a target into a texture the game then samples
// (textures::RegisterResolved), and Present shows the last full-screen
// colour resolve (the front buffer).

// Surface sizes from SetRenderTarget (the registers only hold the pitch):
// (pitch << 12 | EDRAM base tile) -> (width, height).
std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> g_surface_sizes;

struct TargetFormat {
  RenderFormat resource, rtv, view, view_gamma;
  uint32_t components;
};

// Xenos colour render target format (RB_COLOR_INFO bits 16-19) -> host.
TargetFormat ColorFormat(uint32_t xenos) {
  switch (xenos) {
    case 1:  // 8_8_8_8_GAMMA: the hardware gamma-encodes on write
      return {RenderFormat::R8G8B8A8_TYPELESS, RenderFormat::R8G8B8A8_UNORM_SRGB,
              RenderFormat::R8G8B8A8_UNORM, RenderFormat::R8G8B8A8_UNORM_SRGB, 4};
    case 2:
    case 10:
      return {RenderFormat::R10G10B10A2_TYPELESS, RenderFormat::R10G10B10A2_UNORM,
              RenderFormat::R10G10B10A2_UNORM, RenderFormat::UNKNOWN, 4};
    case 3:  // 2_10_10_10_FLOAT (7e3)
    case 5:
    case 7:
    case 12:
      return {RenderFormat::R16G16B16A16_TYPELESS, RenderFormat::R16G16B16A16_FLOAT,
              RenderFormat::R16G16B16A16_FLOAT, RenderFormat::UNKNOWN, 4};
    case 4:
    case 6:
      return {RenderFormat::R16G16_TYPELESS, RenderFormat::R16G16_FLOAT, RenderFormat::R16G16_FLOAT,
              RenderFormat::UNKNOWN, 2};
    case 14:
      return {RenderFormat::R32_TYPELESS, RenderFormat::R32_FLOAT, RenderFormat::R32_FLOAT,
              RenderFormat::UNKNOWN, 1};
    case 15:
      return {RenderFormat::R32G32_TYPELESS, RenderFormat::R32G32_FLOAT, RenderFormat::R32G32_FLOAT,
              RenderFormat::UNKNOWN, 2};
    default:  // 0: 8_8_8_8
      return {RenderFormat::R8G8B8A8_TYPELESS, RenderFormat::R8G8B8A8_UNORM,
              RenderFormat::R8G8B8A8_UNORM, RenderFormat::R8G8B8A8_UNORM_SRGB, 4};
  }
}

// A barrier for a texture whose layout the renderer keeps (`layout`).
void Transition(Renderer* r, plume::RenderTexture* texture, RenderTextureLayout& layout,
                RenderTextureLayout to) {
  if (layout == to) return;
  Barrier(r, texture, to);
  layout = to;
}

ColorTarget* GetColorTarget(Renderer* r, uint32_t base, uint32_t pitch, uint32_t format,
                            uint32_t height) {
  const uint64_t key = uint64_t(base) | (uint64_t(pitch) << 12) | (uint64_t(format) << 26) |
                       (uint64_t(height) << 32);
  if (auto it = r->color_targets.find(key); it != r->color_targets.end()) return &it->second;
  if (r->color_targets.size() >= kMaxColorTargets) return nullptr;
  const TargetFormat f = ColorFormat(format);
  const uint32_t scale = TargetScale(pitch, height);
  const uint32_t host_w = HostWidth(pitch, height, scale), host_h = HostHeight(pitch, height, scale);
  plume::RenderTextureDesc d = plume::RenderTextureDesc::Texture2D(
      host_w, host_h, 1, f.resource, plume::RenderTextureFlag::RENDER_TARGET);
  d.committed = true;
  const plume::RenderClearValue cv = plume::RenderClearValue::Color(plume::RenderColor(0, 0, 0, 0), f.rtv);
  d.optimizedClearValue = &cv;
  std::shared_ptr<plume::RenderTexture> resource = TryCreateTexture(r, d);
  if (!resource) {
    if (TargetFailureLogged()) REXLOG_ERROR("native renderer: could not create a render target ({}x{})", host_w, host_h);
    OutOfVideoMemory(r, "a render target");
    return nullptr;
  }
  ColorTarget& t = r->color_targets[key];
  t.resource = std::move(resource);
  t.resource->setName(fmt::format("render target {}x{} fmt {} tile {}", pitch, height, format, base));
  t.resource_format = f.resource;
  t.format = f.rtv;
  t.view_format = f.view;
  t.view_gamma_format = f.view_gamma;
  t.components = f.components;
  t.width = pitch;
  t.height = height;
  t.scale = scale;
  t.host_w = host_w;
  t.host_h = host_h;
  t.rtv = t.resource->createTextureView(plume::RenderTextureViewDesc::Texture2D(f.rtv));
  REXLOG_INFO("native renderer: render target {}x{} format {} at EDRAM tile {}", pitch, height,
              format, base);
  return &t;
}

DepthTarget* GetDepthTarget(Renderer* r, uint32_t base, uint32_t pitch, uint32_t height) {
  const uint64_t key = uint64_t(base) | (uint64_t(pitch) << 12) | (uint64_t(height) << 32);
  if (auto it = r->depth_targets.find(key); it != r->depth_targets.end()) return &it->second;
  if (r->depth_targets.size() >= kMaxDepthTargets) return nullptr;
  // D24S8 (or D32F S8: backend::DepthFormat), copyable to a sampled depth
  // texture (typeless underneath).
  const uint32_t scale = TargetScale(pitch, height);
  const uint32_t host_w = HostWidth(pitch, height, scale), host_h = HostHeight(pitch, height, scale);
  plume::RenderTextureDesc d = plume::RenderTextureDesc::Texture2D(
      host_w, host_h, 1, backend::DepthFormat(),
      plume::RenderTextureFlag::DEPTH_TARGET);
  d.committed = true;
  const plume::RenderClearValue cv =
      plume::RenderClearValue::Depth(plume::RenderDepth(1.0f), backend::DepthFormat());
  d.optimizedClearValue = &cv;
  std::shared_ptr<plume::RenderTexture> resource = TryCreateTexture(r, d);
  if (!resource) {
    if (TargetFailureLogged()) REXLOG_ERROR("native renderer: could not create a depth target ({}x{})", host_w, host_h);
    OutOfVideoMemory(r, "a depth target");
    return nullptr;
  }
  DepthTarget& t = r->depth_targets[key];
  t.resource = std::move(resource);
  t.resource->setName(fmt::format("depth target {}x{} tile {}", pitch, height, base));
  t.width = pitch;
  t.height = height;
  t.scale = scale;
  t.host_w = host_w;
  t.host_h = host_h;
  return &t;
}

struct Targets {
  ColorTarget* color = nullptr;
  DepthTarget* depth = nullptr;
};

// The targets the EDRAM registers select now.
Targets CurrentTargets(Renderer* r) {
  const uint32_t si = Reg(RB_SURFACE_INFO), ci = Reg(RB_COLOR_INFO), di = Reg(RB_DEPTH_INFO);
  const uint32_t pitch = si & 0x3FFF;
  if (!pitch || pitch > 4096) return {};
  const uint32_t base = ci & 0xFFF;
  uint32_t height = pitch == 1280 ? 720 : pitch;
  if (auto it = g_surface_sizes.find((pitch << 12) | base); it != g_surface_sizes.end()) {
    height = it->second.second;
  }
  Targets t;
  t.color = GetColorTarget(r, base, pitch, (ci >> 16) & 0xF, height);
  t.depth = GetDepthTarget(r, di & 0xFFF, pitch, height);
  if (t.color && base == 0 && pitch == 1280) r->main_target = t.color;
  return t;
}

// A frame not shown (SetHalfFrames): what the frame before drew is left out, and only that. A target it didn't draw is
// drawn now - the entrances' effects the game draws in every other frame could meet the frames not shown alone - and so
// is one the CPU reads (BakeTarget: several frames in a row, each its own picture).
bool LeftOut(const Renderer* r, const ColorTarget* t) {
  return r->hidden_frame && !(t && (BakeTarget(t->width, t->height) || t->used_frame + 1 != r->frames));
}

// Binds the current targets for drawing / clearing.
bool BindTargets(Renderer* r, const Targets& t) {
  if (!t.color) return false;
  ProbeTarget(r, t.color);  // (SVR2011_TEST_SCENE)
  Transition(r, t.color->resource.get(), t.color->layout, RenderTextureLayout::COLOR_WRITE);
  if (t.depth) Transition(r, t.depth->resource.get(), t.depth->layout, RenderTextureLayout::DEPTH_WRITE);
  std::unique_ptr<plume::RenderFramebuffer>& fb = t.color->framebuffers[t.depth];
  if (!fb) {
    const plume::RenderTexture* color = t.color->resource.get();
    const plume::RenderTextureView* view = t.color->rtv.get();
    plume::RenderFramebufferDesc desc(&color, 1, t.depth ? t.depth->resource.get() : nullptr);
    desc.colorAttachmentViews = &view;
    fb = r->device->createFramebuffer(desc);
    if (!fb) return false;
  }
  if (r->list_state.framebuffer != fb.get()) {
    r->list->setFramebuffer(fb.get());
    r->list_state.framebuffer = fb.get();
  }
  t.color->used_frame = r->frames;
  t.color->dirty = true;  // (native_lazy_clear: OnClear takes it back for its own bind)
  if (t.depth) t.depth->dirty = true;
  return true;
}

plume::RenderComparisonFunction Compare(uint32_t xenos) {  // Xenos 0 never .. 7 always
  return plume::RenderComparisonFunction(int(plume::RenderComparisonFunction::NEVER) + (xenos & 7));
}

plume::RenderBlend Blend(uint32_t xenos) {
  using B = plume::RenderBlend;
  switch (xenos) {
    case 0: return B::ZERO;
    case 1: return B::ONE;
    case 4: return B::SRC_COLOR;
    case 5: return B::INV_SRC_COLOR;
    case 6: return B::SRC_ALPHA;
    case 7: return B::INV_SRC_ALPHA;
    case 8: return B::DEST_COLOR;
    case 9: return B::INV_DEST_COLOR;
    case 10: return B::DEST_ALPHA;
    case 11: return B::INV_DEST_ALPHA;
    case 12: case 14: return B::BLEND_FACTOR;
    case 13: case 15: return B::INV_BLEND_FACTOR;
    case 16: return B::SRC_ALPHA_SAT;
    default: return B::ONE;
  }
}

plume::RenderBlend BlendAlpha(uint32_t xenos) {  // colour factors are invalid for alpha
  using B = plume::RenderBlend;
  switch (Blend(xenos)) {
    case B::SRC_COLOR: return B::SRC_ALPHA;
    case B::INV_SRC_COLOR: return B::INV_SRC_ALPHA;
    case B::DEST_COLOR: return B::DEST_ALPHA;
    case B::INV_DEST_COLOR: return B::INV_DEST_ALPHA;
    default: return Blend(xenos);
  }
}

plume::RenderBlendOperation BlendOp(uint32_t xenos) {
  using O = plume::RenderBlendOperation;
  switch (xenos) {
    case 1: return O::SUBTRACT;
    case 2: return O::MIN;
    case 3: return O::MAX;
    case 4: return O::REV_SUBTRACT;
    default: return O::ADD;
  }
}

// Xenos stencil ops (xenos.h StencilOp, D3D9's numbers minus one): keep, zero, replace, incr_clamp, decr_clamp,
// invert, incr_wrap, decr_wrap. (3/4 and 6/7 were swapped until 2.2.2: the game's stencil shadow volumes - the
// ropes' and turnbuckles' (z-pass, front 6 / back 7) - clamped at 0 when a back face came first, leaving whole
// faces of the volumes as dark rectangles on the mat.)
plume::RenderStencilOp StencilOp(uint32_t xenos) {
  using S = plume::RenderStencilOp;
  static const S ops[8] = {S::KEEP, S::ZERO, S::REPLACE, S::INCREMENT_AND_CLAMP,
                           S::DECREMENT_AND_CLAMP, S::INVERT, S::INCREMENT_AND_WRAP,
                           S::DECREMENT_AND_WRAP};
  return ops[xenos & 7];
}

// Xenos vertex format (+ whether the shader reads it as uint) -> DXGI.
// A 360 D3DDECLTYPE is: bits 0-5 format, 8 signed, 9 integer (not
// normalized), 10-21 the component swizzle (3 bits per xyzw: 0-3 a
// component, 4 zero, 5 one). The XDK applies the swizzle by patching the
// shader's vertex fetches, which the converted shaders (captured unpatched)
// don't have, so it is applied here: missing components already read as
// 0/0/0/1, and D3DCOLOR's ZYXW is a BGRA format.
constexpr uint32_t kSwizzleXYZW = 0 | 1 << 3 | 2 << 6 | 3 << 9;
constexpr uint32_t kSwizzleZYXW = 2 | 1 << 3 | 0 << 6 | 3 << 9;

bool SwizzleSupported(uint32_t type) {
  const uint32_t swizzle = (type >> 10) & 0xFFF;
  for (uint32_t i = 0; i < 4; ++i) {
    const uint32_t c = (swizzle >> (3 * i)) & 7;
    if (c != i && c != 4 && c != 5) return swizzle == kSwizzleZYXW && (type & 0x3F) == 6;
  }
  return true;
}

RenderFormat VertexFormat(uint32_t type, bool as_uint) {
  using F = RenderFormat;
  const bool is_signed = type & 0x100;
  switch (type & 0x3F) {
    case 6:
      if (as_uint) return is_signed ? F::R8G8B8A8_SINT : F::R8G8B8A8_UINT;
      if (((type >> 10) & 0xFFF) == kSwizzleZYXW) return F::B8G8R8A8_UNORM;  // D3DCOLOR
      return is_signed ? F::R8G8B8A8_SNORM : F::R8G8B8A8_UNORM;
    case 7:  return as_uint ? F::R10G10B10A2_UINT : F::R10G10B10A2_UNORM;
    case 16: case 17: return F::R32_UINT;  // 10_11_11 / 11_11_10, unpacked in the shader
    case 25:
      if (as_uint) return is_signed ? F::R16G16_SINT : F::R16G16_UINT;
      return is_signed ? F::R16G16_SNORM : F::R16G16_UNORM;
    case 26:
      if (as_uint) return is_signed ? F::R16G16B16A16_SINT : F::R16G16B16A16_UINT;
      return is_signed ? F::R16G16B16A16_SNORM : F::R16G16B16A16_UNORM;
    case 31: return F::R16G16_FLOAT;
    case 32: return F::R16G16B16A16_FLOAT;
    case 33: case 36: return as_uint ? F::R32_UINT : F::R32_FLOAT;
    case 34: case 37: return as_uint ? F::R32G32_UINT : F::R32G32_FLOAT;
    case 35: case 38: return as_uint ? F::R32G32B32A32_UINT : F::R32G32B32A32_FLOAT;
    case 57: return as_uint ? F::R32G32B32_UINT : F::R32G32B32_FLOAT;
    default: return F::UNKNOWN;
  }
}

const char* kUsageNames[] = {"POSITION", "BLENDWEIGHT", "BLENDINDICES", "NORMAL", "PSIZE",
                             "TEXCOORD", "TANGENT", "BINORMAL", "TESSFACTOR", "POSITIONT",
                             "COLOR", "FOG", "DEPTH", "SAMPLE"};

struct Element {
  uint32_t stream, offset, type, usage, index;
};

std::vector<Element> Declaration() {
  std::vector<Element> out;
  const uint32_t decl = Be32(Device() + guest::kDeviceVertexDeclaration);
  if (!decl) return out;
  const uint8_t* p = Virtual(decl);
  const uint32_t n = std::min<uint32_t>(Be32(p + 0x18), 16);
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t* e = p + 0x34 + 12 * i;
    out.push_back({Be16(e), Be16(e + 2), Be32(e + 4), e[9], e[10]});
  }
  return out;
}

// Vertex data is 8in32: each 32-bit word is byte-swapped, which is right for
// 32-bit and 8-bit components (Xenos takes x from the low byte of the swapped
// word, as DXGI does). 16-bit components come in memory order instead (x is
// the first half), so the words holding them get their halves swapped back:
// the stream's elements (declaration) decide which words those are.
// Returns a signature of the words it fixes (0 = none), for caching.
uint64_t HalfWords(const std::vector<Element>& decl, uint32_t stream, uint32_t* words,
                   uint32_t* count) {
  *count = 0;
  for (const Element& e : decl) {
    if (e.stream != stream) continue;
    const uint32_t f = e.type & 0x3F;
    const uint32_t bytes = (f == 25 || f == 31) ? 4 : (f == 26 || f == 32) ? 8 : 0;
    for (uint32_t b = 0; b < bytes && *count < 16; b += 4) words[(*count)++] = e.offset + b;
  }
  return *count ? XXH3_64bits(words, *count * 4) : 0;
}

void FixHalfWords(uint8_t* data, uint64_t size, uint32_t stride, uint32_t offset,
                  const std::vector<Element>& decl, uint32_t stream) {
  uint32_t words[16], count;
  if (!HalfWords(decl, stream, words, &count) || stride < 4) return;
  for (uint64_t v = offset; v + stride <= size; v += stride) {
    for (uint32_t i = 0; i < count; ++i) {
      if (words[i] + 4 > stride) continue;
      uint32_t w;
      std::memcpy(&w, data + v + words[i], 4);
      w = (w >> 16) | (w << 16);
      std::memcpy(data + v + words[i], &w, 4);
    }
  }
}

// Guest vertices -> little-endian into `dst` (mapped upload memory: write-
// combined, so it is only ever written, never read back): converted in a
// scratch buffer, then copied over in one go.
void ConvertVertices(uint8_t* dst, const uint8_t* src, uint64_t size, uint32_t stride,
                     uint32_t offset, const std::vector<Element>& decl, uint32_t stream) {
  uint32_t words[16], count;
  if (!HalfWords(decl, stream, words, &count) || stride < 4) {
    Swap32(dst, src, size);
    return;
  }
  thread_local std::vector<uint8_t> scratch;
  if (scratch.size() < size) scratch.resize(size);
  Swap32(scratch.data(), src, size);
  FixHalfWords(scratch.data(), size, stride, offset, decl, stream);
  std::memcpy(dst, scratch.data(), size);
}

// A map's entry for `key`, through the last-used memo (Renderer::BufferMemo).
template <size_t N>
inline CachedBuffer& MemoBuffer(std::unordered_map<uint64_t, CachedBuffer>& map, Renderer::BufferMemo (&memo)[N],
                                uint64_t key) {
  Renderer::BufferMemo& m = memo[(key * 0x9E3779B97F4A7C15ull) >> 54 & (N - 1)];
  static const bool off = EnvFlag("SVR2011_TEST_NO_BUFFER_MEMO");  // (test aid: every look-up through the map)
  if (m.buffer && m.key == key && !off) return *m.buffer;
  CachedBuffer& c = map[key];
  m.key = key;
  m.buffer = &c;
  return c;
}

// A guest index buffer (16-bit big-endian), converted whole and cached like a
// static vertex buffer (re-checked every 4th frame) - rather than converting
// each draw's indices into the ring (~4% of a phone's render thread in
// heavy entrances). One the game keeps rewriting is left to the ring (null).
RenderBufferReference IndexBuffer(Renderer* r, uint32_t address, uint32_t size) {
  constexpr uint32_t kRingAfterChanges = 3;
  CachedBuffer& c = MemoBuffer(r->index_buffers, r->index_memo, (uint64_t(address) << 32) | size);
  if (c.dynamic || size < 2) return {};
  if (c.resource && r->frames - c.checked_frame < 4 && !NoCache()) return c.resource->at(0);
  const uint8_t* src = ObjectData(address);
  const uint64_t hash = XXH3_64bits(src, size);
  g_hash_vb_static += size;
  c.checked_frame = r->frames;
  if (c.resource && c.hash == hash) return c.resource->at(0);
  if (c.resource) {
    Retire(r, std::move(c.resource));
    c.resource.reset();
    if (++c.changes >= kRingAfterChanges) {
      c.dynamic = true;
      return {};
    }
  }
  c.resource = CreateBuffer(r, size);
  if (!c.resource) return {};
  c.resource->setName(fmt::format("index buffer {:08X} size {}", address, size));
  c.hash = hash;
  c.size = size;
  Swap16(static_cast<uint8_t*>(c.resource->map()), src, size & ~1u);
  c.resource->unmap();
  return c.resource->at(0);
}

// Vertex buffer object -> converted (little-endian) GPU buffer, cached per
// guest buffer (and layout) and re-converted when its contents change. A
// buffer that keeps changing is converted into the frame's upload ring at
// every draw instead (the game refills those between draws of a frame).
// Returns the buffer (a null reference if none).
RenderBufferReference VertexBuffer(Renderer* r, uint32_t object, uint32_t stream, const Stream& s,
                                   const std::vector<Element>& decl, uint32_t* out_size) {
  constexpr uint32_t kDynamicAfterChanges = 3;
  constexpr uint32_t kMaxDynamicSize = 512u << 10;
  const uint8_t* obj = Virtual(object);
  const uint32_t w0 = Be32(obj + 0x18), w1 = Be32(obj + 0x1C);
  const uint32_t address = w0 & ~3u;
  const uint32_t size = ((w1 >> 2) & 0xFFFFFF) * 4;
  *out_size = size;
  if (!size) return {};
  uint32_t words[16], count;
  uint64_t layout = HalfWords(decl, stream, words, &count);
  if (layout) layout ^= (uint64_t(s.stride) << 32) ^ s.offset;
  CachedBuffer& c = MemoBuffer(r->vertex_buffers, r->vertex_memo,
                               ((uint64_t(address) << 32) | size) ^ (layout * 0x9E3779B97F4A7C15ull));
  const uint8_t* src = ObjectData(address);
  if (c.dynamic) {
    // Re-converted only when the contents changed since this frame's last
    // conversion (a hash is far cheaper than the conversion) - for buffers
    // drawn more than once a frame; the others are just converted.
    if (c.use_frame != r->frames) {
      c.last_uses = c.use_frame + 1 == r->frames ? c.uses : 0;
      // (Its last frame of use need not be the previous frame.)
      if (c.uses > 1 && !c.changed_in_frame && c.demotions < 2) {
        if (++c.stable_frames >= 30) c.per_frame = true;
      } else if (c.changed_in_frame) {
        c.stable_frames = 0;
      }
      c.changed_in_frame = false;
      c.uses = 0;
      c.use_frame = r->frames;
    }
    ++c.uses;
    const bool repeat = c.ring_frame == r->frames && c.ring_ref.ref;
    if (repeat && c.per_frame && (r->frames & 7)) return c.ring_ref;
    const bool hashing = repeat || c.last_uses > 1;
    const uint64_t hash = hashing ? XXH3_64bits(src, size) : 0;
    if (hashing) g_hash_vb_dynamic += size;
    static const bool vb_stats = EnvFlag("SVR2011_NATIVE_VB_STATS");
    if (vb_stats && hashing) g_vb_stats[(uint64_t(address) << 32) | size] += 1;
    if (repeat && c.ring_hashed) {
      if (c.ring_hash == hash) {
        ++g_repeat_same;
        return c.ring_ref;
      }
      ++g_repeat_changed;
      c.changed_in_frame = true;
      if (c.per_frame) {
        c.per_frame = false;
        c.stable_frames = 0;
        ++c.demotions;
        ++g_vb_demotions;
      }
    }
    auto [cpu, ref] = Allocate(r, size, 256);
    if (cpu) {
      ConvertVertices(cpu, src, size, s.stride, s.offset, decl, stream);
      c.ring_frame = r->frames;
      c.ring_hash = hash;
      c.ring_hashed = hashing;
      c.ring_ref = ref;
      return ref;
    }
    // Ring full: fall back to the cached buffer (re-checked below).
  }
  // A static buffer is re-checked every 4th frame (buffers the game rewrites
  // turn dynamic after a few changes, then are checked at every use).
  if (c.resource && r->frames - c.checked_frame < 4 && !NoCache()) return c.resource->at(0);
  const uint64_t hash = XXH3_64bits(src, size);
  g_hash_vb_static += size;
  c.checked_frame = r->frames;
  if (c.resource && c.hash == hash) return c.resource->at(0);
  if (c.resource) {
    Retire(r, std::move(c.resource));
    c.resource.reset();
    if (++c.changes >= kDynamicAfterChanges && size <= kMaxDynamicSize && !c.dynamic) {
      c.dynamic = true;
      return VertexBuffer(r, object, stream, s, decl, out_size);
    }
  }
  c.resource = CreateBuffer(r, size);
  if (!c.resource) return {};
  c.resource->setName(fmt::format("vertex buffer {:08X} size {}", address, size));
  c.hash = hash;
  c.size = size;
  auto* dst = static_cast<uint8_t*>(c.resource->map());
  ConvertVertices(dst, src, size, s.stride, s.offset, decl, stream);  // 8in32 (all this game's)
  c.resource->unmap();
  return c.resource->at(0);
}

struct PipelineKey {
  uint64_t vs, ps;
  uint8_t vs_variant, ps_variant, topology;
  uint8_t rt_format;  // RenderFormat of the render target
  uint32_t depth, blend, colour_mask, cull, stencil_ref_mask;
  uint32_t layout_hash;
  float bias_scale, bias_offset;  // polygon offset (0 when off)
};

// A shader's compiled form for this device (made at its first use).
plume::RenderShader* Compiled(Renderer* r, const std::vector<uint8_t>& code,
                              std::unique_ptr<plume::RenderShader>& compiled) {
  if (!compiled && !code.empty())
    compiled = r->device->createShader(code.data(), code.size(), "main", backend::ShaderFormat());
  return compiled.get();
}

plume::RenderShader* Compiled(Renderer* r, Shader* s, int variant) {
  if (s->code[variant].empty()) variant = 0;
  return Compiled(r, s->code[variant], s->compiled[variant]);
}

void NotePipeline(const PipelineKey& key, uint64_t h, uint32_t layout_base_hash,
                  const std::vector<plume::RenderInputElement>& layout, const plume::RenderInputSlot* slots,
                  uint32_t slot_count);
std::unique_ptr<plume::RenderPipeline> TakePrebuilt(uint64_t h);
std::unique_ptr<plume::RenderPipeline> CreatePipeline(Renderer* r, const PipelineKey& key, plume::RenderShader* vs,
                                                      plume::RenderShader* ps, bool has_ps,
                                                      const plume::RenderInputElement* layout,
                                                      uint32_t layout_count, const plume::RenderInputSlot* slots,
                                                      uint32_t slot_count, bool render_thread);

const plume::RenderPipeline* Pipeline(Renderer* r, Shader* vs, int vs_variant, Shader* ps,
                                      int ps_variant, const std::vector<plume::RenderInputElement>& layout,
                                      const plume::RenderInputSlot* slots, uint32_t slot_count,
                                      uint32_t layout_hash, uint32_t layout_base_hash,
                                      plume::RenderPrimitiveTopology topology, RenderFormat rt_format) {
  PipelineKey key = {};
  key.rt_format = uint8_t(rt_format);
  key.vs = vs->hash;
  key.ps = ps ? ps->hash : 0;
  key.vs_variant = uint8_t(vs_variant);
  key.ps_variant = uint8_t(ps_variant);
  key.topology = uint8_t(topology);
  key.depth = Reg(RB_DEPTHCONTROL);
  key.blend = Reg(RB_BLENDCONTROL0);
  key.colour_mask = Reg(RB_COLOR_MASK) & 0xF;
  key.cull = Reg(PA_SU_SC_MODE_CNTL) & 0x7;
  key.stencil_ref_mask = Reg(RB_STENCILREFMASK) & 0xFFFF00;  // masks (ref is dynamic)
  key.layout_hash = layout_hash;
  // Polygon offset (PA_SU_SC_MODE_CNTL bit 11 front / 12 back enable): the
  // front values (the game culls or uses the same for both).
  if (Reg(PA_SU_SC_MODE_CNTL) & (3u << 11)) {
    key.bias_scale = RegFloat(PA_SU_POLY_OFFSET_FRONT_SCALE);
    key.bias_offset = RegFloat(PA_SU_POLY_OFFSET_FRONT_SCALE + 1);
  }
  const uint64_t h = XXH3_64bits(&key, sizeof(key));
  auto it = r->pipelines.find(h);
  if (it != r->pipelines.end()) return it->second.get();
  // Built ahead (the known pipelines, in the menus)?
  if (std::unique_ptr<plume::RenderPipeline> built = TakePrebuilt(h)) {
    return (r->pipelines[h] = std::move(built)).get();
  }
  NotePipeline(key, h, layout_base_hash, layout, slots, slot_count);

  plume::RenderShader* vs_compiled = Compiled(r, vs, vs_variant);
  plume::RenderShader* ps_compiled = nullptr;
  // SVR2011_NATIVE_DEBUG_PS=<name> + SVR2011_NATIVE_DEBUG_PS_FOR=<hash>,...:
  // those pixel shaders are replaced by <shader dir>/<name>.ps<extension>.
  static const std::pair<std::vector<uint8_t>, std::string> debug_override = [] {
    std::pair<std::vector<uint8_t>, std::string> o;
    char* e = nullptr;
    size_t n = 0;
    if (_dupenv_s(&e, &n, "SVR2011_NATIVE_DEBUG_PS") == 0 && e) {
      o.first = ReadShader(std::string(e) + ".ps");
      free(e);
    }
    if (_dupenv_s(&e, &n, "SVR2011_NATIVE_DEBUG_PS_FOR") == 0 && e) {
      o.second = e;
      free(e);
    }
    return o;
  }();
  static std::unique_ptr<plume::RenderShader> debug_solid_shader, debug_override_shader;
  char ps_name[20];
  std::snprintf(ps_name, sizeof(ps_name), "%016llX", static_cast<unsigned long long>(key.ps));
  if (g_debug_solid && !g_debug_ps.empty()) {
    ps_compiled = Compiled(r, g_debug_ps, debug_solid_shader);
  } else if (ps && !debug_override.first.empty() &&
             debug_override.second.find(ps_name) != std::string::npos) {
    ps_compiled = Compiled(r, debug_override.first, debug_override_shader);
  } else if (ps) {
    ps_compiled = Compiled(r, ps, ps_variant);
  }
  std::unique_ptr<plume::RenderPipeline> pso =
      CreatePipeline(r, key, vs_compiled, ps_compiled, ps != nullptr, layout.data(), uint32_t(layout.size()),
                     slots, slot_count, true);
  return (r->pipelines[h] = std::move(pso)).get();
}

// A pipeline from its key (no draw state is read: the background builder
// makes the known ones with it too). `render_thread`: logged, timed.
std::unique_ptr<plume::RenderPipeline> CreatePipeline(Renderer* r, const PipelineKey& key, plume::RenderShader* vs,
                                                      plume::RenderShader* ps, bool has_ps,
                                                      const plume::RenderInputElement* layout,
                                                      uint32_t layout_count, const plume::RenderInputSlot* slots,
                                                      uint32_t slot_count, bool render_thread) {
  const auto topology = plume::RenderPrimitiveTopology(key.topology);
  const auto rt_format = RenderFormat(key.rt_format);
  plume::RenderGraphicsPipelineDesc d;
  d.pipelineLayout = r->layout.get();
  d.vertexShader = vs;
  d.pixelShader = ps;
  // Blend (render target 0).
  const uint32_t bc = key.blend;
  plume::RenderBlendDesc& bt = d.renderTargetBlend[0];
  bt.srcBlend = Blend(bc & 0x1F);
  bt.blendOp = BlendOp((bc >> 5) & 7);
  bt.dstBlend = Blend((bc >> 8) & 0x1F);
  bt.srcBlendAlpha = BlendAlpha((bc >> 16) & 0x1F);
  bt.blendOpAlpha = BlendOp((bc >> 21) & 7);
  bt.dstBlendAlpha = BlendAlpha((bc >> 24) & 0x1F);
  using B = plume::RenderBlend;
  using O = plume::RenderBlendOperation;
  bt.blendEnabled = !(bt.srcBlend == B::ONE && bt.dstBlend == B::ZERO && bt.blendOp == O::ADD &&
                      bt.srcBlendAlpha == B::ONE && bt.dstBlendAlpha == B::ZERO &&
                      bt.blendOpAlpha == O::ADD);
  bt.renderTargetWriteMask = uint8_t(key.colour_mask);
  // Rasterizer.
  const bool cull_front = key.cull & 1, cull_back = key.cull & 2, front_cw = key.cull & 4;
  d.cullMode = cull_front ? plume::RenderCullMode::FRONT
               : cull_back ? plume::RenderCullMode::BACK
                           : plume::RenderCullMode::NONE;
  d.frontFace = front_cw ? plume::RenderFrontFace::CLOCKWISE : plume::RenderFrontFace::COUNTER_CLOCKWISE;
  d.depthClipEnabled = true;
  // Xenos offsets are in depth units of the 24-bit buffer and slopes in 1/16
  // (as Xenia converts them). (D32F's unit is 2^(exponent - 23): the same
  // 2^-24 at depths 0.5..1, where scenes are; nearer, a smaller offset.)
  d.depthBias = int32_t(std::lround(double(key.bias_offset) * double(1 << 24)));
  d.slopeScaledDepthBias = key.bias_scale * (1.0f / 16.0f);
  // Depth / stencil.
  const uint32_t dc = key.depth;
  d.depthEnabled = (dc >> 1) & 1;
  d.depthWriteEnabled = (dc >> 2) & 1;
  d.depthFunction = Compare((dc >> 4) & 7);
  d.stencilEnabled = dc & 1;
  d.stencilReadMask = uint8_t(key.stencil_ref_mask >> 8);
  d.stencilWriteMask = uint8_t(key.stencil_ref_mask >> 16);
  d.stencilFrontFace.failOp = StencilOp((dc >> 11) & 7);
  d.stencilFrontFace.depthFailOp = StencilOp((dc >> 17) & 7);
  d.stencilFrontFace.passOp = StencilOp((dc >> 14) & 7);
  d.stencilFrontFace.compareFunction = Compare((dc >> 8) & 7);
  if ((dc >> 7) & 1) {
    d.stencilBackFace.failOp = StencilOp((dc >> 23) & 7);
    d.stencilBackFace.depthFailOp = StencilOp((dc >> 29) & 7);
    d.stencilBackFace.passOp = StencilOp((dc >> 26) & 7);
    d.stencilBackFace.compareFunction = Compare((dc >> 20) & 7);
  } else {
    d.stencilBackFace = d.stencilFrontFace;
  }
  d.dynamicStencilReferenceEnabled = true;
  d.dynamicBlendFactorEnabled = true;
  if (g_no_depth) {
    d.depthEnabled = false;
    d.stencilEnabled = false;
  }
  if (g_no_blend) {
    bt.blendEnabled = false;
    bt.renderTargetWriteMask = uint8_t(plume::RenderColorWriteEnable::ALL);
  }
  if (g_debug_solid_state) {
    bt.blendEnabled = false;
    bt.renderTargetWriteMask = uint8_t(plume::RenderColorWriteEnable::ALL);
    d.cullMode = plume::RenderCullMode::NONE;
    d.depthEnabled = false;
    d.stencilEnabled = false;
  }
  d.inputElements = layout;
  d.inputElementsCount = layout_count;
  d.inputSlots = slots;
  d.inputSlotsCount = slot_count;
  d.primitiveTopology = topology;
  d.renderTargetCount = 1;
  d.renderTargetFormat[0] = rt_format;
  d.depthTargetFormat = backend::DepthFormat();
  // Logged before it is built: a GPU driver that crashes compiling it (seen
  // under Proton) leaves this as the log's last pipeline.
  if (render_thread) REXLOG_INFO("native renderer: pipeline {} vs {:016X}.{} ps {:016X}.{} rt {} blend {:08X}{} mask {:X} "
              "depth {:08X} cull {} bias {}/{} topology {}",
              r->pipelines.size(), key.vs, key.vs_variant, key.ps, key.ps_variant, int(rt_format),
              key.blend, bt.blendEnabled ? " on" : "", key.colour_mask, key.depth, key.cull,
              key.bias_offset, key.bias_scale, int(topology));
  std::unique_ptr<plume::RenderPipeline> pso;
  const auto build_start = std::chrono::steady_clock::now();
  if (d.vertexShader && (d.pixelShader || !has_ps)) pso = r->device->createGraphicsPipeline(d);
  if (pso && !backend::PipelineCreated(pso.get())) pso.reset();
  g_pipeline_cache_dirty = true;
  g_last_pipeline_build = std::chrono::steady_clock::now().time_since_epoch().count();
  if (render_thread) {
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - build_start).count();
    g_pipeline_ms += ms;
    if (ms >= 20.0) REXLOG_INFO("native renderer: pipeline {} took {:.0f} ms", r->pipelines.size(), ms);
  }
  if (!pso && render_thread) {
    REXLOG_WARN("native renderer: pipeline creation failed (vs {:016X} ps {:016X})", key.vs,
                key.ps);
  }
  return pso;
}

// ---------------------------------------------------------------------------
// known pipelines: built ahead, in the menus
//
// A pipeline is compiled the first time the game draws with its state - in
// the middle of a scene, a hitch on slow CPUs and drivers. So every pipeline
// the renderer builds is noted (its key, vertex layout and slot strides:
// what it takes to build it again without the game's draw state) in
// UserData\cache\native_pipelines.list, beside the shipped list
// (native_shaders\pipelines.list). At start a background thread builds all
// the known ones at low priority while no match, entrance or cutscene is on
// (it waits in them); the render thread takes them from it instead of
// compiling them. They go into the pipeline cache too (D3D12 library, Vulkan
// cache), so on later starts they only load.

struct PipelineRecord {
  PipelineKey key;  // (layout_hash: the layout's own; Vulkan adds the strides)
  std::vector<std::string> names;
  std::vector<plume::RenderInputElement> layout;  // (semantic names point into names)
  uint32_t strides[16] = {};
};

struct PrebuiltPipelines {
  std::mutex mutex;
  std::condition_variable changed;
  std::unordered_map<uint64_t, std::unique_ptr<plume::RenderPipeline>> ready;  // built, not taken yet
  std::unordered_set<uint64_t> claimed;  // the render thread builds these itself
  uint64_t busy = 0;                     // the one being built now
  std::unordered_set<uint64_t> known;    // listed (render thread)
  std::ofstream list;                    // the player's list, appended to (render thread)
  std::atomic<uint32_t> total{0}, done{0};
  std::atomic<bool> running{false};
} g_prebuilt;

// The key's hash (the pipelines' map key) for this API: Vulkan pipelines
// have the strides of the slots they use built in.
uint64_t RecordHash(PipelineRecord& rec) {
  PipelineKey key = rec.key;
  if (backend::ActiveApi() == backend::Api::kVulkan) {
    for (const auto& e : rec.layout) key.layout_hash = key.layout_hash * 31 + rec.strides[e.slotIndex & 15] * 977;
  }
  return XXH3_64bits(&key, sizeof(key));
}

uint32_t FloatBits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

float BitsFloat(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

// One line: the key, the 16 strides, then the elements
// (name index location format slot offset).
std::string FormatRecord(const PipelineKey& k, uint32_t layout_base_hash,
                         const std::vector<plume::RenderInputElement>& layout, const plume::RenderInputSlot* slots,
                         uint32_t slot_count) {
  std::string s = fmt::format("{:016X} {} {:016X} {} {} {} {:08X} {:08X} {:X} {:X} {:X} {:08X} {:08X} {:08X} |", k.vs,
                              k.vs_variant, k.ps, k.ps_variant, k.topology, k.rt_format, k.depth, k.blend,
                              k.colour_mask, k.cull, k.stencil_ref_mask, layout_base_hash, FloatBits(k.bias_scale),
                              FloatBits(k.bias_offset));
  for (uint32_t i = 0; i < 16; ++i) s += fmt::format(" {}", i < slot_count ? slots[i].stride : 0);
  s += " |";
  for (const auto& e : layout) {
    s += fmt::format(" {} {} {} {} {} {}", e.semanticName, e.semanticIndex, e.location, int(e.format), e.slotIndex,
                     e.alignedByteOffset);
  }
  return s;
}

bool ParseRecord(const std::string& line, PipelineRecord& rec) {
  const size_t bar1 = line.find('|'), bar2 = bar1 == std::string::npos ? bar1 : line.find('|', bar1 + 1);
  if (bar2 == std::string::npos) return false;
  std::istringstream head(line.substr(0, bar1)), strides(line.substr(bar1 + 1, bar2 - bar1 - 1)),
      elements(line.substr(bar2 + 1));
  PipelineKey& k = rec.key;
  k = {};
  uint32_t vsv, psv, topology, rt, scale, offset;
  if (!(head >> std::hex >> k.vs >> std::dec >> vsv >> std::hex >> k.ps >> std::dec >> psv >> topology >> rt >>
        std::hex >> k.depth >> k.blend >> k.colour_mask >> k.cull >> k.stencil_ref_mask >> k.layout_hash >> scale >>
        offset)) {
    return false;
  }
  k.vs_variant = uint8_t(vsv), k.ps_variant = uint8_t(psv), k.topology = uint8_t(topology), k.rt_format = uint8_t(rt);
  k.bias_scale = BitsFloat(scale), k.bias_offset = BitsFloat(offset);
  for (uint32_t i = 0; i < 16; ++i) {
    if (!(strides >> rec.strides[i])) return false;
  }
  std::string name;
  uint32_t index, location, format, slot, element_offset;
  while (elements >> name >> index >> location >> format >> slot >> element_offset) {
    rec.names.push_back(name);
    plume::RenderInputElement e;
    e.semanticIndex = index;
    e.location = location;
    e.format = RenderFormat(format);
    e.slotIndex = slot;
    e.alignedByteOffset = element_offset;
    rec.layout.push_back(e);
  }
  for (size_t i = 0; i < rec.layout.size(); ++i) rec.layout[i].semanticName = rec.names[i].c_str();
  return true;
}

std::filesystem::path PlayerPipelineList() { return PipelineCacheFile().parent_path() / "native_pipelines.list"; }

// The render thread is about to build a pipeline itself: claimed (the
// builder skips it), and listed for next time if it's new.
void NotePipeline(const PipelineKey& key, uint64_t h, uint32_t layout_base_hash,
                  const std::vector<plume::RenderInputElement>& layout, const plume::RenderInputSlot* slots,
                  uint32_t slot_count) {
  {
    std::lock_guard lock(g_prebuilt.mutex);
    g_prebuilt.claimed.insert(h);
  }
  if (!g_prebuilt.known.insert(h).second) return;
  if (!g_prebuilt.list.is_open()) {
    std::error_code ec;
    std::filesystem::create_directories(PlayerPipelineList().parent_path(), ec);
    g_prebuilt.list.open(PlayerPipelineList(), std::ios::app);
  }
  g_prebuilt.list << FormatRecord(key, layout_base_hash, layout, slots, slot_count) << '\n';
  g_prebuilt.list.flush();
}

// A pipeline the builder made (waiting if it's building this one now).
std::unique_ptr<plume::RenderPipeline> TakePrebuilt(uint64_t h) {
  std::unique_lock lock(g_prebuilt.mutex);
  g_prebuilt.changed.wait(lock, [h] { return g_prebuilt.busy != h; });
  auto it = g_prebuilt.ready.find(h);
  if (it == g_prebuilt.ready.end()) return nullptr;
  std::unique_ptr<plume::RenderPipeline> p = std::move(it->second);
  g_prebuilt.ready.erase(it);
  return p;
}

void PrebuildPipelines(Renderer* r, std::vector<PipelineRecord> records) {
#if defined(_WIN32)
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#else
  setpriority(PRIO_PROCESS, 0, 10);
#endif
  rex::thread::set_current_thread_name("native pipelines");
  const auto start = std::chrono::steady_clock::now();
  // The builder's own copies of the shaders (files read and compiled here,
  // not on the render thread).
  std::unordered_map<uint64_t, std::unique_ptr<Shader>> shaders;
  auto shader = [&](uint64_t hash, bool pixel) -> Shader* {
    std::unique_ptr<Shader>& s = shaders[hash * 2 + (pixel ? 1 : 0)];
    if (!s) {
      s = std::make_unique<Shader>();
      s->hash = hash;
      s->pixel = pixel;
      char name[64];
      std::snprintf(name, sizeof(name), "%016llX.%s", static_cast<unsigned long long>(hash), pixel ? "ps" : "vs");
      if (ShaderExists(name)) {
        LoadShader(*s);
      } else {
        s->loaded = s->missing = true;  // (a list from an older version)
      }
    }
    return s->missing ? nullptr : s.get();
  };
  uint32_t built = 0, waited_ms = 0;
  // Debug: SVR2011_PREBUILD_DELAY_MS=<ms> - a pause before each (a slow PC).
  const uint32_t delay_ms = [] {
    char* v = nullptr;
    size_t n = 0;
    uint32_t ms = 0;
    if (_dupenv_s(&v, &n, "SVR2011_PREBUILD_DELAY_MS") == 0 && v) {
      ms = uint32_t(std::strtoul(v, nullptr, 10));
      free(v);
    }
    return ms;
  }();
  for (PipelineRecord& rec : records) {
    if (delay_ms) std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
    // Not while a match, entrance or cutscene is on: the game needs the CPU.
    while (g_match_scene.load() && !g_failed) {
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      waited_ms += 250;
    }
    if (g_failed || !REXCVAR_GET(native_prepare_pipelines)) break;  // (turned off in game)
    const uint64_t h = RecordHash(rec);
    {
      std::lock_guard lock(g_prebuilt.mutex);
      if (g_prebuilt.claimed.count(h) || g_prebuilt.ready.count(h)) {
        ++g_prebuilt.done;
        continue;
      }
      g_prebuilt.busy = h;
    }
    std::unique_ptr<plume::RenderPipeline> pso;
    Shader* vs = shader(rec.key.vs, false);
    Shader* ps = rec.key.ps ? shader(rec.key.ps, true) : nullptr;
    if (vs && (ps || !rec.key.ps)) {
      plume::RenderInputSlot slots[16];
      for (uint32_t i = 0; i < 16; ++i) slots[i] = plume::RenderInputSlot(i, rec.strides[i]);
      pso = CreatePipeline(r, rec.key, Compiled(r, vs, rec.key.vs_variant),
                           ps ? Compiled(r, ps, rec.key.ps_variant) : nullptr, ps != nullptr, rec.layout.data(),
                           uint32_t(rec.layout.size()), slots, 16, false);
    }
    {
      std::lock_guard lock(g_prebuilt.mutex);
      g_prebuilt.busy = 0;
      if (pso) g_prebuilt.ready[h] = std::move(pso), ++built;
    }
    g_prebuilt.changed.notify_all();
    ++g_prebuilt.done;
  }
  g_prebuilt.running = false;
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  REXLOG_INFO("native renderer: {} of {} known pipelines built ahead in {:.1f} s ({:.1f} s of it waiting for a "
              "scene to end)",
              built, records.size(), secs, waited_ms / 1000.0);
}

void StartPrebuildingPipelines(Renderer* r) {
  if (!REXCVAR_GET(native_prepare_pipelines) || g_debug_solid || g_no_depth || g_no_blend) return;
  if (backend::VulkanSingleThread()) return;
  std::vector<PipelineRecord> records;
  std::unordered_set<uint64_t> seen;
  // (the shipped list beside the exe even when the shaders come from elsewhere: dev runs)
  const std::filesystem::path shipped = rex::filesystem::GetExecutableFolder() / "native_shaders" / "pipelines.list";
  for (const std::filesystem::path& file : {shipped, PlayerPipelineList()}) {
    std::ifstream in(file);
    std::string line;
    uint32_t count = 0;
    while (std::getline(in, line)) {
      PipelineRecord rec;
      if (!ParseRecord(line, rec)) continue;
      const uint64_t h = RecordHash(rec);
      if (!seen.insert(h).second) continue;
      g_prebuilt.known.insert(h);
      records.push_back(std::move(rec));
      ++count;
    }
    if (count) REXLOG_INFO("native renderer: {} known pipelines in {}", count, file.string());
  }
  if (records.empty()) return;
  g_prebuilt.total = uint32_t(records.size());
  g_prebuilt.running = true;
  std::thread(PrebuildPipelines, r, std::move(records)).detach();
}

}  // namespace

bool PreparingPipelines(uint32_t* done, uint32_t* total, bool* paused) {
  if (!g_prebuilt.running.load()) return false;
  *done = g_prebuilt.done.load();
  *total = g_prebuilt.total.load();
  *paused = g_match_scene.load();
  return true;
}

namespace {

// Copies the shader constants from the device mirror, little-endian.
RenderBufferReference Constants(Renderer* r, uint32_t device_offset, uint32_t bytes) {
  auto [cpu, gpu] = Allocate(r, bytes);
  if (!cpu) return {};
  Swap32(cpu, Device() + device_offset, bytes);
  return gpu;
}

// Uploads float4 constants [first, first + bytes/16) of the GPU constant file.
// The device mirror holds them all (the XDK also writes it inline, with no
// hookable call), big-endian: byte-swapped 16 bytes at a time straight into
// the upload; the constants loaded from memory for this draw (so far only
// the shaders' literal c252-c255) take precedence.
// The free camera's F8 hold (free_cam.h) stops the world updates, and with them the game's write of the light's view x
// projection: the shadow map's draws read it from vertex constants c54-c57 (g_fm44ViewProj, the caster shader
// 58FF12DD), which the scene's draws then set to the camera's. Held, the shadow map's draws found c54-c57 zero - every
// caster at one depth, the whole picture lit: no real-time shadows in a held frame. So each running frame keeps those
// four constants as its first shadow map draw has them, and a held frame's shadow map draws get them back when they
// are zero. Nothing changes while the match runs.
void HeldShadowLight(const ColorTarget* color) {
  if (color->width != 1120 || color->height != 1120 || color->format != RenderFormat::R32_FLOAT) return;
  static uint8_t kept[64];
  static bool have = false;
  static uint64_t kept_frame = ~0ull;
  uint8_t* light = const_cast<uint8_t*>(Device()) + 0x780 + 16 * 54;  // (the device's mirror, big-endian: c54-c57)
  bool zero = true;
  for (int i = 0; i < 64 && zero; ++i) zero = light[i] == 0;
  if (!svr2011::FreeCamPaused()) {
    if (!zero && kept_frame != g_r->frames) std::memcpy(kept, light, 64), have = true, kept_frame = g_r->frames;
    return;
  }
  if (!zero || !have) return;
  std::memcpy(light, kept, 64);
  g_const_dirty[0] |= (1ull << (63 - 54 / 4)) | (1ull << (63 - 57 / 4));  // (blocks c52-c55, c56-c59)
}

RenderBufferReference GpuConstants(Renderer* r, uint32_t first, uint32_t bytes) {
  ConstTimer timer(g_ct_gpu_ns);
  const uint32_t count = bytes / 16;
  const uint8_t* mirror = Device() + 0x780 + 16 * first;
  bool loaded_here = false;
  for (uint32_t k = 0; k < g_loaded_draw_count; ++k)
    if (g_loaded_draw[k] >= first && g_loaded_draw[k] < first + count) loaded_here = true;
  const int stage = first ? 1 : 0;
  Renderer::ConstantUpload& last = r->constant_uploads[stage];
  uint8_t* shadow = g_const_shadow[stage];
  static const bool check = REXCVAR_GET(native_constant_check);
  uint64_t& dirty = g_const_dirty[stage];
  if (!loaded_here && !g_const_force[stage] && last.ref.ref && bytes == sizeof(g_const_shadow[0])) {
    bool changed = false;
    for (uint64_t m = dirty; m && !changed;) {
      const uint32_t block = uint32_t(__builtin_clzll(m));  // (bit 63 = block 0)
      m &= ~(1ull << (63 - block));
      changed = std::memcmp(mirror + 64 * block, shadow + 64 * block, 64) != 0;
      g_hash_const += 64;
    }
    if (!changed) {
      dirty = 0;
      if (check && std::memcmp(mirror, shadow, bytes) != 0 && g_const_stale++ < 16) {
        REXLOG_WARN("native renderer: {} constants changed without a flush (upload was stale)",
                    stage ? "pixel" : "vertex");
      } else {
        ++r->perf_const_reused;
        return last.ref;
      }
    }
  }
  // The copy for later comparisons: the written blocks (all when unknown).
  if (bytes == sizeof(g_const_shadow[0])) {
    if (g_const_force[stage] || dirty == ~0ull || check) {
      std::memcpy(shadow, mirror, bytes);
    } else {
      for (uint64_t m = dirty; m;) {
        const uint32_t block = uint32_t(__builtin_clzll(m));
        m &= ~(1ull << (63 - block));
        std::memcpy(shadow + 64 * block, mirror + 64 * block, 64);
      }
    }
  }
  dirty = 0;
  // (loaded constants overlay this draw's upload only: the next one re-uploads)
  g_const_force[stage] = loaded_here;
  auto [cpu, gpu] = Allocate(r, bytes);
  if (!cpu) return {};
  ++r->perf_const_uploads;
  last = {0, gpu};
  // (in-between frames: the vertex rows are put together in g_interp_vs_rows and copied up - the upload's memory is
  // not for reading back)
  uint8_t* const upload = cpu;
  if (first == 0 && bytes == kVertexConstantsBytes && r->interp && r->recording)
    cpu = reinterpret_cast<uint8_t*>(g_interp_vs_rows);
  Swap32(cpu, mirror, bytes);
  for (uint32_t k = 0; k < g_loaded_draw_count; ++k) {
    const uint32_t index = g_loaded_draw[k];
    if (index >= first && index < first + count)
      std::memcpy(cpu + 16 * (index - first), g_gpu_constants[index], 16);
  }
  // Debug: SVR2011_NATIVE_CONSTANT=<index 0-511>:<x>[,...] overrides a
  // constant's x (pixel constants are 256 + n).
  static const std::vector<std::pair<uint32_t, float>> overrides = [] {
    std::vector<std::pair<uint32_t, float>> v;
    char* e = nullptr;
    size_t n = 0;
    if (_dupenv_s(&e, &n, "SVR2011_NATIVE_CONSTANT") == 0 && e) {
      for (char* p = e; *p;) {
        const uint32_t index = std::strtoul(p, &p, 10);
        if (*p != ':') break;
        const float value = std::strtof(p + 1, &p);
        if (index < 512) v.emplace_back(index, value);
        if (*p == ',') ++p;
        else break;
      }
      free(e);
    }
    return v;
  }();
  for (const auto& [index, value] : overrides)
    if (index >= first && index < first + count) std::memcpy(cpu + 16 * (index - first), &value, 4);
  if (cpu != upload) std::memcpy(upload, cpu, bytes);
  return gpu;
}

textures::Context TextureContext(Renderer* r);

// Debug: SVR2011_NATIVE_BLANK_CYCLE=a,b,c,... binds the placeholder instead of
// the texture in fetch slot a, then b, ... for 10 s each (-1 = none); the
// window title shows the current one.
int BlankedSlot(Renderer* r) {
  static const std::vector<int> cycle = [] {
    std::vector<int> v;
    char* e = nullptr;
    size_t n = 0;
    if (_dupenv_s(&e, &n, "SVR2011_NATIVE_BLANK_CYCLE") == 0 && e) {
      for (char* p = e; *p;) {
        v.push_back(std::strtol(p, &p, 10));
        if (*p == ',') ++p;
        else break;
      }
      free(e);
    }
    return v;
  }();
  if (cycle.empty()) return -2;
  return cycle[(r->frames / 600) % cycle.size()];
}

// Slot tables: a texture's swizzle for the shaders (3 bits a component: 0-3
// xyzw, 4 zero, 5 one), from its view's component mapping.
constexpr uint32_t kIdentitySwizzle = 0x688;
uint32_t SlotSwizzle(Renderer* r, uint32_t index) {
#if defined(_WIN32)
  const auto* table = static_cast<const TableRecord*>(r->texture_sets[0].get());
  if (index >= table->entries.size() || !table->entries[index].view) return kIdentitySwizzle;
  const plume::RenderComponentMapping& m =
      static_cast<const plume::D3D11TextureView*>(table->entries[index].view)->desc.componentMapping;
  const plume::RenderSwizzle c[4] = {m.r, m.g, m.b, m.a};
  uint32_t code = 0;
  for (uint32_t i = 0; i < 4; ++i) {
    uint32_t v = i;
    switch (c[i]) {
      case plume::RenderSwizzle::ZERO: v = 4; break;
      case plume::RenderSwizzle::ONE: v = 5; break;
      case plume::RenderSwizzle::R: v = 0; break;
      case plume::RenderSwizzle::G: v = 1; break;
      case plume::RenderSwizzle::B: v = 2; break;
      case plume::RenderSwizzle::A: v = 3; break;
      default: break;  // (IDENTITY)
    }
    code |= v << (3 * i);
  }
  return code;
#else
  return kIdentitySwizzle;
#endif
}

// Each shader stage's fetch slots' last answers (SharedConstants): most draws sample what the draw before them did
// in the same slot (80% of the lookups in a 6-man match), and while the frame and textures::Generation stay the same
// fetch constants get the same texture and sampler - the lookups (a key hash, two maps, the recheck rules) are
// skipped. Debug: SVR2011_NATIVE_NO_SLOT_MEMO=1 looks every one up.
struct SlotMemo {
  uint32_t fetch[6] = {};
  uint32_t dimension = UINT32_MAX;
  uint64_t frame = ~0ull, generation = 0;
  uint32_t srv = UINT32_MAX, sampler = UINT32_MAX;  // (sampler: UINT32_MAX until asked)
};
SlotMemo g_slot_memo[2][32];
const bool g_slot_memo_on = std::getenv("SVR2011_NATIVE_NO_SLOT_MEMO") == nullptr;

// `ndc`: g_NdcScale (x, y) and g_HalfPixelOffset (the NDC offset, z, w).
RenderBufferReference SharedConstants(Renderer* r, bool alpha_test, const Shader* vs,
                                      const Shader* ps, const float ndc[4]) {
  ConstTimer timer(g_ct_shared_ns);
  ++g_ct_draws;
  auto [cpu, gpu] = Allocate(r, kSharedConstantsBytes);
  if (!cpu) return {};
  auto* u = reinterpret_cast<uint32_t*>(cpu);
  std::memset(cpu, 0, kSharedConstantsBytes);
  // Compact tables: the draw's textures and samplers get places in its own
  // sets (the indices below are those places; unused slots read place 0).
  const bool compact = backend::CompactTables();
  // Slot tables (Direct3D 11): each slot's texture and sampler at its own
  // place, and where the indices would be, its swizzle (D3D11 views have none).
  const bool slots = SlotTables();
  uint32_t places[2][kSlotTextures], used[3] = {}, samplers = 0;
  if (compact || slots) std::fill(&places[0][0], &places[0][0] + 2 * kSlotTextures, UINT32_MAX);
  if (slots) std::fill(u, u + 24 * 4, kIdentitySwizzle);
  // g_ResourceIndices[32] (uint4): 2D, 3D, cube, sampler blocks of 8 x uint4.
  for (uint32_t slot = 0; slot < 32 && !compact && !slots; ++slot) {
    u[(0 * 8 + slot / 4) * 4 + slot % 4] = 0;  // placeholder 2D
    u[(1 * 8 + slot / 4) * 4 + slot % 4] = 1;  // placeholder 3D
    u[(2 * 8 + slot / 4) * 4 + slot % 4] = 2;  // placeholder cube
    u[(3 * 8 + slot / 4) * 4 + slot % 4] = 0;  // linear wrap
  }
  // The textures the shaders sample, from the fetch constants.
  const textures::Context& ctx = r->texture_context;
  {
  ConstTimer tex_timer(g_ct_tex_ns);
  for (const Shader* s : {vs, ps}) {
    for (const auto& [slot, dimension] : s->textures) {
      ++g_ct_textures;
      const uint8_t* f = Device() + guest::RegisterOffset(0x4800) + slot * 24;
      uint32_t fetch[6];
      for (int k = 0; k < 6; ++k) fetch[k] = Be32(f + 4 * k);
      if (g_const_times) {
        uint32_t* lf = g_ct_last_fetch[s == ps ? 1 : 0][slot & 31];
        if (!std::memcmp(lf, fetch, sizeof(fetch))) ++g_ct_tex_same;
        std::memcpy(lf, fetch, sizeof(fetch));
      }
      {
        // debug: SVR2011_NATIVE_BLANK_CYCLE slot gets the placeholder, or with
        // SVR2011_NATIVE_CYCLE_ALPHA=1 its alpha forced to 1 (=2: every other
        // slot's alpha forced to 1)
        static const int alpha_mode = [] {
          char* e = nullptr;
          size_t n = 0;
          int m = 0;
          if (_dupenv_s(&e, &n, "SVR2011_NATIVE_CYCLE_ALPHA") == 0 && e) {
            m = std::atoi(e);
            free(e);
          }
          return m;
        }();
        const int blanked = BlankedSlot(r);
        if (blanked != -2) {
          const bool hit = int(slot) == blanked;
          if (alpha_mode == 0 && hit) continue;
          if ((alpha_mode == 1 && hit) || (alpha_mode == 2 && !hit))
            fetch[3] = (fetch[3] & ~(7u << 10)) | (5u << 10);
        }
      }
      SlotMemo& memo = g_slot_memo[s == ps ? 1 : 0][slot & 31];
      uint32_t srv;
      if (g_slot_memo_on && memo.frame == ctx.frame && memo.dimension == dimension &&
          memo.generation == textures::Generation() && !std::memcmp(memo.fetch, fetch, sizeof(fetch))) {
        srv = memo.srv;
        ++g_ct_memo_hits;
      } else {
        srv = textures::Texture(ctx, fetch, dimension);
        std::memcpy(memo.fetch, fetch, sizeof(fetch));
        memo.dimension = dimension;
        memo.frame = ctx.frame;
        memo.generation = textures::Generation();  // (after the lookup: its own upload counted)
        memo.srv = srv;
        memo.sampler = UINT32_MAX;
      }
      auto sampler_of = [&] {
        if (memo.sampler == UINT32_MAX) memo.sampler = textures::Sampler(ctx, fetch);
        return memo.sampler;
      };
      if (slots) {
        if (dimension > 2 || slot >= kSlotCount[dimension] || srv == UINT32_MAX) continue;
        const uint32_t index = r->texture_base[dimension] + srv;
        places[0][kSlotFirst[dimension] + slot] = index;
        u[(dimension * 8 + slot / 4) * 4 + slot % 4] = SlotSwizzle(r, index);
        places[1][SlotSampler(slot) & 15] = sampler_of();
        continue;
      }
      if (compact) {
        if (dimension > 2 || used[dimension] >= kCompactPlaces[dimension]) {
          static bool warned = false;
          if (!warned) REXLOG_WARN("native renderer: a draw has more textures than the compact tables hold");
          warned = true;
          continue;
        }
        const uint32_t place = used[dimension]++;
        places[0][kCompactFirst[dimension] + place] =
            srv == UINT32_MAX ? UINT32_MAX : r->texture_base[dimension] + srv;
        u[(dimension * 8 + slot / 4) * 4 + slot % 4] = place;
        if (srv == UINT32_MAX) continue;
        const uint32_t sampler = sampler_of();
        uint32_t s = 0;
        while (s < samplers && places[1][s] != sampler) ++s;  // (shared)
        if (s == samplers && samplers < kCompactSamplers) places[1][samplers++] = sampler;
        u[(3 * 8 + slot / 4) * 4 + slot % 4] = s < kCompactSamplers ? s : 0;
        continue;
      }
      if (srv == UINT32_MAX) continue;
      u[(dimension * 8 + slot / 4) * 4 + slot % 4] = srv;
      u[(3 * 8 + slot / 4) * 4 + slot % 4] = sampler_of();
    }
  }
  }
  if (compact || slots) {
    ConstTimer sets_timer(g_ct_sets_ns);
    r->draw_sets[0] = CompactSet(r, 0, places[0]);
    r->draw_sets[1] = CompactSet(r, 1, places[1]);
  }
  // c32: g_Booleans (vertex b0-b31), g_SwappedTexcoords, g_HalfPixelOffset;
  // c33: g_AlphaThreshold, g_NdcScale, g_PsBooleans (pixel b0-b31, the
  // register file's bools 128-159).
  const uint8_t* bools = Device() + guest::RegisterOffset(0x4900);
  u[32 * 4 + 0] = Be32(bools);
  u[33 * 4 + 3] = Be32(bools + 16);
  u[32 * 4 + 1] = 0;  // vertex data is converted per element: no swapped texcoords
  std::memcpy(&u[32 * 4 + 2], ndc + 2, 8);  // g_HalfPixelOffset (the NDC offset)
  std::memcpy(&u[33 * 4 + 1], ndc, 8);      // g_NdcScale
  const float threshold = alpha_test ? RegFloat(RB_ALPHA_REF) : 0.0f;
  std::memcpy(&u[33 * 4 + 0], &threshold, 4);
  return gpu;
}

// Binds the draw's constants (vertex, pixel, shared, own; null: none) - root
// CBVs on D3D12; on Vulkan their offsets in this frame's upload ring (bound
// as set 2) in the push constants. The pipeline layout must be set.
void BindConstants(Renderer* r, const RenderBufferReference constants[4]) {
  if (backend::ActiveApi() == backend::Api::kVulkan) {
    const plume::RenderBuffer* ring = r->rings[r->back_index].buffer.get();
    uint32_t offsets[4];
    for (int i = 0; i < 4; ++i) {
      offsets[i] = constants[i].ref == ring ? uint32_t(constants[i].offset) : 0;
      if (constants[i].ref && constants[i].ref != ring) {
        static bool warned = false;
        if (!warned) REXLOG_ERROR("native renderer: constants outside the frame's upload ring (not readable on Vulkan)");
        warned = true;
      }
    }
    r->list->setGraphicsPushConstants(0, offsets, 0, sizeof(offsets));
    // (compact tables: the vertex, pixel and shared constants as uniform buffers)
    if (backend::CompactTables())
      r->list->setGraphicsDescriptorSetDynamic(r->constant_sets[r->back_index].get(), 2, offsets, 3);
    return;
  }
  for (uint32_t i = 0; i < 4; ++i)
    if (constants[i].ref) r->list->setGraphicsRootDescriptor(constants[i], i);
}

// At every draw (drawn or not): constants set through the mirror have reached
// the GPU; blocks loaded from memory for this draw take precedence.
// The XDK also writes constants into the mirror inline (no hookable call),
// so the whole mirror is taken at every draw; blocks loaded from memory for
// the draw (so far only the shaders' literal c252-c255) take precedence.
void ApplyPendingConstants() {
  std::memcpy(g_loaded_draw, g_loaded_pending, g_loaded_pending_count * sizeof(uint16_t));
  g_loaded_draw_count = g_loaded_pending_count;
  for (uint32_t k = 0; k < g_loaded_pending_count; ++k) g_constants_loaded[g_loaded_pending[k]] = false;
  g_loaded_pending_count = 0;
}

// A vertex shader's input layout for the current vertex declaration.
struct InputLayout {
  std::vector<Element> decl;
  std::vector<plume::RenderInputElement> layout;
  std::vector<std::string> names;  // (the layout's semantic names point here)
  bool packed_normals = false, uses_zero_stream = false;
  uint32_t hash = 0;  // (of the layout; strides are added per draw)
};
std::unordered_map<uint64_t, InputLayout> g_input_layouts;

const InputLayout& GetInputLayout(const Shader* vs) {
  // Keyed by the shader's contents and the declaration's elements (a
  // declaration object's address may be reused for another).
  uint64_t key = vs->hash * 0x9E3779B97F4A7C15ull;
  if (const uint32_t d = Be32(Device() + guest::kDeviceVertexDeclaration)) {
    const uint8_t* p = Virtual(d);
    const uint32_t n = std::min<uint32_t>(Be32(p + 0x18), 16);
    key ^= XXH3_64bits(p + 0x34, 12 * n) + n;
  }
  auto [it, inserted] = g_input_layouts.try_emplace(key);
  InputLayout& il = it->second;
  if (!inserted) return il;
  il.decl = Declaration();
  const std::vector<Element>& decl = il.decl;
  il.names.reserve(vs->inputs.size());
  for (const ShaderInput& in : vs->inputs) il.names.push_back(in.semantic);
  std::vector<plume::RenderInputElement>& layout = il.layout;
  for (size_t k = 0; k < vs->inputs.size(); ++k) {
    const ShaderInput& in = vs->inputs[k];
    plume::RenderInputElement e;
    e.semanticName = il.names[k].c_str();
    e.semanticIndex = in.index;
    e.location = in.location >= 0 ? uint32_t(in.location) : uint32_t(layout.size());
    const Element* found = nullptr;
    for (const Element& el : decl) {
      if (el.usage < std::size(kUsageNames) && in.semantic == kUsageNames[el.usage] &&
          el.index == in.index) {
        found = &el;
        break;
      }
    }
    RenderFormat fmt = found ? VertexFormat(found->type, in.is_uint) : RenderFormat::UNKNOWN;
    if (found && !SwizzleSupported(found->type)) {
      static std::unordered_map<uint32_t, bool> logged;
      if (logged.emplace(found->type, true).second)
        REXLOG_WARN("native renderer: vertex type {:08X} has an unsupported swizzle", found->type);
    }
    if (found && fmt != RenderFormat::UNKNOWN && found->stream < 15) {
      e.format = fmt;
      e.slotIndex = found->stream;
      e.alignedByteOffset = found->offset;
      if (in.semantic == "NORMAL" && (found->type & 0x3F) == 17) il.packed_normals = true;
    } else {
      e.format = in.is_uint ? RenderFormat::R32G32B32A32_UINT : RenderFormat::R32G32B32A32_FLOAT;
      e.slotIndex = 15;  // zero stream
      e.alignedByteOffset = 0;
      il.uses_zero_stream = true;
    }
    layout.push_back(e);
  }
  for (const auto& e : layout) {
    il.hash = il.hash * 31 + uint32_t(e.format) * 7 + e.slotIndex * 131 + e.alignedByteOffset * 17 +
              e.semanticIndex;
  }
  return il;
}

// Whether a draw's positions are flat 2D in the target's pixels (a HUD
// sprite: x, y within the target, one depth in 0..1), from its first 64
// vertices (float positions only; a DrawPrimitiveUP's or its vertex
// buffer's). `full`: they cover the whole target (a fade).
bool FlatPixels(const std::vector<Element>& decl, const PendingUP* up, bool indexed, uint32_t start,
                uint32_t count, int32_t base_vertex, float tw, float th, bool* full) {
  for (const Element& el : decl) {
    if (el.usage != 0 || el.index != 0) continue;
    const RenderFormat f = VertexFormat(el.type, false);
    const int comps = f == RenderFormat::R32G32_FLOAT ? 2 : f == RenderFormat::R32G32B32_FLOAT ? 3
                      : f == RenderFormat::R32G32B32A32_FLOAT ? 4 : 0;
    if (!comps) return false;
    const uint8_t* data = nullptr;
    uint32_t stride = 0;
    if (up) {
      if (el.stream != 0) return false;
      data = ObjectData(up->data), stride = up->stride;
    } else {
      if (el.stream >= 15 || !g_streams[el.stream].buffer) return false;
      const Stream& st = g_streams[el.stream];
      data = ObjectData(Be32(Virtual(st.buffer) + 0x18) & ~3u) + st.offset, stride = st.stride;
    }
    if (!data || !stride || !count) return false;
    const uint8_t* ib = nullptr;
    if (indexed && !up) {
      const uint32_t ibo = Be32(Device() + guest::kDeviceIndexBuffer);
      if (!ibo) return false;
      ib = ObjectData(Be32(Virtual(ibo) + 0x18)) + start * 2;
    }
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (uint32_t k = 0; k < std::min<uint32_t>(count, 64); ++k) {
      const int64_t v = ib ? int64_t(Be16(ib + 2 * k)) + base_vertex : int64_t(up ? k : start + k);
      if (v < 0) return false;
      const uint8_t* q = data + v * stride + el.offset;
      for (int c = 0; c < std::min(comps, 3); ++c) {
        const float x = BeFloat(q + 4 * c);
        mn[c] = std::min(mn[c], x), mx[c] = std::max(mx[c], x);
      }
    }
    const bool flat = comps == 2 || (mn[2] == mx[2] && mn[2] >= 0.0f && mn[2] <= 1.0f);
    const bool pixels = mn[0] >= -2 && mn[1] >= -2 && mx[0] <= tw + 2 && mx[1] <= th + 2 &&
                        (mx[0] - mn[0] > 2 || mx[1] - mn[1] > 2);
    *full = mn[0] <= 1 && mn[1] <= 1 && mx[0] >= tw - 1 && mx[1] >= th - 1;
    return flat && pixels;
  }
  return false;
}

// Wide / tall screens: a 2D box showing a scene copy (the pause menu's preview of the match, report 9378d8). The
// scene's targets and their resolves are window-shaped there (HostWidth), but the game's 2D draws sample them with
// the uvs of its 16:9 picture - the whole wide copy squeezed into the box, the wrestlers narrower. Such a draw (flat
// 2D in pixels, no depth, not covering its whole target - screen passes, which do, keep sampling all of the copy)
// samples the copy's 16:9 middle: its first texture coordinates, u -> 0.5 + (u - 0.5) * kx (v likewise, ky). The
// element to change (a float pair, TEXCOORD0) or null; `crop`: kx, ky. Test aid SVR2011_TEST_NO_COPY_CROP=1: off.
const Element* CropOfReshapedCopy(Renderer* r, const Shader* ps, const std::vector<Element>& decl, const PendingUP* up,
                                  bool indexed, uint32_t start, uint32_t count, int32_t base_vertex, float tw, float th,
                                  float crop[2]) {
  static const bool off = EnvFlag("SVR2011_TEST_NO_COPY_CROP");
  if (off || (g_wide <= 1.0f && g_tall <= 1.0f) || !ps) return nullptr;
  float kx = 1.0f, ky = 1.0f;
  for (const auto& [slot, dimension] : ps->textures) {
    if (dimension != 0) continue;
    const uint8_t* fc = Device() + guest::RegisterOffset(0x4800) + slot * 24;
    const auto it = r->resolved.find(Be32(fc + 4) & 0xFFFFF000u);
    if (it == r->resolved.end() || !it->second.width || !it->second.height || !it->second.host_w ||
        !it->second.host_h)
      continue;
    const ResolvedTexture& t = it->second;
    const float guest = float(t.width) / float(t.height), host = float(t.host_w) / float(t.host_h);
    if (host > guest * 1.01f) kx = guest / host;
    else if (host < guest / 1.01f) ky = host / guest;
    if (kx != 1.0f || ky != 1.0f) break;
  }
  if (kx == 1.0f && ky == 1.0f) return nullptr;
  bool full = false;
  if (!FlatPixels(decl, up, indexed, start, count, base_vertex, tw, th, &full) || full) return nullptr;
  for (const Element& tc : decl) {
    if (tc.usage != 5 || tc.index != 0) continue;
    if (VertexFormat(tc.type, false) != RenderFormat::R32G32_FLOAT) break;
    crop[0] = kx, crop[1] = ky;
    static uint32_t told = 0;
    if (told++ < 4)
      REXLOG_INFO("native renderer: a 2D box shows a {} scene copy - its 16:9 middle (u x {:.3f}, v x {:.3f})",
                  kx != 1.0f ? "wide" : "tall", kx, ky);
    return &tc;
  }
  static uint32_t told = 0;
  if (told++ < 4) REXLOG_INFO("native renderer: a 2D box shows a reshaped scene copy, but no float-pair TEXCOORD0 - left as it is");
  return nullptr;
}

// The crop above on converted vertices: `dst` (write-only ring memory) holds `n` vertices of `stride` from guest
// `src` (big-endian); their TEXCOORD0 written again from the guest's.
void CropCopyUvs(uint8_t* dst, const uint8_t* src, uint32_t n, uint32_t stride, const Element& tc, const float crop[2]) {
  for (uint32_t v = 0; v < n; ++v) {
    const uint8_t* q = src + size_t(v) * stride + tc.offset;
    const float uv[2] = {0.5f + (BeFloat(q) - 0.5f) * crop[0], 0.5f + (BeFloat(q + 4) - 0.5f) * crop[1]};
    std::memcpy(dst + size_t(v) * stride + tc.offset, uv, sizeof(uv));
  }
}

// `up`: a DrawVerticesUP (stream 0 is the game's vertex data, not a buffer).
#if SVR2011_FSR2
// FSR 2's mask values (reactive) for the HUD, blended draws, skinned ones and the crowd; composition 1 for all.
// (Test aid: SVR2011_TEST_FSR2_MASK=<hud>,<blended>,<skinned>,<crowd>; 0,0,0,0 = no masks.)
float g_fsr2_mask_values[4] = {1.0f, 0.5f, 0.35f, 0.5f};
bool g_fsr2_masks_off = false;

// This draw's frame noted (the list started again in a new frame); false without the mask shader.
bool Fsr2MaskWanted(Renderer* r) {
  static const bool read = [] {
    if (const char* v = std::getenv("SVR2011_TEST_FSR2_MASK")) {
      std::sscanf(v, "%f,%f,%f,%f", &g_fsr2_mask_values[0], &g_fsr2_mask_values[1], &g_fsr2_mask_values[2],
                  &g_fsr2_mask_values[3]);
      g_fsr2_masks_off = g_fsr2_mask_values[0] <= 0 && g_fsr2_mask_values[1] <= 0 && g_fsr2_mask_values[2] <= 0 &&
                         g_fsr2_mask_values[3] <= 0;
    }
    return true;
  }();
  (void)read;
  if (g_fsr2_masks_off) return false;
  if (r->fsr2_mask_code.empty()) {
    r->fsr2_mask_code = ReadShader("fsr2_mask.ps");
    if (r->fsr2_mask_code.empty()) {
      REXLOG_WARN("native renderer: fsr2_mask.ps missing - FSR 2 without masks");
      g_fsr2_masks_off = true;
      return false;
    }
  }
  if (r->fsr2_mask_draws_frame != r->frames) {
    r->fsr2_mask_draws.clear();
    r->fsr2_mask_after_3d = 0;
    r->fsr2_mask_draws_frame = r->frames;
  }
  return true;
}

// The mask pipeline of a draw: its vertex shader and input layout, fsr2_mask.ps into the two R8 targets (the
// largest value kept), depth tested as the draw (less-equal: drawn again over its own depth) without writing.
const plume::RenderPipeline* Fsr2MaskPipeline(Renderer* r, Shader* vs, int vs_variant,
                                              const std::vector<plume::RenderInputElement>& layout,
                                              const plume::RenderInputSlot* slots, uint32_t layout_hash,
                                              plume::RenderPrimitiveTopology topology, bool depth_test) {
  const uint32_t cull = Reg(PA_SU_SC_MODE_CNTL) & 7;
  const uint64_t parts[3] = {vs->hash,
                             uint64_t(vs_variant) | uint64_t(topology) << 8 | uint64_t(cull) << 16 |
                                 uint64_t(depth_test) << 24,
                             layout_hash};
  const uint64_t h = XXH3_64bits(parts, sizeof(parts));
  auto& slot = r->fsr2_mask_pipelines[h];
  if (slot) return slot.get();
  if (!r->fsr2_mask_ps)
    r->fsr2_mask_ps = r->device->createShader(r->fsr2_mask_code.data(), r->fsr2_mask_code.size(), "main",
                                              backend::ShaderFormat());
  plume::RenderGraphicsPipelineDesc d;
  d.pipelineLayout = r->layout.get();
  d.vertexShader = Compiled(r, vs, vs_variant);
  d.pixelShader = r->fsr2_mask_ps.get();
  for (int t = 0; t < 2; ++t) {
    plume::RenderBlendDesc& b = d.renderTargetBlend[t];
    b.blendEnabled = true;
    b.srcBlend = b.dstBlend = b.srcBlendAlpha = b.dstBlendAlpha = plume::RenderBlend::ONE;
    b.blendOp = b.blendOpAlpha = plume::RenderBlendOperation::MAX;
    b.renderTargetWriteMask = uint8_t(plume::RenderColorWriteEnable::ALL);
    d.renderTargetFormat[t] = RenderFormat::R8_UNORM;
  }
  d.renderTargetCount = 2;
  d.cullMode = (cull & 1)   ? plume::RenderCullMode::FRONT
               : (cull & 2) ? plume::RenderCullMode::BACK
                            : plume::RenderCullMode::NONE;
  d.frontFace = (cull & 4) ? plume::RenderFrontFace::CLOCKWISE : plume::RenderFrontFace::COUNTER_CLOCKWISE;
  d.depthClipEnabled = true;
  d.depthEnabled = depth_test;
  d.depthWriteEnabled = false;
  d.depthFunction = plume::RenderComparisonFunction::LESS_EQUAL;
  d.stencilEnabled = false;
  d.dynamicStencilReferenceEnabled = true;
  d.dynamicBlendFactorEnabled = true;
  d.inputElements = layout.data();
  d.inputElementsCount = uint32_t(layout.size());
  d.inputSlots = slots;
  d.inputSlotsCount = 16;
  d.primitiveTopology = topology;
  d.depthTargetFormat = backend::DepthFormat();
  if (d.vertexShader && d.pixelShader) slot = r->device->createGraphicsPipeline(d);
  if (slot && !backend::PipelineCreated(slot.get())) slot.reset();
  if (!slot) {
    static int logged = 0;
    if (logged++ < 3) REXLOG_WARN("native renderer: FSR 2 mask pipeline for vs {:016X} failed", vs->hash);
  }
  return slot.get();
}

// The frame's noted mask draws drawn again over the scene's depth (the scene being resolved: `depth`, `w` x `h`)
// into the reactive and composition targets.
void DrawFsr2Masks(Renderer* r, DepthTarget* depth, uint32_t w, uint32_t h) {
  if (r->fsr2_mask_draws_frame != r->frames || r->fsr2_mask_draws.empty() || !depth || !depth->resource) return;
  auto* list = r->list;
  if (!r->fsr2_reactive || r->fsr2_mask_w != w || r->fsr2_mask_h != h) {
    for (auto* t : {&r->fsr2_reactive, &r->fsr2_composition})
      if (*t) Retire(r, std::move(*t));
    r->fsr2_mask_framebuffers.clear();  // (they name the old textures)
    for (auto* t : {&r->fsr2_reactive, &r->fsr2_composition}) {
      *t = r->device->createTexture(plume::RenderTextureDesc::Texture2D(
          w, h, 1, RenderFormat::R8_UNORM, plume::RenderTextureFlag::RENDER_TARGET));
      if (!*t) return;
    }
    r->fsr2_reactive->setName("FSR 2 reactive");
    r->fsr2_composition->setName("FSR 2 composition");
    r->fsr2_reactive_layout = r->fsr2_composition_layout = RenderTextureLayout::UNKNOWN;
    r->fsr2_mask_w = w, r->fsr2_mask_h = h;
  }
  plume::RenderFramebuffer* fb = nullptr;
  for (auto& f : r->fsr2_mask_framebuffers)
    if (f.depth == depth->resource) fb = f.framebuffer.get();
  if (!fb) {
    const plume::RenderTexture* colors[2] = {r->fsr2_reactive.get(), r->fsr2_composition.get()};
    auto made = r->device->createFramebuffer(plume::RenderFramebufferDesc(colors, 2, depth->resource.get()));
    if (!made) return;
    fb = made.get();
    if (r->fsr2_mask_framebuffers.size() > 4) r->fsr2_mask_framebuffers.erase(r->fsr2_mask_framebuffers.begin());
    r->fsr2_mask_framebuffers.push_back({depth->resource, std::move(made)});
  }
  Transition(r, r->fsr2_reactive.get(), r->fsr2_reactive_layout, RenderTextureLayout::COLOR_WRITE);
  Transition(r, r->fsr2_composition.get(), r->fsr2_composition_layout, RenderTextureLayout::COLOR_WRITE);
  Transition(r, depth->resource.get(), depth->layout, RenderTextureLayout::DEPTH_WRITE);
  list->setFramebuffer(fb);
  list->clearColor(0, plume::RenderColor(0, 0, 0, 0));
  list->clearColor(1, plume::RenderColor(0, 0, 0, 0));
  list->setGraphicsPipelineLayout(r->layout.get());
  r->list_state = {};
  BindTables(r, list);
  r->list_state.bound = true;
  for (size_t i = 0; i < r->fsr2_mask_draws.size(); ++i) {
    const auto& m = r->fsr2_mask_draws[i];
    if (m.hud && i < r->fsr2_mask_after_3d) continue;  // (a full-screen background, a flare in the scene)
    list->setPipeline(m.pso);
    BindConstants(r, m.constants);
    list->setVertexBuffers(0, m.views, m.view_count, m.slots);
    list->setViewports(m.viewport);
    list->setScissors(m.scissor);
    list->setStencilReference(m.stencil_ref);
    if (m.indexed) {
      list->setIndexBuffer(&m.ibv);
      list->drawIndexedInstanced(m.count, 1, 0, m.base, 0);
    } else {
      list->drawInstanced(m.count, 1, m.start, 0);
    }
  }
  Transition(r, r->fsr2_reactive.get(), r->fsr2_reactive_layout, RenderTextureLayout::SHADER_READ);
  Transition(r, r->fsr2_composition.get(), r->fsr2_composition_layout, RenderTextureLayout::SHADER_READ);
  r->list_state = {};  // (the next draw binds its own framebuffer, pipeline, buffers)
  r->fsr2_mask_frame = r->frames;
  static bool logged = false;
  if (!logged) {
    logged = true;
    REXLOG_INFO("native renderer: FSR 2 masks: {} draws", r->fsr2_mask_draws.size());
  }
}

// The skinned draws' motion pipeline: fsr2_skin.vs with the draw's input layout, fsr2_skin.ps into the motion
// vectors (RGBA16F), depth tested as the draw (less-equal, no writes); null without the shaders (test aid
// SVR2011_TEST_FSR2_NO_SKIN: none).
const plume::RenderPipeline* Fsr2SkinPipeline(Renderer* r, const std::vector<plume::RenderInputElement>& layout,
                                              const plume::RenderInputSlot* slots, uint32_t layout_hash,
                                              plume::RenderPrimitiveTopology topology) {
  static const bool off = EnvFlag("SVR2011_TEST_FSR2_NO_SKIN");
  if (off || r->fsr2_skin_off) return nullptr;
  if (!r->fsr2_skin_vs) {
    r->fsr2_skin_vs_code = ReadShader("fsr2_skin.vs");
    r->fsr2_skin_ps_code = ReadShader("fsr2_skin.ps");
    if (r->fsr2_skin_vs_code.empty() || r->fsr2_skin_ps_code.empty()) {
      REXLOG_WARN("native renderer: fsr2_skin.vs / .ps missing - the wrestlers keep the camera's motion");
      r->fsr2_skin_off = true;
      return nullptr;
    }
    r->fsr2_skin_vs = r->device->createShader(r->fsr2_skin_vs_code.data(), r->fsr2_skin_vs_code.size(), "main",
                                              backend::ShaderFormat());
    r->fsr2_skin_ps = r->device->createShader(r->fsr2_skin_ps_code.data(), r->fsr2_skin_ps_code.size(), "main",
                                              backend::ShaderFormat());
    if (!r->fsr2_skin_vs || !r->fsr2_skin_ps) {
      r->fsr2_skin_off = true;
      return nullptr;
    }
  }
  const uint32_t cull = Reg(PA_SU_SC_MODE_CNTL) & 7;
  const uint64_t parts[2] = {uint64_t(topology) << 8 | uint64_t(cull) << 16, layout_hash};
  const uint64_t h = XXH3_64bits(parts, sizeof(parts));
  auto& slot = r->fsr2_skin_pipelines[h];
  if (slot) return slot.get();
  plume::RenderGraphicsPipelineDesc d;
  d.pipelineLayout = r->layout.get();
  d.vertexShader = r->fsr2_skin_vs.get();
  d.pixelShader = r->fsr2_skin_ps.get();
  d.renderTargetBlend[0].blendEnabled = false;
  d.renderTargetBlend[0].renderTargetWriteMask = uint8_t(plume::RenderColorWriteEnable::ALL);
  d.renderTargetFormat[0] = RenderFormat::R16G16B16A16_FLOAT;
  d.renderTargetCount = 1;
  d.cullMode = (cull & 1)   ? plume::RenderCullMode::FRONT
               : (cull & 2) ? plume::RenderCullMode::BACK
                            : plume::RenderCullMode::NONE;
  d.frontFace = (cull & 4) ? plume::RenderFrontFace::CLOCKWISE : plume::RenderFrontFace::COUNTER_CLOCKWISE;
  d.depthClipEnabled = true;
  d.depthEnabled = true;
  d.depthWriteEnabled = false;
  d.depthFunction = plume::RenderComparisonFunction::LESS_EQUAL;
  d.stencilEnabled = false;
  d.dynamicStencilReferenceEnabled = true;
  d.dynamicBlendFactorEnabled = true;
  d.inputElements = layout.data();
  d.inputElementsCount = uint32_t(layout.size());
  d.inputSlots = slots;
  d.inputSlotsCount = 16;
  d.primitiveTopology = topology;
  d.depthTargetFormat = backend::DepthFormat();
  slot = r->device->createGraphicsPipeline(d);
  if (slot && !backend::PipelineCreated(slot.get())) slot.reset();
  if (!slot) {
    static int logged = 0;
    if (logged++ < 3) REXLOG_WARN("native renderer: FSR 2 skinned motion pipeline failed");
  }
  return slot.get();
}

// The skinned draws noted this frame drawn again into the motion vectors with their own motion (where their last
// frame's bones are known), over the scene's depth (`depth`, `w` x `h`: the motion vectors' size); the camera's
// motion pass keeps those texels (alpha 1).
void DrawFsr2SkinMotion(Renderer* r, DepthTarget* depth, uint32_t w, uint32_t h) {
  if (r->fsr2_mask_draws_frame != r->frames || !depth || !depth->resource || !r->fsr2_motion ||
      r->fsr2_depth_w != w || r->fsr2_depth_h != h)
    return;
  uint32_t drawn = 0;
  plume::RenderFramebuffer* fb = nullptr;
  auto* list = r->list;
  for (const auto& m : r->fsr2_mask_draws) {
    if (!m.skin_key || !m.skin_pso) continue;
    const auto now = r->fsr2_skin_now.find(m.skin_key);
    const auto prev = r->fsr2_skin_prev.find(m.skin_key);
    if (now == r->fsr2_skin_now.end() || prev == r->fsr2_skin_prev.end()) continue;
    if (!fb) {
      for (auto& f : r->fsr2_skin_framebuffers)
        if (f.depth == depth->resource) fb = f.framebuffer.get();
      if (!fb) {
        const plume::RenderTexture* color = r->fsr2_motion.get();
        auto made = r->device->createFramebuffer(plume::RenderFramebufferDesc(&color, 1, depth->resource.get()));
        if (!made) return;
        fb = made.get();
        if (r->fsr2_skin_framebuffers.size() > 4) r->fsr2_skin_framebuffers.erase(r->fsr2_skin_framebuffers.begin());
        r->fsr2_skin_framebuffers.push_back({depth->resource, std::move(made)});
      }
      Transition(r, r->fsr2_motion.get(), r->fsr2_motion_layout, RenderTextureLayout::COLOR_WRITE);
      Transition(r, depth->resource.get(), depth->layout, RenderTextureLayout::DEPTH_WRITE);
      list->setFramebuffer(fb);
      list->setGraphicsPipelineLayout(r->layout.get());
      r->list_state = {};
      BindTables(r, list);
      r->list_state.bound = true;
    }
    // own constants: VP now / then, bones now / then, the bone count and NDC offset, the NDC scale, the size
    constexpr size_t kSize = (4 + 4 + 64 + 64 + 3) * 16;
    auto [cpu, gpu] = Allocate(r, kSize);
    if (!cpu) break;
    float* c = reinterpret_cast<float*>(cpu);
    std::memcpy(c, now->second.rows, 16 * 4);                 // c54-c57 now
    std::memcpy(c + 16, prev->second.rows, 16 * 4);           // then
    std::memcpy(c + 32, now->second.rows + 16, 64 * 16);      // bones now
    std::memcpy(c + 32 + 256, prev->second.rows + 16, 64 * 16);  // then
    float* params = c + 32 + 512;
    params[0] = float(m.skin_bones), params[1] = 0, params[2] = m.skin_ndc[2], params[3] = m.skin_ndc[3];
    params[4] = m.skin_ndc[0], params[5] = m.skin_ndc[1], params[6] = 0, params[7] = 0;
    params[8] = float(w), params[9] = float(h), params[10] = 0, params[11] = 0;
    RenderBufferReference constants[4] = {m.constants[0], m.constants[1], m.constants[2], gpu};
    list->setPipeline(m.skin_pso);
    BindConstants(r, constants);
    list->setVertexBuffers(0, m.views, m.view_count, m.slots);
    list->setViewports(m.viewport);
    list->setScissors(m.scissor);
    list->setStencilReference(m.stencil_ref);
    if (m.indexed) {
      list->setIndexBuffer(&m.ibv);
      list->drawIndexedInstanced(m.count, 1, 0, m.base, 0);
    } else {
      list->drawInstanced(m.count, 1, m.start, 0);
    }
    ++drawn;
  }
  if (fb) {
    Transition(r, r->fsr2_motion.get(), r->fsr2_motion_layout, RenderTextureLayout::SHADER_READ);
    r->list_state = {};
  }
  static bool logged = false;
  if (!logged && drawn) {
    logged = true;
    REXLOG_INFO("native renderer: FSR 2 / DLSS: {} skinned draws with their own motion", drawn);
  }
}
#endif

// Research aid (fps unlock, in-between frames): SVR2011_TEST_INTERP_CENSUS=1 - in a match, every 300th frame and the
// one after it are compared draw by draw: each draw's key (its vertex data, range, shaders and target - what would
// match it to itself a frame later), where its vertices come from (a buffer kept across frames, one the game
// rewrites, or vertices handed over with the draw) and which constant rows differ from the same draw a frame before
// (the view x projection c50-c57, the world / bone rows c74-c137, other vertex rows, pixel rows). One summary per
// pair in the log: what share of the picture could be drawn at an in-between pose. Logs only - nothing drawn changes.
struct InterpCensusRow {
  uint32_t draws = 0, prims = 0, matched = 0, repeat = 0;
  uint32_t same = 0, vp = 0, bones = 0, vs_other = 0, ps = 0;  // (of the matched)
};
struct InterpCensusState {
  std::unordered_map<uint64_t, std::vector<uint8_t>> prev;  // key -> 512 constant rows (16 bytes each)
  std::unordered_map<uint64_t, uint32_t> uses;              // base key -> uses in this frame
  std::map<std::string, InterpCensusRow> rows;
  uint32_t vs_rows[256] = {}, ps_rows[256] = {};  // (matched draws in which the row differs)
  std::vector<std::string> notes;                 // (the bigger draws with no match / rewritten vertices)
  uint64_t frame = ~0ull;
  int phase = 0;  // 0 idle, 1 storing, 2 comparing
  int pairs = 0;
};
InterpCensusState g_interp_census;

void InterpCensusFlush(InterpCensusState& s) {
  if (s.phase != 2) return;
  REXLOG_INFO("[interp census] pair {} (match frame {}):", s.pairs, Be32(Virtual(0x82E3CD0C)));
  for (const auto& [name, r] : s.rows)
    REXLOG_INFO("[interp census]   {}: draws {} prims {} matched {} (2nd+ use of a key {}) | same {} vp {} bones {} "
                "other-vs {} ps {}", name, r.draws, r.prims, r.matched, r.repeat, r.same, r.vp, r.bones, r.vs_other,
                r.ps);
  std::string v, p;
  for (int i = 0; i < 256; ++i) {
    if (s.vs_rows[i] && !(i >= 50 && i <= 57) && !(i >= 74 && i <= 137)) v += fmt::format(" c{}:{}", i, s.vs_rows[i]);
    if (s.ps_rows[i]) p += fmt::format(" c{}:{}", i, s.ps_rows[i]);
  }
  REXLOG_INFO("[interp census]   other vertex rows differing (row:draws):{}", v.empty() ? std::string(" none") : v);
  REXLOG_INFO("[interp census]   pixel rows differing (row:draws):{}", p.empty() ? std::string(" none") : p);
  for (const std::string& u : s.notes) REXLOG_INFO("[interp census]   {}", u);
}

// At a drawn draw. `where`: 0 kept buffer, 1 rewritten buffer (in the frame's ring), 2 vertices with the draw.
void InterpCensusDraw(uint64_t frame, const uint64_t key_parts[8], int where, bool skinned, bool indices,
                      const char* pass, uint32_t prims, uint64_t vs_hash, uint64_t ps_hash, uint32_t blend) {
  InterpCensusState& s = g_interp_census;
  if (frame != s.frame) {  // (a new frame)
    InterpCensusFlush(s);
    s.frame = frame;
    s.uses.clear();
    if (s.phase == 1) {
      s.phase = 2, ++s.pairs;
      s.rows.clear(), s.notes.clear();
      std::fill(std::begin(s.vs_rows), std::end(s.vs_rows), 0u);
      std::fill(std::begin(s.ps_rows), std::end(s.ps_rows), 0u);
    } else {
      s.prev.clear();
      s.phase = g_match_scene.load() && frame % 300 == 0 && s.pairs < 40 ? 1 : 0;
    }
  }
  if (s.phase == 0) return;
  const uint64_t base_key = XXH3_64bits(key_parts, 8 * sizeof(uint64_t));
  const uint32_t use = s.uses[base_key]++;
  const uint64_t key = base_key + use * 0x9E3779B97F4A7C15ull;
  const uint8_t* c = Device() + guest::RegisterOffset(0x4000);
  if (s.phase == 1) {
    s.prev[key].assign(c, c + 512 * 16);
    return;
  }
  static const char* const kinds[3] = {"kept", "rewritten", "with-draw"};
  InterpCensusRow& r = s.rows[fmt::format("{} / {} / {}", pass, kinds[where],
                                          skinned ? "skinned" : indices ? "indexed-bones" : "plain")];
  ++r.draws, r.prims += prims, r.repeat += use ? 1 : 0;
  const auto it = s.prev.find(key);
  const bool matched = it != s.prev.end();
  if (matched) {
    ++r.matched;
    const uint8_t* q = it->second.data();
    bool vp = false, bones = false, other = false, ps = false;
    for (int i = 0; i < 512; ++i) {
      if (!std::memcmp(c + 16 * i, q + 16 * i, 16)) continue;
      if (i >= 256) {
        ps = true, ++s.ps_rows[i - 256];
      } else {
        ++s.vs_rows[i];
        if (i >= 50 && i <= 57) vp = true;
        else if (i >= 74 && i <= 137) bones = true;
        else other = true;
      }
    }
    r.vp += vp, r.bones += bones, r.vs_other += other, r.ps += ps, r.same += !(vp || bones || other || ps);
  }
  if ((!matched || where != 0) && prims >= 64 && s.notes.size() < 60)
    s.notes.push_back(fmt::format("{} {} draw: {} prims, {}, vs {:016X} ps {:016X} blend {:08X}{}", pass,
                                  kinds[where], prims, matched ? "matched" : "NO match", vs_hash, ps_hash, blend,
                                  skinned ? " skinned" : indices ? " indexed-bones" : ""));
}

// Research aid (fps unlock S2, in-between frames): SVR2011_TEST_INTERP_BLEND=<t, 0..1> with SVR2011_TEST_FRAME_SHOT /
// _SHOTS=3 - the second of the three frames shot is drawn at an in-between pose: every draw matched to itself in the
// frame before (the census key above) gets its vertex constant rows blended, row = before + (now - before) * t; a
// draw without a match gets the view rows c50-c57 of its pass blended (the n-th different view x projection of the
// frame with the n-th of the frame before). t = 0: that frame should look like the one before it (what the rows
// don't carry stays the newer frame's); t = 1: unchanged. Only that one frame differs; a log line counts its draws.
struct InterpBlendState {
  std::unordered_map<uint64_t, std::vector<float>> now, prev;  // key -> 256 vertex rows, as uploaded
  std::unordered_map<uint64_t, uint32_t> uses;
  std::vector<std::vector<float>> views_now, views_prev;  // the frame's different c50-c57 blocks, in order
  uint64_t frame = ~0ull;
  uint32_t matched = 0, view_only = 0, plain = 0;
  float max_move = 0;  // (the largest change of a matched row's value: a cut shows as a huge one)
  bool blending = false;
};
InterpBlendState g_interp_blend;

float InterpBlendT() {
  static const float t = [] {
    const char* v = std::getenv("SVR2011_TEST_INTERP_BLEND");
    return v ? float(std::atof(v)) : -1.0f;
  }();
  return t;
}

// The draw's vertex rows for the GPU, blended - or null: as they are. `key_parts` as the census's.
const float* InterpBlendRows(uint64_t frame, const uint64_t key_parts[8]) {
  InterpBlendState& s = g_interp_blend;
  if (frame != s.frame) {
    if (s.blending)
      REXLOG_INFO("[interp blend] t {} in the frame before this one: {} draws blended by their own match, {} by their "
                  "pass's view only, {} as they were; largest row change {:.3f}", InterpBlendT(), s.matched,
                  s.view_only, s.plain, s.max_move);
    s.frame = frame;
    std::swap(s.now, s.prev), s.now.clear();
    std::swap(s.views_now, s.views_prev), s.views_now.clear();
    s.uses.clear();
    s.matched = s.view_only = s.plain = 0, s.max_move = 0;
    s.blending = g_match_scene.load() && g_interp_shots_taken == 1;
  }
  static thread_local std::vector<float> out;
  std::vector<float> cur(256 * 4);
  Swap32(reinterpret_cast<uint8_t*>(cur.data()), Device() + 0x780, 256 * 16);
  for (uint32_t k = 0; k < g_loaded_draw_count; ++k)
    if (g_loaded_draw[k] < 256) std::memcpy(&cur[4 * g_loaded_draw[k]], g_gpu_constants[g_loaded_draw[k]], 16);
  const uint64_t base_key = XXH3_64bits(key_parts, 8 * sizeof(uint64_t));
  const uint64_t key = base_key + s.uses[base_key]++ * 0x9E3779B97F4A7C15ull;
  // (the frame's different views, in order)
  size_t view = 0;
  for (; view < s.views_now.size(); ++view)
    if (!std::memcmp(s.views_now[view].data(), &cur[4 * 50], 8 * 16)) break;
  if (view == s.views_now.size()) s.views_now.emplace_back(cur.begin() + 4 * 50, cur.begin() + 4 * 58);
  const auto it = s.prev.find(key);
  const float* result = nullptr;
  if (s.blending) {
    const float t = InterpBlendT();
    if (it != s.prev.end()) {
      out = cur;
      const std::vector<float>& before = it->second;
      for (size_t i = 0; i < out.size(); ++i) {
        const float a = before[i], b = cur[i];
        if (a == b || !std::isfinite(a) || !std::isfinite(b)) continue;
        out[i] = a + (b - a) * t;
        s.max_move = std::max(s.max_move, std::fabs(b - a));
      }
      ++s.matched, result = out.data();
    } else if (s.views_prev.size() == s.views_now.size() || view < s.views_prev.size()) {
      out = cur;
      const std::vector<float>& before = s.views_prev[view];
      for (size_t i = 0; i < before.size(); ++i) {
        const float a = before[i], b = cur[4 * 50 + i];
        if (std::isfinite(a) && std::isfinite(b)) out[4 * 50 + i] = a + (b - a) * t;
      }
      ++s.view_only, result = out.data();
    } else {
      ++s.plain;
    }
  }
  s.now[key] = std::move(cur);
  return result;
}

void Draw(Renderer* r, uint32_t primitive, int32_t base_vertex, uint32_t start, uint32_t count,
          bool indexed, const PendingUP* up = nullptr) {
  static uint32_t timed_draws = 0;  // (the render thread's)
  SampledTimer timer(r->perf_draw_ms, timed_draws);
  DrawLaps laps;
  ApplyPendingConstants();
  ++r->frame_stats.draws;
  // LIGHT BEAMS off: each draw's kind for the beam objects' learning (frame_rate.cpp) - a beam: the match's additive,
  // depth-tested light draw left out below; anything else (2D, shadows, opaque) keeps its object.
  if (!g_light_beams)
    svr2011::BeamDrawSeen(!g_frame_2d && Reg(RB_BLENDCONTROL0) == 0x01060106 && ((Reg(RB_DEPTHCONTROL) >> 1) & 1),
                          g_match_scene.load());
  if (g_stop_at_resolve && g_resolved_this_frame) return;
  const Targets targets = CurrentTargets(r);
  if (LeftOut(r, targets.color)) return;  // (a frame not shown: SetHalfFrames)
  if (!targets.color) {
    ++r->frame_stats.skipped_target;
    return;
  }
  if (g_probe.active && targets.color->width == 1120 && targets.color->height == 1120 &&
      targets.color->format == RenderFormat::R32_FLOAT)
    ++g_probe.shadow_draws;  // (SVR2011_TEST_SCENE)
  if (!g_shadows && targets.color->width == 1120 && targets.color->height == 1120 &&
      targets.color->format == RenderFormat::R32_FLOAT) {
    ++r->frame_stats.skipped_target;  // (native_shadows off: the shadow map keeps its clear)
    return;
  }
  // Test aid SVR2011_TEST_SKIP_BLEND=<hex RB_BLENDCONTROL0>: draws with that blend left out (what a class of draws is);
  // SVR2011_TEST_SKIP_BLEND_ODD=1: only in odd frames (two frame shots in a row: the same moment with and without).
  static const uint32_t skip_blend = [] {
    const char* v = std::getenv("SVR2011_TEST_SKIP_BLEND");
    return v ? uint32_t(std::strtoul(v, nullptr, 16)) : 0u;
  }();
  static const bool skip_odd = std::getenv("SVR2011_TEST_SKIP_BLEND_ODD") != nullptr;
  if (skip_blend && Reg(RB_BLENDCONTROL0) == skip_blend && (!skip_odd || (r->frames & 1))) {
    ++r->frame_stats.skipped_target;
    return;
  }
  if (g_census_on && g_match_scene.load() && !g_frame_2d)
    CensusAdd(g_census_blends, uint64_t(Reg(RB_BLENDCONTROL0)) << 1 | ((Reg(RB_DEPTHCONTROL) >> 1) & 1), count);
  // native_light_beams off: the match's additive, depth-tested light draws (the arena's beams and flares).
  if (!g_light_beams && g_match_scene.load() && !g_frame_2d && Reg(RB_BLENDCONTROL0) == 0x01060106 &&
      ((Reg(RB_DEPTHCONTROL) >> 1) & 1)) {
    ++r->frame_stats.skipped_target;
    return;
  }
  Shader* vs = FindShader(Be32(Device() + guest::kDeviceCurrentVertexShader));
  Shader* ps = FindShader(Be32(Device() + guest::kDeviceCurrentPixelShader));
  if (!vs || !ps) {
    ++r->frame_stats.skipped_shader;
    return;
  }
  if (g_census_on) {  // (test aid SVR2011_NATIVE_CENSUS: what a frame's draws are, in the 5 s perf log)
    const uint64_t depth = (Reg(RB_DEPTHCONTROL) >> 1) & 1;
    CensusAdd(g_census_targets, uint64_t(targets.color->width) << 40 | uint64_t(targets.color->height) << 24 |
                                    uint64_t(targets.color->format) << 8 | depth, count);
    CensusAdd(g_census_shaders, (vs->hash & 0xFFFFFFFF) << 32 | (ps->hash & 0xFFFFFFFF), count);
  }
  // Nothing to draw (report 98aeb0: CROWD OFF leaves the arena's people as meshes without triangles, and the game
  // still draws each one - up to 2,800 a frame in a wide shot, every one through the pipeline, constants and
  // binding below on a phone's CPU). SVR2011_TEST_EMPTY_DRAWS=1: drawn as before.
  static const bool empty_old = std::getenv("SVR2011_TEST_EMPTY_DRAWS") != nullptr;
  if (count == 0 && !up && !empty_old) {
    ++r->frame_stats.skipped_prim;
    return;
  }

  // Topology; quad lists become triangle lists.
  using T = plume::RenderPrimitiveTopology;
  T topology;
  bool quads = false;
  switch (primitive) {
    case 1: topology = T::POINT_LIST; break;
    case 2: topology = T::LINE_LIST; break;
    case 3: topology = T::LINE_STRIP; break;
    case 4: topology = T::TRIANGLE_LIST; break;
    case 6: topology = T::TRIANGLE_STRIP; break;
    case 13: topology = T::TRIANGLE_LIST; quads = true; break;
    default:
      ++r->frame_stats.skipped_prim;
      return;
  }

  laps.Lap(0);
  // Input layout: every input the vertex shader declares, from the game's
  // vertex declaration (or a zero stream when the declaration lacks it).
  // Built once per (shader, declaration contents) - not per draw.
  const InputLayout& il = GetInputLayout(vs);
  const std::vector<Element>& decl = il.decl;
  const std::vector<plume::RenderInputElement>& layout = il.layout;
  const bool packed_normals = il.packed_normals;
  const bool uses_zero_stream = il.uses_zero_stream;
  uint32_t layout_hash = il.hash;
  // The vertex buffer slots (0-15; strides as set now). Vulkan pipelines
  // have the strides of the slots they use built in.
  plume::RenderInputSlot slots[16];
  for (uint32_t i = 0; i < 16; ++i) {
    const uint32_t stride = up && i == 0 ? up->stride : i < 15 && !up ? g_streams[i].stride : 0;
    slots[i] = plume::RenderInputSlot(i, stride);
  }
  if (backend::ActiveApi() == backend::Api::kVulkan) {
    for (const auto& e : layout) layout_hash = layout_hash * 31 + slots[e.slotIndex].stride * 977;
  }

  // Alpha test: RB_COLORCONTROL bit 3 with a "greater" function (the only
  // kind the converted shaders implement: discard below the threshold).
  const uint32_t cc = Reg(RB_COLORCONTROL);
  const bool alpha_test = (cc & 8) && ((cc & 7) == 4 || (cc & 7) == 6);

  const plume::RenderPipeline* pso =
      Pipeline(r, vs, packed_normals ? 1 : 0, ps, alpha_test ? 2 : 0, layout, slots, 16,
               layout_hash, il.hash, topology, targets.color->format);
  if (!pso) {
    ++r->frame_stats.skipped_shader;
    return;
  }

  laps.Lap(1);
  // (wide / tall screens: a 2D box showing a scene copy - its 16:9 middle, CropOfReshapedCopy)
  float crop[2] = {1.0f, 1.0f};
  const Element* crop_tc = ((Reg(RB_DEPTHCONTROL) >> 1) & 1)
                               ? nullptr
                               : CropOfReshapedCopy(r, ps, decl, up, indexed, start, count, base_vertex,
                                                    float(targets.color->width), float(targets.color->height), crop);
  // Vertex buffers for the streams the layout uses.
  plume::RenderVertexBufferView views[16] = {};
  uint32_t max_slot = 0;
  if (up) {
    // The game's vertices, converted into the ring.
    const uint64_t bytes = uint64_t(up->count) * up->stride;
    auto [cpu, ref] = Allocate(r, bytes, 16);
    if (!cpu || !bytes) return;
    ConvertVertices(cpu, ObjectData(up->data), bytes, up->stride, 0, decl, 0);
    if (crop_tc && crop_tc->stream == 0 && crop_tc->offset + 8 <= up->stride)
      CropCopyUvs(cpu, ObjectData(up->data), up->count, up->stride, *crop_tc, crop);
    views[0] = plume::RenderVertexBufferView(ref, uint32_t(bytes));
  }
  for (const auto& e : layout) {
    max_slot = std::max(max_slot, e.slotIndex);
    if (e.slotIndex == 15 || up) continue;
    const Stream& s = g_streams[e.slotIndex];
    if (!s.buffer || views[e.slotIndex].buffer.ref) continue;
    uint32_t size = 0;
    const RenderBufferReference vb = VertexBuffer(r, s.buffer, e.slotIndex, s, decl, &size);
    if (!vb.ref || s.offset >= size) continue;
    if (crop_tc && crop_tc->stream == e.slotIndex && s.stride >= crop_tc->offset + 8) {
      // (the box's stream: converted again into the ring for this draw, its uvs cropped - the cached copy stays)
      const uint8_t* src = ObjectData(Be32(Virtual(s.buffer) + 0x18) & ~3u);
      auto [cpu, ref] = Allocate(r, size, 256);
      if (cpu && src) {
        ConvertVertices(cpu, src, size, s.stride, s.offset, decl, e.slotIndex);
        CropCopyUvs(cpu + s.offset, src + s.offset, (size - s.offset) / s.stride, s.stride, *crop_tc, crop);
        views[e.slotIndex] = plume::RenderVertexBufferView(RenderBufferReference(ref.ref, ref.offset + s.offset),
                                                           size - s.offset);
        continue;
      }
    }
    views[e.slotIndex] = plume::RenderVertexBufferView(
        RenderBufferReference(vb.ref, vb.offset + s.offset), size - s.offset);
  }
  if (uses_zero_stream) {
    views[15] = plume::RenderVertexBufferView(r->zero_buffer->at(0), 256);
  }

  laps.Lap(2);
  // Indices (16-bit big-endian), converted into the ring.
  uint32_t draw_count = count;
  bool draw_indexed = indexed;
  int32_t draw_base = base_vertex;
  plume::RenderIndexBufferView ibv;
  if (indexed) {
    const uint32_t ib = Be32(Device() + guest::kDeviceIndexBuffer);
    if (!ib) {
      ++r->frame_stats.skipped_prim;
      return;
    }
    const uint8_t* obj = Virtual(ib);
    const uint32_t address = Be32(obj + 0x18), size = Be32(obj + 0x1C);
    if ((start + count) * 2 > size) {
      ++r->frame_stats.skipped_prim;
      return;
    }
    const uint8_t* src = ObjectData(address) + start * 2;
    const uint32_t out_count = quads ? count / 4 * 6 : count;
    const RenderBufferReference cached = quads ? RenderBufferReference{} : IndexBuffer(r, address, size);
    if (cached.ref) {
      ibv = plume::RenderIndexBufferView(RenderBufferReference(cached.ref, cached.offset + start * 2ull),
                                         count * 2, RenderFormat::R16_UINT);
      draw_count = count;
    } else {
      auto [cpu, gpu] = Allocate(r, out_count * 2ull, 4);
      if (!cpu) return;
      auto* dst = reinterpret_cast<uint16_t*>(cpu);
      if (quads) {
        for (uint32_t q = 0; q + 3 < count; q += 4) {
          const uint16_t a = Be16(src + 2 * q), b = Be16(src + 2 * q + 2),
                         c = Be16(src + 2 * q + 4), d = Be16(src + 2 * q + 6);
          *dst++ = a; *dst++ = b; *dst++ = c;
          *dst++ = a; *dst++ = c; *dst++ = d;
        }
      } else {
        Swap16(cpu, src, count * 2ull);
      }
      ibv = plume::RenderIndexBufferView(gpu, out_count * 2, RenderFormat::R16_UINT);
      draw_count = out_count;
    }
  } else if (quads) {
    // Non-indexed quad list: two triangles per quad, from vertex `start`.
    const uint32_t out_count = count / 4 * 6;
    auto [cpu, gpu] = Allocate(r, out_count * 2ull, 4);
    if (!cpu || !out_count) return;
    auto* dst = reinterpret_cast<uint16_t*>(cpu);
    for (uint32_t q = 0; q + 3 < count; q += 4) {
      *dst++ = uint16_t(q); *dst++ = uint16_t(q + 1); *dst++ = uint16_t(q + 2);
      *dst++ = uint16_t(q); *dst++ = uint16_t(q + 2); *dst++ = uint16_t(q + 3);
    }
    ibv = plume::RenderIndexBufferView(gpu, out_count * 2, RenderFormat::R16_UINT);
    draw_count = out_count;
    draw_indexed = true;
    draw_base = int32_t(start);
  }

  laps.Lap(3);
  // Viewport from the Xenos viewport transform.
  const float xs = RegFloat(PA_CL_VPORT_XSCALE), xo = RegFloat(PA_CL_VPORT_XOFFSET);
  const float ys = RegFloat(PA_CL_VPORT_YSCALE), yo = RegFloat(PA_CL_VPORT_YOFFSET);
  const float zs = RegFloat(PA_CL_VPORT_ZSCALE), zo = RegFloat(PA_CL_VPORT_ZOFFSET);
  plume::RenderViewport vp(xo - std::fabs(xs), yo - std::fabs(ys), 2 * std::fabs(xs),
                           2 * std::fabs(ys), zo, zo + zs);
  const float tw = float(targets.color->width), th = float(targets.color->height);
  // The shaders' position goes through g_NdcScale / g_HalfPixelOffset: with
  // the viewport transform off (PA_CL_VTE_CNTL) positions are in pixels of
  // the target; with it on, the Xenos viewport's flips are kept (viewports
  // here don't flip). D3D9-style pixel centres (PA_SU_VTX_CNTL bit 0
  // clear) put pixel centres on integer coordinates: half a pixel is added.
  const uint32_t vte = Reg(PA_CL_VTE_CNTL);
  float ndc[4] = {xs < 0 ? -1.0f : 1.0f, ys > 0 ? -1.0f : 1.0f, 0.0f, 0.0f};
  if (!(vte & 1)) {  // x scale/offset off
    vp.x = 0;
    vp.width = tw;
    ndc[0] = 2.0f / tw;
    ndc[2] = -1.0f;
  }
  if (!(vte & 4)) {  // y scale/offset off
    vp.y = 0;
    vp.height = th;
    ndc[1] = -2.0f / th;
    ndc[3] = 1.0f;
  }
  if (!(vte & 0x10)) {  // z scale/offset off
    vp.minDepth = 0;
    vp.maxDepth = 1;
  }
  if (vp.width <= 0 || vp.height <= 0) vp = plume::RenderViewport(0, 0, tw, th, 0, 1);
  if (!(Reg(PA_SU_VTX_CNTL) & 1)) {
    ndc[2] += 1.0f / vp.width;
    ndc[3] -= 1.0f / vp.height;
  }
  vp.minDepth = std::clamp(vp.minDepth, 0.0f, 1.0f);
  vp.maxDepth = std::clamp(vp.maxDepth, 0.0f, 1.0f);
  // (ndc above is in guest pixels; the target has `ts` times as many - and
  // `tsx` across on a wide screen.)
  const uint32_t ts = targets.color ? targets.color->scale : targets.depth ? targets.depth->scale : g_scale;
  const float tsx = targets.color && targets.color->host_w ? float(targets.color->host_w) / tw : float(ts);
  const float tsy = targets.color && targets.color->host_h ? float(targets.color->host_h) / th : float(ts);
  // (the scene at native_render_scale: fewer host pixels per guest pixel)
  const float base = float(ts) * (targets.color && SceneTarget(tw, th) ? g_res : 1.0f);
  const bool reshaped = tsx > base * 1.001f || tsy > base * 1.001f;  // (wide or tall)
  // Wide screen: the HUD's 2D sprites (vertices in the game's 1280 x 720
  // pixels, drawn without depth) go in the 16:9 middle, unstretched; a sprite
  // covering the whole screen (a fade) and everything else fill the width.
  bool middle = false;
  const bool depth_test = (Reg(RB_DEPTHCONTROL) >> 1) & 1;
  // Free camera F7 (free_cam.h): in a match, the HUD isn't drawn - its 2D sprites (as below: flat in the target's
  // pixels, no depth, not a full-screen fade or pass) and the players' bars on the floor (in the world, no depth,
  // alpha blended: the frame's last draws; the scene's one draw without depth, the ring's, blends otherwise).
  if (svr2011::UiHidden() && g_match_scene.load() && !g_frame_2d && (vte & 1) && !depth_test) {
    bool full = false;
    if (Reg(RB_BLENDCONTROL0) == 0x07060706 ||
        (FlatPixels(decl, up, indexed, start, count, base_vertex, tw, th, &full) && !full)) {
      ++r->frame_stats.skipped_target;
      return;
    }
  }
  if (reshaped && depth_test) ++r->frame_stats.wide_3d;
  if (reshaped && g_frame_2d) {
    // (screen-space passes keep the target's width; so does the scene - a 2D screen has no depth-tested draws, the
    // first frame after one does)
    middle = (vte & 1) != 0 && !depth_test;
  } else if (reshaped && (vte & 1) && !depth_test) {
    bool full = false;
    middle = FlatPixels(decl, up, indexed, start, count, base_vertex, tw, th, &full) && !full;
  }
  const float pad = middle ? (float(targets.color->host_w) - tw * base) * 0.5f : 0.0f;
  const float pad_y = middle && targets.color->host_h ? (float(targets.color->host_h) - th * base) * 0.5f : 0.0f;
  const float sx = middle ? base : tsx;
  const float sy = middle ? base : tsy;
  vp.x = vp.x * sx + pad;
  vp.y = vp.y * sy + pad_y;
  vp.width *= sx;
  vp.height *= sy;
  // native_jitter: the match scene's 3D draws (projected, depth tested, into the scene target) moved by this frame's
  // sub-pixel offset - in NDC, through g_HalfPixelOffset (the shaders add it times w: the same in every depth).
  if ((g_jitter[0] != 0.0f || g_jitter[1] != 0.0f) && g_match_scene.load() && !g_frame_2d && !middle && (vte & 1) && depth_test &&
      SceneTarget(uint32_t(tw), uint32_t(th))) {
    ndc[2] += 2.0f * g_jitter[0] / vp.width;
    ndc[3] -= 2.0f * g_jitter[1] / vp.height;
  }
#if SVR2011_FSR2
  // FSR 2's camera: the scene's view x projection as the game's shaders have it - vertex constants c54-c57 (its
  // columns; c50-c53 the view's), taken from the frame's first 3D scene draw. (The scene view global, 0x82E3CC00,
  // is the game logic's: a frame ahead of what the render thread draws.)
  if (g_fsr2 && g_match_scene.load() && !middle && (vte & 1) && depth_test && r->fsr2_vp_frame[0] != r->frames &&
      SceneTarget(uint32_t(tw), uint32_t(th))) {
    const uint8_t* c = Device() + guest::RegisterOffset(0x4000);
    float vp[16];
    for (int col = 0; col < 4; ++col)
      for (int row = 0; row < 4; ++row) vp[row * 4 + col] = BeFloat(c + 16 * (54 + col) + 4 * row);
    // (a perspective camera: w = the view's depth - a unit forward, the view's last column (0, 0, 0, 1))
    const float fwd = std::sqrt(vp[3] * vp[3] + vp[7] * vp[7] + vp[11] * vp[11]);
    if (std::fabs(fwd - 1.0f) < 0.01f && BeFloat(c + 16 * 53 + 12) == 1.0f && vp[15] == BeFloat(c + 16 * 52 + 12)) {
      std::memcpy(r->fsr2_vp[1], r->fsr2_vp[0], sizeof(vp));
      r->fsr2_vp_frame[1] = r->fsr2_vp_frame[0];
      std::memcpy(r->fsr2_vp[0], vp, sizeof(vp));
      r->fsr2_vp_frame[0] = r->frames;
    }
  }
#endif
  // Window scissor: D3D keeps it in the mirrored 0x2000 group (0x2011 top-left,
  // 0x2012 bottom-right; x in bits 0-14, y in bits 16-30), already clamped to
  // the scissor rect when the game enables one (device +0x2F00).
  const uint32_t sc_tl = Reg(PA_SC_WINDOW_SCISSOR_TL), sc_br = Reg(PA_SC_WINDOW_SCISSOR_BR);
  plume::RenderRect scissor(
      int32_t(std::lround(float(std::min<uint32_t>(sc_tl & 0x7FFF, targets.color->width)) * sx + pad)),
      int32_t(std::lround(float(std::min<uint32_t>((sc_tl >> 16) & 0x7FFF, targets.color->height)) * sy + pad_y)),
      int32_t(std::lround(float(std::min<uint32_t>(sc_br & 0x7FFF, targets.color->width)) * sx + pad)),
      int32_t(std::lround(float(std::min<uint32_t>((sc_br >> 16) & 0x7FFF, targets.color->height)) * sy + pad_y)));

  if (r->frames >= g_drawlog_frame && r->frames < g_drawlog_end && g_drawlog) {
    char tex[256] = "";
    for (const Shader* sh : {vs, ps}) {
      for (const auto& [slot, dimension] : sh->textures) {
        const uint8_t* fc = Device() + guest::RegisterOffset(0x4800) + slot * 24;
        const uint32_t base = Be32(fc + 4) & 0xFFFFF000u;
        auto it = r->resolved.find(base);
        char one[64];
        if (it != r->resolved.end()) {
          std::snprintf(one, sizeof(one), " %s%u:R%ux%u@%X/f%u/%ux%u", sh == vs ? "v" : "p", slot,
                        it->second.width, it->second.height, base, Be32(fc + 4) & 0x3F,
                        (Be32(fc + 8) & 0x1FFF) + 1, ((Be32(fc + 8) >> 13) & 0x1FFF) + 1);
        } else {
          // (a texture: its base and size - which picture a draw samples)
          std::snprintf(one, sizeof(one), " %s%u:t@%X/%ux%u", sh == vs ? "v" : "p", slot, base,
                        (Be32(fc + 8) & 0x1FFF) + 1, ((Be32(fc + 8) >> 13) & 0x1FFF) + 1);
        }
        std::strncat(tex, one, sizeof(tex) - std::strlen(tex) - 1);
      }
    }
    // The positions' extent (float positions only; the first 64 vertices).
    char pos[160] = "?";
    for (const Element& el : decl) {
      if (el.usage != 0 || el.index != 0) continue;
      const RenderFormat pf = VertexFormat(el.type, false);
      const int comps = pf == RenderFormat::R32G32_FLOAT ? 2 : pf == RenderFormat::R32G32B32_FLOAT ? 3
                        : pf == RenderFormat::R32G32B32A32_FLOAT ? 4 : 0;
      if (!comps) {
        std::snprintf(pos, sizeof(pos), "fmt%d", int(pf));
        break;
      }
      const uint8_t* data = nullptr;
      uint32_t stride = 0;
      if (up) {
        data = ObjectData(up->data), stride = up->stride;
      } else if (el.stream < 15 && g_streams[el.stream].buffer) {
        const Stream& st = g_streams[el.stream];
        data = ObjectData(Be32(Virtual(st.buffer) + 0x18) & ~3u) + st.offset, stride = st.stride;
      }
      if (!data || !stride) break;
      float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
      const uint32_t n = std::min<uint32_t>(indexed ? count : count, 64);
      const uint8_t* ib = nullptr;
      if (indexed && !up) {
        const uint8_t* obj = Virtual(Be32(Device() + guest::kDeviceIndexBuffer));
        ib = ObjectData(Be32(obj + 0x18)) + start * 2;
      }
      for (uint32_t k = 0; k < n; ++k) {
        const int64_t v = ib ? int64_t(Be16(ib + 2 * k)) + base_vertex : int64_t(up ? k : start + k);
        const uint8_t* q = data + v * stride + el.offset;
        for (int c = 0; c < std::min(comps, 3); ++c) {
          const float f = BeFloat(q + 4 * c);
          mn[c] = std::min(mn[c], f), mx[c] = std::max(mx[c], f);
        }
      }
      std::snprintf(pos, sizeof(pos), "x %.1f..%.1f y %.1f..%.1f z %.2f..%.2f", mn[0], mx[0], mn[1], mx[1],
                    comps > 2 ? mn[2] : 0.0f, comps > 2 ? mx[2] : 0.0f);
      // (a 2D draw's first texture coordinates' extent, float pairs: which part of its picture it shows)
      for (const Element& tc : decl) {
        if (tc.usage != 5 || tc.index != 0 || tc.stream != el.stream ||
            VertexFormat(tc.type, false) != RenderFormat::R32G32_FLOAT)
          continue;
        float a[2] = {1e30f, 1e30f}, b[2] = {-1e30f, -1e30f};
        for (uint32_t k = 0; k < n; ++k) {
          const int64_t v = ib ? int64_t(Be16(ib + 2 * k)) + base_vertex : int64_t(up ? k : start + k);
          for (int c = 0; c < 2; ++c) {
            const float f = BeFloat(data + v * stride + tc.offset + 4 * c);
            a[c] = std::min(a[c], f), b[c] = std::max(b[c], f);
          }
        }
        const size_t len = std::strlen(pos);
        std::snprintf(pos + len, sizeof(pos) - len, " uv %.3f..%.3f %.3f..%.3f", a[0], b[0], a[1], b[1]);
        break;
      }
      break;
    }
    std::fprintf(g_drawlog, "f%llu %4u tgt %ux%u vte %02X z %u blend %08X prim %u n %u%s vs %08X ps %08X vp %.0f,%.0f %.0fx%.0f |%s | pos %s\n",
                 (unsigned long long)r->frames, r->frame_stats.drawn, targets.color->width, targets.color->height, Reg(PA_CL_VTE_CNTL) & 0x3F,
                 (Reg(RB_DEPTHCONTROL) >> 1) & 1, Reg(RB_BLENDCONTROL0), primitive, count, up ? " UP" : "",
                 uint32_t(vs->hash), uint32_t(ps->hash), vp.x, vp.y, vp.width, vp.height, tex, pos);
  }
  if (r->frames == g_dump_frame && r->frame_stats.drawn >= g_dump_first &&
      r->frame_stats.drawn < g_dump_first + g_dump_count) {
    if (!g_dump) {
      // (SVR2011_NATIVE_DUMP_FILE: elsewhere - phones whose game folder adb can't read)
      const char* file = std::getenv("SVR2011_NATIVE_DUMP_FILE");
      g_dump = std::fopen(file ? file : "native_draws.txt", "w");
    }
    FILE* f = g_dump;
    std::fprintf(f, "=== draw %u: prim %u base %d start %u count %u indexed %d | vs %016llX v%d ps %016llX v%d\n",
                 r->frame_stats.drawn, primitive, base_vertex, start, count, indexed,
                 (unsigned long long)vs->hash, packed_normals ? 1 : 0, (unsigned long long)ps->hash,
                 alpha_test ? 2 : 0);
    std::fprintf(f, "viewport %.1f %.1f %.1f %.1f z %.3f..%.3f  depthctl %08X cull %u\n", vp.x,
                 vp.y, vp.width, vp.height, vp.minDepth, vp.maxDepth, Reg(RB_DEPTHCONTROL),
                 Reg(PA_SU_SC_MODE_CNTL) & 7);
    std::fprintf(f, "target %ux%u fmt %d | vte %08X blend %08X colorctl %08X mask %X | surface %08X color %08X depth %08X\n",
                 targets.color->width, targets.color->height, int(targets.color->format),
                 Reg(PA_CL_VTE_CNTL), Reg(RB_BLENDCONTROL0), Reg(RB_COLORCONTROL),
                 Reg(RB_COLOR_MASK) & 0xF, Reg(RB_SURFACE_INFO), Reg(RB_COLOR_INFO),
                 Reg(RB_DEPTH_INFO));
    {
      const uint8_t* b = Device() + guest::RegisterOffset(0x4900);
      std::fprintf(f, "bools %08X %08X %08X %08X | %08X %08X %08X %08X\n", Be32(b), Be32(b + 4),
                   Be32(b + 8), Be32(b + 12), Be32(b + 16), Be32(b + 20), Be32(b + 24), Be32(b + 28));
      std::fprintf(f, "regs 2000-2012:");
      for (uint32_t reg = 0x2000; reg <= 0x2012; ++reg) std::fprintf(f, " %08X", Reg(reg));
      std::fprintf(f, "\n");
    }
    for (const Shader* sh : {vs, ps}) {
      for (const auto& [slot, dimension] : sh->textures) {
        const uint8_t* fc = Device() + guest::RegisterOffset(0x4800) + slot * 24;
        std::fprintf(f, "  %s tex slot %u dim %u: %08X %08X %08X %08X %08X %08X\n",
                     sh == vs ? "vs" : "ps", slot, dimension, Be32(fc), Be32(fc + 4), Be32(fc + 8),
                     Be32(fc + 12), Be32(fc + 16), Be32(fc + 20));
      }
    }
    if (up) {
      const uint8_t* v = ObjectData(up->data);
      for (uint32_t i = 0; i < up->count && i < 4; ++i) {
        std::fprintf(f, "  up v%u:", i);
        for (uint32_t k = 0; k < up->stride / 4; ++k) std::fprintf(f, " %g", BeFloat(v + i * up->stride + 4 * k));
        std::fprintf(f, "\n");
      }
    }
    for (const Element& el : decl)
      std::fprintf(f, "  decl s%u +%u type %08X usage %u.%u\n", el.stream, el.offset, el.type, el.usage,
                   el.index);
    for (const auto& e : layout)
      std::fprintf(f, "  input %s%u fmt %d slot %u +%u\n", e.semanticName, e.semanticIndex,
                   int(e.format), e.slotIndex, e.alignedByteOffset);
    for (uint32_t sl = 0; sl < 4; ++sl) {
      const Stream& st = g_streams[sl];
      if (!st.buffer) continue;
      const uint8_t* obj = Virtual(st.buffer);
      const uint32_t w0 = Be32(obj + 0x18), w1 = Be32(obj + 0x1C);
      std::fprintf(f, "  stream %u: obj %08X fetch %08X %08X stride %u offset %u\n", sl, st.buffer, w0,
                   w1, st.stride, st.offset);
      const uint8_t* vtx = ObjectData(w0 & ~3u);
      for (uint32_t v = 0; v < 3 && st.stride; ++v) {
        std::fprintf(f, "    v%u:", v);
        for (uint32_t k = 0; k < st.stride / 4 && k < 12; ++k) {
          const uint8_t* q = vtx + v * st.stride + 4 * k;
          std::fprintf(f, " %08X(%g)", Be32(q), BeFloat(q));
        }
        std::fprintf(f, "\n");
      }
    }
    if (indexed) {
      const uint8_t* obj = Virtual(Be32(Device() + guest::kDeviceIndexBuffer));
      const uint8_t* ix = ObjectData(Be32(obj + 0x18)) + start * 2;
      std::fprintf(f, "  ib %08X size %u first:", Be32(obj + 0x18), Be32(obj + 0x1C));
      for (uint32_t k = 0; k < 12 && k < count; ++k) std::fprintf(f, " %u", Be16(ix + 2 * k));
      std::fprintf(f, "\n");
    }
    // The constants the draw uses (GPU constant file): vertex gc0-gc255,
    // pixel pc0-pc255.
    // (as GpuConstants uploads them: the device mirror, loaded constants over it)
    for (uint32_t k = 0; k < 512; ++k) {
      float v[4];
      const uint8_t* m = Device() + 0x780 + 16 * k;
      for (int c = 0; c < 4; ++c) v[c] = BeFloat(m + 4 * c);
      for (uint32_t i = 0; i < g_loaded_draw_count; ++i)
        if (g_loaded_draw[i] == k) std::memcpy(v, g_gpu_constants[k], 16);
      std::fprintf(f, "  %s%u = %g %g %g %g\n", k < 256 ? "gc" : "pc", k & 255, v[0], v[1], v[2], v[3]);
    }
    std::fflush(f);
  }

  auto* list = r->list;
  auto& ls = r->list_state;
  laps.Lap(4);
  BindTargets(r, targets);  // (barriers first: they end a Vulkan render pass)
  if (!ls.bound) {
    list->setGraphicsPipelineLayout(r->layout.get());
    BindTables(r, list);
    ls.bound = true;
  }
  laps.Lap(6);
  RenderBufferReference draw_constants[4];
  {
    // (Superstar Threads' attire bake - the 2080x1024 target: its paint layers checked at every draw)
    textures::SetCheckEveryUse(targets.color->width == 2080 && targets.color->height == 1024);
    HeldShadowLight(targets.color);
    RenderBufferReference constants[4] = {GpuConstants(r, 0, kVertexConstantsBytes),
                                           GpuConstants(r, 256, kPixelConstantsBytes),
                                           SharedConstants(r, alpha_test, vs, ps, ndc), {}};
    textures::SetCheckEveryUse(false);
    laps.Lap(5);
    // (research aid SVR2011_TEST_INTERP_BLEND: this draw's vertex rows at an in-between pose - InterpBlendRows)
    if (InterpBlendT() >= 0.0f && g_match_scene.load()) {
      uint64_t parts[8] = {0, 0, uint64_t(start), uint64_t(draw_count), uint64_t(uint32_t(draw_base)), vs->hash,
                           ps->hash, uint64_t(targets.color->width) << 32 | targets.color->height};
      for (const Element& el : decl)
        if (el.usage == 0 && el.index == 0 && el.stream < 15 && !up)
          parts[0] = g_streams[el.stream].buffer, parts[1] = g_streams[el.stream].offset;
      if (const float* rows = InterpBlendRows(r->frames, parts)) {
        auto [blend_cpu, blend_gpu] = Allocate(r, kVertexConstantsBytes);
        if (blend_cpu) {
          std::memcpy(blend_cpu, rows, kVertexConstantsBytes);
          constants[0] = blend_gpu;
        }
      }
    }
    auto [cpu, gpu] = Allocate(r, 256);
    if (cpu) {
      const uint32_t n = r->frame_stats.drawn * 2654435761u;
      const float c[4] = {0.25f + ((n >> 8) & 0xFF) / 340.0f, 0.25f + ((n >> 16) & 0xFF) / 340.0f,
                          0.25f + ((n >> 24) & 0xFF) / 340.0f, 1.0f};
      std::memcpy(cpu, c, sizeof(c));
      constants[3] = gpu;
    }
    BindConstants(r, constants);
    // (native_frame_interp: the vertex rows an in-between frame's replay binds instead - InterpRows)
    if (r->interp && r->recording && !r->interp_flushed) {
      uint64_t parts[8] = {0, 0, uint64_t(start), uint64_t(draw_count), uint64_t(uint32_t(draw_base)), vs->hash,
                           ps->hash, uint64_t(targets.color->width) << 32 | targets.color->height};
      for (const Element& el : decl)
        if (el.usage == 0 && el.index == 0 && el.stream < 15 && !up)
          parts[0] = g_streams[el.stream].buffer, parts[1] = g_streams[el.stream].offset;
      // (blended over the picture without writing depth: an effect - see InterpRows)
      const uint32_t interp_blend = Reg(RB_BLENDCONTROL0);
      // (but not a model: a figure close to the camera is faded - drawn twice, first writing depth, then blended
      // without writing it. Taken as an effect, the second pass lost its partner and was drawn as now over a first
      // pass drawn part of the way: only slivers of the referee passed the depth test, for as long as he stood
      // there - 1 Dec, read from a captured frame: draws 584-592 and the same nine again as 593-601. A model's
      // shader has the full bone array; a flash's or a beam's has none or one matrix.
      // Test aid SVR2011_TEST_INTERP_FADE_OLD=1: as before.)
      static const bool fade_old = EnvInt("SVR2011_TEST_INTERP_FADE_OLD", 0) != 0;
      const InterpPlan* const interp_plan = fade_old ? nullptr : InterpPlanFor(vs->hash);
      const bool interp_blended_no_depth = ((interp_blend & 0x1F) != 1 || ((interp_blend >> 8) & 0x1F) != 0) &&
                                           !((Reg(RB_DEPTHCONTROL) >> 2) & 1);
      const bool interp_effect = interp_blended_no_depth && !(interp_plan && interp_plan->bones >= 21);
      g_interp_model_blend = interp_blended_no_depth && !interp_effect;
      g_interp_blend_draw = interp_blended_no_depth;
      // (the rows this draw really has: the latest upload's - GpuConstants keeps them)
      g_interp_dump_draw.color = targets.color, g_interp_dump_draw.depth = targets.depth;
      g_interp_dump_draw.depth_control = Reg(RB_DEPTHCONTROL), g_interp_dump_draw.blend = interp_blend;
      g_interp_dump_draw.vp[0] = vp.x, g_interp_dump_draw.vp[1] = vp.y;
      g_interp_dump_draw.vp[2] = vp.width, g_interp_dump_draw.vp[3] = vp.height;
      const float* interp_uploaded = constants[0].ref ? g_interp_vs_rows : nullptr;
      if (const float* rows = interp_uploaded ? InterpRows(parts, interp_effect, interp_uploaded) : nullptr;
          rows && constants[0].ref) {
        RenderBufferReference alts[3] = {};
        for (int k = 0; k < InterpSteps(r); ++k) {
          auto [between_cpu, between_gpu] = Allocate(r, kVertexConstantsBytes);
          if (!between_cpu) break;  // (the ring is full: that step as the frame)
          std::memcpy(between_cpu, rows + size_t(k) * 1024, kVertexConstantsBytes);
          alts[k] = between_gpu;
        }
        if (backend::ActiveApi() == backend::Api::kVulkan) {
          const plume::RenderBuffer* ring = r->rings[r->back_index].buffer.get();
          uint32_t offsets[4], alt_offsets[3] = {};
          for (int i = 0; i < 4; ++i) offsets[i] = constants[i].ref == ring ? uint32_t(constants[i].offset) : 0;
          for (int k = 0; k < 3; ++k) alt_offsets[k] = alts[k].ref == ring ? uint32_t(alts[k].offset) : 0;
          r->recorder->setConstantOffsetsAlt(
              backend::CompactTables() ? r->constant_sets[r->back_index].get() : nullptr, offsets, alt_offsets);
        } else {
          r->recorder->setGraphicsRootDescriptorAlt(constants[0], alts, 0);
        }
      }
    }
    std::copy(constants, constants + 4, draw_constants);
  }
  if (backend::CompactTables() || SlotTables()) BindCompactSets(r, list);
  if (ls.pso != pso) {
    list->setPipeline(pso);
    ls.pso = pso;
  }
  {
    const uint32_t n = max_slot + 1;
    bool same = ls.view_count == n;
    for (uint32_t i = 0; same && i < n; ++i) {
      same = ls.views[i].buffer.ref == views[i].buffer.ref && ls.views[i].buffer.offset == views[i].buffer.offset &&
             ls.views[i].size == views[i].size && ls.slots[i].index == slots[i].index &&
             ls.slots[i].stride == slots[i].stride;
    }
    if (!same) {
      list->setVertexBuffers(0, views, n, slots);
      std::copy(views, views + n, ls.views);
      std::copy(slots, slots + n, ls.slots);
      ls.view_count = n;
    }
  }
  const uint32_t stencil_ref = Reg(RB_STENCILREFMASK) & 0xFF;
  if (ls.stencil_ref != stencil_ref) {
    list->setStencilReference(stencil_ref);
    ls.stencil_ref = stencil_ref;
  }
  const float blend_factor[4] = {RegFloat(RB_BLEND_RED), RegFloat(RB_BLEND_RED + 1),
                                 RegFloat(RB_BLEND_RED + 2), RegFloat(RB_BLEND_RED + 3)};
  if (std::memcmp(ls.blend, blend_factor, sizeof(blend_factor))) {
    list->setBlendFactor(blend_factor);
    std::memcpy(ls.blend, blend_factor, sizeof(blend_factor));
  }
  // (Debug, SVR2011_NATIVE_GPU_TEST=4: a quarter-size viewport - as many triangles, 1/16 the pixels)
  static const bool quarter_viewport = [] {
    const char* t = std::getenv("SVR2011_NATIVE_GPU_TEST");
    return t && t[0] == '4';
  }();
  if (quarter_viewport) {
    vp.width *= 0.25f;
    vp.height *= 0.25f;
  }
  if (std::memcmp(&ls.viewport, &vp, sizeof(vp))) {
    list->setViewports(vp);
    ls.viewport = vp;
  }
  // Debug (GPU cost): SVR2011_NATIVE_GPU_TEST=1 draws into a 1x1 scissor (no
  // rasterisation / pixel work, vertex work kept), =2 skips the draw calls.
  static const int gpu_test = [] {
    const char* v = std::getenv("SVR2011_NATIVE_GPU_TEST");
    return v ? std::atoi(v) : 0;
  }();
  // (=3 with SVR2011_NATIVE_GPU_TEST_RANGE=<first>,<last>: those draws of each frame only)
  static const std::pair<uint32_t, uint32_t> gpu_range = [] {
    std::pair<uint32_t, uint32_t> v{0, ~0u};
    if (const char* e = std::getenv("SVR2011_NATIVE_GPU_TEST_RANGE")) std::sscanf(e, "%u,%u", &v.first, &v.second);
    return v;
  }();
  if (gpu_test == 1 || (gpu_test == 3 && r->frame_stats.drawn >= gpu_range.first &&
                        r->frame_stats.drawn <= gpu_range.second))
    scissor = plume::RenderRect(0, 0, 1, 1);
  if (std::memcmp(&ls.scissor, &scissor, sizeof(scissor))) {
    list->setScissors(scissor);
    ls.scissor = scissor;
  }
  if (gpu_test == 2) {
    ++r->frame_stats.drawn;
    return;
  }
  if (draw_indexed) {
    if (ls.ibv.buffer.ref != ibv.buffer.ref || ls.ibv.buffer.offset != ibv.buffer.offset ||
        ls.ibv.size != ibv.size) {
      list->setIndexBuffer(&ibv);
      ls.ibv = ibv;
    }
    laps.Lap(6);
    list->drawIndexedInstanced(draw_count, 1, 0, draw_base, 0);
  } else {
    laps.Lap(6);
    list->drawInstanced(draw_count, 1, start, 0);
  }
  laps.Lap(7);
  ++r->frame_stats.drawn;
  // (research aid SVR2011_TEST_INTERP_CENSUS: see InterpCensusDraw)
  if (static const bool interp_census = std::getenv("SVR2011_TEST_INTERP_CENSUS") != nullptr; interp_census) {
    uint64_t parts[8] = {0, 0, uint64_t(start), uint64_t(draw_count), uint64_t(uint32_t(draw_base)), vs->hash,
                         ps->hash, uint64_t(targets.color->width) << 32 | targets.color->height};
    bool has_weights = false, has_indices = false;
    int where = up ? 2 : 0;
    const plume::RenderBuffer* ring = r->rings[r->back_index].buffer.get();
    for (const Element& el : decl) {
      has_weights |= el.usage == 1, has_indices |= el.usage == 2;
      if (el.usage == 0 && el.index == 0 && el.stream < 15 && !up) {
        parts[0] = g_streams[el.stream].buffer, parts[1] = g_streams[el.stream].offset;
        if (views[el.stream].buffer.ref == ring) where = 1;
      }
    }
    const bool shadow_pass = targets.color->width == 1120 && targets.color->height == 1120 &&
                             targets.color->format == RenderFormat::R32_FLOAT;
    const char* pass = shadow_pass ? "shadow"
                       : !((Reg(RB_DEPTHCONTROL) >> 1) & 1) ? "no-depth"
                       : SceneTarget(targets.color->width, targets.color->height) ? "scene-3d" : "other-3d";
    InterpCensusDraw(r->frames, parts, where, has_weights && has_indices, has_indices, pass, draw_count, vs->hash,
                     ps->hash, Reg(RB_BLENDCONTROL0));
  }
#if SVR2011_FSR2
  // FSR 2's masks: this draw noted for them (drawn again at the scene's resolve) when it is the HUD (no depth
  // test - the ring's no-depth quad, blend 01860186, aside), blended over the scene, or skinned (the wrestlers,
  // the referee: they move without motion vectors).
  if (g_fsr2 && g_match_scene.load() && !middle && targets.depth && SceneTarget(uint32_t(tw), uint32_t(th))) {
    const uint32_t blend = Reg(RB_BLENDCONTROL0);
    // (blended: drawn over the scene without writing depth - the game's models blend too, alpha 1, writing it)
    const bool blended =
        ((blend & 0x1F) != 1 || ((blend >> 8) & 0x1F) != 0) && !((Reg(RB_DEPTHCONTROL) >> 2) & 1);
    // (skinned: weights and indices - the wrestlers, the referee, the 3D front-row fans; ropes and rigid props
    // have indices only)
    bool weights = false, indices = false;
    for (const Element& el : decl) weights |= el.usage == 1, indices |= el.usage == 2;
    const bool skinned = weights && indices;
    float mask[4] = {0, 0, 0, 0};  // (reactive, composition)
    if (!depth_test && blend != 0x01860186u) {
      mask[0] = g_fsr2_mask_values[0], mask[1] = 1.0f;
    } else if (depth_test && blended) {
      mask[0] = g_fsr2_mask_values[1], mask[1] = 1.0f;
    } else if (depth_test && skinned) {
      mask[0] = g_fsr2_mask_values[2], mask[1] = 1.0f;
    }
    // (the crowd: alpha-tested, blended, indices without weights - animated cut-outs with no motion vectors)
    else if (depth_test && alpha_test && indices && ((blend & 0x1F) != 1 || ((blend >> 8) & 0x1F) != 0)) {
      mask[0] = g_fsr2_mask_values[3], mask[1] = 1.0f;
    }
    // (test aid SVR2011_TEST_FSR2_IDS: every scene draw, its number in the masks - logged at match frame 900)
    static const bool ids = EnvFlag("SVR2011_TEST_FSR2_IDS");
    if (ids) {
      const uint32_t n = r->frame_stats.drawn;
      mask[0] = float(n % 255 + 1) / 255.0f, mask[1] = float(n / 255) / 255.0f;
      if (Be32(Virtual(0x82E3CD0C)) == 900) {
        std::string u;
        for (const Element& el : decl) u += fmt::format(" {}.{}", el.usage, el.index);
        REXLOG_INFO("[fsr2ids] {} blend {:08X} depth {:08X} cc {:08X} vs {:016X} ps {:016X} n {} decl{}", n, blend,
                    Reg(RB_DEPTHCONTROL), Reg(RB_COLORCONTROL), vs->hash, ps->hash, draw_count, u);
      }
    }
    if ((mask[0] > 0.0f || mask[1] > 0.0f) && Fsr2MaskWanted(r)) {
      const plume::RenderPipeline* mask_pso =
          Fsr2MaskPipeline(r, vs, packed_normals ? 1 : 0, layout, slots, layout_hash, topology, depth_test);
      auto [cpu, gpu] = Allocate(r, 256);
      if (mask_pso && cpu) {
        std::memcpy(cpu, mask, sizeof(mask));
        Renderer::Fsr2MaskDraw m;
        m.pso = mask_pso;
        std::copy(draw_constants, draw_constants + 4, m.constants);
        m.constants[3] = gpu;
        m.view_count = max_slot + 1;
        std::copy(views, views + m.view_count, m.views);
        std::copy(slots, slots + m.view_count, m.slots);
        m.ibv = ibv;
        m.indexed = draw_indexed;
        m.count = draw_count;
        m.start = start;
        m.base = draw_base;
        m.viewport = vp;
        m.scissor = scissor;
        m.stencil_ref = stencil_ref;
        m.hud = !depth_test;
        // (a skinned draw: its view x projection and bones kept by its key - the vertex data's, its range, its
        // shader - for the next frame's motion, and its own motion pipeline)
        if (depth_test && skinned) {
          if (r->fsr2_skin_frame != r->frames) {
            std::swap(r->fsr2_skin_prev, r->fsr2_skin_now);
            r->fsr2_skin_now.clear();
            if (r->fsr2_skin_frame + 1 != r->frames) r->fsr2_skin_prev.clear();  // (frames skipped: none to match)
            r->fsr2_skin_frame = r->frames;
          }
          uint64_t key_parts[6] = {0, 0, uint64_t(start), uint64_t(draw_count), uint64_t(uint32_t(draw_base)),
                                   vs->hash};
          for (const Element& el : decl)
            if (el.usage == 0 && el.index == 0 && el.stream < 15)
              key_parts[0] = g_streams[el.stream].buffer, key_parts[1] = g_streams[el.stream].offset;
          const uint64_t key = XXH3_64bits(key_parts, sizeof(key_parts));
          auto& rows = r->fsr2_skin_now[key];
          const uint8_t* c = Device() + guest::RegisterOffset(0x4000);
          for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 4; ++k) rows.rows[i * 4 + k] = BeFloat(c + 16 * (54 + i) + 4 * k);
          for (int i = 0; i < 64; ++i)
            for (int k = 0; k < 4; ++k) rows.rows[16 + i * 4 + k] = BeFloat(c + 16 * (74 + i) + 4 * k);
          const uint32_t bools = Be32(Device() + guest::RegisterOffset(0x4900));
          m.skin_bones = (bools & (1u << 3)) ? 4 : (bools & (1u << 2)) ? 3 : (bools & (1u << 1)) ? 2 : 1;
          std::copy(ndc, ndc + 4, m.skin_ndc);
          m.skin_pso = Fsr2SkinPipeline(r, layout, slots, layout_hash, topology);
          m.skin_key = m.skin_pso ? key : 0;
        }
        r->fsr2_mask_draws.push_back(m);
      }
    }
    if (depth_test && Fsr2MaskWanted(r)) r->fsr2_mask_after_3d = r->fsr2_mask_draws.size();
  }
#endif
}

}  // namespace

// ---------------------------------------------------------------------------
// entry points

uint32_t LastFrameDraws() { return g_last_draws.load(); }
uint64_t FramesShown() { return g_frames_shown.load(); }

FrameCosts LastFrameCosts() {
  std::lock_guard lock(g_costs_mutex);
  return g_costs;
}

float InBetweenShownFps() { return g_interp_shown_fps.load(std::memory_order_relaxed); }

std::string RendererLabel() {
  if (g_failed) return "Native - stopped";
  if (!g_main) return "Native - starting";
  return fmt::format("Native {}x", g_scale);
}

// (always: the game draws only with the native renderer)
bool Enabled() { return true; }

// No switching to the emulated renderer any more.
bool CanSwitch() { return false; }

bool UpscalerAvailable(const std::string& kind, std::string* why) {
  std::string reason;
  if (kind == "fsr2") {
#if SVR2011_FSR2
    const backend::Api api = backend::ActiveApi();
    if (api == backend::Api::kD3D11)
      reason = "FSR 2 needs compute shaders: Direct3D 12 or Vulkan (the game draws with Direct3D 11)";
    else if (api == backend::Api::kNone)
      reason = "FSR 2: the renderer hasn't started";
#else
    reason = "FSR 2 isn't in this build (Windows only)";
#endif
  } else if (kind == "dlss") {
#if SVR2011_DLSS
    const backend::Api api = backend::ActiveApi();
    if (api == backend::Api::kD3D11)
      reason = "DLSS needs Direct3D 12 (the game draws with Direct3D 11)";
    else if (api == backend::Api::kNone || !g_r)
      reason = "DLSS: the renderer hasn't started";
    else if (!svr2011::dlss::Probe(DlssHost(g_r), &reason) && reason.empty())
      reason = "DLSS can't run here";
#else
    reason = "DLSS isn't in this build (built without the DLSS SDK)";
#endif
  } else {
    reason = "unknown upscaler " + kind;
  }
  static std::mutex mutex;
  static std::set<std::string> logged;
  if (!reason.empty()) {
    std::lock_guard lock(mutex);
    if (logged.insert(reason).second) REXLOG_INFO("native renderer: upscaling choice hidden - {}", reason);
  }
  if (why) *why = reason;
  return reason.empty();
}

void SetNativeActive(bool) {}

std::string FailureReason() {
  std::lock_guard lock(g_fail_mutex);
  return g_fail_reason;
}

bool NativeActive() { return g_main && !g_failed && !g_suspended; }

void SetMatchScene(bool in_match) { g_match_scene = in_match; }
// (test aid SVR2011_TEST_BEAM_DRAWS=1: the old way - every beam object made, only its draws left out)
bool LightBeamsCut() {
  static const bool old = std::getenv("SVR2011_TEST_BEAM_DRAWS") != nullptr;
  return !old && !g_light_beams && g_match_scene.load(std::memory_order_relaxed);
}

void RequestFrameCapture(bool previous) {
  {
    std::lock_guard lock(g_capture_mutex);
    g_capture.clear();
  }
  g_capture_output = previous ? g_last_shown_output.load() : -1;
  g_capture_wanted = true;
}
bool TakeFrameCapture(std::vector<uint8_t>& rgb, uint32_t& width, uint32_t& height) {
  std::lock_guard lock(g_capture_mutex);
  if (g_capture.empty()) return false;
  rgb = std::move(g_capture), width = g_capture_w, height = g_capture_h;
  g_capture.clear();
  return true;
}

float CameraFovScale() { return g_fov_scale.load(std::memory_order_relaxed); }

// a^-1 (4 x 4, Gauss-Jordan); false if singular.
bool Invert4(const float a[16], float out[16]) {
  double m[4][8];
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 8; ++c) m[r][c] = c < 4 ? a[r * 4 + c] : (c - 4 == r ? 1.0 : 0.0);
  for (int c = 0; c < 4; ++c) {
    int piv = c;
    for (int r = c + 1; r < 4; ++r)
      if (std::fabs(m[r][c]) > std::fabs(m[piv][c])) piv = r;
    if (std::fabs(m[piv][c]) < 1e-12) return false;
    std::swap(m[piv], m[c]);
    const double inv = 1.0 / m[c][c];
    for (int k = 0; k < 8; ++k) m[c][k] *= inv;
    for (int r = 0; r < 4; ++r)
      if (r != c) {
        const double f = m[r][c];
        for (int k = 0; k < 8; ++k) m[r][k] -= f * m[c][k];
      }
  }
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) out[r * 4 + c] = float(m[r][c + 4]);
  return true;
}

void SetWindowSizeSource(std::function<std::pair<uint32_t, uint32_t>()> source) {
  g_window_size = std::move(source);
}

void Attach(rex::memory::Memory* memory) {
  g_memory = memory;
  // Debug: SVR2011_HASH_MEM=<hex physical>:<hex size>[,...] - the regions'
  // hashes every 2 s in the log (in either renderer mode).
  if (const char* spec = std::getenv("SVR2011_HASH_MEM")) {
    std::vector<std::pair<uint32_t, uint32_t>> regions;
    for (const char* s = spec; *s;) {
      char* e = nullptr;
      const uint32_t a = uint32_t(std::strtoul(s, &e, 16));
      if (!e || *e != ':') break;
      const uint32_t n = uint32_t(std::strtoul(e + 1, &e, 16));
      regions.emplace_back(a, n);
      s = *e == ',' ? e + 1 : e;
    }
    std::thread([memory, regions] {
      rex::thread::set_current_thread_name("memory regions log");
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        std::string line;
        for (const auto& [a, n] : regions) {
          line += fmt::format(" {:08X}={:016X}", a, XXH3_64bits(memory->TranslatePhysical(a), n));
        }
        REXLOG_INFO("[svr2011] memory hashes:{}", line);
      }
    }).detach();
  }
  g_virtual_base = memory->virtual_membase();
  for (uint32_t i = 0; i < 4096; ++i) {
    const auto* heap = memory->LookupHeap(i << 20);
    g_virtual_offset[i] = heap ? heap->host_address_offset() : 0;
  }
  // The camera's aspect ratio (wide screens) is in read-only data.
  if (auto* heap = memory->LookupHeap(kAspectConstant)) {
    heap->Protect(kAspectConstant & ~0xFFFu, 0x1000,
                  rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite);
  }
  // On a crash (usually the emulator aborting on a lost GPU device - the
  // same device as this renderer's), log the device's fault details.
  svr2011::SetCrashHook([] {
    Renderer* r = g_r;
    if (!r || !r->device) return;
    if (backend::DeviceLost(r->device.get())) backend::ReportDeviceLost(r->device.get());
  });
  if (REXCVAR_GET(native_renderer) != "main")
    REXLOG_WARN("native renderer: native_renderer = {} is no longer used - the game always draws natively",
                REXCVAR_GET(native_renderer));
  {
    g_main = true;
    g_scale = 1;  // set with the frame images' size at the first frame (ApplyOutputSettings)
    // The emulated GPU keeps running the command stream but no longer draws;
    // its presentation shows this renderer's frames (only: no fallback).
    rex::external_frame::SetHostDrawingDisabled(true);
    rex::external_frame::SetProvider([](rex::external_frame::Frame& f) {
      if (g_failed || g_suspended) return false;
      return backend::GetFrame(f);
    });
    REXLOG_INFO("native renderer: main renderer at {}x resolution (the only one: no emulated fallback)", g_scale);
  }
}

// Present: the front buffer (the last full-screen colour resolve of the
// frame; with SVR2011_NATIVE_STOP_AT_RESOLVE the main target before
// post-processing) is copied to the window.
// The pipeline showing a texture in the frame image (shaders/present.*.hlsl).
// (the full-screen triangle with pixel shader `ps_name`: present.ps, or FSR 1's fsr_easu.ps / fsr_rcas.ps)
const plume::RenderPipeline* PresentPipeline(Renderer* r, const char* ps_name = "present.ps") {
  struct Built {
    std::unique_ptr<plume::RenderShader> vs, ps;
    std::unique_ptr<plume::RenderPipeline> pso;
  };
  static std::map<std::string, Built> built;
  const bool tried = built.count(ps_name) != 0;
  Built& b = built[ps_name];
  if (tried) return b.pso.get();
  auto& vs = b.vs;
  auto& ps = b.ps;
  auto& pso = b.pso;
  const std::vector<uint8_t> vs_code = ReadShader("present.vs");
  const std::vector<uint8_t> ps_code = ReadShader(ps_name);
  if (vs_code.empty() || ps_code.empty()) {
    REXLOG_WARN("native renderer: {} shaders missing", ps_name);
    return nullptr;
  }
  plume::RenderGraphicsPipelineDesc d;
  d.pipelineLayout = r->layout.get();
  d.vertexShader = Compiled(r, vs_code, vs);
  d.pixelShader = Compiled(r, ps_code, ps);
  d.renderTargetBlend[0] = plume::RenderBlendDesc::Copy();
  d.cullMode = plume::RenderCullMode::NONE;
  d.depthClipEnabled = true;
  d.primitiveTopology = plume::RenderPrimitiveTopology::TRIANGLE_LIST;
  d.renderTargetCount = 1;
  d.renderTargetFormat[0] = RenderFormat::R8G8B8A8_UNORM;
  if (d.vertexShader && d.pixelShader) pso = r->device->createGraphicsPipeline(d);
  if (pso && !backend::PipelineCreated(pso.get())) pso.reset();
  if (!pso) REXLOG_ERROR("native renderer: could not create the {} pipeline", ps_name);
  return pso.get();
}

plume::RenderTexture* FrameImage(Renderer* r) { return r->outputs[r->output_index].get(); }


#if SVR2011_FSR2
// FSR 2 (experimental): the front buffer (the resolve copy at physical `base`; `region` the part shown) gathered with
// this frame's scene depth (caught at the scene's resolve) into FSR 1's intermediate, the window's size; false if it
// couldn't (Present uses FSR 1 then). `swap`: the copy's red and blue swapped.
bool PresentFsr2(Renderer* r, uint32_t base, const float region[2], bool* swap) {
  auto it = r->resolved.find(base);
  if (it == r->resolved.end() || !it->second.resource || !r->fsr_image) return false;
  ResolvedTexture& color = it->second;
  const uint32_t rw = std::min(uint32_t(float(color.host_w) * region[0] + 0.5f), r->fsr2_depth_w);
  const uint32_t rh = std::min(uint32_t(float(color.host_h) * region[1] + 0.5f), r->fsr2_depth_h);
  if (rw < 64 || rh < 64) return false;
  auto* list = r->list;
  if (!r->fsr2 || r->fsr2->MaxRenderWidth() != r->fsr2_depth_w || r->fsr2->MaxRenderHeight() != r->fsr2_depth_h ||
      r->fsr2->DisplayWidth() != g_out_w || r->fsr2->DisplayHeight() != g_out_h) {
    if (r->fsr2 && !WaitIdle(r, "FSR 2 sizes")) return false;
    r->fsr2.reset();
    svr2011::fsr2::Host host;
    host.device = r->device.get();
    host.format = backend::ShaderFormat();
    host.vulkan = backend::ActiveApi() == backend::Api::kVulkan;
    host.read_shader = [](const std::string& name) { return ReadShader(name); };
    r->fsr2 = svr2011::fsr2::Create(host, r->fsr2_depth_w, r->fsr2_depth_h, g_out_w, g_out_h, kFrames);
    if (!r->fsr2) {
      r->fsr2_failed = true;  // (FSR 1 from now on)
      g_fsr2 = false;
      return false;
    }
    // The motion vectors: none yet (a still camera's) - cleared once.
    if (r->fsr2_motion) Retire(r, std::move(r->fsr2_motion));
    r->fsr2_motion = r->device->createTexture(plume::RenderTextureDesc::Texture2D(
        r->fsr2_depth_w, r->fsr2_depth_h, 1, RenderFormat::R16G16B16A16_FLOAT,
        plume::RenderTextureFlag::RENDER_TARGET | plume::RenderTextureFlag::STORAGE |
            plume::RenderTextureFlag::UNORDERED_ACCESS));
    if (!r->fsr2_motion) return false;
    if (r->fsr2_depth32) Retire(r, std::move(r->fsr2_depth32));
    r->fsr2_depth32 = r->device->createTexture(plume::RenderTextureDesc::Texture2D(
        r->fsr2_depth_w, r->fsr2_depth_h, 1, RenderFormat::R32_FLOAT,
        plume::RenderTextureFlag::STORAGE | plume::RenderTextureFlag::UNORDERED_ACCESS));
    if (!r->fsr2_depth32) return false;
    r->fsr2_depth32->setName("FSR 2 / DLSS depth");
    const plume::RenderTexture* mv = r->fsr2_motion.get();
    auto fb = r->device->createFramebuffer(plume::RenderFramebufferDesc(&mv, 1));
    Barrier(r, r->fsr2_motion.get(), RenderTextureLayout::COLOR_WRITE);
    list->setFramebuffer(fb.get());
    list->clearColor(0, plume::RenderColor(0, 0, 0, 0));
    Barrier(r, r->fsr2_motion.get(), RenderTextureLayout::SHADER_READ);
    Retire(r, std::shared_ptr<plume::RenderFramebuffer>(std::move(fb)));
    r->fsr2_motion_layout = RenderTextureLayout::SHADER_READ;
    r->list_state = {};
  }
  if (r->fsr_image_fresh && r->fsr_framebuffer) {  // (a render target: cleared before any other use - Direct3D 12)
    Barrier(r, r->fsr_image.get(), RenderTextureLayout::COLOR_WRITE);
    list->setFramebuffer(r->fsr_framebuffer.get());
    list->clearColor(0, plume::RenderColor(0, 0, 0, 1));
    r->fsr_image_fresh = false;
    r->list_state = {};
  }
  using svr2011::fsr2::Texture;
  svr2011::fsr2::Frame f;
  // (UNKNOWN: plume knows where each is - the backend's first barrier always goes)
  // (read as the target's view format: the copy's own is typeless - an invalid view on Direct3D 12)
  const RenderFormat color_format = color.view_format != RenderFormat::UNKNOWN ? color.view_format : color.format;
  f.color = Texture{color.resource.get(), color_format, color.host_w, color.host_h, RenderTextureLayout::UNKNOWN};
  f.depth = Texture{r->fsr2_depth.get(), backend::DepthFormat(), r->fsr2_depth_w, r->fsr2_depth_h,
                    RenderTextureLayout::UNKNOWN};
  f.motion = Texture{r->fsr2_motion.get(), RenderFormat::R16G16B16A16_FLOAT, r->fsr2_depth_w, r->fsr2_depth_h,
                     RenderTextureLayout::UNKNOWN};
  f.output = Texture{r->fsr_image.get(), RenderFormat::R8G8B8A8_UNORM, g_out_w, g_out_h, RenderTextureLayout::UNKNOWN};
  if (r->fsr2_mask_frame == r->frames && r->fsr2_reactive && r->fsr2_mask_w == r->fsr2_depth_w &&
      r->fsr2_mask_h == r->fsr2_depth_h) {
    f.reactive = Texture{r->fsr2_reactive.get(), RenderFormat::R8_UNORM, r->fsr2_mask_w, r->fsr2_mask_h,
                         RenderTextureLayout::UNKNOWN};
    f.composition = Texture{r->fsr2_composition.get(), RenderFormat::R8_UNORM, r->fsr2_mask_w, r->fsr2_mask_h,
                            RenderTextureLayout::UNKNOWN};
  }
  f.render_w = rw;
  f.render_h = rh;
  f.jitter_x = g_jitter[0];
  f.jitter_y = g_jitter[1];
  f.frame_ms = 1000.0f / 60.0f;
  f.fov_y = 0.2967f;  // (a match camera's; the scene camera's below when its projection was caught)
  if (r->fsr2_vp_frame[0] == r->frames) {
    const float* m = r->fsr2_vp[0];
    const float sy = std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
    if (sy > 0.01f) f.fov_y = 2.0f * std::atan(1.0f / sy);
  }
  f.sharpness = g_fsr_sharpness;
  f.reset = r->fsr2_last_frame == ~0ull || r->fsr2_last_frame + 1 != r->frames;
  // The camera's motion vectors: this frame's clip space (unjittered) to the last frame's - none (identity) without
  // both cameras.
  {
    float reproject[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float inv[16];
    // (test aid: SVR2011_TEST_FSR2_NO_MOTION - none, to compare)
    static const bool no_motion = EnvFlag("SVR2011_TEST_FSR2_NO_MOTION");
    if (!no_motion && !f.reset && r->fsr2_vp_frame[0] == r->frames && r->fsr2_vp_frame[1] + 1 == r->frames &&
        Invert4(r->fsr2_vp[0], inv)) {
      for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
          float sum = 0;
          for (int k = 0; k < 4; ++k) sum += inv[i * 4 + k] * r->fsr2_vp[1][k * 4 + j];
          reproject[i * 4 + j] = sum;
        }
    }
    const float jitter[2] = {2.0f * g_jitter[0] / float(rw), -2.0f * g_jitter[1] / float(rh)};
    Texture depth32{r->fsr2_depth32.get(), RenderFormat::R32_FLOAT, r->fsr2_depth_w, r->fsr2_depth_h,
                    RenderTextureLayout::UNKNOWN};
    r->fsr2->Motion(list, r->back_index, f.depth, f.motion, depth32, reproject, jitter, rw, rh);
    f.motion.layout = RenderTextureLayout::UNKNOWN;
    // Test aid: SVR2011_TEST_FSR2_DUMP=<prefix> - FSR 2's colour and motion (raw texels: the motion RGBA16F, the rest 4 bytes) and the
    // reprojection (<prefix>.txt) in the frames SVR2011_TEST_FRAME_SHOT(S/_AT) take: the motion vectors checked
    // offline against the next frame.
    static const std::string dump = [] {
      char* v = nullptr;
      size_t n = 0;
      std::string s;
      if (_dupenv_s(&v, &n, "SVR2011_TEST_FSR2_DUMP") == 0 && v) s = v, free(v);
      return s;
    }();
    static int dumps_taken = 0;
    if (!dump.empty() && !r->hidden_frame && dumps_taken < std::max(1, EnvInt("SVR2011_TEST_FRAME_SHOTS", 1)) &&
        Be32(Virtual(0x82E3CD0C)) > uint32_t(std::max(1, EnvInt("SVR2011_TEST_FRAME_SHOT_AT", 600)))) {
      const int i = dumps_taken++;
      auto take = [&](plume::RenderTexture* t, RenderFormat format, uint32_t w, uint32_t h, const char* what,
                      uint32_t bytes = 4) {
        Renderer::Fsr2Dump d;
        d.w = w, d.h = h, d.bytes = bytes, d.row = ((w * bytes + 255) & ~255u) / bytes;
        d.file = dump + "_" + std::to_string(i) + "_" + what + ".raw";
        d.buffer = r->device->createBuffer(plume::RenderBufferDesc::ReadbackBuffer(uint64_t(d.row) * h * bytes));
        if (!d.buffer) return;
        Barrier(r, t, RenderTextureLayout::COPY_SOURCE);
        list->copyTextureRegion(
            plume::RenderTextureCopyLocation::PlacedFootprint(d.buffer.get(), format, w, h, 1, d.row),
            plume::RenderTextureCopyLocation::Subresource(t));
        Barrier(r, t, RenderTextureLayout::SHADER_READ);
        r->fsr2_dumps.push_back(std::move(d));
      };
      take(color.resource.get(), color_format, color.host_w, color.host_h, "color");
      take(r->fsr2_motion.get(), RenderFormat::R16G16B16A16_FLOAT, r->fsr2_depth_w, r->fsr2_depth_h, "motion", 8);
      if (f.reactive.texture) {
        take(r->fsr2_reactive.get(), RenderFormat::R8_UNORM, r->fsr2_mask_w, r->fsr2_mask_h, "reactive", 1);
        take(r->fsr2_composition.get(), RenderFormat::R8_UNORM, r->fsr2_mask_w, r->fsr2_mask_h, "composition", 1);
      }
      if (FILE* t = std::fopen((dump + ".txt").c_str(), i ? "a" : "w")) {
        std::fprintf(t, "%d render %u %u color %u %u depth %u %u jitter %.6f %.6f swap %d reset %d reproject", i, rw, rh,
                     color.host_w, color.host_h, r->fsr2_depth_w, r->fsr2_depth_h, g_jitter[0], g_jitter[1],
                     color.swap_rb ? 1 : 0, f.reset ? 1 : 0);
        for (float v : reproject) std::fprintf(t, " %.9g", v);
        std::fprintf(t, "\n");
        std::fclose(t);
      }
      r->list_state = {};
    }
  }
  bool upscaled = false;
#if SVR2011_DLSS
  if (g_dlss) {
    static int32_t quality = 1;
    if ((r->frames & 31) == 0 || !r->dlss) quality = REXCVAR_GET(native_upscale_quality);
    if (!r->dlss || r->dlss->MaxRenderWidth() != r->fsr2_depth_w || r->dlss->MaxRenderHeight() != r->fsr2_depth_h ||
        r->dlss->DisplayWidth() != g_out_w || r->dlss->DisplayHeight() != g_out_h || r->dlss->Quality() != quality) {
      if (r->dlss && !WaitIdle(r, "DLSS sizes")) return false;
      r->dlss = svr2011::dlss::Create(DlssHost(r), r->fsr2_depth_w, r->fsr2_depth_h, g_out_w, g_out_h, quality);
      if (!r->dlss) {
        r->dlss_failed = true;  // (FSR 2 from now on)
        g_dlss = false;
      }
    }
    if (r->dlss) {
      svr2011::fsr2::Frame d = f;
      d.depth = Texture{r->fsr2_depth32.get(), RenderFormat::R32_FLOAT, r->fsr2_depth_w, r->fsr2_depth_h,
                        RenderTextureLayout::UNKNOWN};
      upscaled = r->dlss->Dispatch(list, d);
      if (!upscaled && !r->dlss_failed) {
        static int fails = 0;
        if (++fails > 30) r->dlss_failed = true, g_dlss = false;  // (a lasting failure: FSR 2)
      }
      // (DLSS sets its own state: the renderer binds everything again)
      r->list_state = {};
      static bool logged = false;
      if (upscaled && !logged) {
        logged = true;
        REXLOG_INFO("native renderer: DLSS {}x{} -> {}x{}", rw, rh, g_out_w, g_out_h);
      }
    }
  }
#endif
  if (!upscaled && !r->fsr2->Dispatch(list, r->back_index, f)) return false;
  // (back to what the renderer tracks: the colour, depth and motion read; the result read by the present pass)
  color.layout = RenderTextureLayout::SHADER_READ;
  r->fsr2_depth_layout = RenderTextureLayout::SHADER_READ;
  r->fsr2_motion_layout = RenderTextureLayout::SHADER_READ;
  Barrier(r, color.resource.get(), RenderTextureLayout::SHADER_READ);
  Barrier(r, r->fsr2_depth.get(), RenderTextureLayout::SHADER_READ);
  Barrier(r, r->fsr_image.get(), RenderTextureLayout::SHADER_READ);
  if (f.reactive.texture) {
    r->fsr2_reactive_layout = r->fsr2_composition_layout = RenderTextureLayout::SHADER_READ;
    Barrier(r, r->fsr2_reactive.get(), RenderTextureLayout::SHADER_READ);
    Barrier(r, r->fsr2_composition.get(), RenderTextureLayout::SHADER_READ);
  }
  Barrier(r, r->fsr2_depth32.get(), RenderTextureLayout::SHADER_READ);
  r->list_state = {};
  r->fsr2_last_frame = r->frames;
  *swap = color.swap_rb;
  static bool logged = false;
  if (!logged) {
    logged = true;
    REXLOG_INFO("native renderer: FSR 2 {}x{} -> {}x{}", rw, rh, g_out_w, g_out_h);
  }
  return true;
}
#endif

// Draws the front buffer texture Swap named into the frame image; false if
// it can't be shown.
bool PresentFrontBuffer(Renderer* r, uint32_t front_buffer) {
  if (!front_buffer || g_stop_at_resolve) return false;
  const uint8_t* obj = Virtual(front_buffer);
  if ((Be32(obj) & 0xF) != 3) return false;  // not a texture
  uint32_t fetch[6];
  for (int k = 0; k < 6; ++k) fetch[k] = Be32(obj + 0x1C + 4 * k);
  // The object's fetch constant has a virtual address; textures:: expects
  // the physical one the GPU sees.
  const uint32_t physical = g_memory->GetPhysicalAddress(fetch[1] & 0xFFFFF000u);
  fetch[1] = (fetch[1] & 0xFFFu) | physical;
  const plume::RenderPipeline* pso = PresentPipeline(r);
  if (!pso) return false;
  InterpDumpNote(fmt::format("present of the front buffer, texture base {:08X}", physical & 0xFFFFF000u));
  const textures::Context ctx = TextureContext(r);
  const uint32_t srv = textures::Texture(ctx, fetch, 0);
  if (srv == UINT32_MAX) return false;
  // (bilinear whatever the game's fetch says: present.ps averages a bigger front buffer down with bilinear taps
  // - with the game's point filter each tap was one texel, so ANTI-ALIASING 2X, a 2:1 scene, averaged nothing)
  uint32_t linear_fetch[6];
  std::memcpy(linear_fetch, fetch, sizeof(linear_fetch));
  linear_fetch[3] = (linear_fetch[3] & ~(0xFu << 19)) | (1u << 19) | (1u << 21);  // (mag / min filter: linear)
  const uint32_t sampler = textures::Sampler(ctx, linear_fetch);
  const uint32_t w = (fetch[2] & 0x1FFF) + 1, h = ((fetch[2] >> 13) & 0x1FFF) + 1;
  const float scale[2] = {std::min(1.0f, float(kWidth) / float(w)),
                          std::min(1.0f, float(kHeight) / float(h))};
  const float out_size[2] = {float(g_out_w), float(g_out_h)};
  auto* list = r->list;
  // A full-screen pass: texture table index `tex` (the sampler's), constants {tex, sampler, c, the frame's size}.
  auto pass = [&](const plume::RenderPipeline* p, uint32_t tex, const float c[2]) {
    auto [cpu, gpu] = Allocate(r, 256);
    if (!cpu) return false;
    const uint32_t indices[2] = {tex, sampler};
    std::memcpy(cpu, indices, 8);
    std::memcpy(cpu + 8, c, 8);
    std::memcpy(cpu + 16, out_size, 8);
    list->setGraphicsPipelineLayout(r->layout.get());
    BindTables(r, list);
    if (backend::CompactTables() || SlotTables()) {
      // (compact / slot tables: the texture and sampler in place 0 of the draw's sets)
      uint32_t places[2][kSlotTextures];
      std::fill(&places[0][0], &places[0][0] + 2 * kSlotTextures, UINT32_MAX);
      places[0][0] = r->texture_base[0] + tex;
      places[1][0] = sampler;
      r->draw_sets[0] = CompactSet(r, 0, places[0]);
      r->draw_sets[1] = CompactSet(r, 1, places[1]);
      BindCompactSets(r, list);
      const uint32_t zero[2] = {0, 0};
      std::memcpy(cpu, zero, 8);
    }
    const RenderBufferReference constants[4] = {{}, {}, {}, gpu};
    BindConstants(r, constants);
    list->setPipeline(p);
    list->setViewports(plume::RenderViewport(0, 0, out_size[0], out_size[1], 0, 1));
    return true;
  };
  // FSR 2 (experimental; this frame's scene depth caught): into the intermediate, shown through RCAS unsharpened.
  bool fsr2 = false, fsr2_swap = false;
#if SVR2011_FSR2
  if (g_fsr2 && r->fsr2_depth && r->fsr2_depth_frame == r->frames)
    fsr2 = PresentFsr2(r, fetch[1] & 0xFFFFF000u, scale, &fsr2_swap);  // (fetch[1]: physical by now)
  // (the front buffer's fetch swizzle - ZYXW: red and blue swapped - on top of the copy's own swap)
  if (fsr2 && ((fetch[3] >> 1) & 7) == 2) fsr2_swap = !fsr2_swap;
#endif
  // FSR 1 (the scene smaller than the frame): EASU into the intermediate, then RCAS into the frame image below.
  const plume::RenderPipeline* easu =
      !fsr2 && g_fsr && r->fsr_framebuffer ? PresentPipeline(r, "fsr_easu.ps") : nullptr;
  const plume::RenderPipeline* rcas = easu || fsr2 ? PresentPipeline(r, "fsr_rcas.ps") : nullptr;
  if (easu) {
    Barrier(r, r->fsr_image.get(), RenderTextureLayout::COLOR_WRITE);
    list->setFramebuffer(r->fsr_framebuffer.get());
    if (r->fsr_image_fresh) {  // (a render target is cleared before its first draw - Direct3D 12)
      list->clearColor(0, plume::RenderColor(0, 0, 0, 1));
      r->fsr_image_fresh = false;
    }
    if (!pass(easu, srv, scale)) return false;
    list->setScissors(plume::RenderRect(0, 0, int32_t(out_size[0]), int32_t(out_size[1])));
    list->drawInstanced(3, 1, 0, 0);
    Barrier(r, r->fsr_image.get(), RenderTextureLayout::SHADER_READ);
    r->list_state = {};
  }
  Barrier(r, FrameImage(r), RenderTextureLayout::COLOR_WRITE);
  list->setFramebuffer(r->output_framebuffers[r->output_index].get());
  // (RCAS's strength: 2 stops of sharpening over the 0-1 setting, 1 the most)
  // (FSR 2 sharpened already; y: its result red / blue swapped back)
  const float sharp[2] = {
      !fsr2 && g_fsr_sharpness > 0.0f ? std::exp2(-2.0f * (1.0f - g_fsr_sharpness)) : 0.0f, fsr2_swap ? 1.0f : 0.0f};
  if (!(rcas ? pass(rcas, kFsrSrv, sharp) : pass(pso, srv, scale))) return false;
  if (g_frame_2d && g_wide > 1.0f) {
    // A 2D screen on a wide one: its 16:9 middle, black sides.
    list->clearColor(0, plume::RenderColor(0, 0, 0, 1));
    const int32_t mid = int32_t(std::lround(out_size[1] * kAspect16x9)), x0 = (int32_t(out_size[0]) - mid) / 2;
    list->setScissors(plume::RenderRect(x0, 0, x0 + mid, int32_t(out_size[1])));
  } else if (g_frame_2d && g_tall > 1.0f) {
    // On a tall one: its 16:9 middle, black above and below.
    list->clearColor(0, plume::RenderColor(0, 0, 0, 1));
    const int32_t mid = int32_t(std::lround(out_size[0] / kAspect16x9)), y0 = (int32_t(out_size[1]) - mid) / 2;
    list->setScissors(plume::RenderRect(0, y0, int32_t(out_size[0]), y0 + mid));
  } else {
    list->setScissors(plume::RenderRect(0, 0, int32_t(out_size[0]), int32_t(out_size[1])));
  }
  list->drawInstanced(3, 1, 0, 0);
  // Shader-readable between frames: the emulator's presentation reads it.
  Barrier(r, FrameImage(r), RenderTextureLayout::SHADER_READ);
  r->list_state = {};
  return true;
}

void OnPresent(uint32_t front_buffer) {
  svr2011::LatencyOnSwap();  // (frame_rate.h: test aid)
  // (android_perf.h: the phone's clocks - the frames the game makes, shown or not: 60 online, FRAME RATE 30 too)
  svr2011::PerfHintFrame(svr2011::Lockstep() || HalfFrames() ? 60 : svr2011::FrameRateNow());
  std::lock_guard lock(g_mutex);
  Renderer* r = Get();
  if (!r) return;
  if (!BeginFrame(r)) return;
  auto* list = r->list;
  plume::RenderTexture* back = FrameImage(r);
  const bool shown = r->hidden_frame || PresentFrontBuffer(r, front_buffer);  // (a frame not shown: no picture made)
  plume::RenderTexture* src = nullptr;
  RenderTextureLayout* src_layout = nullptr;
  uint32_t w = 0, h = 0, src_host_w = 0, src_host_h = 0;
  RenderFormat src_format = RenderFormat::UNKNOWN;
  // SVR2011_NATIVE_PRESENT=<hex physical address>: show that resolve instead.
  static const uint32_t forced = [] {
    char* v = nullptr;
    size_t n = 0;
    uint32_t a = 0;
    if (_dupenv_s(&v, &n, "SVR2011_NATIVE_PRESENT") == 0 && v) {
      a = uint32_t(std::strtoul(v, nullptr, 16)) & 0xFFFFF000u;
      free(v);
    }
    return a;
  }();
  if (shown) {
    // done
  } else if (!g_stop_at_resolve && (forced || r->present_source)) {
    auto it = r->resolved.find(forced ? forced : r->present_source);
    if (it != r->resolved.end()) {
      src = it->second.resource.get();
      src_layout = &it->second.layout;
      w = it->second.width;
      h = it->second.height;
      src_host_w = it->second.host_w;
      src_host_h = it->second.host_h;
      src_format = it->second.format;
    }
  }
  if (!shown && !src && r->main_target) {
    src = r->main_target->resource.get();
    src_layout = &r->main_target->layout;
    w = r->main_target->width;
    h = r->main_target->height;
    src_host_w = r->main_target->host_w;
    src_host_h = r->main_target->host_h;
    src_format = r->main_target->resource_format;
  }
  // The frame image is RGBA8: copy only what is in the same format family.
  if (src && src_format != RenderFormat::R8G8B8A8_TYPELESS) {
    static bool logged = false;
    if (!logged) REXLOG_WARN("native renderer: front buffer format {} is not RGBA8", int(src_format));
    logged = true;
    src = nullptr;
  }
  if (src) {
    Barrier(r, back, RenderTextureLayout::COPY_DEST);
    const RenderTextureLayout before = *src_layout;
    Transition(r, src, *src_layout, RenderTextureLayout::COPY_SOURCE);
    // (a fallback: unscaled, cut to the frame image)
    const plume::RenderBox box(0, 0, int32_t(std::min(src_host_w ? src_host_w : std::min(w, kWidth) * g_scale, g_out_w)),
                               int32_t(std::min(src_host_h ? src_host_h : std::min(h, kHeight) * g_scale, g_out_h)));
    list->copyTextureRegion(plume::RenderTextureCopyLocation::Subresource(back),
                            plume::RenderTextureCopyLocation::Subresource(src), 0, 0, 0, &box);
    if (before != RenderTextureLayout::UNKNOWN) Transition(r, src, *src_layout, before);
    Barrier(r, back, RenderTextureLayout::SHADER_READ);
  } else if (!shown) {
    Barrier(r, back, RenderTextureLayout::COLOR_WRITE);
    list->setFramebuffer(r->output_framebuffers[r->output_index].get());
    list->clearColor(0, plume::RenderColor(0.05f, 0.05f, 0.08f, 1.0f));
    Barrier(r, back, RenderTextureLayout::SHADER_READ);
  }
  // Test aid: SVR2011_TEST_FRAME_SHOT=<file.ppm> - the frame image as it is (the window's pixels, not a desktop
  // capture), once, 10 s into a match (upscaling comparisons); SVR2011_TEST_FRAME_SHOTS=<n>: n frames in a row
  // (<file>_<i>.ppm - motion bursts), SVR2011_TEST_FRAME_SHOT_AT=<match frames> instead of 600;
  // SVR2011_TEST_FRAME_SHOT_ON_2D=1: from the frame after the match's first frame without the scene after that.
  // SVR2011_TEST_FRAME_SHOT_EVERY=<k>: the n shots k match frames apart (contact sheets across a move).
  static const std::string frame_shot = [] {
    char* v = nullptr;
    size_t n = 0;
    std::string s;
    if (_dupenv_s(&v, &n, "SVR2011_TEST_FRAME_SHOT") == 0 && v) s = v, free(v);
    return s;
  }();
  static const int frame_shots = std::max(1, EnvInt("SVR2011_TEST_FRAME_SHOTS", 1));
  static const uint32_t frame_shot_at = uint32_t(std::max(1, EnvInt("SVR2011_TEST_FRAME_SHOT_AT", 600)));
  static const bool frame_shot_on_2d = EnvInt("SVR2011_TEST_FRAME_SHOT_ON_2D", 0) != 0;
  static const uint32_t frame_shot_every = uint32_t(std::max(0, EnvInt("SVR2011_TEST_FRAME_SHOT_EVERY", 0)));
  static int frame_shots_taken = 0;
  // (SVR2011_TEST_FRAME_SHOT_SCENE=<frames>: counted in frames of the match scene instead - entrances, where the
  // match's clock stands)
  static const uint32_t scene_at = uint32_t(std::max(0, EnvInt("SVR2011_TEST_FRAME_SHOT_SCENE", 0)));
  static uint32_t scene_frames = 0;
  if (g_match_scene.load()) ++scene_frames;
  bool test_shot = !frame_shot.empty() && frame_shots_taken < frame_shots && !r->hidden_frame &&
                   g_match_scene.load() &&
                   (scene_at ? scene_frames > scene_at + frame_shot_every * uint32_t(frame_shots_taken)
                             : Be32(Virtual(0x82E3CD0C)) > frame_shot_at + frame_shot_every * uint32_t(frame_shots_taken)) &&
                   (!frame_shot_on_2d || g_flat_frame_seen);
  if (frame_shot_on_2d && g_match_scene.load() && Be32(Virtual(0x82E3CD0C)) <= frame_shot_at) g_flat_frame_seen = false;
  // Test aid: SVR2011_TEST_SHOT_REQUEST=<file> - whenever that file appears (anywhere: menus, story walks), the next
  // frame is shot to the file named in it (a .png, at most 1920 wide; a .ppm name: the .png beside it - test frame
  // shot below) and the request file is removed (a hidden test game has no window to capture).
  static const std::string shot_request = [] {
    char* v = nullptr;
    size_t n = 0;
    std::string s;
    if (_dupenv_s(&v, &n, "SVR2011_TEST_SHOT_REQUEST") == 0 && v) s = v, free(v);
    return s;
  }();
  static uint32_t shot_request_poll = 0;
  std::string requested_file;
  SceneCommands(requested_file);  // (SVR2011_TEST_SCENE)
  const bool capture = !r->hidden_frame && g_capture_wanted.exchange(false);  // (RequestFrameCapture)
  if (capture) test_shot = true;
  // (the frame shown before this one: its image is still in the ring - kOutputs - for a few frames)
  const int capture_output = capture ? g_capture_output.exchange(-1) : -1;
  plume::RenderTexture* shot_src = capture_output >= 0 && uint32_t(capture_output) != r->output_index
                                       ? r->outputs[uint32_t(capture_output) % kOutputs].get()
                                       : back;
  if (!r->hidden_frame) g_last_shown_output = int(r->output_index);
  if (!test_shot && !shot_request.empty() && !r->hidden_frame && ++shot_request_poll % 15 == 0)
    if (FILE* f = std::fopen(shot_request.c_str(), "rb")) {
      char name[512] = {};
      const size_t got = std::fread(name, 1, sizeof name - 1, f);
      std::fclose(f);
      std::remove(shot_request.c_str());
      requested_file.assign(name, got);
      while (!requested_file.empty() && std::isspace(uint8_t(requested_file.back()))) requested_file.pop_back();
    }
  std::shared_ptr<plume::RenderBuffer> shot, interp_shots[3];
  const uint32_t shot_row = (g_out_w + 63) & ~63u;  // (256-byte rows)
  std::string shot_file = requested_file.empty() ? frame_shot : requested_file;
  if (!requested_file.empty()) test_shot = true;
  if (test_shot) {
    if (frame_shots > 1 && requested_file.empty()) {
      const size_t dot = shot_file.rfind('.');
      shot_file.insert(dot == std::string::npos ? shot_file.size() : dot, "_" + std::to_string(frame_shots_taken));
    }
    if (requested_file.empty() && !capture) g_interp_shots_taken = ++frame_shots_taken;  // (InterpBlendRows)
    shot = r->device->createBuffer(plume::RenderBufferDesc::ReadbackBuffer(uint64_t(shot_row) * g_out_h * 4));
    if (shot) {
      Barrier(r, shot_src, RenderTextureLayout::COPY_SOURCE);
      list->copyTextureRegion(plume::RenderTextureCopyLocation::PlacedFootprint(
                                  shot.get(), RenderFormat::R8G8B8A8_UNORM, g_out_w, g_out_h, 1, shot_row),
                              plume::RenderTextureCopyLocation::Subresource(shot_src));
      // (test aid SVR2011_TEST_INTERP_SHOT=2: this frame's in-between frames shot too - <file>_b1 .. _b3; the
      // frames shown in order are then ..._b1, _b2, _b3, the frame)
      static const bool step_shots = EnvInt("SVR2011_TEST_INTERP_SHOT", 0) == 2;
      if (step_shots && r->interp && r->recording && requested_file.empty() && !capture) {
        const plume::RenderBuffer* bufs[3] = {};
        for (int k = 0; k < InterpSteps(r); ++k) {
          interp_shots[k] =
              r->device->createBuffer(plume::RenderBufferDesc::ReadbackBuffer(uint64_t(shot_row) * g_out_h * 4));
          if (!interp_shots[k]) continue;
          bufs[k] = interp_shots[k].get();
          list->copyTextureRegion(plume::RenderTextureCopyLocation::PlacedFootprint(
                                      interp_shots[k].get(), RenderFormat::R8G8B8A8_UNORM, g_out_w, g_out_h, 1, shot_row),
                                  plume::RenderTextureCopyLocation::Subresource(shot_src));
        }
        r->recorder->SetStepShots(bufs);
      }
      Barrier(r, shot_src, RenderTextureLayout::SHADER_READ);
    }
  }
#if SVR2011_DEBUG_SUITE
  // (a dbg_shot due: the frame image copied to a readback buffer, written once the frame is done - below)
  if (!shot && !r->hidden_frame && svr2011::dbg::ShotWanted()) {
    shot = r->device->createBuffer(plume::RenderBufferDesc::ReadbackBuffer(uint64_t(shot_row) * g_out_h * 4));
    if (shot) {
      Barrier(r, back, RenderTextureLayout::COPY_SOURCE);
      list->copyTextureRegion(plume::RenderTextureCopyLocation::PlacedFootprint(
                                  shot.get(), RenderFormat::R8G8B8A8_UNORM, g_out_w, g_out_h, 1, shot_row),
                              plume::RenderTextureCopyLocation::Subresource(back));
      Barrier(r, back, RenderTextureLayout::SHADER_READ);
    }
  }
#endif
  ProbeFrameEnd(r);  // (SVR2011_TEST_SCENE)
  if (REXCVAR_GET(native_gpu_time) && !r->interp && r->gpu_queries[r->back_index]) {
    r->list->writeTimestamp(r->gpu_queries[r->back_index].get(), 1);
    r->gpu_timed[r->back_index] = true;
  }
  r->list->end();
  // Debug: SVR2011_NATIVE_TEST_STALL=<frame> stalls the GPU queue for good at
  // that frame (as a stuck GPU job would), to test WaitForFrame's way out.
  static const uint64_t stall_frame = [] {
    char* v = nullptr;
    size_t n = 0;
    uint64_t f = ~0ull;
    if (_dupenv_s(&v, &n, "SVR2011_NATIVE_TEST_STALL") == 0 && v) {
      f = std::strtoull(v, nullptr, 10);
      free(v);
    }
    return f;
  }();
  if (r->frames == stall_frame) {
    backend::StallQueue(r->queue.get());
    REXLOG_WARN("native renderer: test stall at frame {}", r->frames);
  }
  plume::RenderCommandList* submit = r->list;
  if (r->recording) {
    r->recorder->Finish();  // (the worker has recorded the whole frame)
    submit = r->recorder->target();
  }
  bool between = false;  // (an in-between frame was drawn: shown first, below)
  if (r->interp && !r->recording) InterpFrameWanted(r);  // (counted; never wanted)
  if (r->interp && r->recording) {
    between = InterpFrameWanted(r);
    if (between) {
      const uint32_t o = r->output_index;
      const auto replay0 = std::chrono::steady_clock::now();
      // (research aid SVR2011_TEST_INTERP_ORDER=1: the in-between replays in the opposite order - does a fault
      // belong to a step's rows or to its place among the replays?)
      static const bool reversed = EnvInt("SVR2011_TEST_INTERP_ORDER", 0) != 0;
      for (int n = 0; n < InterpSteps(r); ++n) {
        const int k = reversed ? InterpSteps(r) - 1 - n : n;
        r->recorder->SetAlt(r->output_framebuffers[o].get(), r->interp_output_framebuffers[k][o].get(),
                            r->outputs[o].get(), r->interp_outputs[k][o].get());
        r->recorder->ReplayAll(r->interp_lists[k][r->back_index].get(), k + 1);
        r->queue->executeCommandLists(r->interp_lists[k][r->back_index].get(),
                                      backend::ActiveApi() == backend::Api::kVulkan
                                          ? nullptr
                                          : r->interp_fences[k][r->back_index].get());
      }
      g_interp.replay_ms +=
          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - replay0).count();
    }
    const auto plain0 = std::chrono::steady_clock::now();
    r->recorder->ReplayAll(submit, 0);
    r->recorder->Reset();
    if (!between)  // (recorded, but no in-between frame came of it - a cut, a still or first frame: its replay's time)
      ++g_interp.lone, g_interp.lone_ms +=
          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - plain0).count();
  }
  if (r->interp && !r->recording) ++g_interp.direct;
  {
    ScopeTimer t(r->perf_submit_ms);  // (with the wait for the queue, shared with the emulator)
    r->queue->executeCommandLists(submit, r->fences[r->back_index].get());
  }
  r->submitted[r->back_index] = true;
  if (TestGpuMs()) {
    if (g_match_scene.load() && !r->hidden_frame)
      g_test_gpu_free = std::max(g_test_gpu_free, std::chrono::steady_clock::now()) + std::chrono::milliseconds(TestGpuMs());
    g_test_gpu_done[r->back_index] = g_test_gpu_free;
  }
  ProbeCollect(r);  // (SVR2011_TEST_SCENE)
  // (test: SVR2011_TEST_DEVICE_LOST_AT=<frame> - the device taken as lost there)
  static const uint64_t test_lost = uint64_t(EnvInt("SVR2011_TEST_DEVICE_LOST_AT", 0));
  // (test: SVR2011_TEST_REMOVE_DEVICE_AT=<frame> - the device really removed there, Direct3D 12: report 101f23's path)
  static const uint64_t test_remove = uint64_t(EnvInt("SVR2011_TEST_REMOVE_DEVICE_AT", 0));
  if (test_remove && r->frames == test_remove) backend::TestRemoveDevice(r->device.get());
  if (backend::DeviceLost(r->device.get()) || (test_lost && r->frames == test_lost)) {
    ReportDeviceRemoved(r);
    return;
  }
  if (shot && capture && WaitForFrame(r, r->back_index, "frame capture")) {
    if (const auto* px = static_cast<const uint8_t*>(shot->map())) {
      std::vector<uint8_t> rgb(size_t(g_out_w) * g_out_h * 3);
      for (uint32_t y = 0; y < g_out_h; ++y) {
        const uint8_t* s = px + size_t(y) * shot_row * 4;
        uint8_t* d = rgb.data() + size_t(y) * g_out_w * 3;
        for (uint32_t x = 0; x < g_out_w; ++x) std::memcpy(d + size_t(x) * 3, s + size_t(x) * 4, 3);
      }
      shot->unmap();
      std::lock_guard lock(g_capture_mutex);
      g_capture = std::move(rgb), g_capture_w = g_out_w, g_capture_h = g_out_h;
    }
  } else if (shot && test_shot && WaitForFrame(r, r->back_index, "test frame shot")) {
    if (const auto* px = static_cast<const uint8_t*>(shot->map()); px && requested_file.empty()) {
      if (FILE* f = std::fopen(shot_file.c_str(), "wb")) {  // (SVR2011_TEST_FRAME_SHOT: binary PPM, RGB, full size)
        std::fprintf(f, "P6\n%u %u\n255\n", g_out_w, g_out_h);
        std::vector<uint8_t> row(size_t(g_out_w) * 3);
        for (uint32_t y = 0; y < g_out_h; ++y) {
          const uint8_t* s = px + size_t(y) * shot_row * 4;
          for (uint32_t x = 0; x < g_out_w; ++x) std::memcpy(&row[size_t(x) * 3], s + size_t(x) * 4, 3);
          std::fwrite(row.data(), 1, row.size(), f);
        }
        std::fclose(f);
        REXLOG_INFO("native renderer: test frame shot {}x{} -> {} (jitter {} {})", g_out_w, g_out_h, shot_file,
                    g_jitter[0], g_jitter[1]);
      }
      shot->unmap();
      for (int k = 0; k < 3; ++k) {  // (SVR2011_TEST_INTERP_SHOT=2: the in-between frames, when one was made)
        if (!interp_shots[k] || !between) continue;
        const auto* bpx = static_cast<const uint8_t*>(interp_shots[k]->map());
        if (!bpx) continue;
        std::string name = shot_file;
        const size_t dot = name.rfind('.');
        name.insert(dot == std::string::npos ? name.size() : dot, "_b" + std::to_string(k + 1));
        if (FILE* f = std::fopen(name.c_str(), "wb")) {
          std::fprintf(f, "P6\n%u %u\n255\n", g_out_w, g_out_h);
          std::vector<uint8_t> row(size_t(g_out_w) * 3);
          for (uint32_t y = 0; y < g_out_h; ++y) {
            const uint8_t* s = bpx + size_t(y) * shot_row * 4;
            for (uint32_t x = 0; x < g_out_w; ++x) std::memcpy(&row[size_t(x) * 3], s + size_t(x) * 4, 3);
            std::fwrite(row.data(), 1, row.size(), f);
          }
          std::fclose(f);
        }
        interp_shots[k]->unmap();
      }
    } else if (px) {
      // (SVR2011_TEST_SHOT_REQUEST: a PNG, shrunk by a whole factor to at most 1920 wide - a raw 4320x2700 .ppm was
      // 31 MB and long shot runs filled the disk. SVR2011_TEST_SHOT_SIZE=full keeps the frame's size, =<width> another
      // limit. A name asked for as .ppm is written as .png beside it - the log line names the file)
      static const uint32_t max_w = [] {
        char* v = nullptr;
        size_t n = 0;
        std::string s;
        if (_dupenv_s(&v, &n, "SVR2011_TEST_SHOT_SIZE") == 0 && v) s = v, free(v);
        if (s.empty()) return 1920u;
        if (s == "full") return 0u;
        return uint32_t(std::max(0, std::atoi(s.c_str())));
      }();
      std::vector<uint8_t> rgb(size_t(g_out_w) * g_out_h * 3);
      for (uint32_t y = 0; y < g_out_h; ++y) {
        const uint8_t* s = px + size_t(y) * shot_row * 4;
        uint8_t* d = rgb.data() + size_t(y) * g_out_w * 3;
        for (uint32_t x = 0; x < g_out_w; ++x) std::memcpy(d + size_t(x) * 3, s + size_t(x) * 4, 3);
      }
      shot->unmap();
      uint32_t w = g_out_w, h = g_out_h;
      svr2011::png::Shrink(rgb, w, h, max_w);
      std::string file = shot_file;
      if (const size_t dot = file.rfind('.');
          dot != std::string::npos && file.find_first_of("/\\", dot) == std::string::npos) {
        std::string ext = file.substr(dot);
        for (char& ch : ext) ch = char(std::tolower(uint8_t(ch)));
        if (ext == ".ppm") file.replace(dot, std::string::npos, ".png");
      }
      if (svr2011::png::Write(std::filesystem::path(file), rgb, w, h))
        REXLOG_INFO("native renderer: test frame shot {}x{} -> {} (frame {}x{}, jitter {} {})", w, h, file, g_out_w,
                    g_out_h, g_jitter[0], g_jitter[1]);
      else
        REXLOG_WARN("native renderer: test frame shot - {} not written", file);
    }
  }
#if SVR2011_FSR2
  if (!r->fsr2_dumps.empty() && WaitForFrame(r, r->back_index, "FSR 2 dump")) {
    for (auto& d : r->fsr2_dumps)
      if (const auto* px = static_cast<const uint8_t*>(d.buffer->map())) {
        if (FILE* f = std::fopen(d.file.c_str(), "wb")) {
          for (uint32_t y = 0; y < d.h; ++y) std::fwrite(px + size_t(y) * d.row * d.bytes, d.bytes, d.w, f);
          std::fclose(f);
        }
        d.buffer->unmap();
      }
    r->fsr2_dumps.clear();
  }
#endif
#if SVR2011_DEBUG_SUITE
  if (shot && !test_shot && WaitForFrame(r, r->back_index, "dbg shot")) {
    if (const auto* px = static_cast<const uint8_t*>(shot->map())) {
      svr2011::dbg::WriteShot(px, g_out_w, g_out_h, shot_row * 4);
      shot->unmap();
    }
  }
#endif
  // This frame, for the emulator's next swap (rex/external_frame.h).
  g_last_hidden = r->hidden_frame;
  if (!r->hidden_frame) {  // (a frame not shown keeps the last one on screen)
    if (r->interp) {  // (the in-between frames, in order, before the frame itself: InterpPublished)
      backend::PublishInBetween(nullptr, 0, 0, nullptr);
      for (int k = 0; between && k < InterpSteps(r); ++k)
        backend::PublishInBetween(r->interp_outputs[k][r->output_index], g_out_w, g_out_h,
                                  r->interp_fences[k][r->back_index].get());
    }
    backend::PublishFrame(r->outputs[r->output_index], g_out_w, g_out_h, r->fences[r->back_index].get());
    if (r->interp) InterpPublished(between ? InterpSteps(r) : 0);
#if defined(__ANDROID__)
    if (r->interp) InterpDisplayRate();
#endif
  }
  r->frame_open = false;
  ++r->frames;
  {
    // native_jitter: the next frame's offset - Halton (2, 3), 8 frames, centred on the pixel.
    static bool jitter = REXCVAR_GET(native_jitter);
    if ((r->frames & 31) == 0) jitter = REXCVAR_GET(native_jitter);
    // (FSR 2 gathers the jittered frames: on with it, in the frames it runs)
#if SVR2011_FSR2
    const bool fsr2_jitter = g_fsr2 && r->fsr2_last_frame + 2 >= r->frames;
#else
    const bool fsr2_jitter = false;
#endif
    auto halton = [](uint32_t i, uint32_t b) {
      float f = 1.0f, v = 0.0f;
      for (; i; i /= b) v += (f /= float(b)) * float(i % b);
      return v;
    };
    const uint32_t i = uint32_t(r->frames % 8) + 1;
    g_jitter[0] = jitter || fsr2_jitter ? halton(i, 2) - 0.5f : 0.0f;
    g_jitter[1] = jitter || fsr2_jitter ? halton(i, 3) - 0.5f : 0.0f;
  }
  if (!g_last_hidden.load()) {  // (a frame not shown drew nothing: it says nothing about the screen)
    // A 2D screen (no depth-tested draws into the wide / tall targets): the next frame's 2D in the 16:9 middle,
    // black bars around it. In a match only once it lasts (kFrames2d): a big move's camera cut has a lone frame
    // or two without the scene (2 draws), which got the bars and the next frame's scene squeezed into the
    // 16:9 band - a "cut in half" flash with a black line (16:10 report, 23 Oct).
    constexpr int kFrames2d = 4;
    static int run_2d = 0;
    const bool flat =
        (g_wide > 1.0f || g_tall > 1.0f) && r->frame_stats.drawn > 0 && r->frame_stats.wide_3d == 0;
    run_2d = flat ? run_2d + 1 : 0;
    g_frame_2d = flat && (run_2d >= kFrames2d || !g_match_scene.load());
    if (flat && run_2d == 1 && g_match_scene.load()) {
      g_flat_frame_seen = true;  // (test aid: SVR2011_TEST_FRAME_SHOT_ON_2D)
      static int logged = 0;
      if (logged++ < 20)
        REXLOG_INFO("native renderer: frame {} without the scene in a match ({} draws) - kept full size", r->frames,
                    r->frame_stats.drawn);
    }
  }
  {
    static const std::string drawlog = [] {
      char* e = nullptr;
      size_t n = 0;
      std::string s;
      if (_dupenv_s(&e, &n, "SVR2011_DRAWLOG") == 0 && e) {
        s = e;
        free(e);
      }
      return s;
    }();
    if (g_drawlog && r->frames >= g_drawlog_end) {
      std::fclose(g_drawlog);
      g_drawlog = nullptr;
    }
    std::error_code ec;
    if (!drawlog.empty() && r->frames % 15 == 0 && std::filesystem::exists(drawlog + ".go", ec)) {
      std::filesystem::remove(drawlog + ".go", ec);
      g_drawlog = std::fopen(drawlog.c_str(), "w");
      g_drawlog_frame = r->frames;
      static const int frames = [] {
        char* e = nullptr;
        size_t n = 0;
        int f = 1;
        if (_dupenv_s(&e, &n, "SVR2011_DRAWLOG_FRAMES") == 0 && e) {
          f = std::max(1, std::atoi(e));
          free(e);
        }
        return f;
      }();
      g_drawlog_end = r->frames + frames;
    }
  }
  // Debug: SVR2011_NATIVE_DUMP_TRIGGER=<file>: when the file appears, the next
  // frame is dumped (as SVR2011_NATIVE_DUMP_FRAME) and the file removed.
  static const std::filesystem::path trigger = [] {
    char* e = nullptr;
    size_t n = 0;
    std::filesystem::path t;
    if (_dupenv_s(&e, &n, "SVR2011_NATIVE_DUMP_TRIGGER") == 0 && e) {
      t = e;
      free(e);
    }
    return t;
  }();
  if (!trigger.empty() && r->frames % 15 == 0) {
    std::error_code ec;
    if (std::filesystem::exists(trigger, ec)) {
      std::filesystem::remove(trigger, ec);
      g_dump_frame = r->frames + 1;
      g_dump_first = 0;
      g_dump_count = 100000;
      if (g_dump) {
        std::fclose(g_dump);
        g_dump = nullptr;
      }
    }
  }
  UpdateTitle(r);
  backend::DrainDebugMessages(r->device.get());
}

void OnDrawIndexed(const PPCContext& ctx) {
  std::lock_guard lock(g_mutex);
  Renderer* r = Get();
  if (!r) return;
  if (!BeginFrame(r)) return;
  if (g_census_on) {
    const Shader* vs = FindShader(Be32(Device() + guest::kDeviceCurrentVertexShader));
    const uint32_t h = vs ? uint32_t(vs->hash) : 0;
    if (h == 0xCCCD34E5 || h == 0xE52D1CD0) {
      std::string s = fmt::format("{:08X} {}", h, ctx.r7.u32 ? "drawn" : "empty");
      ++g_census_chains[s + CensusChain(ctx, 9)];
    }
    // (report 207688: the LIGHT BEAMS class - additive, depth tested, in a match - and who draws it)
    if (g_match_scene.load() && !g_frame_2d && Reg(RB_BLENDCONTROL0) == 0x01060106 && ((Reg(RB_DEPTHCONTROL) >> 1) & 1))
      ++g_census_chains[fmt::format("beam vs {:08X} made by", h) + svr2011::DrawMakerChain()];
  }
  Draw(r, ctx.r4.u32, static_cast<int32_t>(ctx.r5.u32), ctx.r6.u32, ctx.r7.u32, true);
}

// DrawVerticesUP(device, primitive, count, stride) returns the space (r3) the
// game then fills with the vertices; the draw is made at EndVertices.
void OnDrawUP(const PPCContext& args, uint32_t data) {
  std::lock_guard lock(g_mutex);
  Renderer* r = Get();
  if (!r) return;
  r->pending_up = {data != 0, args.r4.u32, args.r5.u32, args.r6.u32, data};
  static const bool log_up = EnvFlag("SVR2011_NATIVE_LOG_UP");
  if (log_up) {  // debug: VS c1 at DrawVerticesUP
    const uint8_t* c = Device() + 0x780 + 16;
    REXLOG_INFO("native renderer: UP begin vs {:08X} c1 {} {} {} {} (loaded {})",
                Be32(Device() + guest::kDeviceCurrentVertexShader), BeFloat(c), BeFloat(c + 4),
                BeFloat(c + 8), BeFloat(c + 12), g_constants_loaded[1]);
  }
}

void OnEndVertices() {
  std::lock_guard lock(g_mutex);
  Renderer* r = g_failed ? nullptr : g_r;
  if (!r || !r->pending_up.active) return;
  const PendingUP up = r->pending_up;
  r->pending_up.active = false;
  static const bool log_up = EnvFlag("SVR2011_NATIVE_LOG_UP");
  if (log_up) {  // debug: VS c1 at EndVertices
    const uint8_t* c = Device() + 0x780 + 16;
    REXLOG_INFO("native renderer: UP end c1 {} {} {} {} gpu {} {} {} {}", BeFloat(c), BeFloat(c + 4),
                BeFloat(c + 8), BeFloat(c + 12), g_gpu_constants[1][0], g_gpu_constants[1][1],
                g_gpu_constants[1][2], g_gpu_constants[1][3]);
  }
  if (!BeginFrame(r)) return;
  Draw(r, up.primitive, 0, 0, up.count, false, &up);
}

// D3DDevice_Clear(device, flags, target index (-1 all), rect left/top/right/
// bottom (r6-r9), colour* (r10, float4, NULL = black), z (f1), stencil (stack
// argument at caller r1 + 0x5C)): flags 0x0F colour targets, 0x10 depth,
// 0x20 stencil.
void OnClear(const PPCContext& ctx) {
  std::lock_guard lock(g_mutex);
  Renderer* r = Get();
  if (!r) return;
  if (!BeginFrame(r)) return;
  if (g_stop_at_resolve && g_resolved_this_frame) return;
  const Targets t = CurrentTargets(r);
  if (LeftOut(r, t.color)) return;  // (a frame not shown: SetHalfFrames)
  if (!t.color) return;
  const uint32_t flags = ctx.r4.u32;
  float colour[4] = {0, 0, 0, 0};
  if ((flags & 0xF) && ctx.r10.u32) {
    const uint8_t* c = Virtual(ctx.r10.u32);
    for (int i = 0; i < 4; ++i) colour[i] = BeFloat(c + 4 * i);
  }
  bool clear_colour = flags & 0xF;
  bool clear_depth = (flags & 0x10) && t.depth, clear_stencil = (flags & 0x20) && t.depth;
  const float z = std::clamp(static_cast<float>(ctx.f1.f64), 0.0f, 1.0f);
  const uint8_t stencil = uint8_t(Be32(Virtual(ctx.r1.u32 + 0x5C)));
  // native_lazy_clear: a target nothing was drawn into since its last clear, cleared again to the same values, is
  // left alone. The game clears some targets every frame whether it draws into them or not - the shadow map with
  // SHADOWS off (1120 x 1120), and in the big arenas an 80 x 64 target twenty times a frame - and every such clear
  // is a render pass of its own: on a tile-based GPU (phones) a pass's set-up and all its pixels stored, for
  // nothing. Only Draw and this function write a guest target (both through BindTargets).
  if (REXCVAR_GET(native_lazy_clear)) {
    if (clear_colour && !t.color->dirty && std::memcmp(colour, t.color->clear_colour, sizeof(colour)) == 0)
      clear_colour = false;
    if (t.depth && !t.depth->dirty) {
      if (clear_depth && t.depth->cleared_z && t.depth->clear_z == z) clear_depth = false;
      if (clear_stencil && t.depth->cleared_stencil && t.depth->clear_stencil == stencil) clear_stencil = false;
    }
    if (!clear_colour && !clear_depth && !clear_stencil) return;
  }
  const bool colour_was_dirty = t.color->dirty, depth_was_dirty = t.depth && t.depth->dirty;
  if (!BindTargets(r, t)) return;
  if (clear_colour) {
    r->list->clearColor(0, plume::RenderColor(colour[0], colour[1], colour[2], colour[3]));
    t.color->dirty = false;
    std::memcpy(t.color->clear_colour, colour, sizeof(colour));
  } else {
    t.color->dirty = colour_was_dirty;
  }
  if (clear_depth || clear_stencil) {
    r->list->clearDepthStencil(clear_depth, clear_stencil, z, stencil);
    // (a part not cleared now keeps its known clear only if nothing drew since)
    if (clear_depth) t.depth->cleared_z = true, t.depth->clear_z = z;
    else if (depth_was_dirty) t.depth->cleared_z = false;
    if (clear_stencil) t.depth->cleared_stencil = true, t.depth->clear_stencil = stencil;
    else if (depth_was_dirty) t.depth->cleared_stencil = false;
    t.depth->dirty = false;
  } else if (t.depth) {
    t.depth->dirty = depth_was_dirty;
  }
}


// ---------------------------------------------------------------------------
// resolve write-back

// Ends the frame's command list, runs it and waits for the GPU, then opens a
// new list for the rest of the frame (for reading GPU results on the CPU).
bool FlushFrameAndWait(Renderer* r) {
  if (!r->frame_open) return true;
  r->list->end();
  plume::RenderCommandList* submit = r->list;
  if (r->recording) {
    r->recorder->Finish();
    submit = r->recorder->target();
    if (r->interp) {  // (the part so far as it is; this frame gets no in-between one)
      r->recorder->ReplayAll(submit, 0);
      r->recorder->Reset();
      r->interp_flushed = true;
    }
  }
  r->queue->executeCommandLists(submit, r->fences[r->back_index].get());
  r->submitted[r->back_index] = true;
  if (!WaitForFrame(r, r->back_index, "resolve write-back")) return false;
  r->frame_open = false;
  return BeginFrame(r);
}

// Some resolves are read by the game's own code, not only sampled: Superstar
// Threads bakes an attire's textures on the GPU (2048x1024 and its mips)
// and then builds the attire texture from them on the CPU. The native
// renderer's resolves live only on the host GPU, so the game read whatever
// was in guest memory. A resolve that isn't one of the recurring per-frame
// ones (its destination not resolved in the last 30 frames) is copied back
// to guest memory at once: the frame so far runs, the image is read back and
// written at the guest's size, tiled and byte-swapped as the destination
// texture says (32-bit colour, k_8_8_8_8 only).
// The resolves the game's own code reads (the rest are only sampled, and each
// write-back waits for the GPU): Superstar Threads' attire bake (2048x1024
// and its mips, from a 2080-wide target), a Created Superstar's portrait
// (736x1280, compressed into the save and its Community Creations preview)
// and a highlight reel's cover (128x128 from a 160x128 target). A wider rule
// (any power-of-two resolve not repeated every frame) also took entrances'
// 512x512 and 64x64 effect targets, resolved every other frame: hundreds of
// GPU waits a second, the frame rate in single digits as entrances started.
bool CpuReadsResolve(uint32_t dst_w, uint32_t dst_h, uint32_t src_w, uint32_t src_h) {
  if (src_w == 2080 && src_h == 1024) return true;                    // Threads bake
  if (dst_h > dst_w && src_h == 1280) return true;                    // portrait
  if (dst_w == 128 && dst_h == 128 && src_w == 160 && src_h == 128) return true;  // reel cover
  return false;
}

bool WriteBackResolve(Renderer* r, uint32_t base, const ResolvedTexture& dst, const uint32_t fetch[6],
                      bool swap_rb, uint32_t src_w, uint32_t src_h) {
  if (dst.format != RenderFormat::R8G8B8A8_TYPELESS || (fetch[1] & 0x3F) != 6) return false;
  if (!CpuReadsResolve(dst.width, dst.height, src_w, src_h)) return false;
  const uint32_t guest_w = dst.width, guest_h = dst.height;
  const uint32_t host_w = dst.host_w ? dst.host_w : guest_w * dst.scale;
  const uint32_t host_h = dst.host_h ? dst.host_h : guest_h * dst.scale;
  const uint32_t row_texels = (host_w + 63) & ~63u;  // (256-byte rows)
  std::shared_ptr<plume::RenderBuffer> buffer =
      r->device->createBuffer(plume::RenderBufferDesc::ReadbackBuffer(uint64_t(row_texels) * host_h * 4));
  if (!buffer) return false;
  auto& layout = const_cast<ResolvedTexture&>(dst).layout;
  Transition(r, dst.resource.get(), layout, RenderTextureLayout::COPY_SOURCE);
  r->list->copyTextureRegion(plume::RenderTextureCopyLocation::PlacedFootprint(
                                 buffer.get(), RenderFormat::R8G8B8A8_UNORM, host_w, host_h, 1, row_texels),
                             plume::RenderTextureCopyLocation::Subresource(dst.resource.get()));
  Transition(r, dst.resource.get(), layout, RenderTextureLayout::SHADER_READ);
  const auto wait_start = std::chrono::steady_clock::now();
  if (!FlushFrameAndWait(r)) return false;
  g_write_back_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wait_start).count();
  ++g_write_backs;
  g_write_back_w = guest_w;
  g_write_back_h = guest_h;
  const auto* src = static_cast<const uint8_t*>(buffer->map());
  if (!src) return false;
  const bool tiled = fetch[0] >> 31;
  const uint32_t pitch = std::max(((fetch[0] >> 22) & 0x1FFu) * 32, guest_w);
  const uint32_t endian = (fetch[1] >> 6) & 3;
  const uint32_t mask = endian == 1 ? 1 : endian == 2 ? 3 : endian == 3 ? 2 : 0;
  auto* guest = const_cast<uint8_t*>(Physical(base));
  const uint64_t limit = 0x20000000ull - base;
  const uint32_t sx = std::max(1u, host_w / guest_w), sy = std::max(1u, host_h / guest_h);
  for (uint32_t y = 0; y < guest_h; ++y) {
    for (uint32_t x = 0; x < guest_w; ++x) {
      uint32_t sum[4] = {};  // (the host pixels of this guest pixel, averaged)
      for (uint32_t j = 0; j < sy; ++j) {
        const uint8_t* row = src + (size_t(std::min(y * sy + j, host_h - 1)) * row_texels) * 4;
        for (uint32_t i = 0; i < sx; ++i) {
          const uint8_t* q = row + size_t(std::min(x * sx + i, host_w - 1)) * 4;
          for (int c = 0; c < 4; ++c) sum[c] += q[c];
        }
      }
      const uint32_t n = sx * sy;
      uint8_t px[4];
      for (int c = 0; c < 4; ++c) px[c] = uint8_t((sum[c] + n / 2) / n);
      if (swap_rb) std::swap(px[0], px[2]);
      const int64_t off = tiled ? texture_util::GetTiledOffset2D(int32_t(x), int32_t(y), pitch, 2)
                                : (int64_t(y) * pitch + x) * 4;
      if (off < 0 || uint64_t(off) + 4 > limit) continue;
      for (uint32_t c = 0; c < 4; ++c) guest[off + (c ^ mask)] = px[c];
    }
  }
  buffer->unmap();
  // (the span written: tiled textures are laid out in 32 x 32 tiles)
  const uint64_t rows = tiled ? (uint64_t(guest_h) + 31) & ~31ull : guest_h;
  textures::GuestWritten(base, uint32_t(std::min<uint64_t>(uint64_t(pitch) * rows * 4, limit)));
  static uint32_t logged = 0;
  if (logged++ < 32) {
    REXLOG_INFO("native renderer: resolve {:08X} ({}x{}) written back to guest memory", base, guest_w, guest_h);
  }
  return true;
}

// D3DDevice_Resolve(device, flags, ..., destination texture in r8): flags 0-3
// colour target n, 4 depth. Copies the current target into the texture the
// game will sample (always the whole surface from (0, 0) in this game).
void GuestWritten(uint32_t address, uint32_t size) {
  std::lock_guard lock(g_mutex);
  if (!g_memory || !size) return;
  textures::GuestWritten(g_memory->GetPhysicalAddress(address), size);
}

void OnResolve(const PPCContext& ctx) {
  std::lock_guard lock(g_mutex);
  Renderer* r = Get();
  if (!r || !ctx.r8.u32) return;
  if (!BeginFrame(r)) return;
  const Targets t = CurrentTargets(r);
  const bool depth = (ctx.r4.u32 & 7) == 4;
  if (t.color && t.color == r->main_target && !depth) {
    if (g_stop_at_resolve && g_resolved_this_frame) return;
    g_resolved_this_frame = true;
  }
  const uint8_t* obj = Virtual(ctx.r8.u32);
  if ((Be32(obj) & 0xF) != 3) return;  // not a texture
  uint32_t fetch[6];
  for (int k = 0; k < 6; ++k) fetch[k] = Be32(obj + 0x1C + 4 * k);
  // The object's fetch constant holds a guest virtual address (0xE0000000+
  // view); the fetch constants draws use hold the physical address.
  const uint32_t base = g_memory->GetPhysicalAddress(fetch[1] & 0xFFFFF000u);
  const uint32_t width = (fetch[2] & 0x1FFF) + 1, height = ((fetch[2] >> 13) & 0x1FFF) + 1;
  plume::RenderTexture* src = nullptr;
  RenderTextureLayout* src_layout = nullptr;
  RenderFormat family = RenderFormat::UNKNOWN;
  uint32_t src_w = 0, src_h = 0, scale = g_scale, src_host_w = 0, src_host_h = 0;
  if (depth) {
    if (!t.depth) return;
    src = t.depth->resource.get();
    src_layout = &t.depth->layout;
    family = backend::DepthFormat();
    src_w = t.depth->width;
    src_h = t.depth->height;
    scale = t.depth->scale;
    src_host_w = t.depth->host_w;
    src_host_h = t.depth->host_h;
  } else {
    if (!t.color) return;
    src = t.color->resource.get();
    src_layout = &t.color->layout;
    family = t.color->resource_format;
    src_w = t.color->width;
    src_h = t.color->height;
    scale = t.color->scale;
    src_host_w = t.color->host_w;
    src_host_h = t.color->host_h;
  }
  // A frame not shown (SetHalfFrames): nothing was drawn, so a texture resolved in every frame keeps the last shown
  // frame's picture (a copy now would put that frame's finished image, its HUD included, where the scene belongs). One
  // not resolved in the frame before - a single grab of the picture - is copied.
  if (LeftOut(r, t.color)) {
    if (auto it = r->resolved.find(base); it != r->resolved.end() && it->second.resource &&
                                          (it->second.last_frame + 1 == r->frames || it->second.last_frame == r->frames)) {
      if (it->second.last_frame != r->frames) ++it->second.streak;  // (resolved in this frame too, as far as that goes)
      it->second.last_frame = r->frames;
      return;
    }
  }
  {
    static std::unordered_map<uint64_t, bool> logged;
    static const bool log_all = EnvFlag("SVR2011_LOG_RESOLVES");  // (debug: every resolve)
    if (log_all || logged.size() < 256 &&
        logged.emplace((uint64_t(base) << 20) ^ (uint64_t(width) << 8) ^ height ^ (uint64_t(family) << 50), true).second) {
      REXLOG_INFO("native renderer: resolve flags {} -> texture {:08X} base {:08X} {}x{} fetch {:08X} {:08X} {:08X} from {}x{} format {}",
                  ctx.r4.u32, ctx.r8.u32, base, width, height, fetch[0], fetch[1], fetch[2], src_w,
                  src_h, int(family));
    }
  }
  InterpDumpNote(fmt::format("resolve of the {} target {}x{} ({}) -> texture base {:08X} {}x{}", depth ? "depth" : "colour",
                             src_w, src_h, t.color == r->main_target ? "the main target" : "another target", base, width,
                             height));
  // Depth can only be copied whole, so its copy has the target's size.
  const uint32_t dst_w = depth ? src_w : std::min(width, src_w);
  const uint32_t dst_h = depth ? src_h : std::min(height, src_h);
  // (the host width: the target's share of it)
  const uint32_t dst_host_w =
      depth || dst_w == src_w ? src_host_w : std::max(1u, uint32_t(uint64_t(src_host_w) * dst_w / src_w));
  const uint32_t dst_host_h =
      depth || dst_h == src_h ? src_host_h : std::max(1u, uint32_t(uint64_t(src_host_h) * dst_h / src_h));
  ResolvedTexture& dst = r->resolved[base];
  if (!dst.resource || dst.width != dst_w || dst.height != dst_h || dst.format != family ||
      dst.scale != scale || dst.host_w != dst_host_w || dst.host_h != dst_host_h) {
    if (dst.resource) {
      textures::ReleaseResolved(r->texture_context, dst.resource.get());
      Retire(r, std::move(dst.resource));
    }
    dst = {};
    plume::RenderTextureDesc d = plume::RenderTextureDesc::Texture2D(
        dst_host_w, dst_host_h, 1, family,
        depth && (backend::ActiveApi() == backend::Api::kVulkan || SlotTables()) ? plume::RenderTextureFlag::DEPTH_TARGET
                                                                : plume::RenderTextureFlag::NONE);
    d.committed = true;
    dst.resource = r->device->createTexture(d);
    if (!dst.resource) {
      REXLOG_ERROR("native renderer: could not create a resolve texture");
      r->resolved.erase(base);
      return;
    }
    dst.resource->setName(fmt::format("resolve {:08X} {}x{}", base, dst_w, dst_h));
    dst.width = dst_w;
    dst.height = dst_h;
    dst.format = family;
    dst.scale = scale;
    dst.host_w = dst_host_w;
    dst.host_h = dst_host_h;
  }
  auto* list = r->list;
#if SVR2011_FSR2
  if (g_fsr2 && !depth && t.depth && g_match_scene.load() && SceneTarget(src_w, src_h) &&
      t.depth->host_w == src_host_w && t.depth->host_h == src_host_h) {
    // FSR 2's depth: the scene's, copied as the scene is resolved (its colour - the front buffer - comes later).
    if (!r->fsr2_depth || r->fsr2_depth_w != src_host_w || r->fsr2_depth_h != src_host_h) {
      if (r->fsr2_depth) Retire(r, std::move(r->fsr2_depth));
      plume::RenderTextureDesc d = plume::RenderTextureDesc::Texture2D(
          src_host_w, src_host_h, 1, backend::DepthFormat(),
          backend::ActiveApi() == backend::Api::kVulkan ? plume::RenderTextureFlag::DEPTH_TARGET
                                                        : plume::RenderTextureFlag::NONE);
      d.committed = true;
      r->fsr2_depth = r->device->createTexture(d);
      r->fsr2_depth_layout = RenderTextureLayout::UNKNOWN;
      r->fsr2_depth_w = src_host_w, r->fsr2_depth_h = src_host_h;
      if (r->fsr2_depth) r->fsr2_depth->setName("FSR 2 depth");
    }
    DrawFsr2Masks(r, t.depth, src_host_w, src_host_h);
    DrawFsr2SkinMotion(r, t.depth, src_host_w, src_host_h);
    if (r->fsr2_depth) {
      const RenderTextureLayout before = t.depth->layout;
      Transition(r, t.depth->resource.get(), t.depth->layout, RenderTextureLayout::COPY_SOURCE);
      Transition(r, r->fsr2_depth.get(), r->fsr2_depth_layout, RenderTextureLayout::COPY_DEST);
      list->copyTexture(r->fsr2_depth.get(), t.depth->resource.get());
      Transition(r, r->fsr2_depth.get(), r->fsr2_depth_layout, RenderTextureLayout::SHADER_READ);
      if (before != RenderTextureLayout::UNKNOWN) Transition(r, t.depth->resource.get(), t.depth->layout, before);
      r->fsr2_depth_frame = r->frames;
    }
  }
#endif
  const RenderTextureLayout src_before = *src_layout;
  Transition(r, src, *src_layout, RenderTextureLayout::COPY_SOURCE);
  Transition(r, dst.resource.get(), dst.layout, RenderTextureLayout::COPY_DEST);
  if (depth) {
    list->copyTexture(dst.resource.get(), src);
  } else {
    const plume::RenderBox box(0, 0, int32_t(dst_host_w), int32_t(dst_host_h));
    list->copyTextureRegion(plume::RenderTextureCopyLocation::Subresource(dst.resource.get()),
                            plume::RenderTextureCopyLocation::Subresource(src), 0, 0, 0, &box);
  }
  Transition(r, dst.resource.get(), dst.layout, RenderTextureLayout::SHADER_READ);
  if (src_before != RenderTextureLayout::UNKNOWN) Transition(r, src, *src_layout, src_before);
  if (depth) {
    dst.last_frame = r->frames;
    textures::RegisterResolved(base, dst.resource.get(), backend::DepthFormat(),
                               RenderFormat::UNKNOWN, 1, false, dst_w * dst_h * 4);
  } else {
    // Resolves to ARGB textures store red and blue swapped (copy_dest_swap),
    // undone by those textures' ZYXW fetch swizzle; the copy here is RGBA,
    // so the view swaps them back. (The mirror doesn't hold the resolve's
    // RB_COPY_DEST_INFO: the destination's swizzle tells.)
    const bool swap_rb = t.color->components == 4 && ((fetch[3] >> 1) & 7) == 2;
    dst.swap_rb = swap_rb;
    dst.view_format = t.color->view_format;
    textures::RegisterResolved(base, dst.resource.get(), t.color->view_format,
                               t.color->view_gamma_format, t.color->components, swap_rb,
                               dst_w * dst_h * 4);
    if (dst_w >= kWidth && dst_h >= kHeight) r->present_source = base;
    static const bool write_back = REXCVAR_GET(native_resolve_write_back);
    // Per-frame resolves (the scene, post-processing chains: resolved in
    // every frame) are left alone; bursts such as the attire bake - several
    // resolves into the same texture, one per attire part - are all copied.
    if (dst.last_frame != r->frames) {
      dst.streak = dst.last_frame != ~0ull && dst.last_frame + 1 == r->frames ? dst.streak + 1 : 0;
      dst.last_frame = r->frames;
    }
    const bool recurring = dst.streak >= 30 || t.color == r->main_target;
    if (write_back && !recurring && WriteBackResolve(r, base, dst, fetch, swap_rb, src_w, src_h)) {
      textures::ForgetResolved(base);  // (sampled from memory from now on)
    }
  }
  ++r->frame_stats.resolves;
}

// D3DDevice_SetRenderTarget(device, index, surface): the surface object has
// the EDRAM registers (+0x18 RB_SURFACE_INFO, +0x1C RB_COLOR_INFO) and the
// size (+0x24: width - 1 in bits 18-30, height - 1 in bits 3-15).
void OnSetRenderTarget(uint32_t index, uint32_t surface) {
  if (!g_memory || index != 0 || !surface) return;
  std::lock_guard lock(g_mutex);
  const uint8_t* obj = Virtual(surface);
  if ((Be32(obj) & 0xF) != 4) return;  // not a surface
  const uint32_t si = Be32(obj + 0x18), ci = Be32(obj + 0x1C), dims = Be32(obj + 0x24);
  const uint32_t w = ((dims >> 18) & 0x1FFF) + 1, h = ((dims >> 3) & 0x1FFF) + 1;
  if (w > 4096 || h > 4096) return;
  const uint32_t key = ((si & 0x3FFF) << 12) | (ci & 0xFFF);
  auto [it, added] = g_surface_sizes.try_emplace(key, w, h);
  if (added) {
    REXLOG_INFO("native renderer: surface {:08X}: {}x{} pitch {} tile {} format {}", surface, w,
                h, si & 0x3FFF, ci & 0xFFF, (ci >> 16) & 0xF);
  }
  it->second = {w, h};
}

void OnSetStreamSource(uint32_t stream, uint32_t buffer, uint32_t offset, uint32_t stride) {
  if (stream >= 15) return;  // slot 15 is the renderer's zero stream
  std::lock_guard lock(g_mutex);
  g_streams[stream] = {buffer, offset, stride};
}

void OnSetShaderConstants(bool pixel, uint32_t start, uint32_t count) {
  // (each draw takes all constants from the mirror; this marks the blocks)
  if (!count) return;
  const uint32_t a = std::min(start, 255u) / 4, b = std::min(start + count - 1, 255u) / 4;
  for (uint32_t block = a; block <= b; ++block) g_const_dirty[pixel ? 1 : 0] |= 1ull << (63 - block);
}

// D3D writes the dirty mirror ranges to the GPU: take them from the mirror.
void OnFlushShaderConstants(uint64_t mask, uint32_t reg) {
  // Each draw takes the constants from the mirror (GpuConstants), which D3D
  // has just updated; this tells it which stage changed.
  if (!mask) return;
  g_const_dirty[reg >= 0x4400 ? 1 : 0] |= mask;
  static int logged = 0;
  if (logged < 4 && reg != 0x4000 && reg != 0x4400) {
    ++logged;
    REXLOG_WARN("native renderer: constant flush at register {:04X} (mask {:016X})", reg, mask);
  }
}

// 82925D78(device, shader, base): the shader object's table (offset at +20)
// lists {u16 first float4, u16 dword count, u32 offset}; each block is loaded
// from base + offset into the constant file (LOAD_ALU_CONSTANT).
void OnLoadShaderConstants(uint32_t shader_object, uint32_t base) {
  if (!g_memory || !shader_object) return;
  std::lock_guard lock(g_mutex);
  const uint8_t* obj = Virtual(shader_object);
  const uint32_t table_offset = Be32(obj + 20);
  if (!table_offset) return;
  const uint8_t* table = obj + table_offset + 20;
  const uint32_t table_size = Be32(obj + table_offset + 16);
  if (table_size > 0x10000) {  // (not a shader object's table: 8 bytes an entry, a few dozen at most)
    static std::atomic<int> bad{0};
    if (bad++ < 4)
      REXLOG_WARN("native renderer: shader object {:08X} has a constant table of {} bytes - not loaded", shader_object,
                  table_size);
    return;
  }
  const uint8_t* end = table + table_size;
  {
    // Log each distinct table once (which constant ranges come from memory). Never destroyed: the runtime's disc
    // error path left by exit() while this thread drew on - a destroyed map's read of 0 (2.1.9 report edcc87).
    static auto& seen = *new std::unordered_map<uint64_t, int>;
    const uint64_t key = end > table ? XXH3_64bits(table, size_t(end - table)) : 0;
    if (seen.size() < 64 && seen.emplace(key, 0).second) {
      std::string entries;
      for (const uint8_t* e = table; e < end && entries.size() < 200; e += 8)
        entries += fmt::format(" [{}+{}]", Be16(e), Be16(e + 2));
      REXLOG_INFO("native renderer: constant table{} (object {:08X}, base {:08X})", entries,
                  shader_object, base);
    }
  }
  for (const uint8_t* e = table; e < end;) {
    const uint32_t first = Be16(e), dwords = Be16(e + 2);
    if (!dwords) break;
    const uint32_t offset = Be32(e + 4);
    e += 8;
    const uint8_t* src = ObjectData(base + offset);
    for (uint32_t d = 0; d < dwords; ++d) {
      const uint32_t index = first + d / 4;
      if (index >= 512) break;
      g_gpu_constants[index][d % 4] = BeFloat(src + 4 * d);
      if (!g_constants_loaded[index]) {
        g_constants_loaded[index] = true;
        g_loaded_pending[g_loaded_pending_count++] = uint16_t(index);
      }
    }
  }
}

void OnShaderCreated(uint32_t container, uint32_t object, bool pixel) {
  if (!g_memory || !container || !object) return;
  const uint8_t* p = Virtual(container);
  const uint32_t size = Be32(p + 4) + Be32(p + 8);
  if (size <= 0x24 || size > 0x100000) return;
  Shader s;
  s.hash = Fnv1a(p, size);
  s.pixel = pixel;
  std::lock_guard lock(g_shader_mutex);
  g_shaders[object] = std::move(s);
}

}  // namespace svr2011::native

namespace svr2011::native {
void SetHalfFrames(bool on) { g_half_frames = on; }
void SetHalfSuspended(bool on) { g_half_suspended = on; }
bool HalfFrames() { return g_half_frames.load() && Enabled(); }
bool LastFrameHidden() { return g_last_hidden.load(); }
}  // namespace svr2011::native
