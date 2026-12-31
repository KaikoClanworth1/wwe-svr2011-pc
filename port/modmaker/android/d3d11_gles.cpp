// The Mod Maker on Android: the Direct3D 11 stand-in of compat/d3d11.h over OpenGL ES 3.
//
// The 3D views (editor.cpp, char_preview.cpp, room_view.cpp, and full_preview.cpp / weapon_view.cpp / room_preview.cpp
// through them) are compiled as they are; what they ask of Direct3D is done here with GL:
// - buffers keep their bytes and become GL buffers when drawn with;
// - textures become GL textures on the UI thread at first use (their pixels may come from a worker thread).
//   DXT1/3/5 pictures are sent as they are where the phone's GPU takes them, else unpacked to RGBA here;
// - render targets and depth are GL framebuffers, drawn into upside down, so that row 0 of a target is the top of
//   the picture as in Direct3D: Dear ImGui shows it the right way up and a read-back hands out rows top first;
// - each view's one HLSL shader has a GLSL translation below, picked by the name the view compiles it under
//   ("room", "char", "editor"). A view whose shader has no translation gets a compile error with that in words.
// Not done: multisampled targets (the views take their plain path), wireframe fill (drawn solid).
#include <GLES3/gl3.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

#include "d3d11.h"       // (compat/)
#include "d3d11_gles.h"
#include "d3dcompiler.h"
#include "shell.h"

namespace {

using mm::android::OnUiThreadNow;

#define GL_S3TC_DXT1 0x83F1  // (GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, and DXT3 / DXT5 after it)
#define GL_S3TC_DXT3 0x83F2
#define GL_S3TC_DXT5 0x83F3

// GL names let go of on any thread, deleted on the UI thread (mm::d3d::EndFrame).
std::mutex g_dead_mutex;
std::vector<unsigned> g_dead_buffers, g_dead_renderbuffers, g_dead_fbos;

bool IsDepth(DXGI_FORMAT f) { return f == DXGI_FORMAT_D24_UNORM_S8_UINT || f == DXGI_FORMAT_D32_FLOAT; }
bool IsColour8(DXGI_FORMAT f) { return f == DXGI_FORMAT_R8G8B8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM; }
bool IsBlock(DXGI_FORMAT f) { return f == DXGI_FORMAT_BC1_UNORM || f == DXGI_FORMAT_BC2_UNORM || f == DXGI_FORMAT_BC3_UNORM; }

bool HasS3tc() {
  static int has = -1;
  if (has < 0) {
    has = 0;
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; ++i) {
      const char* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
      if (e && !std::strcmp(e, "GL_EXT_texture_compression_s3tc")) has = 1;
    }
  }
  return has == 1;
}

// ---- DXT1 / DXT3 / DXT5 to RGBA (for a GPU without them)
void Colours(const uint8_t* b, uint8_t out[4][4], bool dxt1) {
  const unsigned c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
  const auto put = [&](int i, unsigned c) {
    out[i][0] = uint8_t(((c >> 11) & 31) * 255 / 31), out[i][1] = uint8_t(((c >> 5) & 63) * 255 / 63), out[i][2] = uint8_t((c & 31) * 255 / 31), out[i][3] = 255;
  };
  put(0, c0), put(1, c1);
  for (int k = 0; k < 3; ++k) {
    if (!dxt1 || c0 > c1) {
      out[2][k] = uint8_t((2 * out[0][k] + out[1][k] + 1) / 3);
      out[3][k] = uint8_t((out[0][k] + 2 * out[1][k] + 1) / 3);
    } else {
      out[2][k] = uint8_t((out[0][k] + out[1][k]) / 2);
      out[3][k] = 0;
    }
  }
  out[2][3] = 255;
  out[3][3] = !dxt1 || c0 > c1 ? 255 : 0;
}

std::vector<uint8_t> Unblock(DXGI_FORMAT f, const uint8_t* src, size_t size, int w, int h) {
  std::vector<uint8_t> out(size_t(w) * h * 4, 255);
  const size_t block = f == DXGI_FORMAT_BC1_UNORM ? 8 : 16;
  const int bw = (w + 3) / 4, bh = (h + 3) / 4;
  if (size < size_t(bw) * bh * block) return out;
  for (int by = 0; by < bh; ++by)
    for (int bx = 0; bx < bw; ++bx) {
      const uint8_t* b = src + (size_t(by) * bw + bx) * block;
      uint8_t alpha[16];
      std::memset(alpha, 255, 16);
      if (f == DXGI_FORMAT_BC2_UNORM) {
        for (int i = 0; i < 16; ++i) alpha[i] = uint8_t(((b[i / 2] >> ((i & 1) * 4)) & 15) * 17);
        b += 8;
      } else if (f == DXGI_FORMAT_BC3_UNORM) {
        uint8_t a[8] = {b[0], b[1]};
        for (int i = 1; i < 7; ++i)
          a[i + 1] = a[0] > a[1] ? uint8_t(((7 - i) * a[0] + i * a[1] + 3) / 7) : i < 5 ? uint8_t(((5 - i) * a[0] + i * a[1] + 2) / 5) : uint8_t(i == 5 ? 0 : 255);
        uint64_t bits = 0;
        for (int i = 0; i < 6; ++i) bits |= uint64_t(b[2 + i]) << (8 * i);
        for (int i = 0; i < 16; ++i) alpha[i] = a[(bits >> (3 * i)) & 7];
        b += 8;
      }
      uint8_t c[4][4];
      Colours(b, c, f == DXGI_FORMAT_BC1_UNORM);
      const uint32_t idx = b[4] | (b[5] << 8) | (b[6] << 16) | (uint32_t(b[7]) << 24);
      for (int i = 0; i < 16; ++i) {
        const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
        if (x >= w || y >= h) continue;
        const uint8_t* px = c[(idx >> (2 * i)) & 3];
        uint8_t* o = &out[(size_t(y) * w + x) * 4];
        o[0] = px[0], o[1] = px[1], o[2] = px[2];
        o[3] = f == DXGI_FORMAT_BC1_UNORM ? px[3] : alpha[i];
      }
    }
  return out;
}

// `h` rows of `pitch` bytes as tight RGBA (BGRA swapped).
void ToRgba(DXGI_FORMAT f, size_t w, size_t h, const void* src, UINT pitch, std::vector<uint8_t>& out) {
  if (!pitch) pitch = UINT(w * 4);
  out.resize(w * h * 4);
  for (size_t y = 0; y < h; ++y) {
    const uint8_t* s = static_cast<const uint8_t*>(src) + y * pitch;
    uint8_t* o = &out[y * w * 4];
    if (f == DXGI_FORMAT_B8G8R8A8_UNORM) {
      for (size_t x = 0; x < w; ++x) o[x * 4] = s[x * 4 + 2], o[x * 4 + 1] = s[x * 4 + 1], o[x * 4 + 2] = s[x * 4], o[x * 4 + 3] = s[x * 4 + 3];
    } else {
      std::memcpy(o, s, w * 4);
    }
  }
}

