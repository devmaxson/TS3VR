#pragma once
#include <d3d9.h>
#include <cmath>
#include <algorithm>
#include <sstream>
#include "log.h"

namespace ts3vr {
// Remap only the primary World color/depth identities observed at Stock's
// actual main-camera multi-phase entry. Desktop/UI/scene-window targets and
// all camera/projection/input state remain Stock's original logical extent.
struct NativeWorldResolution {
    inline static IDirect3DSurface9 *root=nullptr,*root_depth=nullptr,*backbuffer=nullptr;
    inline static IDirect3DSurface9 *color=nullptr,*presentation=nullptr,*depth=nullptr,*resolve=nullptr;
    inline static UINT logical_width=0,logical_height=0,width=0,height=0;
    inline static D3DSURFACE_DESC color_desc{},depth_desc{};
    inline static bool active=false,failed=false,disabled=false;
    static void error(IDirect3DDevice9* device,const char* api,HRESULT result,IDirect3DSurface9* a=nullptr,IDirect3DSurface9* b=nullptr){
        if(!active||SUCCEEDED(result))return;
        if(!failed){D3DSURFACE_DESC x{},y{},r{},z{};IDirect3DSurface9 *rt=nullptr,*ds=nullptr;
            if(a)a->GetDesc(&x);if(b)b->GetDesc(&y);device->GetRenderTarget(0,&rt);device->GetDepthStencilSurface(&ds);
            if(rt){rt->GetDesc(&r);rt->Release();}if(ds){ds->GetDesc(&z);ds->Release();}
            std::ostringstream line;line<<"failed api="<<api<<" result="<<result<<" inputA="<<x.Width<<'x'<<x.Height<<':'<<x.MultiSampleType<<" inputB="<<y.Width<<'x'<<y.Height<<':'<<y.MultiSampleType<<" currentRT="<<r.Width<<'x'<<r.Height<<':'<<r.MultiSampleType<<" currentDepth="<<z.Width<<'x'<<z.Height<<':'<<z.MultiSampleType;
            Log::instance().write("native-world-resolution",line.str());
        }
        failed=true;
    }
    static float scale(){static const float value=[] {wchar_t text[64]{};
        if(!GetEnvironmentVariableW(L"TS3VR_INTERNAL_WORLD_SCALE",text,64))return 0.f;
        const float n=std::wcstof(text,nullptr);return std::isfinite(n)&&n>=.5f&&n<=2.f?n:0.f;}();return value;}
    static UINT pixel_budget(){static const UINT value=[] {wchar_t text[64]{};
        if(!GetEnvironmentVariableW(L"TS3VR_INTERNAL_WORLD_MAX_PIXELS",text,64))return 0u;
        const auto n=std::wcstoul(text,nullptr,10);return n>=1024*768&&n<=8192*8192?UINT(n):0u;}();return value;}
    static std::pair<UINT,UINT> dimensions(UINT eye_width,UINT eye_height,float factor,UINT budget,UINT minimum_width,UINT minimum_height){
        // For an explicitly uncapped 1:1 world, preserve the runtime dimensions including odd widths.
        static const bool matchEye = [] {
            wchar_t value[2]{};
            return GetEnvironmentVariableW(L"TS3VR_INTERNAL_WORLD_NATIVE_EYES", value, 2) == 1 && value[0] == L'1';
        }();
        if (matchEye && !budget && factor == 1.f && eye_width && eye_height)
            return {std::max(eye_width, minimum_width), std::max(eye_height, minimum_height)};
        UINT w=std::max(8u,UINT(std::lround(eye_width*factor/8))*8),h=std::max(8u,UINT(std::lround(eye_height*factor/8))*8);
        if(budget&&uint64_t(w)*h>budget){const auto ratio=std::sqrt(double(budget)/(double(w)*h));w=std::max(8u,UINT(w*ratio/8)*8);h=std::max(8u,UINT(h*ratio/8)*8);}
        // A large Desktop must not silently lose its existing native detail.
        return {std::max(w,minimum_width),std::max(h,minimum_height)};
    }
    static bool identity(IDirect3DSurface9* a,IDirect3DSurface9* b){
        if(!a||!b)return false;if(a==b)return true;IUnknown *x=nullptr,*y=nullptr;
        a->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&x));b->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&y));
        const bool equal=x&&x==y;if(x)x->Release();if(y)y->Release();return equal;
    }
    static void release_targets(){for(auto** p:{&color,&presentation,&depth,&resolve}){if(*p)(*p)->Release();*p=nullptr;}width=height=0;active=false;}
    static void release(){release_targets();for(auto** p:{&root,&root_depth,&backbuffer}){if(*p)(*p)->Release();*p=nullptr;}logical_width=logical_height=0;}
    static void observe(IDirect3DDevice9* device){
        if(!scale()||disabled||active||!device)return;
        IDirect3DSurface9 *rt=nullptr,*z=nullptr,*bb=nullptr;D3DSURFACE_DESC a{},b{},d{};
        device->GetRenderTarget(0,&rt);device->GetDepthStencilSurface(&z);device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&bb);
        if(rt)rt->GetDesc(&a);if(z)z->GetDesc(&d);if(bb)bb->GetDesc(&b);
        if(rt&&z&&bb&&!identity(rt,bb)&&a.Width==b.Width&&a.Height==b.Height&&a.Format==b.Format&&d.Width==a.Width&&d.Height==a.Height&&d.MultiSampleType==a.MultiSampleType&&d.MultiSampleQuality==a.MultiSampleQuality){
            if(!identity(root,rt)||!identity(root_depth,z)||!identity(backbuffer,bb)){
                release();root=rt;root_depth=z;backbuffer=bb;rt=z=bb=nullptr;color_desc=a;depth_desc=d;logical_width=a.Width;logical_height=a.Height;
                Log::instance().write("native-world-resolution","observed genuine main-camera World target "+std::to_string(logical_width)+"x"+std::to_string(logical_height)+" msaa="+std::to_string(a.MultiSampleType));
            }
        }
        if(rt)rt->Release();if(z)z->Release();if(bb)bb->Release();
    }
    static bool begin(IDirect3DDevice9* device,UINT eye_width,UINT eye_height){
        active=false;failed=false;if(!scale()||disabled||!root||!root_depth||!backbuffer)return false;
        const auto extent=dimensions(eye_width,eye_height,scale(),pixel_budget(),logical_width,logical_height);const auto w=extent.first,h=extent.second;
        if(!color||width!=w||height!=h){
            release_targets();D3DCAPS9 caps{};device->GetDeviceCaps(&caps);
            if(w>caps.MaxTextureWidth||h>caps.MaxTextureHeight)return false;
            HRESULT result=device->CreateRenderTarget(w,h,color_desc.Format,color_desc.MultiSampleType,color_desc.MultiSampleQuality,FALSE,&color,nullptr);
            if(SUCCEEDED(result))result=device->CreateRenderTarget(w,h,color_desc.Format,color_desc.MultiSampleType,color_desc.MultiSampleQuality,FALSE,&presentation,nullptr);
            if(SUCCEEDED(result))result=device->CreateDepthStencilSurface(w,h,depth_desc.Format,depth_desc.MultiSampleType,depth_desc.MultiSampleQuality,TRUE,&depth,nullptr);
            if(SUCCEEDED(result))result=device->CreateRenderTarget(w,h,color_desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&resolve,nullptr);
            if(FAILED(result)){release_targets();disabled=true;Log::instance().write("native-world-resolution","allocation failed; original Stock extent retained result="+std::to_string(result));return false;}
            width=w;height=h;std::ostringstream line;line<<"native World="<<width<<'x'<<height<<" logical Desktop="<<logical_width<<'x'<<logical_height<<" Eye="<<eye_width<<'x'<<eye_height<<" scale="<<scale()<<" max_pixels="<<pixel_budget()<<" msaa="<<color_desc.MultiSampleType;
            Log::instance().write("native-world-resolution",line.str());
        }
        // Clear the larger real World buffers, retaining the original sample
        // count/quality. Stock's following render orchestrator draws all passes.
        HRESULT result=device->SetRenderTarget(0,presentation);
        if(SUCCEEDED(result))result=device->SetDepthStencilSurface(depth);
        const D3DVIEWPORT9 vp{0,0,width,height,0,1};const RECT scissor{0,0,LONG(width),LONG(height)};
        if(SUCCEEDED(result))result=device->SetViewport(&vp);if(SUCCEEDED(result))result=device->SetScissorRect(&scissor);
        DWORD flags=D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER;if(depth_desc.Format==D3DFMT_D24S8||depth_desc.Format==D3DFMT_D24FS8||depth_desc.Format==D3DFMT_D15S1)flags|=D3DCLEAR_STENCIL;
        if(SUCCEEDED(result))result=device->Clear(0,nullptr,flags,0,1,0);
        if(FAILED(result)){disabled=true;failed=true;return false;}
        active=true;return true;
    }
    static bool end(){const bool complete=active&&!failed;active=false;if(failed)disabled=true;return complete;}
    static IDirect3DSurface9* map_color(IDirect3DSurface9* surface){
        if(!active)return surface;if(identity(surface,root))return color;if(identity(surface,backbuffer))return presentation;return surface;
    }
    static IDirect3DSurface9* map_depth(IDirect3DSurface9* surface){return active&&identity(surface,root_depth)?depth:surface;}
    static bool higher_color(IDirect3DSurface9* surface){return active&&(identity(surface,color)||identity(surface,presentation));}
    static bool bound(IDirect3DDevice9* device){
        if(!active)return false;IDirect3DSurface9* target=nullptr;device->GetRenderTarget(0,&target);
        const bool mapped=identity(target,color)||identity(target,presentation);if(target)target->Release();return mapped;
    }
    static RECT rectangle(const RECT& r){return {LONG(std::lround(double(r.left)*width/logical_width)),LONG(std::lround(double(r.top)*height/logical_height)),LONG(std::lround(double(r.right)*width/logical_width)),LONG(std::lround(double(r.bottom)*height/logical_height))};}
    static D3DVIEWPORT9 viewport(const D3DVIEWPORT9& v){const auto r=rectangle({LONG(v.X),LONG(v.Y),LONG(v.X+v.Width),LONG(v.Y+v.Height)});return {DWORD(r.left),DWORD(r.top),DWORD(r.right-r.left),DWORD(r.bottom-r.top),v.MinZ,v.MaxZ};}
    static RECT logical_rectangle(const RECT& r){return {LONG(std::lround(double(r.left)*logical_width/width)),LONG(std::lround(double(r.top)*logical_height/height)),LONG(std::lround(double(r.right)*logical_width/width)),LONG(std::lround(double(r.bottom)*logical_height/height))};}
    static D3DVIEWPORT9 logical_viewport(const D3DVIEWPORT9& v){const auto r=logical_rectangle({LONG(v.X),LONG(v.Y),LONG(v.X+v.Width),LONG(v.Y+v.Height)});return {DWORD(r.left),DWORD(r.top),DWORD(r.right-r.left),DWORD(r.bottom-r.top),v.MinZ,v.MaxZ};}
};
}
