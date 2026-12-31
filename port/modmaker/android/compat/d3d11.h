// The Mod Maker on Android: a stand-in for <d3d11.h> (see windows.h here) - the part of Direct3D 11 the Mod Maker
// uses, with the same names, so the 3D views (editor.cpp, char_preview.cpp, room_view.cpp, full_preview.cpp) and
// app.h's Picture compile as they are. Behind it is OpenGL ES 3 (android/d3d11_gles.cpp): a picture on the GPU is a
// GL texture, a render target a GL framebuffer. Only what those files call exists here.
#pragma once
#include "windows.h"

#include <vector>

using UINT8 = uint8_t;
using UINT64 = uint64_t;
using SIZE_T = size_t;
using FLOAT = float;
using INT = int;
struct RECT { LONG left, top, right, bottom; };
using D3D11_RECT = RECT;
#define E_FAIL (int32_t(0x80004005))
#define E_INVALIDARG (int32_t(0x80070057))

enum DXGI_FORMAT {
  DXGI_FORMAT_UNKNOWN = 0,
  DXGI_FORMAT_R32G32B32A32_FLOAT = 2,
  DXGI_FORMAT_R32G32B32_FLOAT = 6,
  DXGI_FORMAT_R32G32_FLOAT = 16,
  DXGI_FORMAT_R8G8B8A8_UNORM = 28,
  DXGI_FORMAT_R8G8B8A8_UINT = 30,
  DXGI_FORMAT_D32_FLOAT = 40,
  DXGI_FORMAT_R32_FLOAT = 41,
  DXGI_FORMAT_R32_UINT = 42,
  DXGI_FORMAT_D24_UNORM_S8_UINT = 45,
  DXGI_FORMAT_R16_UINT = 57,
  DXGI_FORMAT_BC1_UNORM = 71,
  DXGI_FORMAT_BC2_UNORM = 74,
  DXGI_FORMAT_BC3_UNORM = 77,
  DXGI_FORMAT_B8G8R8A8_UNORM = 87,
};
struct DXGI_SAMPLE_DESC { UINT Count = 1, Quality = 0; };

enum D3D11_USAGE { D3D11_USAGE_DEFAULT = 0, D3D11_USAGE_IMMUTABLE = 1, D3D11_USAGE_DYNAMIC = 2, D3D11_USAGE_STAGING = 3 };
enum D3D11_BIND_FLAG {
  D3D11_BIND_VERTEX_BUFFER = 1, D3D11_BIND_INDEX_BUFFER = 2, D3D11_BIND_CONSTANT_BUFFER = 4, D3D11_BIND_SHADER_RESOURCE = 8,
  D3D11_BIND_RENDER_TARGET = 0x20, D3D11_BIND_DEPTH_STENCIL = 0x40,
};
enum D3D11_CPU_ACCESS_FLAG { D3D11_CPU_ACCESS_WRITE = 0x10000, D3D11_CPU_ACCESS_READ = 0x20000 };
enum D3D11_RESOURCE_MISC_FLAG { D3D11_RESOURCE_MISC_GENERATE_MIPS = 1 };
enum D3D11_MAP { D3D11_MAP_READ = 1, D3D11_MAP_WRITE = 2, D3D11_MAP_READ_WRITE = 3, D3D11_MAP_WRITE_DISCARD = 4, D3D11_MAP_WRITE_NO_OVERWRITE = 5 };
enum D3D11_CLEAR_FLAG { D3D11_CLEAR_DEPTH = 1, D3D11_CLEAR_STENCIL = 2 };
enum D3D11_PRIMITIVE_TOPOLOGY {
  D3D11_PRIMITIVE_TOPOLOGY_POINTLIST = 1, D3D11_PRIMITIVE_TOPOLOGY_LINELIST = 2, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP = 3,
  D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST = 4, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP = 5,
};
enum D3D11_INPUT_CLASSIFICATION { D3D11_INPUT_PER_VERTEX_DATA = 0, D3D11_INPUT_PER_INSTANCE_DATA = 1 };
enum D3D11_FILL_MODE { D3D11_FILL_WIREFRAME = 2, D3D11_FILL_SOLID = 3 };
enum D3D11_CULL_MODE { D3D11_CULL_NONE = 1, D3D11_CULL_FRONT = 2, D3D11_CULL_BACK = 3 };
enum D3D11_DEPTH_WRITE_MASK { D3D11_DEPTH_WRITE_MASK_ZERO = 0, D3D11_DEPTH_WRITE_MASK_ALL = 1 };
enum D3D11_COMPARISON_FUNC {
  D3D11_COMPARISON_NEVER = 1, D3D11_COMPARISON_LESS, D3D11_COMPARISON_EQUAL, D3D11_COMPARISON_LESS_EQUAL, D3D11_COMPARISON_GREATER,
  D3D11_COMPARISON_NOT_EQUAL, D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_ALWAYS,
};
enum D3D11_BLEND {
  D3D11_BLEND_ZERO = 1, D3D11_BLEND_ONE = 2, D3D11_BLEND_SRC_COLOR = 3, D3D11_BLEND_INV_SRC_COLOR = 4, D3D11_BLEND_SRC_ALPHA = 5,
  D3D11_BLEND_INV_SRC_ALPHA = 6, D3D11_BLEND_DEST_ALPHA = 7, D3D11_BLEND_INV_DEST_ALPHA = 8, D3D11_BLEND_DEST_COLOR = 9,
  D3D11_BLEND_INV_DEST_COLOR = 10,
};
enum D3D11_BLEND_OP { D3D11_BLEND_OP_ADD = 1, D3D11_BLEND_OP_SUBTRACT = 2, D3D11_BLEND_OP_REV_SUBTRACT = 3, D3D11_BLEND_OP_MIN = 4, D3D11_BLEND_OP_MAX = 5 };
enum D3D11_COLOR_WRITE_ENABLE { D3D11_COLOR_WRITE_ENABLE_ALL = 15 };
enum D3D11_FILTER {
  D3D11_FILTER_MIN_MAG_MIP_POINT = 0, D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT = 0x14, D3D11_FILTER_MIN_MAG_MIP_LINEAR = 0x15,
  D3D11_FILTER_ANISOTROPIC = 0x55,
};
enum D3D11_TEXTURE_ADDRESS_MODE { D3D11_TEXTURE_ADDRESS_WRAP = 1, D3D11_TEXTURE_ADDRESS_MIRROR = 2, D3D11_TEXTURE_ADDRESS_CLAMP = 3, D3D11_TEXTURE_ADDRESS_BORDER = 4 };
enum D3D11_STENCIL_OP { D3D11_STENCIL_OP_KEEP = 1 };
#define D3D11_FLOAT32_MAX 3.402823466e+38f
#define D3D11_SDK_VERSION 7
#define D3D11_APPEND_ALIGNED_ELEMENT 0xffffffffu