size_t LevelBytes(DXGI_FORMAT f, size_t w, size_t h, UINT pitch) {
  if (IsBlock(f)) return ((w + 3) / 4) * ((h + 3) / 4) * (f == DXGI_FORMAT_BC1_UNORM ? 8 : 16);
  return (pitch ? pitch : w * 4) * h;
}

// The GL side of a texture, made at first use on the UI thread.
void Realize(ID3D11Texture2D* t) {
  if (!t || t->gl || t->renderbuffer || !OnUiThreadNow()) return;
  const D3D11_TEXTURE2D_DESC& d = t->desc;
  if (!d.Width || !d.Height) return;
  if (IsDepth(d.Format)) {
    glGenRenderbuffers(1, &t->renderbuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, t->renderbuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, d.Format == DXGI_FORMAT_D32_FLOAT ? GL_DEPTH_COMPONENT32F : GL_DEPTH24_STENCIL8, GLsizei(d.Width), GLsizei(d.Height));
    return;
  }
  if (d.Usage == D3D11_USAGE_STAGING) return;  // (CPU pixels only)
  glActiveTexture(GL_TEXTURE0);
  glGenTextures(1, &t->gl);
  glBindTexture(GL_TEXTURE_2D, t->gl);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (t->levels.empty()) {  // (a target, or a picture that is filled in later)
    if (!t->staging.empty() && t->staging.size() >= size_t(d.Width) * d.Height * 4)
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(d.Width), GLsizei(d.Height), 0, GL_RGBA, GL_UNSIGNED_BYTE, t->staging.data());
    else
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(d.Width), GLsizei(d.Height), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  } else {
    const bool direct = IsBlock(d.Format) && HasS3tc();
    int sent = 0;
    for (size_t l = 0; l < t->levels.size(); ++l) {
      const GLsizei w = GLsizei(std::max<UINT>(1, d.Width >> l)), h = GLsizei(std::max<UINT>(1, d.Height >> l));
      const std::vector<uint8_t>& px = t->levels[l];
      if (px.empty()) break;
      if (direct) {
        const GLenum f = d.Format == DXGI_FORMAT_BC1_UNORM ? GL_S3TC_DXT1 : d.Format == DXGI_FORMAT_BC2_UNORM ? GL_S3TC_DXT3 : GL_S3TC_DXT5;
        glCompressedTexImage2D(GL_TEXTURE_2D, GLint(l), f, w, h, 0, GLsizei(px.size()), px.data());
      } else if (IsBlock(d.Format)) {
        const std::vector<uint8_t> rgba = Unblock(d.Format, px.data(), px.size(), w, h);
        glTexImage2D(GL_TEXTURE_2D, GLint(l), GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
      } else {
        glTexImage2D(GL_TEXTURE_2D, GLint(l), GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
      }
      ++sent;
    }
    if (sent > 1) {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, sent - 1);
      t->has_mips = true;
    } else if (sent == 0) {
      static const uint8_t kWhite[4] = {255, 255, 255, 255};
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, kWhite);
    }
    std::vector<std::vector<uint8_t>>().swap(t->levels);
  }
}

void Upload(ID3D11Texture2D* t) {
  if (!OnUiThreadNow()) return;  // (kept in staging: Realize sends it)
  if (!t->gl) {
    Realize(t);
    return;
  }
  if (t->staging.size() < size_t(t->desc.Width) * t->desc.Height * 4) return;
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, t->gl);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GLsizei(t->desc.Width), GLsizei(t->desc.Height), GL_RGBA, GL_UNSIGNED_BYTE, t->staging.data());
}

// One framebuffer per (colour, depth) pair seen; a pair's entry dies with either texture (TextureGone).
struct FboKey {
  ID3D11Texture2D* colour;
  ID3D11Texture2D* depth;
  bool operator<(const FboKey& o) const { return colour != o.colour ? colour < o.colour : depth < o.depth; }
};
std::map<FboKey, unsigned> g_fbos;

unsigned Fbo(ID3D11Texture2D* colour, ID3D11Texture2D* depth) {
  if (!colour && !depth) return 0;
  Realize(colour);
  Realize(depth);
  const auto it = g_fbos.find({colour, depth});
  if (it != g_fbos.end()) return it->second;
  unsigned f = 0;
  glGenFramebuffers(1, &f);
  glBindFramebuffer(GL_FRAMEBUFFER, f);
  if (colour && colour->gl) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colour->gl, 0);
  if (depth && depth->renderbuffer)
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, depth->desc.Format == DXGI_FORMAT_D32_FLOAT ? GL_DEPTH_ATTACHMENT : GL_DEPTH_STENCIL_ATTACHMENT,
                              GL_RENDERBUFFER, depth->renderbuffer);
  g_fbos[{colour, depth}] = f;
  return f;
}

void TextureGone(ID3D11Texture2D* t) {
  std::lock_guard lock(g_dead_mutex);
  for (auto it = g_fbos.begin(); it != g_fbos.end();)
    if (it->first.colour == t || it->first.depth == t) g_dead_fbos.push_back(it->second), it = g_fbos.erase(it);
    else ++it;
}

// ---------------------------------------------------------------- the views' shaders, in GLSL
//
// HLSL's mul(v, M) with row_major matrices is "v * M" here with the blocks declared row_major: the same numbers in
// the same order. Clip space: y is turned over (see the top) and z goes from Direct3D's 0..1 to GL's -1..1.
// Attribute places: POSITION 0, NORMAL 1, COLOR 2, TEXCOORD 3, TANGENT 4.

const char kHead[] = "#version 300 es\nprecision highp float;\nprecision highp int;\n";
#define MM_CLIP "gl_Position = vec4(p.x, -p.y, 2.0 * p.z - p.w, p.w);"

const char kRoomBlock[] = "layout(std140, row_major) uniform C { mat4 world; mat4 view; vec4 tint; vec4 mode; vec4 room; vec4 mark; };\n";
const char kRoomVs[] = R"(
layout(location = 0) in vec3 a_p; layout(location = 1) in vec3 a_n; layout(location = 2) in vec4 a_c; layout(location = 3) in vec2 a_uv;
out vec3 v_n; out vec4 v_c; out vec2 v_uv; out vec3 v_w;
void main() {
  vec4 w = vec4(a_p, 1.0) * world;
  vec4 p = w * view;
  v_w = w.xyz;
  v_n = a_n * mat3(world);
  v_c = a_c.bgra;  // (the view's vertex colour is B8G8R8A8)
  v_uv = a_uv;
  )" MM_CLIP R"(
}
)";
const char kRoomPs[] = R"(
uniform sampler2D t;
in vec3 v_n; in vec4 v_c; in vec2 v_uv; in vec3 v_w;
out vec4 o;
void main() {
  vec4 c = texture(t, v_uv) * v_c * tint;
  if (c.a <= mode.z) discard;
  if (mode.x > 0.5) { o = c; return; }
  vec3 n = normalize(v_n + 1e-6);
  float l = 0.78 + 0.16 * abs(n.y) + 0.06 * abs(n.z);
  vec2 e = room.z > 0.5 ? clamp(abs(v_w.xz) / room.xy, 0.0, 1.0) : vec2(0.0, 0.0);
  l *= 1.0 - 0.22 * max(e.x * e.x, e.y * e.y) * (abs(n.y) > 0.7 ? 1.0 : 0.4);
  l *= 0.9 + 0.14 * dot(n, normalize(vec3(-0.4, 0.8, -0.45)));
  float a = mode.w > 0.5 ? c.a : tint.a;
  c.rgb = mix(clamp(c.rgb * l * 1.2, 0.0, 1.0), mark.rgb, mode.y);
  o = vec4(c.rgb, a);
}
)";

