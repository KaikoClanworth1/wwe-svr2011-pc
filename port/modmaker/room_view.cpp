#include "room_view.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <future>
#include <set>

#include "svrfmt/png.h"

// Everything here is in the room's own metres: x to the right, y up, z to the back wall, the camera side at -z - as the floor
// plan. The camera is left-handed, so what is drawn is what the game shows.
namespace mm::room_view {

using namespace svrfmt;

bool g_show_hits = false;

namespace {

constexpr float kPi = 3.14159265f;

struct V3 { float x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 Norm(V3 a) { const float l = std::sqrt(Dot(a, a)); return l > 1e-9f ? a * (1 / l) : a; }

struct M4 { float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; };  // rows; a point is a row on the left
M4 Mul(const M4& a, const M4& b) {
  M4 r;
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) {
      r.m[i * 4 + j] = 0;
      for (int k = 0; k < 4; ++k) r.m[i * 4 + j] += a.m[i * 4 + k] * b.m[k * 4 + j];
    }
  return r;
}
V3 At(const M4& m, V3 p) {
  return {p.x * m.m[0] + p.y * m.m[4] + p.z * m.m[8] + m.m[12], p.x * m.m[1] + p.y * m.m[5] + p.z * m.m[9] + m.m[13],
          p.x * m.m[2] + p.y * m.m[6] + p.z * m.m[10] + m.m[14]};
}
// The other way, for a direction (w 0) or a point (w 1)
V3 Back(const M4& m, V3 p, bool point) {
  const V3 a = {m.m[0], m.m[1], m.m[2]}, b = {m.m[4], m.m[5], m.m[6]}, c = {m.m[8], m.m[9], m.m[10]};
  if (point) p = p - V3{m.m[12], m.m[13], m.m[14]};
  const float d = Dot(a, Cross(b, c));
  if (std::fabs(d) < 1e-12f) return {};
  return {Dot(p, Cross(b, c)) / d, Dot(p, Cross(c, a)) / d, Dot(p, Cross(a, b)) / d};
}

// ---------------------------------------------------------------- the GPU side

struct Vert { float p[3], n[3]; uint32_t c; float uv[2]; };  // c: ARGB

struct Gpu {
  RoomModel m;
  std::vector<Image> pictures;  // (decoded by the loader; gone once they are on the card)
  std::string error;
  ID3D11Buffer *vb = nullptr, *ib = nullptr;
  struct Part { UINT start, count, base; ID3D11ShaderResourceView* tex; bool soft; };
  std::vector<Part> parts;
  std::vector<ID3D11ShaderResourceView*> srvs;
  fs::file_time_type stamp{};
  bool ready = false;
};

ID3D11VertexShader* g_vs = nullptr;
ID3D11PixelShader* g_ps = nullptr;
ID3D11InputLayout* g_layout = nullptr;
ID3D11Buffer *g_cb = nullptr, *g_dyn = nullptr;
UINT g_dyn_size = 0;
ID3D11SamplerState* g_sampler = nullptr;
ID3D11RasterizerState* g_raster = nullptr;
ID3D11DepthStencilState *g_depth = nullptr, *g_depth_ro = nullptr;
ID3D11BlendState *g_over = nullptr, *g_add = nullptr;
ID3D11ShaderResourceView* g_white = nullptr;

struct Cb {
  M4 world, view;
  float tint[4];   // rgb, a
  float mode[4];   // x: 1 plain colour x picture, 0 the room's light; y: how much of `mark`; z: cut below this alpha; w: 1 its picture is see-through
  float room[4];   // half width, half depth, 1: darker toward the corners
  float mark[4];
};

const char* kShader = R"(
cbuffer C : register(b0) { row_major float4x4 world; row_major float4x4 view; float4 tint; float4 mode; float4 room; float4 mark; };
struct VI { float3 p : POSITION; float3 n : NORMAL; float4 c : COLOR; float2 uv : TEXCOORD; };
struct VO { float4 p : SV_Position; float3 n : NORMAL; float4 c : COLOR; float2 uv : TEXCOORD0; float3 w : TEXCOORD1; };
VO vs(VI i) {
  VO o;
  float4 w = mul(float4(i.p, 1), world);
  o.p = mul(w, view);
  o.w = w.xyz;
  o.n = mul(i.n, (float3x3)world);
  o.c = i.c;
  o.uv = i.uv;
  return o;
}
Texture2D t : register(t0);
SamplerState s : register(s0);
float4 ps(VO i) : SV_Target {
  float4 c = t.Sample(s, i.uv) * i.c * tint;
  if (c.a <= mode.z) discard;
  if (mode.x > 0.5) return c;
  float3 n = normalize(i.n + 1e-6);
  float l = 0.78 + 0.16 * abs(n.y) + 0.06 * abs(n.z);
  float2 e = room.z > 0.5 ? saturate(abs(i.w.xz) / room.xy) : float2(0, 0);
  l *= 1 - 0.22 * max(e.x * e.x, e.y * e.y) * (abs(n.y) > 0.7 ? 1.0 : 0.4);
  // (a little shape on top: the preview has no shadows)
  l *= 0.9 + 0.14 * dot(n, normalize(float3(-0.4, 0.8, -0.45)));
  float a = mode.w > 0.5 ? c.a : tint.a;
  c.rgb = lerp(saturate(c.rgb * l * 1.2), mark.rgb, mode.y);
  return float4(c.rgb, a);
}
)";

bool Pipeline() {
  if (g_layout) return true;
  static bool failed = false;
  if (failed || !g_dev) return false;
  failed = true;
  ID3DBlob *vs = nullptr, *ps = nullptr, *err = nullptr;
  if (FAILED(D3DCompile(kShader, std::strlen(kShader), "room", nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vs, &err)) ||
      FAILED(D3DCompile(kShader, std::strlen(kShader), "room", nullptr, nullptr, "ps", "ps_4_0", 0, 0, &ps, &err)))
    return Log(std::string("rooms: 3D view: ") + (err ? static_cast<const char*>(err->GetBufferPointer()) : "no shader")), false;
  g_dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &g_vs);
  g_dev->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g_ps);
  const D3D11_INPUT_ELEMENT_DESC il[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                                         {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
                                         {"COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
                                         {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0}};
  const HRESULT hr = g_dev->CreateInputLayout(il, 4, vs->GetBufferPointer(), vs->GetBufferSize(), &g_layout);
  vs->Release(), ps->Release();
  if (FAILED(hr)) return false;
  D3D11_BUFFER_DESC bd = {sizeof(Cb), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
  g_dev->CreateBuffer(&bd, nullptr, &g_cb);
  D3D11_SAMPLER_DESC sd = {};
  sd.Filter = D3D11_FILTER_ANISOTROPIC, sd.MaxAnisotropy = 8, sd.MaxLOD = D3D11_FLOAT32_MAX;
  sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
  g_dev->CreateSamplerState(&sd, &g_sampler);
  D3D11_RASTERIZER_DESC rd = {};
  rd.FillMode = D3D11_FILL_SOLID, rd.CullMode = D3D11_CULL_NONE, rd.DepthClipEnable = TRUE, rd.MultisampleEnable = TRUE;
  g_dev->CreateRasterizerState(&rd, &g_raster);
  D3D11_DEPTH_STENCIL_DESC dd = {};
  dd.DepthEnable = TRUE, dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL, dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
  g_dev->CreateDepthStencilState(&dd, &g_depth);
  dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
  g_dev->CreateDepthStencilState(&dd, &g_depth_ro);
  D3D11_BLEND_DESC bl = {};  // (the target's own alpha stays 1: the page draws it as a picture)
  auto& b = bl.RenderTarget[0];
  b.BlendEnable = TRUE, b.SrcBlend = D3D11_BLEND_SRC_ALPHA, b.DestBlend = D3D11_BLEND_INV_SRC_ALPHA, b.BlendOp = D3D11_BLEND_OP_ADD;
  b.SrcBlendAlpha = D3D11_BLEND_ZERO, b.DestBlendAlpha = D3D11_BLEND_ONE, b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
  b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  g_dev->CreateBlendState(&bl, &g_over);
  b.DestBlend = D3D11_BLEND_ONE;
  g_dev->CreateBlendState(&bl, &g_add);
  Image white;
  white.w = white.h = 1, white.rgba.assign(4, 255);
  g_white = MakeTexture(white);
  failed = false;
  return g_vs && g_ps && g_cb && g_sampler && g_raster && g_depth && g_depth_ro && g_over && g_add && g_white;
}

// With its smaller versions: a tiled floor far off would shimmer without.
ID3D11ShaderResourceView* MipTexture(const Image& im) {
  if (im.w <= 0 || im.h <= 0 || im.rgba.size() < size_t(im.w) * size_t(im.h) * 4) return nullptr;
  D3D11_TEXTURE2D_DESC td = {};
  td.Width = UINT(im.w), td.Height = UINT(im.h), td.MipLevels = 0, td.ArraySize = 1;
  td.Format = DXGI_FORMAT_R8G8B8A8_UNORM, td.SampleDesc.Count = 1;
  td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
  ID3D11Texture2D* tex = nullptr;
  ID3D11ShaderResourceView* v = nullptr;
  if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &tex))) return nullptr;
  g_ctx->UpdateSubresource(tex, 0, nullptr, im.rgba.data(), UINT(im.w * 4), 0);
  if (SUCCEEDED(g_dev->CreateShaderResourceView(tex, nullptr, &v))) g_ctx->GenerateMips(v);
  tex->Release();
  return v;
}

