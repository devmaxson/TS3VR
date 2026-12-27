#pragma once
#include "frame_metrics.h"
#include "world_trace.h"
#include <d3d9.h>
#include <array>

namespace ts3vr {
// Sparse, nonblocking GPU timestamp observation. Flags=0: never flush or wait
// for telemetry. Timestamp spans can include GPU queue starvation; not utilization.
struct FrameGpuMetrics {
    struct Slot {std::array<IDirect3DQuery9*,14> stamp{};IDirect3DQuery9* freq=nullptr;IDirect3DQuery9* disjoint=nullptr;
        bool pending=false;unsigned marks=0;uint64_t frame=0;std::array<uint64_t,14> issue_qpc{};};
    struct Raw {uint64_t frame=0,frequency=0,ready_qpc=0;std::array<uint64_t,14> ticks{},issue_qpc{};};
    inline static std::array<Raw,2048> raw{};
    inline static unsigned raw_count=0,raw_overflow=0;
    inline static bool raw_sealed=false;
    static uint64_t qpc(){LARGE_INTEGER n{};QueryPerformanceCounter(&n);return uint64_t(n.QuadPart);}
    inline static std::array<Slot,8> slots{};
    inline static int active=-1;
    inline static unsigned ordinal=0;
    inline static bool unsupported=false;
    inline static double previous=0;
    inline static std::array<FrameMetrics::Bucket,7> buckets{};
    inline static uint64_t skipped=0,disjoint_count=0;
    static void release() {
        for(auto& s:slots){for(auto*& q:s.stamp){if(q)q->Release();q=nullptr;}
            if(s.freq)s.freq->Release();if(s.disjoint)s.disjoint->Release();s={};}
        active=-1;unsupported=false;
    }
    static bool ensure(IDirect3DDevice9* device,Slot& s) {
        if(s.freq&&s.disjoint&&s.stamp[13])return true;
        HRESULT result=device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ,&s.freq);
        if(SUCCEEDED(result))result=device->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT,&s.disjoint);
        for(auto*& q:s.stamp)if(SUCCEEDED(result))result=device->CreateQuery(D3DQUERYTYPE_TIMESTAMP,&q);
        if(FAILED(result)){unsupported=true;Log::instance().write("frame-gpu","timestamp queries unavailable; CPU telemetry remains observational result="+std::to_string(result));return false;}
        return true;
    }
    static void poll() {
        for(auto& s:slots)if(s.pending){
            UINT64 frequency=0;BOOL invalid=FALSE;std::array<UINT64,14> t{};
            if(s.freq->GetData(&frequency,sizeof(frequency),0)!=S_OK||s.disjoint->GetData(&invalid,sizeof(invalid),0)!=S_OK)continue;
            bool ready=true;for(unsigned i=0;i<14;++i)if(s.stamp[i]->GetData(&t[i],sizeof(t[i]),0)!=S_OK){ready=false;break;}
            if(!ready)continue;s.pending=false;
            if(invalid||!frequency||s.marks!=16383){++disjoint_count;continue;}
            if(world_trace::enabled()){
                const Raw row{s.frame,frequency,qpc(),t,s.issue_qpc};
                static_assert(sizeof(Raw)==248);
                world_trace::gpu.append(&row,sizeof row);
            }
            if(!world_trace::enabled()&&!raw_sealed){if(raw_count<raw.size())raw[raw_count++]={s.frame,frequency,qpc(),t,s.issue_qpc};else ++raw_overflow;}
            for(unsigned i=0;i<7;++i)if(t[2*i+1]>=t[2*i]){
                const double ms=1000.0*double(t[2*i+1]-t[2*i])/double(frequency);auto& b=buckets[i];
                ++b.count;b.wall+=ms;b.max=(std::max)(b.max,ms);}
        }
        const double now=frame_metric_clock();if(!previous){previous=now;return;}if(now-previous<10000)return;
        const char* names[]{"god","left","left_copy","right","right_copy","stock_ui","composition"};std::ostringstream line;
        line<<"window_ms="<<now-previous<<" timestamp_span_ms=count/avg/max includes_queue_idle=1 skipped="<<skipped<<" disjoint_or_incomplete="<<disjoint_count;
        for(unsigned i=0;i<7;++i){auto& b=buckets[i];line<<' '<<names[i]<<'='<<b.count<<'/'<<(b.count?b.wall/b.count:0)<<'/'<<b.max;}
        Log::instance().write("frame-gpu",line.str());buckets={};previous=now;skipped=disjoint_count=0;
    }
    static void begin(IDirect3DDevice9* device,uint64_t frame=0) {
        if((!frame_metrics_enabled()&&!world_trace::enabled())||!device||unsupported)return;
        poll();active=-1;if(++ordinal%(world_trace::enabled()?32:8))return;
        for(unsigned i=0;i<slots.size();++i)if(!slots[i].pending){auto& s=slots[i];if(!ensure(device,s))return;
            s.marks=0;s.frame=frame;s.issue_qpc={};active=int(i);s.disjoint->Issue(D3DISSUE_BEGIN);mark(0);return;}
        ++skipped;
    }
    static void mark(unsigned index) {
        if(active<0||index>=14)return;auto& s=slots[unsigned(active)];
        s.issue_qpc[index]=qpc();if(SUCCEEDED(s.stamp[index]->Issue(D3DISSUE_END)))s.marks|=1u<<index;
    }
    static void seal_samples() noexcept {
        if(!frame_metrics_enabled()||raw_sealed)return;raw_sealed=true;
        try{wchar_t dir[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;
            std::ofstream out(std::filesystem::path(dir)/L"frame-gpu-samples.csv");
            LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);out<<"# qpc_frequency="<<frequency.QuadPart<<";only original existing sparse queries;GetData_flags0;no extra poll/flush/wait;rows="<<raw_count<<",overflow="<<raw_overflow<<";remaining pending slots not fabricated\n";
            out<<"present,frequency,ready_qpc";for(unsigned i=0;i<14;++i)out<<",gpu_"<<i<<",issue_qpc_"<<i;out<<'\n';
            for(unsigned i=0;i<raw_count;++i){const auto& r=raw[i];out<<r.frame<<','<<r.frequency<<','<<r.ready_qpc;for(unsigned j=0;j<14;++j)out<<','<<r.ticks[j]<<','<<r.issue_qpc[j];out<<'\n';}
        }catch(...){}
    }
    static void end() {
        if(active<0)return;mark(13);auto& s=slots[unsigned(active)];s.freq->Issue(D3DISSUE_END);s.disjoint->Issue(D3DISSUE_END);
        // Missing Eye markers are still closed but not accepted as GPU samples.
        for(unsigned i=0;i<14;++i)if(!(s.marks&(1u<<i)))s.stamp[i]->Issue(D3DISSUE_END);
        s.pending=true;active=-1;
    }
};
}
