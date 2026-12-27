#pragma once
#include <d3d9.h>
#include <atomic>
#include <vector>
#include <mutex>
#include <algorithm>
#include <cstring>
#include "frame_metrics.h"
#include "upload_transport.h"

namespace ts3vr {
inline bool ui_upload_mirror_enabled(){
    static const bool enabled=[] {wchar_t value[8]{};return GetEnvironmentVariableW(L"TS3VR_UI_UPLOAD_MIRROR",value,8)>0&&value[0]==L'1';}();
    return enabled;
}
inline const GUID ui_buffer_upload_guid={0x691af9d3,0x1432,0x43aa,{0xbd,0x12,0xaa,0x97,0x25,0xfa,0x60,0x73}};
// A resource owns this observer through D3DSPD_IUNKNOWN. It holds no COM
// resource reference, so destruction/reset cannot leave a stale buffer key.
// Bytes come exclusively from the caller's successful write Lock/Unlock.
struct UiBufferUpload final : IUnknown {
    upload_transport::Hint transferHint{};
    std::atomic<ULONG> refs{1};std::mutex mutex;
    std::vector<unsigned char> bytes;
    std::vector<std::pair<UINT,UINT>> valid;
    void* pending=nullptr;UINT offset=0,size=0;uint64_t revision=0;
    uint64_t pending_generation=0,completed_generation=0;UINT completed_begin=0,completed_size=0;
    bool rejected=false;
    explicit UiBufferUpload(UINT length):bytes(length){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(iid!=IID_IUnknown)return E_NOINTERFACE;*out=static_cast<IUnknown*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{const auto n=--refs;if(!n)delete this;return n;}
    void invalidate(){std::lock_guard<std::mutex> guard(mutex);valid.clear();pending=nullptr;completed_generation=0;++revision;}
    void begin(UINT at,UINT length,void* data,DWORD flags,uint64_t generation=0){
        std::lock_guard<std::mutex> guard(mutex);
        if(flags&D3DLOCK_READONLY)return;
        if(pending||at>bytes.size()){valid.clear();pending=nullptr;return;}
        if(!length)length=UINT(bytes.size())-at;
        if(uint64_t(at)+length>bytes.size()){valid.clear();return;}
        if(flags&D3DLOCK_DISCARD)valid.clear();
        else {
            std::vector<std::pair<UINT,UINT>> kept;
            for(const auto& r:valid){if(r.second<=at||r.first>=at+length)kept.push_back(r);
                else {if(r.first<at)kept.emplace_back(r.first,at);if(r.second>at+length)kept.emplace_back(at+length,r.second);}}
            valid.swap(kept);
        }
        pending=data;offset=at;size=length;pending_generation=generation;completed_generation=0;
    }
    template<class Unlock> HRESULT end(Unlock unlock){
        std::lock_guard<std::mutex> guard(mutex);
        if(!pending)return unlock();
        upload_transport::copy(bytes.data()+offset,pending,size,transferHint);pending=nullptr;
        valid.emplace_back(offset,offset+size);std::sort(valid.begin(),valid.end());
        size_t out=0;for(const auto& r:valid){if(out&&valid[out-1].second>=r.first)valid[out-1].second=std::max(valid[out-1].second,r.second);else valid[out++]=r;}valid.resize(out);
        const auto result=unlock();if(FAILED(result)){valid.clear();completed_generation=0;}else {++revision;completed_generation=pending_generation;completed_begin=offset;completed_size=size;}
        return result;
    }
    bool read(UINT at,UINT length,std::vector<unsigned char>& out,uint64_t expected_generation=0,bool* current_generation=nullptr){
        std::lock_guard<std::mutex> guard(mutex);
        if(current_generation)*current_generation=false;
        if(rejected||pending||uint64_t(at)+length>bytes.size())return false;
        const auto found=std::find_if(valid.begin(),valid.end(),[&](const auto& r){return r.first<=at&&r.second>=at+length;});
        if(found==valid.end())return false;
        out.assign(bytes.begin()+at,bytes.begin()+at+length);
        // Ownership joins only a complete original native flush, never an
        // arbitrary subrange of a buffer with a matching generation token.
        if(current_generation)*current_generation=expected_generation&&completed_generation==expected_generation&&at==completed_begin&&length==completed_size;
        return true;
    }
};
struct UiUploadStats {
    inline static std::atomic<uint64_t> hits{0},misses{0},verified{0},mismatches{0};
    static void flush(){
        if(!frame_metrics_enabled())return;static uint64_t previous=0;
        const auto now=GetTickCount64();if(now-previous<10000)return;previous=now;
        Log::instance().write("ui-upload-mirror","window_hits="+std::to_string(hits.exchange(0))+" misses="+std::to_string(misses.exchange(0))+" byte_verified="+std::to_string(verified.load())+" mismatches="+std::to_string(mismatches.load()));
    }
};
template<class Buffer> UiBufferUpload* ui_buffer_upload(Buffer* buffer){
    if(!buffer)return nullptr;UiBufferUpload* observer=nullptr;DWORD size=sizeof(observer);
    if(FAILED(buffer->GetPrivateData(ui_buffer_upload_guid,&observer,&size)))return nullptr;
    return observer; // GetPrivateData adds a reference for D3DSPD_IUNKNOWN.
}
template<class Buffer> void attach_ui_buffer_upload(Buffer* buffer,UINT length){
    if(!ui_upload_mirror_enabled()||!buffer||!length||length>1024*1024)return;
    if(auto* existing=ui_buffer_upload(buffer)){existing->Release();return;}
    try {auto* observer=new UiBufferUpload(length);buffer->SetPrivateData(ui_buffer_upload_guid,observer,sizeof(IUnknown*),D3DSPD_IUNKNOWN);observer->Release();}catch(...){/* Optional observer fails open. */}
}
template<class Buffer> bool read_ui_buffer_upload(Buffer* buffer,UINT at,UINT length,std::vector<unsigned char>& out,uint64_t expected_generation=0,bool* current_generation=nullptr){
    if(current_generation)*current_generation=false;
    if(!ui_upload_mirror_enabled())return false;
    auto* observer=ui_buffer_upload(buffer);if(!observer){++UiUploadStats::misses;return false;}
    bool success=false;try{success=observer->read(at,length,out,expected_generation,current_generation);}catch(...){success=false;}
    static const bool verify=[] {wchar_t value[8]{};return DWORD(0)>0&&value[0]==L'1';}();
    static std::atomic<unsigned> probes{0};
    if(success&&verify&&probes.fetch_add(1)<64){
        void* data=nullptr;const auto result=buffer->Lock(at,length,&data,D3DLOCK_READONLY);
        if(SUCCEEDED(result)&&data){const bool equal=!memcmp(data,out.data(),length);buffer->Unlock();
            if(equal)++UiUploadStats::verified;
            else {++UiUploadStats::mismatches;observer->invalidate();observer->rejected=true;success=false;}}
        else success=false;
    }
    if(success)++UiUploadStats::hits;else ++UiUploadStats::misses;
    if(!success&&current_generation)*current_generation=false;
    observer->Release();return success;
}
}
