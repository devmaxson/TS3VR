#pragma once
#include "frame_metrics.h"
#include "iat_hook.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <intrin.h>

namespace ts3vr {
// Optional in-memory flight recorder. No driver queries, waits, resource access,
// debugger suspension or file I/O on Draw. Fixed storage; single render owner.
// CPU accounting is GetThreadTimes (coarse), never inferred from wall time.
struct DrawTailDiagnostics {
    struct Info {
        unsigned kind=0,type=0;
        std::array<int64_t,6> args{};
        uintptr_t caller=0;
    };
    struct Call {
        uint64_t id=0,begin=0,end=0,cpu_begin=0,cpu_end=0,shader=0,constants=0;
        Info info{}; unsigned tid=0,parent=0; int eye=-1; long result=0;
        std::array<uintptr_t,16> returned_stack{};unsigned stack_count=0;
    };
    struct Frame {
        uint64_t present=0,begin=0,end=0,cpu_begin=0,cpu_end=0,calls=0;
        uint64_t draw_ticks=0,observer_ticks=0,omitted_slow_calls=0;
        std::array<Call,32> slow{};unsigned count=0;Call maximum{};
        struct Wait {uint64_t id=0,draw=0,begin=0,end=0,cpu_begin=0,cpu_end=0;uintptr_t caller=0,handle=0;
            unsigned module=0,api=0,count=0;DWORD timeout=0,result=0,error=0;BOOL alertable=FALSE,all=FALSE;};
        std::array<Wait,64> waits{};unsigned wait_count=0,wait_overflow=0;
    };
    struct Event {std::array<Frame,19> frames{};unsigned count=0;uint64_t trigger_present=0;};
    inline static std::array<Frame,64> ring{};
    inline static std::array<Event,4> events{};
    inline static unsigned owner=0,frames=0,event_count=0;
    inline static std::atomic<unsigned> wrong_thread{0};
    inline static unsigned post_remaining=0;
    inline static uint64_t trigger_present=0,total_calls=0;
    inline static thread_local uint64_t active_draw=0;
    inline static uint64_t total_waits=0;
    using WaitSingle=DWORD(WINAPI*)(HANDLE,DWORD);
    using WaitSingleEx=DWORD(WINAPI*)(HANDLE,DWORD,BOOL);
    using WaitMultiple=DWORD(WINAPI*)(DWORD,const HANDLE*,BOOL,DWORD);
    inline static std::array<WaitSingle,4> wait_single{};
    inline static std::array<WaitSingleEx,4> wait_single_ex{};
    inline static std::array<WaitMultiple,4> wait_multiple{};
    inline static std::array<HMODULE,4> driver_modules{};
    inline static bool waits_installed=false;
    inline static bool active=false,sealed=false;
    inline static thread_local unsigned parent=0;
    static bool requested() noexcept {
        static const bool on=[] {wchar_t v[4]{};return DWORD(0)&&v[0]==L'1';}();return on;
    }
    static bool cpu_requested() noexcept {
        static const bool on=[] {wchar_t v[4]{};return !(DWORD(0)&&v[0]==L'0');}();return on;
    }
    static uint64_t qpc() noexcept {LARGE_INTEGER q{};QueryPerformanceCounter(&q);return q.QuadPart;}
    static uint64_t frequency() noexcept {static const uint64_t f=[] {LARGE_INTEGER q{};QueryPerformanceFrequency(&q);return uint64_t(q.QuadPart);}();return f;}
    static uint64_t cpu() noexcept {return frame_metric_thread_ticks();}
    static double ms(uint64_t t) noexcept {return 1000.*double(t)/double(frequency());}
    static Frame& current() noexcept {return ring[(frames-1)%ring.size()];}
    template<typename F> static DWORD observe_wait(unsigned module,unsigned api,uintptr_t caller,uintptr_t handle,
        unsigned count,DWORD timeout,BOOL alertable,BOOL all,F&& original) noexcept {
        if(!active_draw)return original();
        const DWORD previous_error=GetLastError();const uint64_t observer_begin=qpc();Frame::Wait w{};
        w.id=++total_waits;w.draw=active_draw;w.module=module;w.api=api;w.caller=caller;w.handle=handle;
        w.count=count;w.timeout=timeout;w.alertable=alertable;w.all=all;w.cpu_begin=cpu();w.begin=qpc();
        SetLastError(previous_error);w.result=original();w.error=GetLastError();w.end=qpc();w.cpu_end=cpu();
        auto& f=current();if(f.wait_count<f.waits.size())f.waits[f.wait_count++]=w;
        else {++f.wait_overflow;if(ms(w.end-w.begin)>=.25){unsigned min=0;for(unsigned i=1;i<f.waits.size();++i)if(f.waits[i].end-f.waits[i].begin<f.waits[min].end-f.waits[min].begin)min=i;
            if(w.end-w.begin>f.waits[min].end-f.waits[min].begin)f.waits[min]=w;}}
        f.observer_ticks+=(qpc()-observer_begin)-(w.end-w.begin);
        SetLastError(w.error);return w.result;
    }
    template<unsigned M> static DWORD WINAPI single(HANDLE h,DWORD timeout) noexcept {
        return observe_wait(M,1,reinterpret_cast<uintptr_t>(_ReturnAddress()),reinterpret_cast<uintptr_t>(h),1,timeout,FALSE,FALSE,[&]{return wait_single[M](h,timeout);});
    }
    template<unsigned M> static DWORD WINAPI single_ex(HANDLE h,DWORD timeout,BOOL alertable) noexcept {
        return observe_wait(M,2,reinterpret_cast<uintptr_t>(_ReturnAddress()),reinterpret_cast<uintptr_t>(h),1,timeout,alertable,FALSE,[&]{return wait_single_ex[M](h,timeout,alertable);});
    }
    template<unsigned M> static DWORD WINAPI multiple(DWORD count,const HANDLE* handles,BOOL all,DWORD timeout) noexcept {
        // The original array is never dereferenced by the observer. This field
        // is its parameter address, NOT an invented individual object identity.
        return observe_wait(M,3,reinterpret_cast<uintptr_t>(_ReturnAddress()),reinterpret_cast<uintptr_t>(handles),count,timeout,FALSE,all,[&]{return wait_multiple[M](count,handles,all,timeout);});
    }
    template<unsigned M> static void install_module(const wchar_t* name) noexcept {
        driver_modules[M]=GetModuleHandleW(name);if(!driver_modules[M])return;
        patch_import(driver_modules[M],"api-ms-win-core-synch-l1-1-0.dll","WaitForSingleObject",reinterpret_cast<void*>(&single<M>),reinterpret_cast<void**>(&wait_single[M]));
        patch_import(driver_modules[M],"api-ms-win-core-synch-l1-1-0.dll","WaitForSingleObjectEx",reinterpret_cast<void*>(&single_ex<M>),reinterpret_cast<void**>(&wait_single_ex[M]));
        patch_import(driver_modules[M],"api-ms-win-core-synch-l1-2-1.dll","WaitForMultipleObjects",reinterpret_cast<void*>(&multiple<M>),reinterpret_cast<void**>(&wait_multiple[M]));
    }
    static void install_wait_witnesses() noexcept {
        if(waits_installed)return;waits_installed=true;
        // Already loaded modules in this owned process only. Each IAT retains
        // its own exact previous target; other threads simply call it unchanged.
        install_module<0>(L"d3d9on12.dll");install_module<1>(L"d3d12.dll");install_module<2>(L"D3D12Core.dll");install_module<3>(L"dxgi.dll");
    }
    static void snapshot() noexcept {
        if(event_count>=events.size())return;
        auto& event=events[event_count++];event.trigger_present=trigger_present;
        const unsigned n=(std::min)(frames,19u);
        for(unsigned i=frames-n;i<frames;++i)event.frames[event.count++]=ring[i%ring.size()];
    }
    static void begin_frame(uint64_t present,bool gameplay) noexcept {
        if(!requested()||sealed)return;
        const unsigned tid=GetCurrentThreadId();
        if(owner&&owner!=tid){wrong_thread.fetch_add(1,std::memory_order_relaxed);return;}
        if(!gameplay)return;
        if(!owner){owner=tid;install_wait_witnesses();}
        const uint64_t now=qpc(),thread=cpu();
        if(active) {
            auto& f=current();f.end=now;f.cpu_end=thread;
            if(post_remaining) {if(!--post_remaining)snapshot();}
            else if(frames>64&&event_count<events.size()&&
                    (ms(f.maximum.end-f.maximum.begin)>=20.||ms(f.draw_ticks)>=60.)) {
                trigger_present=f.present;post_remaining=2;
            }
        }
        if(frames>=12000||total_calls>=32000000){active=false;return;}
        ++frames;current()={};current().present=present;current().begin=now;current().cpu_begin=thread;active=true;
    }
    static bool accepting() noexcept {
        if(!requested()||!active||sealed)return false;
        if(owner!=GetCurrentThreadId()){wrong_thread.fetch_add(1,std::memory_order_relaxed);return false;}
        return true;
    }
    struct Scope {
        Call call{};uint64_t observer_begin=0,saved_draw=0;bool on=false;
        Scope(const Info& info,uint64_t shader,uint64_t constants,int eye) noexcept {
            if(!(on=accepting()))return;
            const DWORD previous_error=GetLastError();
            observer_begin=qpc();call.info=info;call.shader=shader;call.constants=constants;
            call.eye=eye;call.tid=owner;call.parent=parent;call.id=++total_calls;
            if(cpu_requested())call.cpu_begin=cpu();saved_draw=active_draw;active_draw=call.id;call.begin=qpc();SetLastError(previous_error);
        }
        void finish(long result) noexcept {
            if(!on)return;const DWORD result_error=GetLastError();on=false;call.end=qpc();active_draw=saved_draw;if(cpu_requested())call.cpu_end=cpu();call.result=result;
            auto& f=current();++f.calls;f.draw_ticks+=call.end-call.begin;
            if(ms(call.end-call.begin)>=20.) {
                void* stack[16]{};call.stack_count=CaptureStackBackTrace(1,16,stack,nullptr);
                for(unsigned i=0;i<call.stack_count;++i)call.returned_stack[i]=reinterpret_cast<uintptr_t>(stack[i]);
            }
            if(call.end-call.begin>f.maximum.end-f.maximum.begin)f.maximum=call;
            if(ms(call.end-call.begin)>=.5) {
                if(f.count<f.slow.size())f.slow[f.count++]=call;
                else {++f.omitted_slow_calls;unsigned min=0;for(unsigned i=1;i<f.slow.size();++i)if(f.slow[i].end-f.slow[i].begin<f.slow[min].end-f.slow[min].begin)min=i;
                    if(call.end-call.begin>f.slow[min].end-f.slow[min].begin)f.slow[min]=call;}
            }
            f.observer_ticks+=(qpc()-observer_begin)-(call.end-call.begin);
            SetLastError(result_error);
        }
    };
    struct ParentScope {unsigned saved;explicit ParentScope(unsigned value):saved(parent){if(requested())parent=value;}~ParentScope(){parent=saved;}};
    static void seal() noexcept {
        if(!requested()||sealed)return;
        if(owner&&owner!=GetCurrentThreadId())return;
        if(active){current().end=qpc();current().cpu_end=cpu();if(post_remaining)snapshot();}
        sealed=true;active=false;
        try {
            wchar_t dir[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;
            const std::filesystem::path path(dir);
            std::ofstream meta(path/L"draw-tail-summary.txt");
            meta<<"qpc_frequency="<<frequency()<<" owner_tid="<<owner<<" frames="<<frames<<" calls="<<total_calls<<" events="<<event_count
                <<" wrong_thread="<<wrong_thread.load()<<" cpu_per_draw="<<cpu_requested()
                <<" waits="<<total_waits
                <<" ring_frames=64 event_limit=4 pre_context_max=16 post_frames=2 calls_per_frame=32 last_window_event=4\n"
                <<"GetThreadTimes is coarse CPU accounting; returned_stack is AFTER API return, not a driver wait stack. No new GPU queries/flush/wait. Draw API time includes scoped imported-wait observer work; whole-frame times include all observer work.\n";
            std::ofstream f(path/L"draw-tail-frames.csv"),c(path/L"draw-tail-calls.csv"),w(path/L"draw-tail-waits.csv");
            w<<"event,present,id,draw_id,module,api,caller,handle_or_multiple_array_address,count,timeout,alertable,wait_all,result,last_error,begin_qpc,end_qpc,cpu_begin_100ns,cpu_end_100ns,frame_wait_overflow\n";
            f<<"event,trigger_present,present,begin_qpc,end_qpc,cpu_begin_100ns,cpu_end_100ns,calls,draw_ticks,observer_ticks,omitted_slow_calls,maximum_call\n";
            c<<"event,present,id,kind,type,caller,tid,eye,parent,begin_qpc,end_qpc,cpu_begin_100ns,cpu_end_100ns,shader,constant_generation,result,a0,a1,a2,a3,a4,a5,returned_stack_after_call\n";
            for(unsigned i=0;i<=event_count;++i)for(unsigned j=0;j<(i<event_count?events[i].count:(std::min)(frames,64u));++j){
                const auto& r=i<event_count?events[i].frames[j]:ring[(frames-(std::min)(frames,64u)+j)%ring.size()];const unsigned event=i<event_count?i:4;const uint64_t trigger=i<event_count?events[i].trigger_present:0;
                for(unsigned k=0;k<r.wait_count;++k){const auto& a=r.waits[k];w<<event<<','<<r.present<<','<<a.id<<','<<a.draw<<','<<a.module<<','<<a.api<<','<<a.caller<<','<<a.handle<<','<<a.count<<','<<a.timeout<<','<<a.alertable<<','<<a.all<<','<<a.result<<','<<a.error<<','<<a.begin<<','<<a.end<<','<<a.cpu_begin<<','<<a.cpu_end<<','<<r.wait_overflow<<'\n';}
                f<<event<<','<<trigger<<','<<r.present<<','<<r.begin<<','<<r.end<<','<<r.cpu_begin<<','<<r.cpu_end<<','<<r.calls<<','<<r.draw_ticks<<','<<r.observer_ticks<<','<<r.omitted_slow_calls<<','<<r.maximum.id<<'\n';
                const auto write=[&](const Call& a){if(!a.id)return;c<<event<<','<<r.present<<','<<a.id<<','<<a.info.kind<<','<<a.info.type<<','<<a.info.caller<<','<<a.tid<<','<<a.eye<<','<<a.parent<<','<<a.begin<<','<<a.end<<','<<a.cpu_begin<<','<<a.cpu_end<<','<<a.shader<<','<<a.constants<<','<<a.result;for(auto v:a.info.args)c<<','<<v;c<<',';for(unsigned k=0;k<a.stack_count;++k)c<<a.returned_stack[k]<<';';c<<'\n';};
                bool max_written=false;for(unsigned k=0;k<r.count;++k){write(r.slow[k]);if(r.slow[k].id==r.maximum.id)max_written=true;}if(!max_written)write(r.maximum);
            }
            // Last bounded window is retained even if the rare trigger never fires.
            std::ofstream last(path/L"draw-tail-last.csv");last<<"present,begin_qpc,end_qpc,calls,draw_ticks,observer_ticks,maximum_call,maximum_begin,maximum_end\n";
            for(unsigned i=frames-(std::min)(frames,64u);i<frames;++i){const auto& r=ring[i%ring.size()];last<<r.present<<','<<r.begin<<','<<r.end<<','<<r.calls<<','<<r.draw_ticks<<','<<r.observer_ticks<<','<<r.maximum.id<<','<<r.maximum.begin<<','<<r.maximum.end<<'\n';}
            std::ofstream imports(path/L"draw-tail-imports.tsv");imports<<"slot\tmodule_base\tpath\tprevious_single\tprevious_single_ex\tprevious_multiple\n";
            for(unsigned i=0;i<driver_modules.size();++i){wchar_t name[MAX_PATH]{};if(driver_modules[i])GetModuleFileNameW(driver_modules[i],name,MAX_PATH);
                imports<<i<<'\t'<<reinterpret_cast<uintptr_t>(driver_modules[i])<<'\t'<<std::filesystem::path(name).string()<<'\t'<<reinterpret_cast<uintptr_t>(wait_single[i])<<'\t'<<reinterpret_cast<uintptr_t>(wait_single_ex[i])<<'\t'<<reinterpret_cast<uintptr_t>(wait_multiple[i])<<'\n';}
        } catch(...) {} // Optional recorder never blocks original teardown.
    }
};
}