const char kCharBlock[] =
    "layout(std140, row_major) uniform C { mat4 viewproj; vec4 flags; vec4 key; vec4 fill; vec4 fwd; vec4 shadow[2]; vec4 mat_; vec4 tint; };\n";
const char kCharVs[] = R"(
layout(location = 0) in vec3 a_p; layout(location = 1) in vec3 a_n; layout(location = 3) in vec2 a_uv; layout(location = 4) in vec3 a_t;
out vec3 v_n; out vec2 v_uv; out vec3 v_w; out vec3 v_t;
void main() {
  vec4 p = vec4(a_p, 1.0) * viewproj;
  v_n = a_n; v_uv = a_uv; v_w = a_p; v_t = a_t;
  )" MM_CLIP R"(
}
)";
const char kCharPs[] = R"(
uniform sampler2D t; uniform sampler2D tn; uniform sampler2D tm;
in vec3 v_n; in vec2 v_uv; in vec3 v_w; in vec3 v_t;
out vec4 o;
float sat(float x) { return clamp(x, 0.0, 1.0); }
void main() {
  vec4 tx = texture(t, v_uv);
  if (flags.x > 0.5 && tx.a < 0.3) discard;
  vec3 n = normalize(v_n + 1e-5);
  if (flags.z > 0.5) n = -n;
  else if (flags.z > -0.5) n *= dot(n, fwd.xyz) > 0.0 ? -1.0 : 1.0;
  if (mat_.z > 0.5 && dot(v_t, v_t) > 1e-8) {
    vec3 T = normalize(v_t - n * dot(n, v_t)), B = cross(n, T);
    vec3 m = texture(tn, v_uv).xyz * 2.0 - 1.0;
    n = normalize(T * m.x + B * m.y + n * max(m.z, 0.05));
  }
  float k = sat(dot(n, key.xyz)), f = sat(dot(n, fill.xyz));
  if (flags.y > 0.5) {
    float dark = 1.0;
    for (int j = 0; j < 2; ++j)
      if (shadow[j].w > 0.0) {
        float s = sat((length(v_w.xz - shadow[j].xy) - shadow[j].z) / (0.0 - shadow[j].z));  // (smoothstep(z, 0, x))
        dark *= 1.0 - shadow[j].w * 0.55 * (s * s * (3.0 - 2.0 * s));
      }
    o = vec4(tx.rgb * (0.62 + 0.38 * k) * dark, 1.0);
    return;
  }
  float amb = mix(0.30, 0.52, 0.5 + 0.5 * n.y);
  float rim = pow(1.0 - sat(dot(n, -fwd.xyz)), 3.0) * 0.45;
  vec3 h = normalize(key.xyz - fwd.xyz);
  float mask = mat_.w > 2.5 ? texture(tm, v_uv).a : mat_.w > 1.5 ? dot(tx.rgb, vec3(0.3, 0.59, 0.11)) : mat_.w > 0.5 ? tx.a : 1.0;
  vec3 h2 = normalize(fill.xyz - fwd.xyz);
  float pw = clamp(mat_.y, 1.0, 300.0);
  float shine = mat_.x * 0.45 * mask * (pow(sat(dot(n, h)), pw) + 0.6 * pow(sat(dot(n, h2)), pw));
  o = vec4(tx.rgb * tint.rgb * (amb + 0.80 * k + 0.28 * f + rim) + shine * max(k, f), 1.0);
}
)";

const char kEditorBlock[] = R"(layout(std140, row_major) uniform C { mat4 world; mat4 viewproj; vec4 tint; vec4 flat_; };
layout(std140) uniform D { vec4 mode; };
layout(std140) uniform L { vec4 ldir[6]; vec4 lcol[6]; vec4 lon; };
layout(std140) uniform R { vec4 bend[25]; vec4 rope; };
)";
const char kEditorVs[] = R"(
layout(location = 0) in vec3 a_p; layout(location = 1) in vec3 a_n; layout(location = 2) in vec4 a_c; layout(location = 3) in vec2 a_uv;
out vec3 v_n; out vec4 v_c; out vec2 v_uv;
void main() {
  vec4 w = vec4(a_p, 1.0) * world;
  if (rope.x > 0.5) {
    float u = clamp(((rope.y > 0.5 ? a_p.z : a_p.x) + 28.5) / 2.375, 0.0, 24.0);
    int k = min(int(u), 23);
    w.xyz += mix(bend[k].xyz, bend[k + 1].xyz, u - float(k));
  }
  vec4 p = w * viewproj;
  v_n = a_n * mat3(world);
  v_c = a_c;
  v_uv = a_uv;
  )" MM_CLIP R"(
}
)";
const char kEditorPs[] = R"(
uniform sampler2D t;
in vec3 v_n; in vec4 v_c; in vec2 v_uv;
out vec4 o;
void main() {
  if (flat_.w > 0.5) { o = vec4(flat_.rgb, 1.0); return; }
  vec4 tx = texture(t, v_uv);
  if (flat_.w < -0.5) { o = vec4(tx.rgb * tx.a * v_c.rgb * tint.rgb, 0.0); return; }
  if (mode.x > 1.5) { o = vec4(tint.rgb * 0.55, 1.0 - tx.a); return; }
  if (mode.z < 0.5) { if (tx.a < 0.25 && mode.y < 0.5) discard; }
  else if (tx.a < 0.004) discard;
  vec3 c;
  if (mode.x > 0.5) c = tx.rgb * tint.rgb;
  else {
    vec3 n = normalize(v_n + 1e-5);
    if (lon.x > 0.5) {
      vec3 l = lcol[0].rgb * (0.5 + 0.5 * dot(n, ldir[0].xyz)) + lcol[1].rgb * (0.5 + 0.5 * dot(n, ldir[1].xyz));
      for (int k = 2; k < 6; ++k) l += lcol[k].rgb * max(0.0, dot(n, ldir[k].xyz));
      c = tx.rgb * v_c.rgb * tint.rgb * l * lon.y;
    } else {
      float d = abs(dot(n, normalize(vec3(0.35, -1.0, 0.25))));
      c = tx.rgb * v_c.rgb * tint.rgb * (0.55 + 0.45 * d);
    }
  }
  if (mode.z > 1.5) { o = vec4(c * tx.a, 0.0); return; }
  o = vec4(c, mode.z > 0.5 ? tx.a : 1.0);
}
)";

struct Program {
  const char* name;  // (the name the view gives D3DCompile)
  const char* block;
  const char* vs;
  const char* ps;
  unsigned gl = 0;
  bool failed = false;
};
Program g_programs[] = {{"room", kRoomBlock, kRoomVs, kRoomPs}, {"char", kCharBlock, kCharVs, kCharPs}, {"editor", kEditorBlock, kEditorVs, kEditorPs}};

