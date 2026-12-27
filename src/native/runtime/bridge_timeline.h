#pragma once
#include "frame_metrics.h"
#include <d3d12.h>
#include <array>
#include <fstream>
#include <filesystem>
#include <iomanip>

namespace ts3vr {
// Opt-in bounded observation. No additional flush, wait, signal or resource
// handoff. Unique query/readback ranges are never recycled during the run.
struct BridgeTimeline {
    static constexpr unsigned capacity=16384,none=~0u;
    struct Row{UINT64 pending=0,completed=0,fence=0,begin=0,after_wait=0,submit=0,signal=0,returned=0;uintptr_t source=0,target=0;DWORD thread=0;double wait_cpu=0;UINT64 get_begin=0,get_end=0,event_begin=0,event_end=0,wait_begin=0,wait_end=0;DWORD wait_result=~0u;HRESULT event_result=E_FAIL;bool marks=false;};
    struct Calibration{unsigned ordinal=0;UINT64 gpu=0,cpu=0,before=0,after=0;HRESULT result=E_FAIL;};
    inline static std::array<Row,capacity> rows{};
    inline static std::array<Calibration,capacity/64+2> calibration{};
    inline static unsigned count=0,calibrations=0,overflow=0;
    inline static ID3D12QueryHeap* heap=nullptr;
    inline static ID3D12Resource* readback=nullptr;
    inline static bool attempted=false,available=false,sealed=false;
    inline static UINT64 frequency=0,qpc_frequency=0,origin_qpc=0,origin_utc=0;
    static bool requested(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled;}
    static UINT64 clock(){LARGE_INTEGER n{};QueryPerformanceCounter(&n);return UINT64(n.QuadPart);}
    static void calibrate(ID3D12CommandQueue* queue,unsigned ordinal){
        if(calibrations>=calibration.size())return;auto& c=calibration[calibrations++];c.ordinal=ordinal;c.before=clock();c.result=queue->GetClockCalibration(&c.gpu,&c.cpu);c.after=clock();
    }
    static bool ensure(ID3D12Device* device,ID3D12CommandQueue* queue){
        if(attempted)return available;attempted=true;
        LARGE_INTEGER f{};QueryPerformanceFrequency(&f);qpc_frequency=UINT64(f.QuadPart);
        FILETIME utc{};GetSystemTimeAsFileTime(&utc);ULARGE_INTEGER u{};u.LowPart=utc.dwLowDateTime;u.HighPart=utc.dwHighDateTime;origin_utc=u.QuadPart;origin_qpc=clock();
        HRESULT result=queue->GetTimestampFrequency(&frequency);
        D3D12_QUERY_HEAP_DESC desc{};desc.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;desc.Count=capacity*2;
        if(SUCCEEDED(result)&&frequency)result=device->CreateQueryHeap(&desc,__uuidof(ID3D12QueryHeap),reinterpret_cast<void**>(&heap));
        D3D12_HEAP_PROPERTIES properties{};properties.Type=D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC buffer{};buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buffer.Width=capacity*2*sizeof(UINT64);buffer.Height=1;buffer.DepthOrArraySize=1;buffer.MipLevels=1;buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(SUCCEEDED(result)&&heap)result=device->CreateCommittedResource(&properties,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,__uuidof(ID3D12Resource),reinterpret_cast<void**>(&readback));
        available=SUCCEEDED(result)&&heap&&readback&&frequency;
        if(available)calibrate(queue,0);
        else{if(readback){readback->Release();readback=nullptr;}if(heap){heap->Release();heap=nullptr;}}
        Log::instance().write("bridge-timeline","optional timestamps available="+std::to_string(available)+" result="+std::to_string(result)+" bounded_rows=16384; no extra wait/flush/signal; calibration drift retained");
        return available;
    }
    static unsigned begin(ID3D12Device* device,ID3D12CommandQueue* queue,ID3D12Fence* fence,UINT64 pending,void* source,void* target) noexcept {
        try {
        if(!requested()||sealed||!ensure(device,queue))return none;
        if(count>=capacity){++overflow;return none;}
        const unsigned i=count++;auto& r=rows[i];r.pending=pending;r.source=reinterpret_cast<uintptr_t>(source);r.target=reinterpret_cast<uintptr_t>(target);r.thread=GetCurrentThreadId();
        if(i&&i%64==0)calibrate(queue,i);
        r.begin=clock();return i;
        }catch(...){available=false;return none;}
    }
    static void completed(unsigned i,UINT64 value,UINT64 before,UINT64 after){if(i!=none){auto& r=rows[i];r.completed=value;r.get_begin=before;r.get_end=after;}}
    static void event_set(unsigned i,HRESULT value,UINT64 before,UINT64 after){if(i!=none){auto& r=rows[i];r.event_result=value;r.event_begin=before;r.event_end=after;}}
    static void event_wait(unsigned i,DWORD value,UINT64 before,UINT64 after){if(i!=none){auto& r=rows[i];r.wait_result=value;r.wait_begin=before;r.wait_end=after;}}
    static void waited(unsigned i,double cpu){if(i==none)return;rows[i].after_wait=clock();rows[i].wait_cpu=cpu;}
    static void mark_begin(ID3D12GraphicsCommandList* commands,unsigned i){if(i!=none)commands->EndQuery(heap,D3D12_QUERY_TYPE_TIMESTAMP,2*i);}
    static void mark_end(ID3D12GraphicsCommandList* commands,unsigned i){if(i==none)return;commands->EndQuery(heap,D3D12_QUERY_TYPE_TIMESTAMP,2*i+1);commands->ResolveQueryData(heap,D3D12_QUERY_TYPE_TIMESTAMP,2*i,2,readback,UINT64(i)*2*sizeof(UINT64));rows[i].marks=true;}
    static void submitted(unsigned i){if(i!=none)rows[i].submit=clock();}
    static void signaled(unsigned i,UINT64 value){if(i!=none){rows[i].signal=clock();rows[i].fence=value;}}
    static void returned(unsigned i){if(i!=none)rows[i].returned=clock();}
    static void seal(ID3D12CommandQueue* queue,ID3D12Fence* fence) noexcept {
        if(!requested()||sealed)return;sealed=true;
        if(!available||!queue||!fence)return;
        try {
            calibrate(queue,count);const auto completed=fence->GetCompletedValue();
            wchar_t directory[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;
            const std::filesystem::path path(directory);
            std::ofstream clocks(path/L"bridge-calibration.csv");clocks<<"ordinal,gpu_ticks,cpu_qpc,call_before_qpc,call_after_qpc,hresult\n";
            for(unsigned i=0;i<calibrations;++i){const auto& c=calibration[i];clocks<<c.ordinal<<','<<c.gpu<<','<<c.cpu<<','<<c.before<<','<<c.after<<','<<c.result<<'\n';}
            UINT64* mapped=nullptr;D3D12_RANGE read{0,SIZE_T(capacity)*2*sizeof(UINT64)};const HRESULT map_result=readback->Map(0,&read,reinterpret_cast<void**>(&mapped));
            std::ofstream out(path/L"bridge-timeline.csv");
            out<<"# capacity="<<capacity<<",rows="<<count<<",overflow="<<overflow<<",gpu_frequency="<<frequency<<",qpc_frequency="<<qpc_frequency<<",origin_qpc="<<origin_qpc<<",origin_utc_100ns="<<origin_utc<<",completed_at_seal="<<completed<<",map_result="<<map_result<<"; no new wait at seal; only completed ranges read\n";
            out<<"serial,pending_fence,completed_before_wait,fence,wait_begin_qpc,after_wait_qpc,submit_qpc,signal_qpc,return_qpc,thread,source9,target11,wait_coarse_cpu_ms,valid_gpu,gpu_begin,gpu_end,get_begin,get_end,event_begin,event_end,event_result,event_wait_begin,event_wait_end,event_wait_result\n"<<std::fixed<<std::setprecision(6);
            for(unsigned i=0;i<count;++i){const auto& r=rows[i];const bool valid=SUCCEEDED(map_result)&&mapped&&r.marks&&r.fence&&r.fence<=completed&&completed!=~UINT64(0);
                out<<i<<','<<r.pending<<','<<r.completed<<','<<r.fence<<','<<r.begin<<','<<r.after_wait<<','<<r.submit<<','<<r.signal<<','<<r.returned<<','<<r.thread<<','<<r.source<<','<<r.target<<','<<r.wait_cpu<<','<<valid<<','<<(valid?mapped[2*i]:0)<<','<<(valid?mapped[2*i+1]:0)<<','<<r.get_begin<<','<<r.get_end<<','<<r.event_begin<<','<<r.event_end<<','<<r.event_result<<','<<r.wait_begin<<','<<r.wait_end<<','<<r.wait_result<<'\n';}
            if(SUCCEEDED(map_result)&&mapped){D3D12_RANGE written{0,0};readback->Unmap(0,&written);}
            // Diagnostic objects remain process-owned if ANY GPU work is pending.
            bool all_complete=true;for(unsigned i=0;i<count;++i)if(rows[i].fence>completed||!rows[i].fence)all_complete=false;
            if(all_complete&&completed!=~UINT64(0)){readback->Release();readback=nullptr;heap->Release();heap=nullptr;}
        }catch(...){try{Log::instance().write("bridge-timeline","optional evidence seal failed; normal bridge unchanged");}catch(...){}}
    }
};
}