struct Target {
  UINT w = 0, h = 0;
  ID3D11Texture2D *color = nullptr, *depth = nullptr, *flat = nullptr;
  ID3D11RenderTargetView* rtv = nullptr;
  ID3D11DepthStencilView* dsv = nullptr;
  ID3D11ShaderResourceView* srv = nullptr;
  template <class T>
  static void Drop(T*& p) { if (p) ReleaseAfterFrame(p), p = nullptr; }
  bool Make(UINT nw, UINT nh) {
    if (nw == w && nh == h && srv) return true;
    Drop(rtv), Drop(dsv), Drop(srv), Drop(color), Drop(depth), Drop(flat);
    w = nw, h = nh;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = w, td.Height = h, td.MipLevels = td.ArraySize = 1, td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    UINT q = 0;
    td.SampleDesc.Count = SUCCEEDED(g_dev->CheckMultisampleQualityLevels(td.Format, 4, &q)) && q ? 4 : 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &color))) return false;
    td.Format = DXGI_FORMAT_D32_FLOAT, td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &depth))) return false;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM, td.BindFlags = D3D11_BIND_SHADER_RESOURCE, td.SampleDesc.Count = 1;
    if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &flat))) return false;
    return SUCCEEDED(g_dev->CreateRenderTargetView(color, nullptr, &rtv)) && SUCCEEDED(g_dev->CreateDepthStencilView(depth, nullptr, &dsv)) &&
           SUCCEEDED(g_dev->CreateShaderResourceView(flat, nullptr, &srv));
  }
  void Begin(const float clear[4]) {
    g_ctx->ClearRenderTargetView(rtv, clear);
    g_ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, 1, 0);
    Bind();
  }
  void Bind() {
    g_ctx->OMSetRenderTargets(1, &rtv, dsv);
    const D3D11_VIEWPORT vp = {0, 0, float(w), float(h), 0, 1};
    g_ctx->RSSetViewports(1, &vp);
    g_ctx->RSSetState(g_raster);
    g_ctx->IASetInputLayout(g_layout);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vs, nullptr, 0), g_ctx->PSSetShader(g_ps, nullptr, 0), g_ctx->GSSetShader(nullptr, nullptr, 0);
    g_ctx->VSSetConstantBuffers(0, 1, &g_cb), g_ctx->PSSetConstantBuffers(0, 1, &g_cb);
    g_ctx->PSSetSamplers(0, 1, &g_sampler);
  }
  void End() {
    ID3D11RenderTargetView* none = nullptr;
    g_ctx->OMSetRenderTargets(1, &none, nullptr);
    g_ctx->ResolveSubresource(flat, 0, color, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
  }
};

