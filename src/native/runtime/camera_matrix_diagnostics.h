#pragma once
#include "ensure_directory.h"
#include <windows.h>
#include <d3d9.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <cctype>
#include <algorithm>
#include <cstring>

namespace ts3vr {
// Capture-request-only observation of the actual original Camera submitted to
// MultiPhaseRender. Camera::Update (exact image RVA562940) builds P at70,
// inverse(C2W)=V atB0 and V*P at130. No camera/projection/selector writes.
struct CameraMatrixDiagnostics {
    struct Row {
        uintptr_t camera=0;uint64_t qpc=0;unsigned stage=0,tid=0,enabled=0;int eye=-1;
        std::array<float,96> matrices{};std::array<float,17> lens{};
        std::array<float,12> interests{};std::array<unsigned char,3> interest_flags{};
        D3DVIEWPORT9 viewport{};D3DSURFACE_DESC target{},depth{};
        DWORD z=0,zwrite=0,zfunc=0,cull=0,clip=0,scissor=0;
    };
    inline static std::array<Row,24> rows{};
    inline static unsigned count=0,captures=0,owner=0,overflow=0;
    inline static bool active=false;inline static uint64_t present=0;
    inline static Row selector{};inline static uint64_t selector_present=0;inline static bool selector_valid=false;
    inline static std::string label;
    inline static std::string arm_token;
    inline static bool armed=false,ready=false,arm_ack=false,arm_ack_world=false;
    static std::filesystem::path run_path() {
        wchar_t dir[32768]{};const auto n=DWORD(0);
        return n&&n<32768?std::filesystem::path(dir):std::filesystem::path();
    }
    static bool requested() noexcept {static const bool on=[] {wchar_t v[4]{};return DWORD(0)&&v[0]==L'1';}();return on;}
    static unsigned capture_limit() noexcept {
        static const unsigned limit=[] {wchar_t v[16]{};
            if(!DWORD(0))return 32u;
            const auto n=std::wcstoul(v,nullptr,10);return n>=1&&n<=512?unsigned(n):32u;}();
        return limit;
    }
    static bool copy(void* camera,Row& row) noexcept {
        __try {const auto* b=static_cast<const unsigned char*>(camera);
            std::memcpy(row.matrices.data(),b+0x30,96*sizeof(float));
            std::memcpy(row.lens.data(),b+0x0c,8*sizeof(float));
            std::memcpy(row.lens.data()+8,b+0x1f0,4*sizeof(float));
            std::memcpy(row.lens.data()+12,b+0x200,4*sizeof(float));
            row.lens[16]=*reinterpret_cast<const float*>(b+0x270);
            std::memcpy(row.interests.data(),b+0x230,sizeof(row.interests));
            std::memcpy(row.interest_flags.data(),b+0x6dc,sizeof(row.interest_flags));return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    static void begin(uint64_t frame,const std::string& name) noexcept {
      try {
        if(!requested()||captures>=capture_limit())return;
        if(!armed&&name.empty()) {
            static uint64_t previous=0;const auto now=GetTickCount64();if(now-previous<250)return;previous=now;
            const auto path=run_path()/L"camera-matrix-arm.request";
            if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return;
            std::ifstream input(path);std::getline(input,arm_token);input.close();DeleteFileW(path.c_str());
            if(arm_token.empty()||arm_token.size()>96)return;armed=true;arm_ack=false;arm_ack_world=false;
        }
        if(!armed&&name.empty())return;
        if(!name.empty()&&(name.size()>96||!std::all_of(name.begin(),name.end(),[](unsigned char c){return std::isalnum(c)||c=='-'||c=='_';})))return;
        armed=true;ready=false;count=0;present=frame;label=name;owner=GetCurrentThreadId();active=true;
        if(selector_valid&&selector_present==frame&&selector.tid==owner)rows[count++]=selector;
      }catch(...){active=false;}
    }
    static void remember_selector(void* camera,uint64_t frame) noexcept {
        if(!requested()||!camera)return;Row row{};if(!copy(camera,row))return;
        row.camera=reinterpret_cast<uintptr_t>(camera);row.stage=3;row.enabled=1;row.tid=GetCurrentThreadId();
        LARGE_INTEGER now{};QueryPerformanceCounter(&now);row.qpc=now.QuadPart;
        selector=row;selector_present=frame;selector_valid=true;
    }
    static void record(void* camera,unsigned stage,int eye,bool enabled,IDirect3DDevice9* device) noexcept {
        if(!active||!camera||owner!=GetCurrentThreadId())return;
        if(count>=rows.size()){++overflow;return;}Row row{};
        if(!copy(camera,row))return;
        for(unsigned i=0;i<count;++i)if(rows[i].camera==reinterpret_cast<uintptr_t>(camera)&&rows[i].stage==stage&&rows[i].eye==eye&&
            !std::memcmp(rows[i].matrices.data(),row.matrices.data(),sizeof(row.matrices)))return;
        row.camera=reinterpret_cast<uintptr_t>(camera);row.stage=stage;row.eye=eye;row.enabled=enabled;row.tid=owner;
        LARGE_INTEGER now{};QueryPerformanceCounter(&now);row.qpc=now.QuadPart;
        if(device){IDirect3DSurface9 *target=nullptr,*depth=nullptr;
            device->GetViewport(&row.viewport);device->GetRenderTarget(0,&target);device->GetDepthStencilSurface(&depth);
            if(target){target->GetDesc(&row.target);target->Release();}if(depth){depth->GetDesc(&row.depth);depth->Release();}
            device->GetRenderState(D3DRS_ZENABLE,&row.z);device->GetRenderState(D3DRS_ZWRITEENABLE,&row.zwrite);device->GetRenderState(D3DRS_ZFUNC,&row.zfunc);
            device->GetRenderState(D3DRS_CULLMODE,&row.cull);device->GetRenderState(D3DRS_CLIPPLANEENABLE,&row.clip);device->GetRenderState(D3DRS_SCISSORTESTENABLE,&row.scissor);
        }
        rows[count++]=row;
    }
    static void end() noexcept {
        if(!active)return;active=false;ready=true;
        const bool world=std::any_of(rows.begin(),rows.begin()+count,[](const auto& r){return r.stage==2&&r.enabled;});

    }
    static void publish(const std::string&,uint64_t) noexcept {}
    struct FrameScope {void* camera=nullptr;IDirect3DDevice9* device=nullptr;~FrameScope(){if(active)record(camera,9,-1,true,device);end();}};
};
}