struct D3D11_BUFFER_DESC {
  UINT ByteWidth = 0;
  D3D11_USAGE Usage = D3D11_USAGE_DEFAULT;
  UINT BindFlags = 0, CPUAccessFlags = 0, MiscFlags = 0, StructureByteStride = 0;
};
struct D3D11_SUBRESOURCE_DATA {
  const void* pSysMem = nullptr;
  UINT SysMemPitch = 0, SysMemSlicePitch = 0;
};
struct D3D11_MAPPED_SUBRESOURCE {
  void* pData = nullptr;
  UINT RowPitch = 0, DepthPitch = 0;
};
struct D3D11_TEXTURE2D_DESC {
  UINT Width = 0, Height = 0, MipLevels = 0, ArraySize = 0;
  DXGI_FORMAT Format = DXGI_FORMAT_UNKNOWN;
  DXGI_SAMPLE_DESC SampleDesc;
  D3D11_USAGE Usage = D3D11_USAGE_DEFAULT;
  UINT BindFlags = 0, CPUAccessFlags = 0, MiscFlags = 0;
};
struct D3D11_VIEWPORT { FLOAT TopLeftX = 0, TopLeftY = 0, Width = 0, Height = 0, MinDepth = 0, MaxDepth = 1; };
struct D3D11_INPUT_ELEMENT_DESC {
  const char* SemanticName;
  UINT SemanticIndex;
  DXGI_FORMAT Format;
  UINT InputSlot, AlignedByteOffset;
  D3D11_INPUT_CLASSIFICATION InputSlotClass;
  UINT InstanceDataStepRate;
};
struct D3D11_RASTERIZER_DESC {
  D3D11_FILL_MODE FillMode = D3D11_FILL_SOLID;
  D3D11_CULL_MODE CullMode = D3D11_CULL_BACK;
  BOOL FrontCounterClockwise = FALSE;
  INT DepthBias = 0;
  FLOAT DepthBiasClamp = 0, SlopeScaledDepthBias = 0;
  BOOL DepthClipEnable = TRUE, ScissorEnable = FALSE, MultisampleEnable = FALSE, AntialiasedLineEnable = FALSE;
};
struct D3D11_DEPTH_STENCILOP_DESC {
  D3D11_STENCIL_OP StencilFailOp = D3D11_STENCIL_OP_KEEP, StencilDepthFailOp = D3D11_STENCIL_OP_KEEP, StencilPassOp = D3D11_STENCIL_OP_KEEP;
  D3D11_COMPARISON_FUNC StencilFunc = D3D11_COMPARISON_ALWAYS;
};
struct D3D11_DEPTH_STENCIL_DESC {
  BOOL DepthEnable = TRUE;
  D3D11_DEPTH_WRITE_MASK DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
  D3D11_COMPARISON_FUNC DepthFunc = D3D11_COMPARISON_LESS;
  BOOL StencilEnable = FALSE;
  UINT8 StencilReadMask = 0xff, StencilWriteMask = 0xff;
  D3D11_DEPTH_STENCILOP_DESC FrontFace, BackFace;
};
struct D3D11_RENDER_TARGET_BLEND_DESC {
  BOOL BlendEnable = FALSE;
  D3D11_BLEND SrcBlend = D3D11_BLEND_ONE, DestBlend = D3D11_BLEND_ZERO;
  D3D11_BLEND_OP BlendOp = D3D11_BLEND_OP_ADD;
  D3D11_BLEND SrcBlendAlpha = D3D11_BLEND_ONE, DestBlendAlpha = D3D11_BLEND_ZERO;
  D3D11_BLEND_OP BlendOpAlpha = D3D11_BLEND_OP_ADD;
  UINT8 RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
};
struct D3D11_BLEND_DESC {
  BOOL AlphaToCoverageEnable = FALSE, IndependentBlendEnable = FALSE;
  D3D11_RENDER_TARGET_BLEND_DESC RenderTarget[8];
};
struct D3D11_SAMPLER_DESC {
  D3D11_FILTER Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  D3D11_TEXTURE_ADDRESS_MODE AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, AddressV = D3D11_TEXTURE_ADDRESS_CLAMP, AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  FLOAT MipLODBias = 0;
  UINT MaxAnisotropy = 1;
  D3D11_COMPARISON_FUNC ComparisonFunc = D3D11_COMPARISON_NEVER;
  FLOAT BorderColor[4] = {0, 0, 0, 0};
  FLOAT MinLOD = 0, MaxLOD = D3D11_FLOAT32_MAX;
};
struct D3D11_SHADER_RESOURCE_VIEW_DESC;
struct D3D11_RENDER_TARGET_VIEW_DESC;
struct D3D11_DEPTH_STENCIL_VIEW_DESC;
struct ID3D11ClassLinkage;
struct ID3D11ClassInstance;