void Set(const Cb& cb) {
  D3D11_MAPPED_SUBRESOURCE ms;
  if (FAILED(g_ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return;
  std::memcpy(ms.pData, &cb, sizeof cb);
  g_ctx->Unmap(g_cb, 0);
}
enum class Mix { kNone, kOver, kAdd };
void Blend(Mix m) {
  g_ctx->OMSetBlendState(m == Mix::kNone ? nullptr : m == Mix::kOver ? g_over : g_add, nullptr, 0xFFFFFFFFu);
  g_ctx->OMSetDepthStencilState(m == Mix::kNone ? g_depth : g_depth_ro, 0);
}

enum class Only { kAll, kSolid, kSoft };
void DrawGpu(const Gpu& g, Cb cb, Only only = Only::kAll) {
  if (only == Only::kSoft && std::none_of(g.parts.begin(), g.parts.end(), [](const Gpu::Part& p) { return p.soft; })) return;
  if (only == Only::kSolid) cb.mode[2] = -1;
  if (only == Only::kSoft) cb.mode[2] = 0.02f, cb.mode[3] = 1;
  Set(cb);
  const UINT stride = sizeof(Vert), zero = 0;
  g_ctx->IASetVertexBuffers(0, 1, &g.vb, &stride, &zero);
  g_ctx->IASetIndexBuffer(g.ib, DXGI_FORMAT_R16_UINT, 0);
  for (const auto& p : g.parts) {
    if (!p.count || (only == Only::kSolid && p.soft) || (only == Only::kSoft && !p.soft)) continue;
    ID3D11ShaderResourceView* t = p.tex ? p.tex : g_white;
    g_ctx->PSSetShaderResources(0, 1, &t);
    g_ctx->DrawIndexed(p.count, p.start, INT(p.base));
  }
}
// Loose triangles, once
void DrawLoose(const std::vector<Vert>& v, ID3D11ShaderResourceView* tex, const Cb& cb) {
  if (v.empty()) return;
  if (g_dyn_size < v.size()) {
    if (g_dyn) g_dyn->Release(), g_dyn = nullptr;
    g_dyn_size = UINT(v.size() * 3 / 2 + 1024);
    D3D11_BUFFER_DESC bd = {UINT(g_dyn_size * sizeof(Vert)), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
    if (FAILED(g_dev->CreateBuffer(&bd, nullptr, &g_dyn))) { g_dyn_size = 0; return; }
  }
  D3D11_MAPPED_SUBRESOURCE ms;
  if (FAILED(g_ctx->Map(g_dyn, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return;
  std::memcpy(ms.pData, v.data(), v.size() * sizeof(Vert));
  g_ctx->Unmap(g_dyn, 0);
  Set(cb);
  const UINT stride = sizeof(Vert), zero = 0;
  g_ctx->IASetVertexBuffers(0, 1, &g_dyn, &stride, &zero);
  ID3D11ShaderResourceView* t = tex ? tex : g_white;
  g_ctx->PSSetShaderResources(0, 1, &t);
  g_ctx->Draw(UINT(v.size()), 0);
}
void AddQuad(std::vector<Vert>& out, V3 a, V3 u, V3 v, V3 n, uint32_t c, float uu = 1, float vv = 1) {
  const auto at = [&](float s, float t) {
    const V3 p = a + u * s + v * t;
    return Vert{{p.x, p.y, p.z}, {n.x, n.y, n.z}, c, {s * uu, t * vv}};
  };
  for (const Vert& q : {at(0, 0), at(1, 0), at(1, 1), at(0, 0), at(1, 1), at(0, 1)}) out.push_back(q);
}

// ---------------------------------------------------------------- the models, loaded one after the other beside the page

struct Want { std::string key, what, picture; int tip = 0; };
std::map<std::string, std::unique_ptr<Gpu>> g_models;
std::deque<Want> g_wanted;
std::set<std::string> g_waiting;
std::future<std::unique_ptr<Gpu>> g_loading;
std::string g_loading_key, g_models_game;

fs::file_time_type StampOf(const std::string& what) {
  std::error_code ec;
  if (what.rfind("builtin:", 0) == 0 || what.rfind("game:", 0) == 0 || what.rfind("weapon:", 0) == 0) return {};
  const auto t = fs::last_write_time(fs::u8path(what.rfind("weaponpack:", 0) == 0 ? what.substr(11) : what), ec);
  return ec ? fs::file_time_type{} : t;
}

void Free(Gpu& g) {
  for (auto* v : g.srvs) if (v) ReleaseAfterFrame(v);
  if (g.vb) ReleaseAfterFrame(g.vb);
  if (g.ib) ReleaseAfterFrame(g.ib);
  g.srvs.clear(), g.vb = g.ib = nullptr;
}

void ToCard(Gpu& g) {
  g.ready = true;
  if (!g.error.empty()) return;
  std::vector<Vert> v;
  std::vector<uint16_t> ix;
  for (const auto& im : g.pictures) g.srvs.push_back(MipTexture(im));
  g.pictures.clear();
  for (const auto& p : g.m.parts) {
    Gpu::Part q = {UINT(ix.size()), UINT(p.tris.size() * 3), UINT(v.size()), nullptr, false};
    if (p.picture >= 0 && size_t(p.picture) < g.srvs.size()) q.tex = g.srvs[size_t(p.picture)], q.soft = g.m.soft[size_t(p.picture)];
    for (size_t k = 0; k < p.verts.size(); ++k) {
      Vert x;
      std::memcpy(x.p, p.verts[k].pos, 12), std::memcpy(x.n, p.verts[k].normal, 12);
      x.c = p.verts[k].color | 0xFF000000u;
      x.uv[0] = p.uvs[k][0], x.uv[1] = p.uvs[k][1];
      v.push_back(x);
    }
    for (const auto& t : p.tris) ix.insert(ix.end(), t.begin(), t.end());
    g.parts.push_back(q);
  }
  D3D11_BUFFER_DESC bd = {UINT(v.size() * sizeof(Vert)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
  D3D11_SUBRESOURCE_DATA sd = {v.data(), 0, 0};
  if (v.empty() || ix.empty() || FAILED(g_dev->CreateBuffer(&bd, &sd, &g.vb))) return void(g.error = "it has nothing to draw");
  bd.ByteWidth = UINT(ix.size() * 2), bd.BindFlags = D3D11_BIND_INDEX_BUFFER, sd.pSysMem = ix.data();
  if (FAILED(g_dev->CreateBuffer(&bd, &sd, &g.ib))) g.error = "the graphics card has no room for it";
}

void Pump() {  // (once a frame)
  static int frame = -1;
  if (frame == ImGui::GetFrameCount()) return;
  frame = ImGui::GetFrameCount();
  if (g_loading.valid()) {
    if (g_loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    auto g = g_loading.get();
    ToCard(*g);
    if (!g->error.empty()) Log("rooms: " + g_loading_key + ": " + g->error);
    if (auto& old = g_models[g_loading_key]; old) Free(*old);
    g_models[g_loading_key] = std::move(g);
    g_waiting.erase(g_loading_key);
  }
  if (g_wanted.empty()) return;
  const Want w = g_wanted.front();
  g_wanted.pop_front();
  g_loading_key = w.key;
  g_loading = std::async(std::launch::async, [w, pac = PathStr(fs::path(g_game) / L"pac"), stamp = StampOf(w.what)] {
    auto g = std::make_unique<Gpu>();
    g->stamp = stamp;
    if (!LoadRoomModel(w.what, pac, w.tip, w.picture, g->m, &g->error) && g->error.empty()) g->error = "it can't be read";
    if (g->error.empty())
      for (const auto& t : g->m.pictures) {
        Image im;
        DdsDecode(t.data, im);
        g->pictures.push_back(std::move(im));
      }
    g->m.pictures.clear();
    return g;
  });
}

// (first: before everything that waits - what is in the room before the little pictures)
Gpu* Get(const std::string& what, int tip, const std::string& picture, bool first) {
  const std::string game = Utf8(g_game);
  if (g_models_game != game) {
    for (auto& [k, g] : g_models) if (g) Free(*g);
    g_models.clear(), g_wanted.clear(), g_waiting.clear(), g_models_game = game;
    if (g_loading.valid()) g_loading.get();
  }
  Pump();
  if (what.empty() || game.empty()) return nullptr;
  const std::string key = what + "|" + std::to_string(tip) + "|" + picture;
  const auto it = g_models.find(key);
  bool have = it != g_models.end() && it->second;
  if (have && what.find(':') != std::string::npos && what.rfind("builtin:", 0) && what.rfind("game:", 0) && what.rfind("weapon:", 0) &&
      ImGui::GetFrameCount() % 60 == int(key.size() % 60)) {
    // (one's own file, saved again from Blender: loaded again)
    if (const auto now = StampOf(what); now != fs::file_time_type{} && now != it->second->stamp && !g_waiting.count(key))
      g_waiting.insert(key), g_wanted.push_front({key, what, picture, tip});
  }
  if (have) return it->second.get();
  if (g_waiting.insert(key).second) {
    if (first) g_wanted.push_front({key, what, picture, tip});
    else g_wanted.push_back({key, what, picture, tip});
  }
  return nullptr;
}

// ---------------------------------------------------------------- places

M4 PlaceM(const ObjectPlace& p) {
  const auto room = [&](float x, float y, float z) {
    const float q[3] = {x, y, z};
    const auto w = p.At(q);
    V3 r;
    WorldToRoom(w[0], w[2], &r.x, &r.z);
    r.y = -w[1] / 10;
    return r;
  };
  const V3 o = room(0, 0, 0), a = room(1, 0, 0) - o, b = room(0, 1, 0) - o, c = room(0, 0, 1) - o;
  M4 m;
  const float v[16] = {a.x, a.y, a.z, 0, b.x, b.y, b.z, 0, c.x, c.y, c.z, 0, o.x, o.y, o.z, 1};
  std::memcpy(m.m, v, sizeof v);
  return m;
}
// A weapon lies on the floor: its thinnest side up when it is thin, a long one on its side.
M4 WeaponM(const RoomWeapon& o, const RoomModel& g) {
  ObjectPlace p{};
  RoomToWorld(o.x, o.z, &p.pos[0], &p.pos[2]);
  p.pos[1] = 0, p.yaw = o.turn * kPi / 180, p.scale[0] = p.scale[1] = p.scale[2] = 1;
  const float s[3] = {g.hi[0] - g.lo[0], g.hi[1] - g.lo[1], g.hi[2] - g.lo[2]};
  M4 lie;
  const float most = std::max({s[0], s[1], s[2]});
  const bool rod = s[1] == most && std::max(s[0], s[2]) < 0.4f * s[1];
  if (s[1] > s[0] || s[1] > s[2]) {
    if (s[2] <= s[0] && (s[2] < 0.35f * s[1] || rod)) {  // y -> z, z -> -y; back onto the floor
      const float v[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, g.lo[2], -(g.lo[1] + g.hi[1]) / 2, 1};
      std::memcpy(lie.m, v, sizeof v);
    } else if (s[0] < s[2] && (s[0] < 0.35f * s[1] || rod)) {
      const float v[16] = {0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, -(g.lo[1] + g.hi[1]) / 2, g.lo[0], 0, 1};
      std::memcpy(lie.m, v, sizeof v);
    }
  }
  return Mul(lie, PlaceM(p));
}
// Half of what an object takes, along x and z (metres)
void Reach(const RoomObject& o, const RoomModel& m, float* hx, float* hz) {
  const float t = o.turn * kPi / 180, c = std::fabs(std::cos(t)), s = std::fabs(std::sin(t));
  const float w = (m.hi[0] - m.lo[0]) / 20 * o.scale * o.stretch[0], d = (m.hi[2] - m.lo[2]) / 20 * o.scale * o.stretch[2];
  *hx = c * w + s * d, *hz = s * w + c * d;
}
float HighOf(const RoomObject& o, const RoomModel& m) { return -m.lo[1] / 10 * o.scale * o.stretch[1]; }

Wall NearestWall(const RoomSpec& r, float x, float z, float* along, float* off) {
  const float d[4] = {r.depth / 2 - z, r.width / 2 - x, r.depth / 2 + z, r.width / 2 + x};
  const int w = int(std::min_element(d, d + 4) - d);
  *off = d[w], *along = w == 0 ? x : w == 1 ? -z : w == 2 ? -x : z;
  return Wall(w);
}
// A place on a wall (metres along it, up), and the way into the room
V3 OnWall(const RoomSpec& r, Wall w, float along, float up) {
  switch (w) {
    case Wall::kBack: return {along, up, r.depth / 2};
    case Wall::kRight: return {r.width / 2, up, -along};
    case Wall::kFront: return {-along, up, -r.depth / 2};
    default: return {-r.width / 2, up, along};
  }
}
V3 Inward(Wall w) { return w == Wall::kBack ? V3{0, 0, -1} : w == Wall::kRight ? V3{-1, 0, 0} : w == Wall::kFront ? V3{0, 0, 1} : V3{1, 0, 0}; }

// (kept: a detailed model's outline takes a moment, and every thing in the room is asked every frame)
const std::vector<std::array<float, 2>>& LineOf(const RoomObject& o, const RoomModel& m) {
  static std::map<std::string, std::vector<std::array<float, 2>>> all;
  char k[256];
  std::snprintf(k, sizeof k, "%p|%g,%g,%g,%g,%g,%g,%g,%g|%s", static_cast<const void*>(&m), o.x, o.y, o.z, o.turn, o.scale, o.stretch[0], o.stretch[1], o.stretch[2], o.hit.c_str());
  if (all.size() > 2000) all.clear();
  const auto it = all.find(k);
  return it != all.end() ? it->second : all[k] = ObjectOutline(o, m);
}

struct { int object = -1; double since = 0; } g_act;  // (ShowWhatItDoes)

float FromOutline(const std::vector<std::array<float, 2>>& p, float x, float z) {  // (0: inside)
  bool in = false;
  float best = 1e9f;
  for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
    const auto &a = p[i], &b = p[j];
    if ((a[1] > z) != (b[1] > z) && x < (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]) + a[0]) in = !in;
    const float ux = b[0] - a[0], uz = b[1] - a[1], l = ux * ux + uz * uz;
    const float t = l > 0 ? std::clamp(((x - a[0]) * ux + (z - a[1]) * uz) / l, 0.0f, 1.0f) : 0;
    best = std::min(best, std::hypot(a[0] + t * ux - x, a[1] + t * uz - z));
  }
  return in ? 0 : best;
}

// ---------------------------------------------------------------- the camera

struct Camera {
  V3 at;
  float yaw = 0, pitch = 0.5f, dist = 20;
  std::string room;  // (which room, how big: another one is looked at anew)
} g_cam, g_still_cam;
const PeopleFn* g_people = nullptr;  // (DrawStill: set while it draws)
int g_still_look = -1;               // (a StillView asked for)

M4 ViewOf(V3 eye, V3 at, float fov, float aspect, float zn = 0.05f, float zf = 400, M4* only_view = nullptr, M4* only_proj = nullptr) {
  const V3 z = Norm(at - eye), x = Norm(Cross({0, 1, 0}, z)), y = Cross(z, x);
  const float ys = 1 / std::tan(fov / 2), xs = ys / aspect, q = zf / (zf - zn);
  M4 v, p;
  const float a[16] = {x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, -Dot(x, eye), -Dot(y, eye), -Dot(z, eye), 1};
  const float b[16] = {xs, 0, 0, 0, 0, ys, 0, 0, 0, 0, q, 1, 0, 0, -zn * q, 0};
  std::memcpy(v.m, a, sizeof a), std::memcpy(p.m, b, sizeof b);
  if (only_view) *only_view = v;
  if (only_proj) *only_proj = p;
  return Mul(v, p);
}
constexpr float kFov = 0.8f;
V3 Eye() {
  const float c = std::cos(g_cam.pitch);
  return g_cam.at + V3{std::sin(g_cam.yaw) * c, std::sin(g_cam.pitch), -std::cos(g_cam.yaw) * c} * g_cam.dist;
}

// ---------------------------------------------------------------- effects

struct EffectArt { ID3D11ShaderResourceView* tex = nullptr; };
std::map<std::string, EffectArt> g_effects;

ID3D11ShaderResourceView* EffectTex(const RoomEffect& e) {
  char tint[64];
  std::snprintf(tint, sizeof tint, "|%.2f,%.2f,%.2f|", e.tint[0], e.tint[1], e.tint[2]);
  const std::string key = e.kind + tint + e.picture;
  if (const auto it = g_effects.find(key); it != g_effects.end()) return it->second.tex;
  if (g_effects.size() > 200) {  // (a colour being dragged about)
    for (auto& [k, a] : g_effects) Release(a.tex);
    g_effects.clear();
  }
  Image im;
  if (!EffectPicture(e, im)) {
    RoomEffect plain = e;
    plain.picture.clear();
    EffectPicture(plain, im);
  }
  return g_effects[key].tex = MipTexture(im);
}

float Rnd(uint32_t n, uint32_t k) {
  uint32_t h = n * 374761393u + k * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
// Every picture of an effect in the air at `now` (updates), turned to the camera: each one's whole way follows from its number.
void Particles(const RoomEffect& e, float now, V3 right, V3 up, V3 eye, std::vector<Vert>& out) {
  EffectMotion m;
  if (!EffectMotionOf(e, m) || m.rate <= 0) return;
  const auto first = int64_t(std::floor((now - float(m.life)) * m.rate)) + 1, last = int64_t(std::floor(now * m.rate));
  struct One { float away, age; V3 p; uint32_t n; };
  std::vector<One> all;
  for (int64_t i = first; i <= last; ++i) {
    const auto n = uint32_t(i);
    const float age = now - float(i) / m.rate;
    const float a = Rnd(n, 1) * 2 * kPi, r = m.around * std::sqrt(Rnd(n, 2));
    const V3 p = {e.x + (r * std::cos(a) + m.side * (Rnd(n, 3) * 2 - 1) * age) / 10, e.y + (m.up * age - m.pull * age * age / 2) / 10,
                  e.z + (r * std::sin(a) + m.side * (Rnd(n, 4) * 2 - 1) * age) / 10};
    if (p.y < -0.3f) continue;
    const V3 d = p - eye;
    all.push_back({Dot(d, d), age, p, n});
  }
  if (!m.adds) std::sort(all.begin(), all.end(), [](const One& a, const One& b) { return a.away > b.away; });
  for (const One& o : all) {
    float f = 1;
    if (o.age < float(m.fade_in)) f = o.age / float(m.fade_in);
    if (o.age > float(m.fade_out)) f = std::min(f, 1 - (o.age - float(m.fade_out)) / std::max(1.0f, float(m.life - m.fade_out)));
    const float s = (m.size0 + (m.size1 - m.size0) * o.age / float(m.life)) / 20, t = m.turns ? Rnd(o.n, 5) * 2 * kPi : 0;
    const V3 u = (right * std::cos(t) + up * std::sin(t)) * s, v = (up * std::cos(t) - right * std::sin(t)) * s;
    AddQuad(out, o.p - u + v, u * 2, v * -2, {0, 1, 0}, uint32_t(std::clamp(f, 0.0f, 1.0f) * 255) << 24 | 0xFFFFFFu);
  }
}

// ---------------------------------------------------------------- the room itself

struct Look { ID3D11ShaderResourceView* tex = nullptr; float cover = 4; };
const Look& LookOf(const std::string& pattern) {
  static std::map<std::string, Look> all;
  if (const auto it = all.find(pattern); it != all.end()) return it->second;
  Look l;
  Image im;
  if (RoomPicture(pattern, im, &l.cover) || LoadImageFile(pattern, im)) l.tex = MipTexture(im);
  return all[pattern] = l;
}

struct Item { int kind, index; const Gpu* g; M4 m; };

bool HitModel(const RoomModel& m, const M4& place, V3 from, V3 dir, float* t) {
  const V3 o = Back(place, from, true), d = Back(place, dir, false);
  float t0 = 0, t1 = *t;
  const float *lo = m.lo, *hi = m.hi, op[3] = {o.x, o.y, o.z}, dp[3] = {d.x, d.y, d.z};
  for (int k = 0; k < 3; ++k) {
    if (std::fabs(dp[k]) < 1e-9f) {
      if (op[k] < lo[k] - 0.3f || op[k] > hi[k] + 0.3f) return false;
      continue;
    }
    float a = (lo[k] - 0.3f - op[k]) / dp[k], b = (hi[k] + 0.3f - op[k]) / dp[k];
    if (a > b) std::swap(a, b);
    t0 = std::max(t0, a), t1 = std::min(t1, b);
  }
  if (t0 > t1) return false;
  if (m.Triangles() > 60000) return *t = t0, true;
  bool hit = false;
  for (const auto& p : m.parts)
    for (const auto& q : p.tris) {
      const auto at = [&](int k) { const float* v = p.verts[q[size_t(k)]].pos; return V3{v[0], v[1], v[2]}; };
      const V3 a = at(0), e1 = at(1) - a, e2 = at(2) - a, h = Cross(d, e2);
      const float det = Dot(e1, h);
      if (std::fabs(det) < 1e-12f) continue;
      const V3 s = o - a, w = Cross(s, e1);
      const float u = Dot(s, h) / det, v = Dot(d, w) / det, x = Dot(e2, w) / det;
      if (u >= 0 && v >= 0 && u + v <= 1 && x > 0 && x < *t) *t = x, hit = true;
    }
  return hit;
}

}  // namespace

// ---------------------------------------------------------------- for the page

const RoomModel* ModelOf(const std::string& what, int tip, const std::string& picture, std::string* error) {
  const Gpu* g = Get(what, tip, picture, true);
  if (!g) return nullptr;
  if (!g->error.empty()) {
    if (error) *error = g->error;
    return nullptr;
  }
  return &g->m;
}

std::string WeaponWhat(const std::string& w) {
  if (w.empty()) return "";
  if (w.find_first_not_of("0123456789") == std::string::npos) return "weapon:" + w;
  return "weaponpack:" + PathStr(fs::path(g_game) / L"Mods" / L"Weapons" / fs::u8path(w) / L"weapon.pac");
}

ImTextureID Thumb(const std::string& what, int size_px) {
  struct Shot { Target t; const Gpu* of = nullptr; };
  static std::map<std::string, Shot> all;
  static int frame = -1, made = 0;
  const Gpu* g = Get(what, 0, "", false);
  if (!g || !g->error.empty() || !Pipeline()) return 0;
  Shot& s = all[what + "|" + std::to_string(size_px)];
  if (s.of == g) return Tex(s.t.srv);
  if (frame != ImGui::GetFrameCount()) frame = ImGui::GetFrameCount(), made = 0;
  if (++made > 4 || !s.t.Make(size_px, size_px)) return 0;
  s.of = g;
  const RoomModel& m = g->m;
  RoomObject o;
  if (const RoomThing* t = RoomThingOf(what)) o.turn = t->turn;
  M4 place = PlaceM(PlaceOfObject(o));
  if (what.rfind("weapon", 0) == 0) {
    const float dx = m.hi[0] - m.lo[0], dz = m.hi[2] - m.lo[2];
    if (dx < dz * 0.6f) o.turn = 90, place = PlaceM(PlaceOfObject(o));  // (its broad side)
  }
  const V3 mid = {0, -m.lo[1] / 20, 0}, size = {m.hi[0] - m.lo[0], m.hi[1] - m.lo[1], m.hi[2] - m.lo[2]};
  const float r = std::max(0.02f, std::sqrt(Dot(size, size)) / 20);
  const V3 eye = mid + Norm({0.55f, 0.45f, -1}) * (r * 3.05f);
  const float clear[4] = {0.165f, 0.176f, 0.208f, 1};
  s.t.Begin(clear);
  Blend(Mix::kNone);
  const Cb look = {place, ViewOf(eye, mid, 0.72f, 1, r * 0.1f, r * 10), {1, 1, 1, 1}, {0, 0, 0.35f, 0}, {}, {}};
  DrawGpu(*g, look, Only::kSolid);
  Blend(Mix::kOver);
  DrawGpu(*g, look, Only::kSoft);
  s.t.End();
  return Tex(s.t.srv);
}

ImTextureID EffectThumb(const std::string& kind) {
  static std::map<std::string, Target> all;
  if (!Pipeline()) return 0;
  Target& t = all[kind];
  if (!t.Make(128, 128)) return 0;
  // (it moves here too)
  static std::map<std::string, int> drawn;
  if (drawn[kind] == ImGui::GetFrameCount()) return Tex(t.srv);
  drawn[kind] = ImGui::GetFrameCount();
  RoomEffect e;
  e.kind = kind;
  if (kind == "dust") e.strength = 4, e.size = 1.8f;  // (to be seen at all this small)
  EffectMotion m;
  EffectMotionOf(e, m);
  const float high = std::clamp(m.up * float(m.life) / 10, 0.0f, 2.6f), r = m.size1 < 0.4f && m.life > 100 ? 0.35f : std::max({high * 0.6f, m.around / 10 * 0.6f, 0.5f});
  const bool falls = m.up <= 0;
  if (falls) e.y = 1;
  const V3 at = {0, falls ? 0.6f : high / 2, 0}, eye = at + V3{0, 0.1f, -1} * (r * 2.6f);
  const float clear[4] = {0.09f, 0.1f, 0.12f, 1};
  t.Begin(clear);
  Blend(m.adds ? Mix::kAdd : Mix::kOver);
  std::vector<Vert> v;
  Particles(e, float(ImGui::GetTime()) * 60 + 600, {1, 0, 0}, {0, 1, 0}, eye, v);
  DrawLoose(v, EffectTex(e), {{}, ViewOf(eye, at, 0.8f, 1), {1, 1, 1, 1}, {1, 0, 0, 0}, {}, {}});
  t.End();
  return Tex(t.srv);
}

void Settle(const RoomSpec& r, RoomObject& o, bool to_wall) {
  const RoomModel* m = ModelOf(o.file, o.tip, o.picture);
  if (!m) {
    o.x = std::clamp(o.x, -r.width / 2 + 0.5f, r.width / 2 - 0.5f), o.z = std::clamp(o.z, -r.depth / 2 + 0.5f, r.depth / 2 - 0.5f);
    return;
  }
  float hx, hz, along, off;
  const Wall w = NearestWall(r, o.x, o.z, &along, &off);
  const RoomThing* t = RoomThingOf(o.file);
  if (to_wall && t && t->to_wall && w != Wall::kFront && off < std::max(1.2f, (m->hi[2] - m->lo[2]) / 20 * o.scale * o.stretch[2] + 0.6f)) {
    // its back to the wall
    static const float kTurn[4] = {0, 270, 180, 90};
    o.turn = std::fmod(kTurn[int(w)] + t->turn, 360.0f);
    Reach(o, *m, &hx, &hz);
    constexpr float kGap = 0.02f;
    if (w == Wall::kBack) o.z = r.depth / 2 - hz - kGap;
    if (w == Wall::kRight) o.x = r.width / 2 - hx - kGap;
    if (w == Wall::kLeft) o.x = -r.width / 2 + hx + kGap;
  }
  Reach(o, *m, &hx, &hz);
  const auto keep = [](float v, float half, float mine) { return mine >= half ? 0.0f : std::clamp(v, -half + mine, half - mine); };
  o.x = keep(o.x, r.width / 2, hx), o.z = keep(o.z, r.depth / 2, hz);
}

std::string InTheWay(const RoomWorld& w, int room, const RoomObject& o) {
  const RoomModel* m = ModelOf(o.file, o.tip, o.picture);
  if (!m || o.hit == "none" || o.hit == "exact") return "";
  const auto line = LineOf(o, *m);
  if (line.empty()) return "";
  const RoomSpec& r = w.rooms[size_t(room)];
  if (room == 0) {
    float x, z;
    RoomToWorld(0, 0, &x, &z);
    if (FromOutline(line, x, z) < 32) return "the place where the match starts";
  }
  for (const auto& d : w.doors)
    for (const DoorEnd* e : {&d.a, &d.b}) {
      if (e->room != room) continue;
      for (float in : {0.8f, 1.6f, 2.4f}) {
        const V3 p = OnWall(r, e->wall, e->along, 0) + Inward(e->wall) * in;
        float x, z;
        RoomToWorld(p.x, p.z, &x, &z);
        if (FromOutline(line, x, z) < 10) return "a door";
      }
    }
  return "";
}

bool MoveOutOfTheWay(const RoomWorld& w, int room, RoomObject& o) {
  if (InTheWay(w, room, o).empty()) return true;
  const RoomSpec& r = w.rooms[size_t(room)];
  for (float away = 0.25f; away < std::max(r.width, r.depth); away += 0.25f)
    for (int k = 0; k < 24; ++k) {
      RoomObject c = o;
      const float a = float(k) * kPi / 12;
      c.x += away * std::cos(a), c.z += away * std::sin(a);
      const float x = c.x, z = c.z;
      Settle(r, c, false);
      if (std::hypot(c.x - x, c.z - z) < 0.3f && InTheWay(w, room, c).empty()) return o.x = c.x, o.z = c.z, true;
    }
  return false;
}

void ShowWhatItDoes(int object) { g_act = {object, ImGui::GetTime()}; }
void LookAtRoom(bool from_above) {
  g_cam.room.clear();
  g_cam.pitch = from_above ? 1.5f : 0.5f, g_cam.yaw = 0;
}

// ---------------------------------------------------------------- the view

void LookStill(StillView v) { g_still_look = int(v); }
void DrawStill(RoomWorld& w, int room, float width, float height, const PeopleFn& people) {
  int pick = kNothing, index = -1;
  std::swap(g_cam, g_still_cam);
  g_people = &people;
  Draw(w, room, pick, index, width, height);
  g_people = nullptr;
  std::swap(g_cam, g_still_cam);
}

Event Draw(RoomWorld& w, int room, int& pick, int& index, float width, float height) {
  Event ev;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float s = g_scale;
  ImGui::InvisibleButton("room_3d", ImVec2(width, height), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
  const bool still = g_people != nullptr;
  static Target targets[2];  // (both can be on the screen)
  Target& target = targets[still];
  if (!Pipeline() || width < 8 || height < 8 || !target.Make(UINT(width), UINT(height))) {
    dl->AddText(at, IM_COL32_WHITE, "The 3D view can't start on this graphics card. Use the floor plan.");
    return ev;
  }
  const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem), hot = hovered && !still, held = still && ImGui::IsItemActive();
  ImGuiIO& io = ImGui::GetIO();
  RoomSpec& r = w.rooms[size_t(room)];
  const float hw = r.width / 2, hd = r.depth / 2;

  // ---- the camera
  const std::string of = std::to_string(room) + "|" + std::to_string(r.width) + "|" + std::to_string(r.depth);
  if (still && (g_still_look >= 0 || g_cam.room != of)) {  // (another room: the same kind of look at it)
    static StillView look = StillView::kNear;
    if (g_still_look >= 0) look = StillView(std::exchange(g_still_look, -1));
    g_cam.room.clear(), g_cam.yaw = 0, g_cam.pitch = look == StillView::kAbove ? 1.5f : 0.5f;
    if (look == StillView::kNear) g_cam.room = of, g_cam.at = {0, 1, 0}, g_cam.pitch = 0.16f, g_cam.dist = 6.5f;
  }
  if (g_cam.room != of) {
    if (g_cam.room.empty() || g_cam.room.substr(0, g_cam.room.find('|')) != std::to_string(room)) {
      const float aspect = width / height, need = std::max(r.depth * 0.75f, r.width / std::min(aspect, 2.2f)) + 3;
      g_cam.dist = need / (2 * std::tan(kFov / 2)) * 0.92f + (g_cam.pitch < 1 ? r.depth * 0.14f : 0), g_cam.at = {0, g_cam.pitch < 1 ? 0.3f : 0, 0};
    }
    g_cam.room = of;
  }
  enum Drag { kIdle, kOrbit, kPan, kMove, kTurn, kLift, kSize };
  static int drag = kIdle, drag_kind = kNothing, drag_index = -1;
  static ImVec2 grab;
  static V3 grab_off;
  static float grab_y = 0, grab_value = 0, grab_far = 1;
  static bool far_enough = false, wall_press = false;
  static Spot wall_spot;
  if (hovered && io.MouseWheel != 0) g_cam.dist = std::clamp(g_cam.dist * std::pow(0.88f, io.MouseWheel), 1.5f, 120.0f);
  if (hot && drag == kIdle && ImGui::IsMouseClicked(1)) drag = io.KeyShift ? kPan : kOrbit, far_enough = true;
  if (hot && drag == kIdle && ImGui::IsMouseClicked(2)) drag = kPan, far_enough = true;
  const int turning = !still ? drag : !held ? kIdle : ImGui::IsMouseDown(2) || io.KeyShift ? kPan : kOrbit;
  if ((turning == kOrbit || turning == kPan) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) && (still || far_enough)) {
    if (turning == kOrbit) {
      g_cam.yaw -= io.MouseDelta.x * 0.006f, g_cam.pitch = std::clamp(g_cam.pitch + io.MouseDelta.y * 0.006f, 0.02f, 1.55f);
    } else {
      const float k = 2 * g_cam.dist * std::tan(kFov / 2) / height;
      const V3 right = {std::cos(g_cam.yaw), 0, std::sin(g_cam.yaw)}, on = {-std::sin(g_cam.yaw), 0, std::cos(g_cam.yaw)};
      g_cam.at = g_cam.at - right * (io.MouseDelta.x * k) + on * (io.MouseDelta.y * k / std::max(0.35f, std::sin(g_cam.pitch)));
      g_cam.at.x = std::clamp(g_cam.at.x, -hw, hw), g_cam.at.z = std::clamp(g_cam.at.z, -hd, hd);
    }
  }
  const V3 eye = Eye(), fwd = Norm(g_cam.at - eye), right = Norm(Cross({0, 1, 0}, fwd)), up = Cross(fwd, right);
  M4 only_view, only_proj;
  const M4 view = ViewOf(eye, g_cam.at, kFov, width / height, 0.05f, 400, &only_view, &only_proj);
  const auto screen = [&](V3 p, ImVec2* q) {
    const float cw = p.x * view.m[3] + p.y * view.m[7] + p.z * view.m[11] + view.m[15];
    const V3 c = At(view, p);
    if (cw < 0.05f) return false;
    *q = {at.x + (c.x / cw * 0.5f + 0.5f) * width, at.y + (0.5f - c.y / cw * 0.5f) * height};
    return true;
  };
  const ImVec2 mouse = io.MousePos;
  const float ty = std::tan(kFov / 2), tx = ty * width / height;
  const V3 ray = Norm(fwd + right * (((mouse.x - at.x) / width * 2 - 1) * tx) + up * ((1 - (mouse.y - at.y) / height * 2) * ty));
  const auto on_plane = [&](float y, V3* p) {
    if (std::fabs(ray.y) < 1e-4f) return false;
    const float t = (y - eye.y) / ray.y;
    if (t <= 0 || t > 300) return false;
    return *p = eye + ray * t, true;
  };
  // (a wall one looks at from behind is left out: nothing hides the room)
  const auto shown = [&](Wall q) { return q != Wall::kFront && Dot(eye - OnWall(r, q, 0, 0), Inward(q)) > 0.05f; };

  // ---- what stands in it
  std::vector<Item> items;
  bool loading = false;
  const auto item = [&](int kind, int i, const std::string& what, int tip, const std::string& pic, auto place) {
    const Gpu* g = Get(what, tip, pic, true);
    if (!g) loading = true;
    if (g && g->error.empty()) items.push_back({kind, i, g, place(g->m)});
  };
  const auto object_item = [&](int kind, int i, const RoomObject& o) {
    item(kind, i, o.file, o.tip, o.picture, [&](const RoomModel&) {
      RoomObject q = o;
      if (q.scale <= 0) q.scale = 1;
      return PlaceM(PlaceOfObject(q));
    });
  };
  for (int i = 0; i < int(r.objects.size()); ++i) object_item(kObject, i, r.objects[size_t(i)]);
  for (int i = 0; i < int(r.weapons.size()); ++i)
    item(kWeapon, i, WeaponWhat(r.weapons[size_t(i)].weapon), 0, "", [&](const RoomModel& m) { return WeaponM(r.weapons[size_t(i)], m); });

  // ---- something dragged in: shown where it would go
  Item ghost{kNothing, -1, nullptr, {}};
  RoomEffect ghost_effect;
  bool ghost_door = false, dropping = false;
  Spot spot;
  const auto find_spot = [&] {
    // the wall under the mouse, else the floor
    float best = 1e9f;
    V3 p;
    if (on_plane(0, &p) && std::fabs(p.x) <= hw && std::fabs(p.z) <= hd) best = std::sqrt(Dot(p - eye, p - eye)), spot.x = p.x, spot.z = p.z;
    else if (on_plane(0, &p)) spot.x = std::clamp(p.x, -hw, hw), spot.z = std::clamp(p.z, -hd, hd);
    for (int k = 0; k < 4; ++k) {
      const Wall q = Wall(k);
      const V3 n = Inward(q), o = OnWall(r, q, 0, 0);
      const float d = Dot(ray, n), t = std::fabs(d) > 1e-5f ? Dot(o - eye, n) / d : -1;
      if (t <= 0 || t >= best || (q != Wall::kFront && !shown(q))) continue;
      const V3 h = eye + ray * t;
      const float along = k == 0 ? h.x : k == 1 ? -h.z : k == 2 ? -h.x : h.z, most = k & 1 ? hd : hw;
      if (std::fabs(along) > most || h.y < 0 || h.y > (q == Wall::kFront ? 0.6f : r.height)) continue;
      best = t, spot = {h.x, h.z, true, q, along};
    }
    if (!spot.on_wall) {
      float off;
      spot.wall = NearestWall(r, spot.x, spot.z, &spot.along, &off);
    }
  };
  const auto snap = [&](float v) { return io.KeyAlt ? v : std::round(v * 4) / 4; };
  if (!still && ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kPayload, ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
      const std::string text(static_cast<const char*>(p->Data), size_t(p->DataSize));
      const std::string kind = text.substr(0, text.find('|')), what = text.substr(std::min(text.size(), kind.size() + 1));
      dropping = true;
      find_spot();
      if (p->IsDelivery()) ev.what = Event::kDropped, ev.payload = text, ev.spot = spot;
      else if (kind == "object") {
        RoomObject o;
        o.file = what, o.x = snap(spot.x), o.z = snap(spot.z);
        if (const RoomThing* t = RoomThingOf(what)) o.turn = t->turn, o.y = t->up;
        if (const RoomModel* m = ModelOf(what)) o.scale = RoomThingOf(what) ? 1 : SensibleScale(*m), Settle(r, o, true);
        const size_t before = items.size();
        object_item(kNothing, -1, o);
        if (items.size() > before) ghost = items.back(), items.pop_back();
      } else if (kind == "weapon") {
        RoomWeapon o;
        o.weapon = what, o.x = snap(spot.x), o.z = snap(spot.z);
        const size_t before = items.size();
        item(kNothing, -1, WeaponWhat(what), 0, "", [&](const RoomModel& m) { return WeaponM(o, m); });
        if (items.size() > before) ghost = items.back(), items.pop_back();
      } else if (kind == "effect") {
        ghost_effect.kind = what, ghost_effect.x = snap(spot.x), ghost_effect.z = snap(spot.z), ghost_effect.y = EffectHeight(what);
        ghost.kind = kEffect;
      } else {
        ghost_door = true;
      }
    }
    ImGui::EndDragDropTarget();
  }

  // ---- under the mouse
  int over = kNothing, over_index = -1, knob = kIdle;
  float over_t = 1e9f;
  V3 over_at;
  const bool free = hot && drag == kIdle && !dropping;
  // the handles of what is picked
  struct Knob { int what; ImVec2 q; const char* tip; bool there; };
  std::vector<Knob> knobs;
  V3 centre;
  float ring = 0, top = 0;
  bool turns = false;
  V3 front;
  const Item* picked = nullptr;
  for (const auto& i : items)
    if (i.kind == pick && i.index == index) picked = &i;
  if (pick == kObject && index >= 0 && index < int(r.objects.size()) && picked) {
    const RoomObject& o = r.objects[size_t(index)];
    float hx, hz;
    Reach(o, picked->g->m, &hx, &hz);
    centre = {o.x, o.y, o.z}, top = HighOf(o, picked->g->m), ring = std::max(0.35f, std::hypot((picked->g->m.hi[0] - picked->g->m.lo[0]) / 20 * o.scale * o.stretch[0], (picked->g->m.hi[2] - picked->g->m.lo[2]) / 20 * o.scale * o.stretch[2]) + 0.15f);
    turns = true, front = {std::sin(o.turn * kPi / 180), 0, -std::cos(o.turn * kPi / 180)};
  } else if (pick == kWeapon && index >= 0 && index < int(r.weapons.size()) && picked) {
    const RoomWeapon& o = r.weapons[size_t(index)];
    centre = {o.x, 0, o.z}, top = 0.3f, ring = 0.8f, turns = true, front = {std::sin(o.turn * kPi / 180), 0, std::cos(o.turn * kPi / 180)};
  } else if (pick == kEffect && index >= 0 && index < int(r.effects.size())) {
    const RoomEffect& o = r.effects[size_t(index)];
    centre = {o.x, o.y, o.z}, ring = 0.5f;
  }
  if (ring > 0) {
    const auto put = [&](int what, V3 p, const char* tip) {
      Knob k{what, {}, tip, false};
      k.there = screen(p, &k.q);
      if (k.there) knobs.push_back(k);
    };
    if (turns) put(kTurn, centre + front * ring, "Drag round: turn it (steps of 15 degrees; hold Alt: any)");
    if (pick != kWeapon) put(kLift, centre + V3{0, top + 0.35f, 0}, "Drag up or down: its height off the floor");
    if (pick != kWeapon) put(kSize, centre + right * (ring * 1.02f) + V3{0, top * 0.5f, 0}, "Drag away or closer: bigger or smaller");
    if (free)
      for (const auto& k : knobs)
        if (std::hypot(mouse.x - k.q.x, mouse.y - k.q.y) < 11 * s) knob = k.what, ImGui::SetTooltip("%s", k.tip);
  }
  if (free && knob == kIdle) {
    for (const auto& i : items) {
      float t = over_t;
      if (HitModel(i.g->m, i.m, eye, ray, &t)) over = i.kind, over_index = i.index, over_t = t;
    }
    if (over != kNothing) over_at = eye + ray * over_t;
    for (int i = 0; i < int(r.effects.size()); ++i) {
      const auto& e = r.effects[size_t(i)];
      ImVec2 q;
      if (screen({e.x, e.y, e.z}, &q) && std::hypot(mouse.x - q.x, mouse.y - q.y) < 13 * s) over = kEffect, over_index = i, over_at = {e.x, e.y, e.z};
    }
    if (over == kNothing || over == kObject)
      for (int i = 0; i < int(w.doors.size()) * 2; ++i) {
        const DoorEnd& e = i & 1 ? w.doors[size_t(i / 2)].b : w.doors[size_t(i / 2)].a;
        if (e.room != room || (e.wall != Wall::kFront && !shown(e.wall))) continue;
        const V3 n = Inward(e.wall), o = OnWall(r, e.wall, e.along, 0);
        const float d = Dot(ray, n), t = std::fabs(d) > 1e-5f ? Dot(o - eye, n) / d : -1;
        const V3 h = eye + ray * t - o;
        if (t > 0 && t < over_t && std::fabs(Dot(h, {n.z, 0, -n.x})) < 0.65f && h.y > 0 && h.y < 2.2f) over = kDoorEnd, over_index = i, over_t = t;
      }
  }

  // ---- the mouse button
  if (hot && !dropping && ImGui::IsMouseClicked(0) && drag == kIdle) {
    grab = mouse, far_enough = false, wall_press = false;
    if (knob != kIdle) {
      drag = knob, drag_kind = pick, drag_index = index, far_enough = true;
      ImVec2 c;
      screen(centre + V3{0, knob == kSize ? top * 0.5f : 0, 0}, &c);
      grab_far = std::max(8.0f, std::hypot(mouse.x - c.x, mouse.y - c.y));
      if (pick == kObject) grab_value = knob == kLift ? r.objects[size_t(index)].y : r.objects[size_t(index)].scale;
      if (pick == kEffect) grab_value = knob == kLift ? r.effects[size_t(index)].y : r.effects[size_t(index)].size;
    } else if (over != kNothing) {
      pick = over, index = over_index, drag = kMove, drag_kind = over, drag_index = over_index;
      grab_y = over_at.y;
      V3 o = over_at;
      if (over == kObject) o = {r.objects[size_t(over_index)].x, 0, r.objects[size_t(over_index)].z};
      if (over == kWeapon) o = {r.weapons[size_t(over_index)].x, 0, r.weapons[size_t(over_index)].z};
      grab_off = {o.x - over_at.x, 0, o.z - over_at.z};
    } else {
      drag = kOrbit;
      if (pick == kNothing) find_spot(), wall_press = spot.on_wall, wall_spot = spot;
      pick = kNothing;
    }
  }
  if (!far_enough && std::hypot(mouse.x - grab.x, mouse.y - grab.y) > 4 * s) far_enough = true;
  bool changed = false;
  if (!still && far_enough && ImGui::IsMouseDown(0)) {
    V3 p;
    if (drag == kMove && drag_kind == kDoorEnd && drag_index < int(w.doors.size()) * 2) {
      find_spot();
      DoorEnd& e = drag_index & 1 ? w.doors[size_t(drag_index / 2)].b : w.doors[size_t(drag_index / 2)].a;
      const float most = (spot.wall == Wall::kBack || spot.wall == Wall::kFront ? hw : hd) - 1.5f;
      e.wall = spot.wall, e.along = snap(std::clamp(spot.along, -most, most)), changed = true;
    } else if (drag == kMove && on_plane(grab_y, &p)) {
      const float x = snap(std::clamp(p.x + grab_off.x, -hw, hw)), z = snap(std::clamp(p.z + grab_off.z, -hd, hd));
      if (drag_kind == kObject && drag_index < int(r.objects.size())) {
        RoomObject& o = r.objects[size_t(drag_index)];
        o.x = x, o.z = z, changed = true;
        Settle(r, o, true);
      } else if (drag_kind == kWeapon && drag_index < int(r.weapons.size())) {
        RoomWeapon& o = r.weapons[size_t(drag_index)];
        o.x = std::clamp(x, -hw + 0.75f, hw - 0.75f), o.z = std::clamp(z, -hd + 0.75f, hd - 0.75f), changed = true;
      } else if (drag_kind == kEffect && drag_index < int(r.effects.size())) {
        r.effects[size_t(drag_index)].x = x, r.effects[size_t(drag_index)].z = z, changed = true;
      }
    } else if (drag == kTurn && on_plane(centre.y, &p)) {
      float t = std::atan2(p.x - centre.x, drag_kind == kWeapon ? p.z - centre.z : centre.z - p.z) * 180 / kPi;
      if (!io.KeyAlt) t = std::round(t / 15) * 15;
      t = std::fmod(t + 720, 360.0f);
      if (drag_kind == kObject) r.objects[size_t(drag_index)].turn = t, Settle(r, r.objects[size_t(drag_index)], false), changed = true;
      if (drag_kind == kWeapon) r.weapons[size_t(drag_index)].turn = t, changed = true;
    } else if (drag == kLift) {
      ImVec2 a, b;
      if (screen(centre, &a) && screen(centre + V3{0, 1, 0}, &b)) {
        float y = grab_value + (grab.y - mouse.y) / std::max(4.0f, std::hypot(a.x - b.x, a.y - b.y));
        y = std::clamp(io.KeyAlt ? y : std::round(y * 10) / 10, 0.0f, 10.0f);
        if (drag_kind == kObject) r.objects[size_t(drag_index)].y = y, changed = true;
        if (drag_kind == kEffect) r.effects[size_t(drag_index)].y = y, changed = true;
      }
    } else if (drag == kSize) {
      ImVec2 c;
      if (screen(centre + V3{0, top * 0.5f, 0}, &c)) {
        const float f = std::hypot(mouse.x - c.x, mouse.y - c.y) / grab_far;
        if (drag_kind == kObject) r.objects[size_t(drag_index)].scale = std::clamp(grab_value * f, grab_value * 0.05f, grab_value * 20), changed = true;
        if (drag_kind == kEffect) r.effects[size_t(drag_index)].size = std::clamp(grab_value * f, 0.25f, 4.0f), changed = true;
        if (drag_kind == kObject) Settle(r, r.objects[size_t(drag_index)], false);
      }
    }
  }
  if (changed) Touch();
  if (!still && drag != kIdle && !ImGui::IsMouseDown(0) && !ImGui::IsMouseDown(1) && !ImGui::IsMouseDown(2)) {
    if (drag >= kMove && far_enough) ev.what = Event::kMoved;
    if (drag == kOrbit && !far_enough && wall_press) ev.what = Event::kWallClicked, ev.spot = wall_spot;
    drag = kIdle, wall_press = false;
  }
  if (hot && over == kDoorEnd && ImGui::IsMouseDoubleClicked(0)) ev.what = Event::kEnterDoor, drag = kIdle;
  // (the places of what was just moved)
  for (auto& i : items) {
    if (i.kind == kObject && i.index < int(r.objects.size()) && r.objects[size_t(i.index)].scale > 0) i.m = PlaceM(PlaceOfObject(r.objects[size_t(i.index)]));
    if (i.kind == kWeapon && i.index < int(r.weapons.size())) i.m = WeaponM(r.weapons[size_t(i.index)], i.g->m);
  }

  // (what an object does when it is hit, shown once: away from the camera, as if one stood here and hit it)
  if (g_act.object >= 0) {
    const float t = float(ImGui::GetTime() - g_act.since) - 0.4f, k = std::clamp(t / 0.33f, 0.0f, 1.0f);
    const RoomObject* o = g_act.object < int(r.objects.size()) ? &r.objects[size_t(g_act.object)] : nullptr;
    const auto it = std::find_if(items.begin(), items.end(), [](const Item& i) { return i.kind == kObject && i.index == g_act.object; });
    if (!o || o->does.empty() || it == items.end() || t > 2.6f) {
      g_act.object = -1;
    } else if (t > 0) {
      if (o->does == "drop") it->m.m[13] -= o->y * k * k;
      if (o->does == "tip") {
        const V3 to = Norm(V3{g_cam.at.x - eye.x, 0, g_cam.at.z - eye.z});
        V3 own[2];
        float reaches[2], along[2];
        for (int q = 0; q < 2; ++q) {
          const float* row = &it->m.m[q * 8];
          const V3 a = {row[0], 0, row[2]};
          const float l = std::max(std::sqrt(Dot(a, a)), 1e-6f);
          along[q] = Dot(a, to) / l, own[q] = a * ((along[q] < 0 ? -1.0f : 1.0f) / l), reaches[q] = l * (it->g->m.hi[q * 2] - it->g->m.lo[q * 2]) / 2;
        }
        // (as things.cpp: away, unless a wall is there - then to a side, last toward him)
        const int f = std::fabs(along[0]) >= std::fabs(along[1]) ? 0 : 1;
        const float half = std::max(reaches[0], reaches[1]), high = HighOf(*o, it->g->m);
        V3 d = own[f];
        int axis = f;
        for (const auto& [way, q] : {std::pair<V3, int>{own[f], f}, {own[1 - f], 1 - f}, {own[1 - f] * -1.0f, 1 - f}, {own[f] * -1.0f, f}})
          if (std::fabs(it->m.m[12] + way.x * (half + high)) <= hw && std::fabs(it->m.m[14] + way.z * (half + high)) <= hd) {
            d = way, axis = q;
            break;
          }
        const float reach = reaches[axis];
        const V3 edge = V3{it->m.m[12], it->m.m[13], it->m.m[14]} + d * reach, s = {d.z, 0, -d.x};
        const float a = 1.5707963f * k * k, c = std::cos(a), n = std::sin(a), up[3] = {0, 1, 0}, dv[3] = {d.x, d.y, d.z}, sv[3] = {s.x, s.y, s.z}, e[3] = {edge.x, edge.y, edge.z};
        M4 turn{};
        for (int i = 0; i < 3; ++i)
          for (int j = 0; j < 3; ++j) turn.m[i * 4 + j] = sv[i] * sv[j] + up[i] * (up[j] * c + dv[j] * n) + dv[i] * (dv[j] * c - up[j] * n);
        for (int j = 0; j < 3; ++j) turn.m[12 + j] = e[j] - (e[0] * turn.m[j] + e[1] * turn.m[4 + j] + e[2] * turn.m[8 + j]);
        turn.m[15] = 1;
        it->m = Mul(it->m, turn);
      }
      const Gpu* broken = o->does == "break" && !o->broken.empty() ? Get(o->broken, 0, "", true) : nullptr;
      if (o->does == "break" && broken && broken->error.empty()) it->g = broken;
      if ((o->does == "break" && o->broken.empty()) || (o->vanish && t > 1.9f)) items.erase(it);
    }
  }

  // ---- drawn
  const float clear[4] = {0.075f, 0.08f, 0.095f, 1};
  target.Begin(clear);
  Blend(Mix::kNone);
  const float b = r.brightness;
  Cb lit = {{}, view, {r.tint[0] * b, r.tint[1] * b, r.tint[2] * b, 1}, {0, 0, 0.35f, 0}, {hw, hd, 1, 0}, {1, 0.72f, 0.2f, 0}};
  std::vector<Vert> v;
  const Gpu* own = nullptr;  // (one's own room, and where it stands: its see-through pictures come after everything solid)
  Cb own_at = lit;
  if (r.model.empty()) {
    const Look &fl = LookOf(r.floor), &wl = LookOf(r.walls);
    AddQuad(v, {-hw, 0, hd}, {r.width, 0, 0}, {0, 0, -r.depth}, {0, 1, 0}, 0xFFFFFFFFu, r.width / fl.cover, r.depth / fl.cover);
    DrawLoose(v, fl.tex, lit);
    v.clear();
    for (Wall q : {Wall::kBack, Wall::kRight, Wall::kLeft}) {
      if (!shown(q)) continue;
      const float half = q == Wall::kBack ? hw : hd;
      const V3 a = OnWall(r, q, -half, r.height), z = OnWall(r, q, half, r.height);
      AddQuad(v, a, z - a, {0, -r.height, 0}, Inward(q), 0xFFFFFFFFu, 2 * half / wl.cover, r.height / wl.cover);
    }
    DrawLoose(v, wl.tex, lit);
  } else if (const Gpu* g = Get(r.model, 0, "", true); g && g->error.empty()) {
    // (one's own room stands on its own middle, not on that of its shape)
    RoomObject o;
    o.scale = r.model_scale, o.turn = r.model_turn;
    M4 back;
    for (int k = 0; k < 3; ++k) back.m[12 + k] = g->m.off[k];
    own = g, own_at.world = Mul(back, PlaceM(PlaceOfObject(o)));
    DrawGpu(*g, own_at, Only::kSolid);
  } else if (!g) {
    loading = true;
  }
  // doors
  v.clear();
  std::vector<Vert> open;
  const auto door = [&](const DoorEnd& e, std::vector<Vert>& to, uint32_t c) {
    const V3 n = Inward(e.wall), side = {n.z, 0, -n.x}, a = OnWall(r, e.wall, e.along, 2.2f) + n * 0.03f;
    AddQuad(to, a - side * -0.6f, side * -1.2f, {0, -2.2f, 0}, n, c);
  };
  for (int i = 0; i < int(w.doors.size()) * 2; ++i) {
    const RoomDoor& d = w.doors[size_t(i / 2)];
    const DoorEnd& e = i & 1 ? d.b : d.a;
    if (e.room != room) continue;
    const bool on = pick == kDoorEnd && index == i;
    if (d.draw && e.wall != Wall::kFront && shown(e.wall)) door(e, v, on ? 0xFFFFD890u : 0xFFFFFFFFu);
    else door(e, open, on ? 0x70FFB830u : 0x38E0A060u);
  }
  DrawLoose(v, LookOf("door").tex, lit);
  for (const auto& i : items) {
    const bool block = i.kind == kObject && r.objects[size_t(i.index)].file == "builtin:block";
    if (block) continue;
    Cb c = lit;
    c.world = i.m;
    c.mode[1] = i.kind == pick && i.index == index ? 0.16f : i.kind == over && i.index == over_index ? 0.08f : 0;
    DrawGpu(*i.g, c, Only::kSolid);
  }
  // how big a man is, where the match starts
  bool grey = room == 0 || still;
  if (still) {
    if ((*g_people)(target.rtv, target.dsv, int(target.w), int(target.h), only_view.m, only_proj.m)) grey = false;
    target.Bind();
    Blend(Mix::kNone);
  }
  if (grey)
    if (const Gpu* g = Get("builtin:man", 0, "", false); g && g->error.empty())
      for (float x : {-1.2f, 1.2f}) {
        RoomObject o;
        o.x = x, o.turn = x < 0 ? 90.0f : 270.0f;
        Cb c = lit;
        c.world = PlaceM(PlaceOfObject(o));
        DrawGpu(*g, c);
      }
  // see-through: what one bumps into, invisible walls, open ways, what is dragged in, the effects
  Blend(Mix::kOver);
  Cb plain = {{}, view, {1, 1, 1, 1}, {1, 0, 0, 0}, {}, {}};
  if (own) DrawGpu(*own, own_at, Only::kSoft);
  DrawLoose(open, nullptr, plain);
  for (const auto& i : items) {
    if (i.kind == kObject && r.objects[size_t(i.index)].file == "builtin:block") continue;
    Cb c = lit;
    c.world = i.m;
    DrawGpu(*i.g, c, Only::kSoft);
  }
  v.clear();
  for (const auto& i : items) {
    if (i.kind != kObject) continue;
    const RoomObject& o = r.objects[size_t(i.index)];
    const bool on = pick == kObject && index == i.index, block = o.file == "builtin:block";
    if (!g_show_hits && !on && !block) continue;
    if (o.hit == "exact") {
      Cb c = plain;
      c.world = i.m, c.tint[0] = 0.25f, c.tint[1] = 0.75f, c.tint[2] = 1, c.tint[3] = 0.3f;
      DrawGpu(*i.g, c);
      continue;
    }
    const bool bad = on && !InTheWay(w, room, o).empty();
    const auto line = LineOf(o, i.g->m);
    const float high = std::max(2.0f, o.y + HighOf(o, i.g->m) + 0.05f);
    const uint32_t c = bad ? 0x66FF4030u : on || block ? 0x4840C0FFu : 0x3040C0FFu;
    for (size_t k = 0; k < line.size(); ++k) {
      V3 a, z;
      WorldToRoom(line[k][0], line[k][1], &a.x, &a.z);
      WorldToRoom(line[(k + 1) % line.size()][0], line[(k + 1) % line.size()][1], &z.x, &z.z);
      a.y = high;
      z.y = high;
      AddQuad(v, a, z - a, {0, -high, 0}, {0, 1, 0}, c);
    }
  }
  DrawLoose(v, nullptr, plain);
  if (ghost.g) {
    Cb c = lit;
    c.world = ghost.m, c.tint[3] = 0.75f, c.mode[1] = 0.12f;
    DrawGpu(*ghost.g, c);
  }
  if (ghost_door && spot.on_wall) {
    v.clear();
    const float most = (spot.wall == Wall::kBack || spot.wall == Wall::kFront ? hw : hd) - 1.5f;
    DoorEnd e;
    e.wall = spot.wall, e.along = snap(std::clamp(spot.along, -most, most));
    door(e, v, 0xC0FFE0A0u);
    DrawLoose(v, LookOf("door").tex, plain);
  }
  const float now = float(std::fmod(ImGui::GetTime(), 3600.0)) * 60 + 600;
  std::vector<const RoomEffect*> fx;
  for (const auto& e : r.effects) fx.push_back(&e);
  if (ghost.kind == kEffect) fx.push_back(&ghost_effect);
  std::sort(fx.begin(), fx.end(), [&](const RoomEffect* a, const RoomEffect* c) {
    const V3 p = V3{a->x, a->y, a->z} - eye, q = V3{c->x, c->y, c->z} - eye;
    return Dot(p, p) > Dot(q, q);
  });
  for (const RoomEffect* e : fx) {
    EffectMotion m;
    if (!EffectMotionOf(*e, m)) continue;
    v.clear();
    Particles(*e, now, right, up, eye, v);
    Blend(m.adds ? Mix::kAdd : Mix::kOver);
    DrawLoose(v, EffectTex(*e), plain);
  }
  target.End();

  // ---- the page's marks over it
  dl->AddImage(Tex(target.srv), at, {at.x + width, at.y + height});
  if (still) return ev;
  dl->PushClipRect(at, {at.x + width, at.y + height}, true);
  const auto text = [&](ImVec2 q, const std::string& t, ImU32 c) {
    const ImVec2 z = ImGui::CalcTextSize(t.c_str());
    q.x -= z.x / 2;
    dl->AddRectFilled({q.x - 4 * s, q.y - 1 * s}, {q.x + z.x + 4 * s, q.y + z.y + 1 * s}, IM_COL32(12, 13, 16, 170), 4 * s);
    dl->AddText(q, c, t.c_str());
  };
  const auto line3 = [&](V3 a, V3 c, ImU32 col, float wide) {
    ImVec2 p, q;
    if (screen(a, &p) && screen(c, &q)) dl->AddLine(p, q, col, wide * s);
  };
  for (Wall q : {Wall::kBack, Wall::kRight, Wall::kFront, Wall::kLeft})  // (the room's edge, also where no wall is drawn)
    if (q == Wall::kFront || !shown(q)) {
      const float half = q == Wall::kBack || q == Wall::kFront ? hw : hd;
      line3(OnWall(r, q, -half, 0), OnWall(r, q, half, 0), IM_COL32(150, 154, 165, 120), 1.5f);
    }
  ImVec2 q;
  for (int i = 0; i < int(w.doors.size()) * 2; ++i) {
    const RoomDoor& d = w.doors[size_t(i / 2)];
    const DoorEnd &e = i & 1 ? d.b : d.a, &to = i & 1 ? d.a : d.b;
    if (e.room == room && screen(OnWall(r, e.wall, e.along, 2.45f), &q)) text({q.x, q.y - 14 * s}, "to " + (to.room < int(w.rooms.size()) ? w.rooms[size_t(to.room)].name : "?"), IM_COL32(240, 205, 160, 255));
  }
  if (room == 0 && screen({0, 0, -1.1f}, &q)) text(q, "the match starts here", IM_COL32(150, 225, 170, 255));
  for (int i = 0; i < int(r.effects.size()); ++i) {
    const auto& e = r.effects[size_t(i)];
    if (!screen({e.x, e.y, e.z}, &q)) continue;
    const bool on = pick == kEffect && index == i;
    dl->AddCircle(q, 8 * s, on ? IM_COL32(255, 190, 60, 255) : IM_COL32(190, 150, 250, 230), 0, 2.5f * s);
    if (on || (over == kEffect && over_index == i)) text({q.x, q.y + 11 * s}, e.kind, IM_COL32(220, 205, 250, 255));
  }
  if (ring > 0 && drag != kMove) {
    ImVec2 last;
    bool have = false;
    if (turns)
      for (int k = 0; k <= 48; ++k) {
        const float a = float(k) * kPi / 24;
        ImVec2 p;
        const bool ok = screen(centre + V3{std::cos(a), 0, std::sin(a)} * ring, &p);
        if (ok && have) dl->AddLine(last, p, IM_COL32(255, 190, 60, 200), 2 * s);
        last = p, have = ok;
      }
    for (const auto& k : knobs) {
      const bool on = knob == k.what || drag == k.what;
      dl->AddCircleFilled(k.q, (on ? 11.0f : 9.0f) * s, IM_COL32(20, 21, 25, 235));
      dl->AddCircle(k.q, (on ? 11.0f : 9.0f) * s, IM_COL32(255, 190, 60, 255), 0, 2 * s);
      const float z = 4 * s;
      const ImU32 c = IM_COL32(255, 220, 150, 255);
      if (k.what == kLift) {
        dl->AddTriangleFilled({k.q.x, k.q.y - z * 1.3f}, {k.q.x + z, k.q.y - 1 * s}, {k.q.x - z, k.q.y - 1 * s}, c);
        dl->AddTriangleFilled({k.q.x, k.q.y + z * 1.3f}, {k.q.x + z, k.q.y + 1 * s}, {k.q.x - z, k.q.y + 1 * s}, c);
      } else if (k.what == kSize) {
        dl->AddRect({k.q.x - z, k.q.y - z}, {k.q.x + z, k.q.y + z}, c, 0, 0, 1.5f * s);
        dl->AddRectFilled({k.q.x - z, k.q.y}, {k.q.x, k.q.y + z}, c);
      } else {
        dl->PathArcTo(k.q, z, 0.6f, 5.4f, 12);
        dl->PathStroke(c, 0, 1.8f * s);
        dl->AddCircleFilled({k.q.x + z * 0.8f, k.q.y - z * 0.6f}, 2 * s, c);
      }
    }
    char t[64] = "";
    if (drag == kTurn) std::snprintf(t, sizeof t, "%.0f degrees", drag_kind == kObject ? r.objects[size_t(drag_index)].turn : r.weapons[size_t(drag_index)].turn);
    if (drag == kLift) std::snprintf(t, sizeof t, "%.1f m up", centre.y);
    if (drag == kSize && drag_kind == kObject) std::snprintf(t, sizeof t, "%.1f m high", top);
    if (drag == kSize && drag_kind == kEffect) std::snprintf(t, sizeof t, "%.2f x", r.effects[size_t(drag_index)].size);
    if (t[0]) text({mouse.x, mouse.y - 30 * s}, t, IM_COL32_WHITE);
  }
  if (pick == kObject && index >= 0 && index < int(r.objects.size()) && drag == kMove)
    if (const std::string why = InTheWay(w, room, r.objects[size_t(index)]); !why.empty()) text({mouse.x, mouse.y - 30 * s}, "In the way of " + why, IM_COL32(255, 150, 130, 255));
  if (ghost_door && !spot.on_wall) text({mouse.x, mouse.y - 30 * s}, "Drop it on a wall", IM_COL32_WHITE);
  if (loading) text({at.x + width / 2, at.y + 8 * s}, "Loading...", IM_COL32(220, 222, 230, 255));
  dl->PopClipRect();
  if (over != kNothing && drag == kIdle) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  if (free && over == kDoorEnd) ImGui::SetTooltip("Drag it along the walls. Double-click: go into that room");
  return ev;
}

}  // namespace mm::room_view
