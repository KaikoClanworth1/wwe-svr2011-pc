// The Mod Maker on Android: a stand-in for <d3dcompiler.h>. The 3D views compile their one HLSL shader when they
// start; here "compiling" looks the source up among the stand-in's own GLSL translations (android/d3d11_gles.cpp)
// and the blob that comes back names the translation. An unknown source fails with a message, as a compile error does.
#pragma once
#include "d3d11.h"

struct ID3DBlob : IUnknown {
  std::vector<char> bytes;
  void* GetBufferPointer() { return bytes.data(); }
  SIZE_T GetBufferSize() { return bytes.size(); }
};
using ID3D10Blob = ID3DBlob;
struct D3D_SHADER_MACRO;
struct ID3DInclude;
HRESULT D3DCompile(const void* source, SIZE_T size, const char* name, const D3D_SHADER_MACRO* defines, ID3DInclude* include,
                   const char* entry, const char* target, UINT flags1, UINT flags2, ID3DBlob** code, ID3DBlob** errors);
