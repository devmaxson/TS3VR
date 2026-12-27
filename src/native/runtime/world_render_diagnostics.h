#pragma once
#include "frame_metrics.h"
#include <d3d9.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <tuple>
#include <string>
#include <cctype>

namespace ts3vr {
// One explicitly requested Stock submission only. Current D3D state is an
// observation, never an owner query or a substitute render/input authority.
struct WorldRenderDiagnostics {
    using Key=std::tuple<unsigned,uint64_t,UINT,UINT,UINT,UINT,UINT,UINT,UINT,UINT,UINT,unsigned>;
    inline static std::map<Key,uint64_t> rows;
    inline static std::filesystem::path directory;
    inline static std::string name;
    inline static bool active=false;
    inline static unsigned operations=0;
    static bool stock_caller(void* caller) {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
        const auto address=reinterpret_cast<uintptr_t>(caller);
        return address>=base&&address<base+nt->OptionalHeader.SizeOfImage;
    }
    static void begin() {
        if(!frame_metrics_enabled())return;
        if(directory.empty()){wchar_t dir[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;directory=dir;}
        const auto request=directory/L"resolution-census.request";
        if(!std::filesystem::exists(request))return;
        std::ifstream input(request);std::getline(input,name);input.close();DeleteFileW(request.c_str());
        for(auto& c:name)if(!std::isalnum(static_cast<unsigned char>(c))&&c!='-'&&c!='_')c='_';
        if(name.empty())name="current";rows.clear();operations=0;active=true;
    }
    static void draw(IDirect3DDevice9* device,unsigned phase,uint64_t shader) {
        if(!active||rows.size()>512||!device)return;
        IDirect3DSurface9 *rt=nullptr,*depth=nullptr,*bb=nullptr;D3DSURFACE_DESC target{},z{};D3DVIEWPORT9 vp{};
        device->GetRenderTarget(0,&rt);device->GetDepthStencilSurface(&depth);device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&bb);
        if(rt)rt->GetDesc(&target);if(depth)depth->GetDesc(&z);device->GetViewport(&vp);
        IUnknown *a=nullptr,*b=nullptr;if(rt)rt->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&a));if(bb)bb->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&b));
        const unsigned is_backbuffer=a&&a==b?1u:0u;if(a)a->Release();if(b)b->Release();
        ++rows[{phase,shader,target.Width,target.Height,vp.X,vp.Y,vp.Width,vp.Height,z.Width,z.Height,unsigned(target.MultiSampleType),is_backbuffer}];
        if(rt)rt->Release();if(depth)depth->Release();if(bb)bb->Release();
    }
    static void operation(IDirect3DDevice9* device,const char* label,unsigned phase,IDirect3DSurface9* source=nullptr,IDirect3DSurface9* destination=nullptr) {
        if(!active||operations++>=128)return;
        D3DSURFACE_DESC a{},b{};if(source)source->GetDesc(&a);if(destination)destination->GetDesc(&b);
        D3DVIEWPORT9 vp{};device->GetViewport(&vp);IDirect3DSurface9* depth=nullptr;D3DSURFACE_DESC z{};
        device->GetDepthStencilSurface(&depth);if(depth){depth->GetDesc(&z);depth->Release();}std::ostringstream line;
        line<<"census="<<name<<" operation="<<label<<" phase="<<phase<<" source="<<reinterpret_cast<uintptr_t>(source)
            <<':'<<a.Width<<'x'<<a.Height<<':'<<a.MultiSampleType<<" destination="<<reinterpret_cast<uintptr_t>(destination)
            <<':'<<b.Width<<'x'<<b.Height<<':'<<b.MultiSampleType<<" viewport="<<vp.X<<','<<vp.Y<<','<<vp.Width<<','<<vp.Height<<" depth="<<z.Width<<'x'<<z.Height<<':'<<z.MultiSampleType<<" caller_rvas=";
        void* stack[16]{};const auto n=CaptureStackBackTrace(1,16,stack,nullptr);const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        for(unsigned i=0;i<n;++i)line<<std::hex<<reinterpret_cast<uintptr_t>(stack[i])-base<<',';
        Log::instance().write("world-render-operation",line.str());
    }
    static void end() { active=false;
    }
};
}