int ProgramByName(const char* name) {
  for (size_t i = 0; i < std::size(g_programs); ++i)
    if (name && !std::strcmp(name, g_programs[i].name)) return int(i);
  return -1;
}

unsigned Compile(GLenum kind, const Program& p, const char* body) {
  const unsigned s = glCreateShader(kind);
  const char* parts[3] = {kHead, p.block, body};
  glShaderSource(s, 3, parts, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1024] = "";
    glGetShaderInfoLog(s, sizeof log, nullptr, log);
    SDL_Log("3D view shader \"%s\" (%s) did not compile: %s", p.name, kind == GL_VERTEX_SHADER ? "vertex" : "pixel", log);
    glDeleteShader(s);
    return 0;
  }
  return s;
}

unsigned Use(int index) {
  if (index < 0 || index >= int(std::size(g_programs))) return 0;
  Program& p = g_programs[index];
  if (p.failed) return 0;
  if (!p.gl) {
    const unsigned vs = Compile(GL_VERTEX_SHADER, p, p.vs), ps = Compile(GL_FRAGMENT_SHADER, p, p.ps);
    if (vs && ps) {
      p.gl = glCreateProgram();
      glAttachShader(p.gl, vs), glAttachShader(p.gl, ps);
      glLinkProgram(p.gl);
      GLint ok = 0;
      glGetProgramiv(p.gl, GL_LINK_STATUS, &ok);
      if (!ok) {
        char log[1024] = "";
        glGetProgramInfoLog(p.gl, sizeof log, nullptr, log);
        SDL_Log("3D view shader \"%s\" did not link: %s", p.name, log);
        glDeleteProgram(p.gl), p.gl = 0;
      }
    }
    if (vs) glDeleteShader(vs);
    if (ps) glDeleteShader(ps);
    if (!p.gl) {
      p.failed = true;
      return 0;
    }
    glUseProgram(p.gl);
    // (texture units as the HLSL registers t0, t1, t2; constant buffers C D L R as b0..b3)
    const char* samplers[3] = {"t", "tn", "tm"};
    for (int i = 0; i < 3; ++i)
      if (const GLint at = glGetUniformLocation(p.gl, samplers[i]); at >= 0) glUniform1i(at, i);
    const char* blocks[4] = {"C", "D", "L", "R"};
    for (unsigned i = 0; i < 4; ++i)
      if (const GLuint at = glGetUniformBlockIndex(p.gl, blocks[i]); at != GL_INVALID_INDEX) glUniformBlockBinding(p.gl, at, i);
    SDL_Log("3D view shader \"%s\" ready", p.name);
  }
  glUseProgram(p.gl);
  return p.gl;
}

// ---------------------------------------------------------------- what the context was told (applied at each draw)

struct State {
  ID3D11Texture2D* colour = nullptr;
  ID3D11Texture2D* depth = nullptr;
  ID3D11BlendState* blend = nullptr;
  ID3D11DepthStencilState* depth_state = nullptr;
  ID3D11RasterizerState* raster = nullptr;
  D3D11_VIEWPORT viewport;
  ID3D11InputLayout* layout = nullptr;
  D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
  ID3D11Buffer* vb = nullptr;
  UINT vb_stride = 0, vb_offset = 0;
  ID3D11Buffer* ib = nullptr;
  DXGI_FORMAT ib_format = DXGI_FORMAT_R16_UINT;
  UINT ib_offset = 0;
  int vs = -1, ps = -1;
  ID3D11Buffer* vs_cb[4] = {};
  ID3D11Buffer* ps_cb[4] = {};
  ID3D11ShaderResourceView* tex[3] = {};
  ID3D11SamplerState* sampler[3] = {};
} g;
unsigned g_vao = 0, g_white = 0;