// ---- the objects. Their fields are the stand-in's own (android/d3d11_gles.cpp); the pages only call the methods.
struct ID3D11Resource : IUnknown {};
struct ID3D11Buffer : ID3D11Resource {
  D3D11_BUFFER_DESC desc;
  std::vector<uint8_t> data;  // (the CPU copy: what Map hands out; sent to GL when it is next drawn with)
  unsigned gl = 0;
  bool dirty = true;
  ~ID3D11Buffer() override;
};
struct ID3D11Texture2D : ID3D11Resource {
  D3D11_TEXTURE2D_DESC desc;
  unsigned gl = 0;             // a GL texture, or
  unsigned renderbuffer = 0;   // a GL renderbuffer (multisampled targets, depth)
  std::vector<uint8_t> staging;  // (D3D11_USAGE_STAGING: the pixels CopyResource read back; a dynamic texture's last Map)
  std::vector<std::vector<uint8_t>> levels;  // (the pixels given at creation, as given, until the GL texture is made)
  bool has_mips = false;
  void GetDesc(D3D11_TEXTURE2D_DESC* out) { *out = desc; }
  ~ID3D11Texture2D() override;
};
struct ID3D11View : IUnknown {};
struct ID3D11ShaderResourceView : ID3D11View {
  unsigned gl = 0;  // the GL texture (made and deleted on the UI thread: android/shell.cpp)
  int width = 0, height = 0;
  ID3D11Texture2D* of = nullptr;  // (a view of a texture made through the device: holds it; gl is that texture's)
  ID3D11ShaderResourceView();
  ~ID3D11ShaderResourceView() override;
};
struct ID3D11RenderTargetView : ID3D11View {
  ID3D11Texture2D* of = nullptr;
  ~ID3D11RenderTargetView() override;
};
struct ID3D11DepthStencilView : ID3D11View {
  ID3D11Texture2D* of = nullptr;
  ~ID3D11DepthStencilView() override;
};
struct ID3D11RasterizerState : IUnknown { D3D11_RASTERIZER_DESC desc; };
struct ID3D11DepthStencilState : IUnknown { D3D11_DEPTH_STENCIL_DESC desc; };
struct ID3D11BlendState : IUnknown { D3D11_BLEND_DESC desc; };
struct ID3D11SamplerState : IUnknown {
  D3D11_SAMPLER_DESC desc;
  unsigned gl[2] = {0, 0};  // (GL sampler objects: for a texture with mip levels, and for one without)
};
// A compiled shader is the id of one of the stand-in's own GLSL programs (d3dcompiler.h here).
struct ID3D11VertexShader : IUnknown { int program = -1; };
struct ID3D11PixelShader : IUnknown { int program = -1; };
struct ID3D11GeometryShader : IUnknown {};
struct ID3D11InputLayout : IUnknown { std::vector<D3D11_INPUT_ELEMENT_DESC> elements; };

