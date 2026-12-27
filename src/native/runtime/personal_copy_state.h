#pragma once
#include <d3d9.h>
#include <array>

namespace ts3vr {
// Exactly one synchronous, state-preserving D3D DrawPrimitive/IndexedPrimitive
// personal copy. No Stock pointer, resource cache or state survives this scope.
// UP draws are deliberately excluded: their documented stream/index side
// effects need the existing full state-block path.
template<class Device,class Shader=IDirect3DPixelShader9>
class PersonalCopyState {
    Device* device;
    Shader* shader=nullptr;
    std::array<float,32> constants{};
    D3DVIEWPORT9 viewport{};
    bool captured=false;
public:
    explicit PersonalCopyState(Device* value):device(value){
        if(!device)return;
        if(FAILED(device->GetPixelShader(&shader)))return;
        if(FAILED(device->GetPixelShaderConstantF(3,constants.data(),8)))return;
        if(FAILED(device->GetViewport(&viewport)))return;
        captured=true;
    }
    PersonalCopyState(const PersonalCopyState&)=delete;
    PersonalCopyState& operator=(const PersonalCopyState&)=delete;
    ~PersonalCopyState(){if(shader)shader->Release();}
    bool valid()const noexcept{return captured;}
    bool restore(){
        if(!captured)return false;
        // Attempt every restoration even after a device-loss failure.
        const HRESULT ps=device->SetPixelShader(shader);
        const HRESULT values=device->SetPixelShaderConstantF(3,constants.data(),8);
        const HRESULT view=device->SetViewport(&viewport);
        return SUCCEEDED(ps)&&SUCCEEDED(values)&&SUCCEEDED(view);
    }
};
}