unsigned GlBuffer(ID3D11Buffer* b, GLenum target) {
  if (!b) return 0;
  if (!b->gl) glGenBuffers(1, &b->gl), b->dirty = true;
  glBindBuffer(target, b->gl);
  if (b->dirty) {
    glBufferData(target, GLsizeiptr(b->data.size()), b->data.data(), b->desc.Usage == D3D11_USAGE_DYNAMIC ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    b->dirty = false;
  }
  return b->gl;
}

GLenum Blend(D3D11_BLEND b) {
  switch (b) {
    case D3D11_BLEND_ZERO: return GL_ZERO;
    case D3D11_BLEND_ONE: return GL_ONE;
    case D3D11_BLEND_SRC_COLOR: return GL_SRC_COLOR;
    case D3D11_BLEND_INV_SRC_COLOR: return GL_ONE_MINUS_SRC_COLOR;
    case D3D11_BLEND_SRC_ALPHA: return GL_SRC_ALPHA;
    case D3D11_BLEND_INV_SRC_ALPHA: return GL_ONE_MINUS_SRC_ALPHA;
    case D3D11_BLEND_DEST_ALPHA: return GL_DST_ALPHA;
    case D3D11_BLEND_INV_DEST_ALPHA: return GL_ONE_MINUS_DST_ALPHA;
    case D3D11_BLEND_DEST_COLOR: return GL_DST_COLOR;
    case D3D11_BLEND_INV_DEST_COLOR: return GL_ONE_MINUS_DST_COLOR;
  }
  return GL_ONE;
}
GLenum BlendOp(D3D11_BLEND_OP o) {
  switch (o) {
    case D3D11_BLEND_OP_ADD: return GL_FUNC_ADD;
    case D3D11_BLEND_OP_SUBTRACT: return GL_FUNC_SUBTRACT;
    case D3D11_BLEND_OP_REV_SUBTRACT: return GL_FUNC_REVERSE_SUBTRACT;
    case D3D11_BLEND_OP_MIN: return GL_MIN;
    case D3D11_BLEND_OP_MAX: return GL_MAX;
  }
  return GL_FUNC_ADD;
}
GLenum Compare(D3D11_COMPARISON_FUNC f) {
  switch (f) {
    case D3D11_COMPARISON_NEVER: return GL_NEVER;
    case D3D11_COMPARISON_LESS: return GL_LESS;
    case D3D11_COMPARISON_EQUAL: return GL_EQUAL;
    case D3D11_COMPARISON_LESS_EQUAL: return GL_LEQUAL;
    case D3D11_COMPARISON_GREATER: return GL_GREATER;
    case D3D11_COMPARISON_NOT_EQUAL: return GL_NOTEQUAL;
    case D3D11_COMPARISON_GREATER_EQUAL: return GL_GEQUAL;
    case D3D11_COMPARISON_ALWAYS: return GL_ALWAYS;
  }
  return GL_LEQUAL;
}
GLint Wrap(D3D11_TEXTURE_ADDRESS_MODE m) {
  return m == D3D11_TEXTURE_ADDRESS_WRAP ? GL_REPEAT : m == D3D11_TEXTURE_ADDRESS_MIRROR ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE;
}

unsigned GlSampler(ID3D11SamplerState* s, bool mips) {
  static unsigned plain[2] = {0, 0};  // (no sampler set: Direct3D's default - linear, clamped)
  unsigned* gl = s ? s->gl : plain;
  if (!gl[mips]) {
    glGenSamplers(1, &gl[mips]);
    const bool point = s && s->desc.Filter == D3D11_FILTER_MIN_MAG_MIP_POINT;
    glSamplerParameteri(gl[mips], GL_TEXTURE_MIN_FILTER, point ? GL_NEAREST : mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glSamplerParameteri(gl[mips], GL_TEXTURE_MAG_FILTER, point ? GL_NEAREST : GL_LINEAR);
    glSamplerParameteri(gl[mips], GL_TEXTURE_WRAP_S, s ? Wrap(s->desc.AddressU) : GL_CLAMP_TO_EDGE);
    glSamplerParameteri(gl[mips], GL_TEXTURE_WRAP_T, s ? Wrap(s->desc.AddressV) : GL_CLAMP_TO_EDGE);
  }
  return gl[mips];
}

// Everything the context was told, put to GL; false: nothing can be drawn (no shader, no vertices).
bool Apply() {
  if (!OnUiThreadNow() || g.vs < 0 || g.vs != g.ps || !g.layout || !g.vb) return false;
  const unsigned program = Use(g.vs);
  if (!program) return false;
  glBindFramebuffer(GL_FRAMEBUFFER, Fbo(g.colour, g.depth));
  glViewport(GLint(g.viewport.TopLeftX), GLint(g.viewport.TopLeftY), GLsizei(g.viewport.Width), GLsizei(g.viewport.Height));
  glDepthRangef(g.viewport.MinDepth, g.viewport.MaxDepth);
  glDisable(GL_SCISSOR_TEST);
  // rasteriser (the picture is drawn upside down, so a clockwise front face arrives counter-clockwise)
  const D3D11_RASTERIZER_DESC raster = g.raster ? g.raster->desc : D3D11_RASTERIZER_DESC();
  if (raster.CullMode == D3D11_CULL_NONE) glDisable(GL_CULL_FACE);
  else {
    glEnable(GL_CULL_FACE);
    glCullFace(raster.CullMode == D3D11_CULL_FRONT ? GL_FRONT : GL_BACK);
    glFrontFace(raster.FrontCounterClockwise ? GL_CW : GL_CCW);
  }
  if (raster.DepthBias || raster.SlopeScaledDepthBias != 0) {
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(raster.SlopeScaledDepthBias, float(raster.DepthBias));
  } else {
    glDisable(GL_POLYGON_OFFSET_FILL);
  }
  // depth
  const D3D11_DEPTH_STENCIL_DESC ds = g.depth_state ? g.depth_state->desc : D3D11_DEPTH_STENCIL_DESC();
  if (ds.DepthEnable && g.depth) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(Compare(ds.DepthFunc));
    glDepthMask(ds.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL ? GL_TRUE : GL_FALSE);
  } else {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
  }
  glDisable(GL_STENCIL_TEST);
  // blending
  const D3D11_RENDER_TARGET_BLEND_DESC bl = g.blend ? g.blend->desc.RenderTarget[0] : D3D11_RENDER_TARGET_BLEND_DESC();
  if (bl.BlendEnable) {
    glEnable(GL_BLEND);
    glBlendFuncSeparate(Blend(bl.SrcBlend), Blend(bl.DestBlend), Blend(bl.SrcBlendAlpha), Blend(bl.DestBlendAlpha));
    glBlendEquationSeparate(BlendOp(bl.BlendOp), BlendOp(bl.BlendOpAlpha));
  } else {
    glDisable(GL_BLEND);
  }
  const UINT8 mask = bl.RenderTargetWriteMask;
  glColorMask(mask & 1, (mask >> 1) & 1, (mask >> 2) & 1, (mask >> 3) & 1);
  // constant buffers (the pixel stage's, else the vertex stage's: the views bind the same buffer to both)
  for (unsigned i = 0; i < 4; ++i) {
    ID3D11Buffer* b = g.ps_cb[i] ? g.ps_cb[i] : g.vs_cb[i];
    if (!b) {  // (Direct3D reads zeros from a buffer that is not bound; GL refuses to draw: a buffer of zeros)
      static unsigned zeros = 0;
      if (!zeros) {
        static const uint8_t kZeros[1024] = {};
        glGenBuffers(1, &zeros);
        glBindBuffer(GL_UNIFORM_BUFFER, zeros);
        glBufferData(GL_UNIFORM_BUFFER, sizeof kZeros, kZeros, GL_STATIC_DRAW);
      }
      glBindBufferBase(GL_UNIFORM_BUFFER, i, zeros);
      continue;
    }
    GlBuffer(b, GL_UNIFORM_BUFFER);
    glBindBufferBase(GL_UNIFORM_BUFFER, i, b->gl);
  }
  // textures
  if (!g_white) {
    static const uint8_t kWhite[4] = {255, 255, 255, 255};
    glGenTextures(1, &g_white);
    glBindTexture(GL_TEXTURE_2D, g_white);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, kWhite);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  for (int i = 2; i >= 0; --i) {
    glActiveTexture(GLenum(GL_TEXTURE0 + i));
    const unsigned tex = mm::d3d::TextureOf(g.tex[i]);
    glBindTexture(GL_TEXTURE_2D, tex ? tex : g_white);
    glBindSampler(GLuint(i), tex ? GlSampler(g.sampler[i], g.tex[i]->of && g.tex[i]->of->has_mips) : 0);
  }
  // vertices
  if (!g_vao) glGenVertexArrays(1, &g_vao);
  glBindVertexArray(g_vao);
  GlBuffer(g.vb, GL_ARRAY_BUFFER);
  for (GLuint i = 0; i < 5; ++i) glDisableVertexAttribArray(i);
  return true;
}

// The vertex layout's places, `base` vertices further on (DrawIndexed's base vertex: GL ES 3.0 has no call for it).
void Attributes(INT base) {
  for (const D3D11_INPUT_ELEMENT_DESC& e : g.layout->elements) {
    const char* s = e.SemanticName;
    const GLuint at = !std::strcmp(s, "POSITION") ? 0 : !std::strcmp(s, "NORMAL") ? 1 : !std::strcmp(s, "COLOR") ? 2 : !std::strcmp(s, "TEXCOORD") ? 3 : 4;
    GLint n = 3;
    GLenum type = GL_FLOAT;
    GLboolean norm = GL_FALSE;
    switch (e.Format) {
      case DXGI_FORMAT_R32G32_FLOAT: n = 2; break;
      case DXGI_FORMAT_R32G32B32_FLOAT: n = 3; break;
      case DXGI_FORMAT_R32G32B32A32_FLOAT: n = 4; break;
      case DXGI_FORMAT_R8G8B8A8_UNORM:
      case DXGI_FORMAT_B8G8R8A8_UNORM: n = 4, type = GL_UNSIGNED_BYTE, norm = GL_TRUE; break;
      default: continue;
    }
    glEnableVertexAttribArray(at);
    glVertexAttribPointer(at, n, type, norm, GLsizei(g.vb_stride),
                          reinterpret_cast<const void*>(uintptr_t(g.vb_offset) + uintptr_t(e.AlignedByteOffset) + uintptr_t(intptr_t(base) * intptr_t(g.vb_stride))));
  }
}

GLenum Topology() {
  switch (g.topology) {
    case D3D11_PRIMITIVE_TOPOLOGY_POINTLIST: return GL_POINTS;
    case D3D11_PRIMITIVE_TOPOLOGY_LINELIST: return GL_LINES;
    case D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP: return GL_LINE_STRIP;
    case D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP: return GL_TRIANGLE_STRIP;
    default: return GL_TRIANGLES;
  }
}

}  // namespace

