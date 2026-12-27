#pragma once
#include <d3d9.h>
#include <array>
namespace ts3vr {
// Actual9on12 Reset witnesses left changed VS c128..207 and PS c128..129
// after ALL.Apply. Preserve readable float banks explicitly in the same scope;
// do not substitute the runtime's partially valid CPU shader shadow.
template<class Device>
class ScopedEyeShaderFloats {
    Device* device=nullptr;
    std::array<float,256*4> vertex{};
    std::array<float,224*4> pixel{};
    bool captured=false;
public:
    explicit ScopedEyeShaderFloats(Device* d):device(d) {
        captured=d&&SUCCEEDED(d->GetVertexShaderConstantF(0,vertex.data(),256))&&
            SUCCEEDED(d->GetPixelShaderConstantF(0,pixel.data(),224));
    }
    bool valid()const noexcept{return captured;}
    HRESULT restore() {
        if(!captured)return S_FALSE;
        captured=false;
        const auto v=device->SetVertexShaderConstantF(0,vertex.data(),256);
        const auto p=device->SetPixelShaderConstantF(0,pixel.data(),224);
        return FAILED(v)?v:p;
    }
};
// A single original-frame/Eye boundary. The block owns its COM references only
// until this synchronous render scope ends; nothing persists across Reset.
template<class Device,class Block=IDirect3DStateBlock9>
class ScopedEyeDeviceState {
    Block* block=nullptr;
public:
    explicit ScopedEyeDeviceState(Device* device) {
        if(device&&FAILED(device->CreateStateBlock(D3DSBT_ALL,&block))&&block){block->Release();block=nullptr;}
    }
    ~ScopedEyeDeviceState(){if(block)block->Release();}
    ScopedEyeDeviceState(const ScopedEyeDeviceState&)=delete;
    ScopedEyeDeviceState& operator=(const ScopedEyeDeviceState&)=delete;
    bool valid()const noexcept{return block!=nullptr;}
    HRESULT restore() {
        if(!block)return S_FALSE;
        auto* owned=block;block=nullptr;const auto result=owned->Apply();owned->Release();return result;
    }
};
}