struct ID3D11Device : IUnknown {
  HRESULT CreateBuffer(const D3D11_BUFFER_DESC* desc, const D3D11_SUBRESOURCE_DATA* init, ID3D11Buffer** out);
  HRESULT CreateTexture2D(const D3D11_TEXTURE2D_DESC* desc, const D3D11_SUBRESOURCE_DATA* init, ID3D11Texture2D** out);
  HRESULT CreateShaderResourceView(ID3D11Resource* res, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView** out);
  HRESULT CreateRenderTargetView(ID3D11Resource* res, const D3D11_RENDER_TARGET_VIEW_DESC*, ID3D11RenderTargetView** out);
  HRESULT CreateDepthStencilView(ID3D11Resource* res, const D3D11_DEPTH_STENCIL_VIEW_DESC*, ID3D11DepthStencilView** out);
  HRESULT CreateVertexShader(const void* code, SIZE_T size, ID3D11ClassLinkage*, ID3D11VertexShader** out);
  HRESULT CreatePixelShader(const void* code, SIZE_T size, ID3D11ClassLinkage*, ID3D11PixelShader** out);
  HRESULT CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* elements, UINT count, const void* code, SIZE_T size, ID3D11InputLayout** out);
  HRESULT CreateRasterizerState(const D3D11_RASTERIZER_DESC* desc, ID3D11RasterizerState** out);
  HRESULT CreateDepthStencilState(const D3D11_DEPTH_STENCIL_DESC* desc, ID3D11DepthStencilState** out);
  HRESULT CreateBlendState(const D3D11_BLEND_DESC* desc, ID3D11BlendState** out);
  HRESULT CreateSamplerState(const D3D11_SAMPLER_DESC* desc, ID3D11SamplerState** out);
  HRESULT CheckMultisampleQualityLevels(DXGI_FORMAT format, UINT samples, UINT* levels);
};

struct ID3D11DeviceContext : IUnknown {
  HRESULT Map(ID3D11Resource* res, UINT sub, D3D11_MAP how, UINT flags, D3D11_MAPPED_SUBRESOURCE* out);
  void Unmap(ID3D11Resource* res, UINT sub);
  void UpdateSubresource(ID3D11Resource* res, UINT sub, const void* box, const void* data, UINT row_pitch, UINT depth_pitch);
  void CopyResource(ID3D11Resource* to, ID3D11Resource* from);
  void ResolveSubresource(ID3D11Resource* to, UINT to_sub, ID3D11Resource* from, UINT from_sub, DXGI_FORMAT format);
  void GenerateMips(ID3D11ShaderResourceView* view);
  void OMSetRenderTargets(UINT count, ID3D11RenderTargetView* const* targets, ID3D11DepthStencilView* depth);
  void OMSetBlendState(ID3D11BlendState* state, const FLOAT factor[4], UINT mask);
  void OMSetDepthStencilState(ID3D11DepthStencilState* state, UINT ref);
  void RSSetState(ID3D11RasterizerState* state);
  void RSSetViewports(UINT count, const D3D11_VIEWPORT* viewports);
  void RSSetScissorRects(UINT count, const D3D11_RECT* rects);
  void IASetInputLayout(ID3D11InputLayout* layout);
  void IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY topology);
  void IASetVertexBuffers(UINT first, UINT count, ID3D11Buffer* const* buffers, const UINT* strides, const UINT* offsets);
  void IASetIndexBuffer(ID3D11Buffer* buffer, DXGI_FORMAT format, UINT offset);
  void VSSetShader(ID3D11VertexShader* shader, ID3D11ClassInstance* const*, UINT);
  void PSSetShader(ID3D11PixelShader* shader, ID3D11ClassInstance* const*, UINT);
  void GSSetShader(ID3D11GeometryShader* shader, ID3D11ClassInstance* const*, UINT);
  void VSSetConstantBuffers(UINT first, UINT count, ID3D11Buffer* const* buffers);
  void PSSetConstantBuffers(UINT first, UINT count, ID3D11Buffer* const* buffers);
  void PSSetShaderResources(UINT first, UINT count, ID3D11ShaderResourceView* const* views);
  void PSSetSamplers(UINT first, UINT count, ID3D11SamplerState* const* samplers);
  void ClearRenderTargetView(ID3D11RenderTargetView* target, const FLOAT rgba[4]);
  void ClearDepthStencilView(ID3D11DepthStencilView* depth, UINT flags, FLOAT z, UINT8 stencil);
  void Draw(UINT count, UINT first);
  void DrawIndexed(UINT count, UINT first, INT base_vertex);
};