namespace mm::d3d {

ID3D11Device* Device() {
  static auto* d = new ID3D11Device;
  return d;
}
ID3D11DeviceContext* Context() {
  static auto* c = new ID3D11DeviceContext;
  return c;
}

unsigned TextureOf(ID3D11ShaderResourceView* v) {
  if (!v) return 0;
  if (v->of) {
    Realize(v->of);
    v->gl = v->of->gl;
  }
  return v->gl;
}

// Every living view, by address (TextureOfAddress).
std::mutex g_views_mutex;
std::map<unsigned long long, ID3D11ShaderResourceView*>& Views() {
  static auto* m = new std::map<unsigned long long, ID3D11ShaderResourceView*>;
  return *m;
}
void ViewBorn(ID3D11ShaderResourceView* v) {
  std::lock_guard lock(g_views_mutex);
  Views()[reinterpret_cast<uintptr_t>(v)] = v;
}
void ViewGone(ID3D11ShaderResourceView* v) {
  std::lock_guard lock(g_views_mutex);
  Views().erase(reinterpret_cast<uintptr_t>(v));
}
unsigned TextureOfAddress(unsigned long long id) {
  ID3D11ShaderResourceView* v = nullptr;
  {
    std::lock_guard lock(g_views_mutex);
    const auto it = Views().find(id);
    if (it != Views().end()) v = it->second;
  }
  return v ? TextureOf(v) : 0;
}

bool AddressIsTarget(unsigned long long id) {
  std::lock_guard lock(g_views_mutex);
  const auto it = Views().find(id);
  return it != Views().end() && it->second->of && (it->second->of->desc.BindFlags & D3D11_BIND_RENDER_TARGET);
}

void EndFrame() {
  // (GL as Dear ImGui's own drawing expects to find it, where it does not set it itself)
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDepthMask(GL_TRUE);
  glDisable(GL_POLYGON_OFFSET_FILL);
  for (GLuint i = 0; i < 3; ++i) glBindSampler(i, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_UNIFORM_BUFFER, 0);
  g = State();
  std::vector<unsigned> buffers, renderbuffers, fbos;
  {
    std::lock_guard lock(g_dead_mutex);
    buffers.swap(g_dead_buffers), renderbuffers.swap(g_dead_renderbuffers), fbos.swap(g_dead_fbos);
  }
  if (!buffers.empty()) glDeleteBuffers(GLsizei(buffers.size()), buffers.data());
  if (!renderbuffers.empty()) glDeleteRenderbuffers(GLsizei(renderbuffers.size()), renderbuffers.data());
  if (!fbos.empty()) glDeleteFramebuffers(GLsizei(fbos.size()), fbos.data());
}

}  // namespace mm::d3d

// ---------------------------------------------------------------- the objects' ends

namespace mm::d3d {
void ViewBorn(ID3D11ShaderResourceView* v);
void ViewGone(ID3D11ShaderResourceView* v);
}  // namespace mm::d3d
ID3D11ShaderResourceView::ID3D11ShaderResourceView() { mm::d3d::ViewBorn(this); }

ID3D11Buffer::~ID3D11Buffer() {
  if (!gl) return;
  std::lock_guard lock(g_dead_mutex);
  g_dead_buffers.push_back(gl);
}

ID3D11Texture2D::~ID3D11Texture2D() {
  TextureGone(this);
  mm::android::DeleteTextureLater(gl);
  if (renderbuffer) {
    std::lock_guard lock(g_dead_mutex);
    g_dead_renderbuffers.push_back(renderbuffer);
  }
}

ID3D11RenderTargetView::~ID3D11RenderTargetView() {
  if (of) of->Release();
}
ID3D11DepthStencilView::~ID3D11DepthStencilView() {
  if (of) of->Release();
}

// ---------------------------------------------------------------- the device

HRESULT ID3D11Device::CreateBuffer(const D3D11_BUFFER_DESC* desc, const D3D11_SUBRESOURCE_DATA* init, ID3D11Buffer** out) {
  if (!desc || !out) return E_INVALIDARG;
  auto* b = new ID3D11Buffer;
  b->desc = *desc;
  b->data.resize(desc->ByteWidth);
  if (init && init->pSysMem) std::memcpy(b->data.data(), init->pSysMem, desc->ByteWidth);
  *out = b;
  return S_OK;
}

HRESULT ID3D11Device::CreateTexture2D(const D3D11_TEXTURE2D_DESC* desc, const D3D11_SUBRESOURCE_DATA* init, ID3D11Texture2D** out) {
  if (!desc || !out) return E_INVALIDARG;
  auto* t = new ID3D11Texture2D;
  t->desc = *desc;
  if (init && (IsColour8(desc->Format) || IsBlock(desc->Format))) {
    // (one entry per mip level, as Direct3D reads them; pixels kept until the GL texture is made on the UI thread)
    const UINT levels = desc->MipLevels ? desc->MipLevels : 1;
    for (UINT l = 0; l < levels; ++l) {
      if (!init[l].pSysMem) break;
      const size_t w = std::max<UINT>(1, desc->Width >> l), h = std::max<UINT>(1, desc->Height >> l);
      std::vector<uint8_t> px;
      if (IsBlock(desc->Format)) {
        const uint8_t* p = static_cast<const uint8_t*>(init[l].pSysMem);
        px.assign(p, p + LevelBytes(desc->Format, w, h, 0));
      } else {
        ToRgba(desc->Format, w, h, init[l].pSysMem, init[l].SysMemPitch, px);
      }
      t->levels.push_back(std::move(px));
    }
  }
  Realize(t);
  *out = t;
  return S_OK;
}

HRESULT ID3D11Device::CreateShaderResourceView(ID3D11Resource* res, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView** out) {
  auto* t = static_cast<ID3D11Texture2D*>(res);
  if (!t || !out) return E_INVALIDARG;
  auto* v = new ID3D11ShaderResourceView;
  t->AddRef();
  v->of = t;
  v->gl = t->gl;
  v->width = int(t->desc.Width), v->height = int(t->desc.Height);
  *out = v;
  return S_OK;
}

HRESULT ID3D11Device::CreateRenderTargetView(ID3D11Resource* res, const D3D11_RENDER_TARGET_VIEW_DESC*, ID3D11RenderTargetView** out) {
  auto* t = static_cast<ID3D11Texture2D*>(res);
  if (!t || !out) return E_INVALIDARG;
  auto* v = new ID3D11RenderTargetView;
  t->AddRef();
  v->of = t;
  *out = v;
  return S_OK;
}

