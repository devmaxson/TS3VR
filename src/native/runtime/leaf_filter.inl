// Only the original SpeedTree material enters this scope. The original LOD selection,
// alpha test and leaf geometry are left to the game.
namespace leaf_filter {
using Render=uintptr_t (__thiscall*)(void*,void*,void*);
Render original=nullptr;
uintptr_t __fastcall render(void* owner,void*,void* objects,void* context) {
    auto* device=active_d3d9_device;
    const auto eye=stock_eye_render_index;
    if( !stock_eye_render_active || eye>=2 || !device)return original(owner,objects,context);
    struct Bias { DWORD original=0,applied=0; bool changed=false; };
    Bias states[4]{};
    for(unsigned stage=0;stage<4;++stage){
        auto& state=states[stage];
        if(FAILED(device->GetSamplerState(stage,D3DSAMP_MIPMAPLODBIAS,&state.original)))continue;
        float bias;
        static_assert(sizeof(bias)==sizeof(DWORD));
        std::memcpy(&bias,&state.original,sizeof(bias));
        if(!std::isfinite(bias) || bias < -4.f || bias>4.f)continue;
        bias+=.5f;
        std::memcpy(&state.applied,&bias,sizeof(bias));
        state.changed=SUCCEEDED(device->SetSamplerState(stage,D3DSAMP_MIPMAPLODBIAS,state.applied));
    }
    const auto result=original(owner,objects,context);
    unsigned restored=0,overridden=0;
    for(unsigned stage=0;stage<4;++stage){
        const auto& state=states[stage];
        if(!state.changed)continue;
        DWORD after=0;
        const auto hr=device->GetSamplerState(stage,D3DSAMP_MIPMAPLODBIAS,&after);
        if(SUCCEEDED(hr) && after!=state.applied){overridden|=1u<<stage;continue;}
        if(SUCCEEDED(device->SetSamplerState(stage,D3DSAMP_MIPMAPLODBIAS,state.original)))restored|=1u<<stage;
    }
    static bool seen[2]{};
    if(!seen[eye]){
        seen[eye]=true;
        std::ostringstream line;line<<"scope="<<1<<" eye="<<eye<<" restoredMask="<<restored<<" stockChangedMask="<<overridden;
        Log::instance().write("leaf-filter",line.str());
    }
    return result;
}
void install() {
    if(!window_support_active())return;
    wchar_t value[16]{};
    DWORD(0);
    if(wcscmp(value,L"medium"))return;
    auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if(!image)return;
    auto** slot=reinterpret_cast<void**>(image+0xbfb7f8);
    if(slot[-2]!=image+0x314410 || slot[-1]!=image+0x314950 || *slot!=image+0x3135b0 ||
       slot[1]!=image+0x313180 || slot[2]!=image+0x3130e0)return;
    constexpr unsigned char prologue[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,0xb4,0x02,0,0};
    if(std::memcmp(*slot,prologue,sizeof(prologue)))return;
    DWORD old;
    if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old))return;
    original=reinterpret_cast<Render>(image+0x3135b0);
    void* previous=InterlockedCompareExchangePointer(slot,reinterpret_cast<void*>(&render),image+0x3135b0);
    DWORD ignored;VirtualProtect(slot,sizeof(void*),old,&ignored);
    if(previous==image+0x3135b0)Log::instance().write("leaf-filter","optional original material filter installed");
}
}
