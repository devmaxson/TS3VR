#pragma once
#include <d3d9.h>
#include <vector>
#include <cstdint>
#include <cstring>

namespace ts3vr {
// Bounded opt-in oracle only. Read current device state; getters' COM refs are
// released immediately. Identity values are never dereferenced or reused.
inline std::vector<unsigned char> personal_copy_witness(IDirect3DDevice9* d)noexcept{
    try {
    std::vector<unsigned char> bytes;bytes.reserve(24000);
    const auto add=[&](const auto& v){const auto* p=reinterpret_cast<const unsigned char*>(&v);bytes.insert(bytes.end(),p,p+sizeof(v));};
    // Release the getter's reference BEFORE vector growth may throw. No
    // diagnostic allocation failure can leak a Stock/driver COM reference.
    const auto object=[&](HRESULT hr,auto* p){const auto id=reinterpret_cast<uintptr_t>(p);if(p)p->Release();add(hr);add(id);};
    for(unsigned s=0;s<210;++s){DWORD v=0;const auto hr=d->GetRenderState(D3DRENDERSTATETYPE(s),&v);add(hr);add(v);}
    IDirect3DPixelShader9* ps=nullptr;auto hr=d->GetPixelShader(&ps);object(hr,ps);
    IDirect3DVertexShader9* vs=nullptr;hr=d->GetVertexShader(&vs);object(hr,vs);
    IDirect3DVertexDeclaration9* declaration=nullptr;hr=d->GetVertexDeclaration(&declaration);object(hr,declaration);
    IDirect3DIndexBuffer9* indices=nullptr;hr=d->GetIndices(&indices);object(hr,indices);
    for(unsigned stream=0;stream<16;++stream){IDirect3DVertexBuffer9* vb=nullptr;UINT offset=0,stride=0;hr=d->GetStreamSource(stream,&vb,&offset,&stride);object(hr,vb);add(offset);add(stride);UINT frequency=0;add(d->GetStreamSourceFreq(stream,&frequency));add(frequency);}
    for(unsigned i=0;i<21;++i){const unsigned stage=i<16?i:256+i-16;IDirect3DBaseTexture9* t=nullptr;hr=d->GetTexture(stage,&t);object(hr,t);for(unsigned state=1;state<=13;++state){DWORD v=0;add(d->GetSamplerState(stage,D3DSAMPLERSTATETYPE(state),&v));add(v);}}
    for(unsigned stage=0;stage<8;++stage)for(unsigned state=0;state<33;++state){DWORD v=0;add(d->GetTextureStageState(stage,D3DTEXTURESTAGESTATETYPE(state),&v));add(v);}
    float vertex[256*4]{},pixel[224*4]{};add(d->GetVertexShaderConstantF(0,vertex,256));add(vertex);add(d->GetPixelShaderConstantF(0,pixel,224));add(pixel);
    int vi[16*4]{},pi[16*4]{};BOOL vb[16]{},pb[16]{};add(d->GetVertexShaderConstantI(0,vi,16));add(vi);add(d->GetPixelShaderConstantI(0,pi,16));add(pi);add(d->GetVertexShaderConstantB(0,vb,16));add(vb);add(d->GetPixelShaderConstantB(0,pb,16));add(pb);
    for(unsigned i=0;i<266;++i){D3DMATRIX matrix{};const auto state=i==0?2u:i==1?3u:i<10?16u+i-2:256u+i-10;add(d->GetTransform(D3DTRANSFORMSTATETYPE(state),&matrix));add(matrix);}
    for(unsigned i=0;i<6;++i){float p[4]{};add(d->GetClipPlane(i,p));add(p);}
    D3DMATERIAL9 material{};add(d->GetMaterial(&material));add(material);
    for(unsigned i=0;i<8;++i){D3DLIGHT9 light{};BOOL on=FALSE;add(d->GetLight(i,&light));add(light);add(d->GetLightEnable(i,&on));add(on);}
    D3DVIEWPORT9 view{};RECT scissor{};DWORD fvf=0;UINT palette=0;
    // Clip-status is output of Draw, not captured pipeline input; the original
    // full state block does not undo that legitimate Draw output either.
    add(d->GetViewport(&view));add(view);add(d->GetScissorRect(&scissor));add(scissor);add(d->GetFVF(&fvf));add(fvf);add(d->GetCurrentTexturePalette(&palette));add(palette);const float patch=d->GetNPatchMode();add(patch);
    return bytes;
    }catch(...){return {};}
}
}