HRESULT ID3D11Device::CreateDepthStencilView(ID3D11Resource* res, const D3D11_DEPTH_STENCIL_VIEW_DESC*, ID3D11DepthStencilView** out) {
  auto* t = static_cast<ID3D11Texture2D*>(res);
  if (!t || !out) return E_INVALIDARG;
  auto* v = new ID3D11DepthStencilView;
  t->AddRef();
  v->of = t;
  *out = v;
  return S_OK;
}

// (the "compiled code" is the translation's number: D3DCompile below)
HRESULT ID3D11Device::CreateVertexShader(const void* code, SIZE_T size, ID3D11ClassLinkage*, ID3D11VertexShader** out) {
  if (!out) return E_INVALIDARG;
  auto* s = new ID3D11VertexShader;
  if (code && size >= sizeof(int)) std::memcpy(&s->program, code, sizeof(int));
  *out = s;
  return S_OK;
}
HRESULT ID3D11Device::CreatePixelShader(const void* code, SIZE_T size, ID3D11ClassLinkage*, ID3D11PixelShader** out) {
  if (!out) return E_INVALIDARG;
  auto* s = new ID3D11PixelShader;
  if (code && size >= sizeof(int)) std::memcpy(&s->program, code, sizeof(int));
  *out = s;
  return S_OK;
}
HRESULT ID3D11Device::CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* elements, UINT count, const void*, SIZE_T, ID3D11InputLayout** out) {
  if (!out) return E_INVALIDARG;
  auto* l = new ID3D11InputLayout;
  l->elements.assign(elements, elements + count);
  *out = l;
  return S_OK;
}
HRESULT ID3D11Device::CreateRasterizerState(const D3D11_RASTERIZER_DESC* desc, ID3D11RasterizerState** out) {
  auto* s = new ID3D11RasterizerState;
  s->desc = *desc;
  *out = s;
  return S_OK;
}
HRESULT ID3D11Device::CreateDepthStencilState(const D3D11_DEPTH_STENCIL_DESC* desc, ID3D11DepthStencilState** out) {
  auto* s = new ID3D11DepthStencilState;
  s->desc = *desc;
  *out = s;
  return S_OK;
}
HRESULT ID3D11Device::CreateBlendState(const D3D11_BLEND_DESC* desc, ID3D11BlendState** out) {
  auto* s = new ID3D11BlendState;
  s->desc = *desc;
  *out = s;
  return S_OK;
}
HRESULT ID3D11Device::CreateSamplerState(const D3D11_SAMPLER_DESC* desc, ID3D11SamplerState** out) {
  auto* s = new ID3D11SamplerState;
  s->desc = *desc;
  *out = s;
  return S_OK;
}
// (no multisampled targets here: every count but 1 has no quality level, so the views take their plain path)
HRESULT ID3D11Device::CheckMultisampleQualityLevels(DXGI_FORMAT, UINT samples, UINT* levels) {
  if (levels) *levels = samples == 1 ? 1 : 0;
  return S_OK;
}

// ---------------------------------------------------------------- the context

HRESULT ID3D11DeviceContext::Map(ID3D11Resource* res, UINT, D3D11_MAP how, UINT, D3D11_MAPPED_SUBRESOURCE* out) {
  if (!res || !out) return E_INVALIDARG;
  if (auto* b = dynamic_cast<ID3D11Buffer*>(res)) {
    out->pData = b->data.data();
    out->RowPitch = out->DepthPitch = UINT(b->data.size());
    return S_OK;
  }
  auto* t = dynamic_cast<ID3D11Texture2D*>(res);
  if (!t) return E_INVALIDARG;
  const size_t need = size_t(t->desc.Width) * t->desc.Height * 4;
  if (how == D3D11_MAP_READ && t->staging.size() < need) return E_FAIL;  // (nothing was copied into it)
  t->staging.resize(need);
  out->pData = t->staging.data();
  out->RowPitch = t->desc.Width * 4;
  out->DepthPitch = UINT(need);
  return S_OK;
}

void ID3D11DeviceContext::Unmap(ID3D11Resource* res, UINT) {
  if (auto* b = dynamic_cast<ID3D11Buffer*>(res)) {
    b->dirty = true;
    return;
  }
  auto* t = dynamic_cast<ID3D11Texture2D*>(res);
  if (!t || t->desc.Usage == D3D11_USAGE_STAGING) return;
  if (t->desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM)  // (the page wrote BGRA: kept and sent as RGBA)
    for (size_t i = 0; i + 3 < t->staging.size(); i += 4) std::swap(t->staging[i], t->staging[i + 2]);
  Upload(t);
}

void ID3D11DeviceContext::UpdateSubresource(ID3D11Resource* res, UINT sub, const void*, const void* data, UINT row_pitch, UINT) {
  if (!res || !data) return;
  if (auto* b = dynamic_cast<ID3D11Buffer*>(res)) {
    std::memcpy(b->data.data(), data, b->data.size());
    b->dirty = true;
    return;
  }
  if (auto* t = dynamic_cast<ID3D11Texture2D*>(res); t && IsColour8(t->desc.Format) && sub == 0) {
    ToRgba(t->desc.Format, t->desc.Width, t->desc.Height, data, row_pitch, t->staging);
    Upload(t);
    if (t->gl && t->desc.Usage != D3D11_USAGE_DYNAMIC) std::vector<uint8_t>().swap(t->staging);
  }
}

// A render target read back into a staging texture (a captured thumbnail, a saved picture): rows top first, as
// Direct3D hands them out, RGBA or BGRA as the staging texture's format says. Or one GPU picture into another.
void ID3D11DeviceContext::CopyResource(ID3D11Resource* to_res, ID3D11Resource* from_res) {
  auto* to = dynamic_cast<ID3D11Texture2D*>(to_res);
  auto* from = dynamic_cast<ID3D11Texture2D*>(from_res);
  if (!to || !from || !OnUiThreadNow()) return;
  const size_t w = from->desc.Width, h = from->desc.Height;
  if (to->desc.Width != w || to->desc.Height != h) return;
  Realize(from);
  if (!from->gl) {  // (CPU pixels to CPU pixels)
    to->staging = from->staging;
    return;
  }
  GLint before = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);
  glBindFramebuffer(GL_FRAMEBUFFER, Fbo(from, nullptr));
  if (to->desc.Usage == D3D11_USAGE_STAGING) {
    to->staging.assign(w * h * 4, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, GLsizei(w), GLsizei(h), GL_RGBA, GL_UNSIGNED_BYTE, to->staging.data());
    if (to->desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM)
      for (size_t i = 0; i + 3 < to->staging.size(); i += 4) std::swap(to->staging[i], to->staging[i + 2]);
  } else {
    Realize(to);
    if (to->gl) {
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, to->gl);
      glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, GLsizei(w), GLsizei(h));
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(before));
}

void ID3D11DeviceContext::ResolveSubresource(ID3D11Resource* to, UINT, ID3D11Resource* from, UINT, DXGI_FORMAT) { CopyResource(to, from); }

