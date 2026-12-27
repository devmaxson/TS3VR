#pragma once

#include <d3d9.h>
#include <d3d9on12.h>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;

namespace ts3vr {

bool d3d9on12_prepare(D3D9ON12_ARGS& arguments);
bool d3d9on12_prepare_d3d11();
void d3d9on12_inspect_device(IDirect3DDevice9* device);
void d3d9on12_inspect_backbuffer_once(IDirect3DDevice9* device);
bool d3d9on12_copy_backbuffer_to_openxr(
    IDirect3DDevice9* device, ID3D11Texture2D* const* targets, UINT target_count,
    bool freeze_content = false);
bool d3d9on12_copy_surfaces_to_openxr(
    IDirect3DDevice9* device,
    IDirect3DSurface9* const* sources,
    ID3D11Texture2D* const* targets,
    UINT target_count);
void d3d9on12_release_copy_resources();
void d3d9on12_seal_diagnostics() noexcept;
void d3d9on12_log_device_diagnostics(const char* phase);
ID3D11Device* d3d9on12_d3d11_device();
ID3D11DeviceContext* d3d9on12_d3d11_context();

}  // namespace ts3vr
