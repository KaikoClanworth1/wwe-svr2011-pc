// The Mod Maker on Android: what the app's frame needs of the Direct3D 11 stand-in (compat/d3d11.h, d3d11_gles.cpp).
#pragma once

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace mm::d3d {
// The one device and its context (app.h's g_dev / g_ctx).
ID3D11Device* Device();
ID3D11DeviceContext* Context();
// A view's GL texture, made now if its pixels came from a worker thread (UI thread only).
unsigned TextureOf(ID3D11ShaderResourceView* v);
// After the pages drew, before ImGui's own drawing: the screen is the target again; GL names let go of are deleted.
void EndFrame();
// The 3D views hand Dear ImGui a view's ADDRESS as the picture to draw (the Direct3D backend's way). `id` is such an
// address of a living view: its GL texture; else 0.
unsigned TextureOfAddress(unsigned long long id);
// The same address is a view of a render target: a 3D view's own picture (not a thumbnail or a page's picture).
bool AddressIsTarget(unsigned long long id);
}  // namespace mm::d3d