void ID3D11DeviceContext::GenerateMips(ID3D11ShaderResourceView* view) {
  if (!view || !OnUiThreadNow()) return;
  if (const unsigned gl = mm::d3d::TextureOf(view)) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gl);
    glGenerateMipmap(GL_TEXTURE_2D);
    if (view->of) view->of->has_mips = true;
  }
}

void ID3D11DeviceContext::OMSetRenderTargets(UINT count, ID3D11RenderTargetView* const* targets, ID3D11DepthStencilView* depth) {
  g.colour = count && targets && targets[0] ? targets[0]->of : nullptr;
  g.depth = depth ? depth->of : nullptr;
  if (OnUiThreadNow()) glBindFramebuffer(GL_FRAMEBUFFER, Fbo(g.colour, g.depth));
}

void ID3D11DeviceContext::ClearRenderTargetView(ID3D11RenderTargetView* target, const FLOAT rgba[4]) {
  if (!target || !target->of || !OnUiThreadNow()) return;
  GLint before = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);
  glBindFramebuffer(GL_FRAMEBUFFER, Fbo(target->of, target->of == g.colour ? g.depth : nullptr));
  glDisable(GL_SCISSOR_TEST);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glClearColor(rgba[0], rgba[1], rgba[2], rgba[3]);
  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(before));
}

void ID3D11DeviceContext::ClearDepthStencilView(ID3D11DepthStencilView* depth, UINT flags, FLOAT z, UINT8 stencil) {
  if (!depth || !depth->of || !OnUiThreadNow()) return;
  GLint before = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);
  // (cleared in the pair it is drawn with; alone when it is not bound)
  glBindFramebuffer(GL_FRAMEBUFFER, Fbo(depth->of == g.depth ? g.colour : nullptr, depth->of));
  glDisable(GL_SCISSOR_TEST);
  glDepthMask(GL_TRUE);
  glClearDepthf(z);
  glClearStencil(stencil);
  glClear((flags & D3D11_CLEAR_DEPTH ? GL_DEPTH_BUFFER_BIT : 0) | (flags & D3D11_CLEAR_STENCIL ? GL_STENCIL_BUFFER_BIT : 0));
  glBindFramebuffer(GL_FRAMEBUFFER, GLuint(before));
}

void ID3D11DeviceContext::OMSetBlendState(ID3D11BlendState* state, const FLOAT[4], UINT) { g.blend = state; }
void ID3D11DeviceContext::OMSetDepthStencilState(ID3D11DepthStencilState* state, UINT) { g.depth_state = state; }
void ID3D11DeviceContext::RSSetState(ID3D11RasterizerState* state) { g.raster = state; }
void ID3D11DeviceContext::RSSetViewports(UINT count, const D3D11_VIEWPORT* viewports) {
  if (count && viewports) g.viewport = viewports[0];
}
void ID3D11DeviceContext::RSSetScissorRects(UINT, const D3D11_RECT*) {}
void ID3D11DeviceContext::IASetInputLayout(ID3D11InputLayout* layout) { g.layout = layout; }
void ID3D11DeviceContext::IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY topology) { g.topology = topology; }
void ID3D11DeviceContext::IASetVertexBuffers(UINT first, UINT count, ID3D11Buffer* const* buffers, const UINT* strides, const UINT* offsets) {
  if (first != 0 || !count || !buffers) return;  // (the views use one stream)
  g.vb = buffers[0];
  g.vb_stride = strides ? strides[0] : 0;
  g.vb_offset = offsets ? offsets[0] : 0;
}
void ID3D11DeviceContext::IASetIndexBuffer(ID3D11Buffer* buffer, DXGI_FORMAT format, UINT offset) {
  g.ib = buffer, g.ib_format = format, g.ib_offset = offset;
}
void ID3D11DeviceContext::VSSetShader(ID3D11VertexShader* shader, ID3D11ClassInstance* const*, UINT) { g.vs = shader ? shader->program : -1; }
void ID3D11DeviceContext::PSSetShader(ID3D11PixelShader* shader, ID3D11ClassInstance* const*, UINT) { g.ps = shader ? shader->program : -1; }
void ID3D11DeviceContext::GSSetShader(ID3D11GeometryShader*, ID3D11ClassInstance* const*, UINT) {}
void ID3D11DeviceContext::VSSetConstantBuffers(UINT first, UINT count, ID3D11Buffer* const* buffers) {
  for (UINT i = 0; i < count && first + i < 4; ++i) g.vs_cb[first + i] = buffers ? buffers[i] : nullptr;
}
void ID3D11DeviceContext::PSSetConstantBuffers(UINT first, UINT count, ID3D11Buffer* const* buffers) {
  for (UINT i = 0; i < count && first + i < 4; ++i) g.ps_cb[first + i] = buffers ? buffers[i] : nullptr;
}
void ID3D11DeviceContext::PSSetShaderResources(UINT first, UINT count, ID3D11ShaderResourceView* const* views) {
  for (UINT i = 0; i < count && first + i < 3; ++i) g.tex[first + i] = views ? views[i] : nullptr;
}
void ID3D11DeviceContext::PSSetSamplers(UINT first, UINT count, ID3D11SamplerState* const* samplers) {
  for (UINT i = 0; i < count && first + i < 3; ++i) g.sampler[first + i] = samplers ? samplers[i] : nullptr;
}

void ID3D11DeviceContext::Draw(UINT count, UINT first) {
  if (!count || !Apply()) return;
  Attributes(0);
  glDrawArrays(Topology(), GLint(first), GLsizei(count));
}

void ID3D11DeviceContext::DrawIndexed(UINT count, UINT first, INT base_vertex) {
  if (!count || !g.ib || !Apply()) return;
  Attributes(base_vertex);
  GlBuffer(g.ib, GL_ELEMENT_ARRAY_BUFFER);
  const bool wide = g.ib_format == DXGI_FORMAT_R32_UINT;
  glDrawElements(Topology(), GLsizei(count), wide ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                 reinterpret_cast<const void*>(uintptr_t(g.ib_offset) + uintptr_t(first) * (wide ? 4 : 2)));
}

// "Compiling" a view's HLSL: its GLSL translation's number, found by the name the view compiles under.
HRESULT D3DCompile(const void*, SIZE_T, const char* name, const D3D_SHADER_MACRO*, ID3DInclude*, const char*, const char*, UINT, UINT,
                   ID3DBlob** code, ID3DBlob** errors) {
  const int index = ProgramByName(name);
  if (index < 0) {
    if (code) *code = nullptr;
    if (errors) {
      const std::string why = std::string("no Android version of the shader \"") + (name ? name : "?") + "\" yet (android/d3d11_gles.cpp)";
      auto* e = new ID3DBlob;
      e->bytes.assign(why.c_str(), why.c_str() + why.size() + 1);
      *errors = e;
    }
    return E_FAIL;
  }
  if (code) {
    auto* b = new ID3DBlob;
    b->bytes.resize(sizeof(int));
    std::memcpy(b->bytes.data(), &index, sizeof(int));
    *code = b;
  }
  if (errors) *errors = nullptr;
  return S_OK;
}
