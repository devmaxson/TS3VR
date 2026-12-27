#include "d3d9ex_interop.h"

#include "log.h"

#include <d3d11.h>
#include <dxgi1_2.h>

#include <iomanip>
#include <iterator>
#include <cstdint>
#include <sstream>

namespace ts3vr {
namespace {

IDirect3DTexture9* d3d9_texture = nullptr;
ID3D11Device* d3d11_device = nullptr;
ID3D11DeviceContext* d3d11_context = nullptr;
ID3D11Texture2D* d3d11_texture = nullptr;
HANDLE shared_handle = nullptr;

std::string hresult_text(HRESULT result) {
    std::ostringstream stream;
    stream << "0x" << std::hex << std::setfill('0') << std::setw(8) << static_cast<unsigned long>(result);
    return stream.str();
}

bool same_luid(const LUID& left, const LUID& right) {
    return left.HighPart == right.HighPart && left.LowPart == right.LowPart;
}

std::string luid_text(const LUID& luid) {
    std::ostringstream stream;
    stream << std::hex << static_cast<unsigned long>(luid.HighPart) << ':' << luid.LowPart;
    return stream.str();
}

}  // namespace

void d3d9ex_interop_release() {
    if (d3d11_texture) {
        d3d11_texture->Release();
        d3d11_texture = nullptr;
    }
    if (d3d11_context) {
        d3d11_context->ClearState();
        d3d11_context->Flush();
        d3d11_context->Release();
        d3d11_context = nullptr;
    }
    if (d3d11_device) {
        d3d11_device->Release();
        d3d11_device = nullptr;
    }
    if (d3d9_texture) {
        d3d9_texture->Release();
        d3d9_texture = nullptr;
    }
    shared_handle = nullptr;
}

bool d3d9ex_interop_create(IDirect3DDevice9* device, UINT adapter_index) {
    d3d9ex_interop_release();
    if (!device) {
        return false;
    }

    IDirect3DDevice9Ex* device_ex = nullptr;
    HRESULT result = device->QueryInterface(__uuidof(IDirect3DDevice9Ex), reinterpret_cast<void**>(&device_ex));
    const bool game_device_is_ex = SUCCEEDED(result);
    Log::instance().write("interop", "device QueryInterface(IDirect3DDevice9Ex)=" + hresult_text(result) +
        " is_ex=" + std::to_string(game_device_is_ex));

    IDirect3D9* d3d9 = nullptr;
    IDirect3D9Ex* d3d9_ex = nullptr;
    LUID d3d9_luid{};
    result = device->GetDirect3D(&d3d9);
    if (SUCCEEDED(result) && game_device_is_ex) {
        result = d3d9->QueryInterface(__uuidof(IDirect3D9Ex), reinterpret_cast<void**>(&d3d9_ex));
    } else if (SUCCEEDED(result)) {
        HMODULE d3d9_module = GetModuleHandleW(L"d3d9.dll");
        using Direct3DCreate9ExFn = HRESULT(WINAPI*)(UINT, IDirect3D9Ex**);
        const auto create9_ex = reinterpret_cast<Direct3DCreate9ExFn>(GetProcAddress(d3d9_module, "Direct3DCreate9Ex"));
        result = create9_ex ? create9_ex(D3D_SDK_VERSION, &d3d9_ex) : E_NOINTERFACE;
        Log::instance().write("interop", "temporary D3D9Ex factory for adapter LUID=" + hresult_text(result));
    }
    if (SUCCEEDED(result) && d3d9_ex) {
        result = d3d9_ex->GetAdapterLUID(adapter_index, &d3d9_luid);
    }
    Log::instance().write("interop", "D3D9Ex adapter LUID result=" + hresult_text(result) + " luid=" + luid_text(d3d9_luid));
    if (d3d9_ex) d3d9_ex->Release();
    if (d3d9) d3d9->Release();
    if (FAILED(result)) {
        if (device_ex) device_ex->Release();
        return false;
    }

    IDXGIFactory1* factory = nullptr;
    IDXGIAdapter1* matching_adapter = nullptr;
    result = CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory));
    if (SUCCEEDED(result)) {
        for (UINT index = 0;; ++index) {
            IDXGIAdapter1* candidate = nullptr;
            if (factory->EnumAdapters1(index, &candidate) == DXGI_ERROR_NOT_FOUND) {
                break;
            }
            DXGI_ADAPTER_DESC1 description{};
            candidate->GetDesc1(&description);
            if (same_luid(description.AdapterLuid, d3d9_luid)) {
                matching_adapter = candidate;
                Log::instance().write("interop", "matched DXGI adapter index=" + std::to_string(index) +
                    " dedicated_vram=" + std::to_string(description.DedicatedVideoMemory));
                break;
            }
            candidate->Release();
        }
    }
    if (!matching_adapter) {
        Log::instance().write("interop", "no DXGI adapter matched D3D9Ex LUID");
        if (factory) factory->Release();
        if (device_ex) device_ex->Release();
        return false;
    }

    D3D_FEATURE_LEVEL created_level{};
    const D3D_FEATURE_LEVEL requested_levels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };
    result = D3D11CreateDevice(
        matching_adapter,
        D3D_DRIVER_TYPE_UNKNOWN,
        nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        requested_levels,
        static_cast<UINT>(std::size(requested_levels)),
        D3D11_SDK_VERSION,
        &d3d11_device,
        &created_level,
        &d3d11_context);
    Log::instance().write("interop", "D3D11CreateDevice=" + hresult_text(result) +
        " feature_level=0x" + hresult_text(static_cast<HRESULT>(created_level)).substr(2));
    matching_adapter->Release();
    factory->Release();
    if (FAILED(result)) {
        if (device_ex) device_ex->Release();
        d3d9ex_interop_release();
        return false;
    }

    result = device->CreateTexture(
        64,
        64,
        1,
        D3DUSAGE_RENDERTARGET,
        D3DFMT_A8R8G8B8,
        D3DPOOL_DEFAULT,
        &d3d9_texture,
        &shared_handle);
    Log::instance().write("interop", "game-device shared CreateTexture=" + hresult_text(result) +
        " handle=" + std::to_string(reinterpret_cast<uintptr_t>(shared_handle)));
    if (SUCCEEDED(result)) {
        result = d3d11_device->OpenSharedResource(
            shared_handle,
            __uuidof(ID3D11Texture2D),
            reinterpret_cast<void**>(&d3d11_texture));
        Log::instance().write("interop", "D3D11 OpenSharedResource=" + hresult_text(result));
    }
    if (SUCCEEDED(result) && d3d11_texture) {
        D3D11_TEXTURE2D_DESC description{};
        d3d11_texture->GetDesc(&description);
        Log::instance().write("interop", "shared texture verified size=" + std::to_string(description.Width) + "x" +
            std::to_string(description.Height) + " format=" + std::to_string(description.Format));
    }
    if (device_ex) device_ex->Release();
    if (FAILED(result)) {
        d3d9ex_interop_release();
        return false;
    }
    return true;
}

}  // namespace ts3vr
