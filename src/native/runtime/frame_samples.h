#pragma once
#include <windows.h>
#include <array>
#include <vector>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include "compact_frame_intervals.h"

namespace ts3vr {
// Bounded, opt-in numerical observations only. No Stock/COM pointer is retained.
// The caller serializes all access with FrameMetrics::mutex. No file I/O occurs
// during measurement: only the explicit window shutdown seals the CSV.
template<unsigned Phases> class FrameSamples {
    struct Sample {
        uint64_t end_utc_100ns=0;
        double cadence=0, thread_cpu=0;
        std::array<double,Phases> wall{};
        std::array<double,Phases> cpu{};
        std::array<double,Phases> foreign_wall{},foreign_cpu{};
        std::array<unsigned,Phases> calls{};
        std::array<double,2> eye_render{};
        unsigned foreign_thread_calls=0;
        unsigned variant_begin=0,variant_end=0;
        std::array<double,5> log_io{};
        uint64_t log_calls=0,log_flushes=0;
    };
    std::vector<Sample> samples;
    CompactFrameIntervals compact;
    Sample current{};
    DWORD owner=0;
    bool started=false,failed=false,sealed=false;
    uint64_t overflow=0;
public:
    static bool compact_enabled() {
        static const bool value=[] {
            wchar_t flag[2]{};
            return GetEnvironmentVariableW(L"TS3VR_FRAME_SAMPLES_COMPACT",flag,2)==1 && flag[0]==L'1';
        }();
        return value;
    }
    void write_compact_progress(std::ostream& out) const {
        if (!compact_enabled()) return;
        out << " compact_intervals=" << compact.completed()
            << " compact_capacity=" << CompactFrameIntervals::capacity
            << " compact_error=" << (compact.allocation_failed() || compact.overflow()!=0);
    }
    void log_io(double total,double wait,double write,double flush,double debug,uint64_t calls,uint64_t flushes) noexcept {
        if(!enabled()||!started||failed||sealed)return;
        if(compact_enabled())return;
        current.log_io={total,wait,write,flush,debug};current.log_calls=calls;current.log_flushes=flushes;
    }
    static bool enabled() {
        static const bool value=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
        return value;
    }
    void cadence(double wall,double cpu,unsigned variant=0) noexcept {
        if(!enabled()||failed||sealed)return;
        if(!started){
            if(compact_enabled())compact.begin();
            else try {samples.reserve(32768);}catch(...){failed=true;return;}
            started=true;owner=GetCurrentThreadId();current={};current.variant_begin=variant;return;
        }
        FILETIME ft{};GetSystemTimeAsFileTime(&ft);ULARGE_INTEGER t{};t.LowPart=ft.dwLowDateTime;t.HighPart=ft.dwHighDateTime;
        if(compact_enabled()){compact.append(t.QuadPart,wall,cpu);return;}
        current.end_utc_100ns=t.QuadPart;current.cadence=wall;current.thread_cpu=cpu;current.variant_end=variant;
        if(samples.size()<32768)samples.push_back(current);else ++overflow;
        current={};current.variant_begin=variant;
    }
    void add(unsigned phase,double wall,unsigned eye_phase,double cpu=0) noexcept {
        if(!enabled()||!started||failed||sealed||phase>=Phases)return;
        if(compact_enabled())return;
        if(GetCurrentThreadId()!=owner){++current.foreign_thread_calls;current.foreign_wall[phase]+=wall;current.foreign_cpu[phase]+=cpu;}
        if(phase==eye_phase&&current.calls[phase]<2)current.eye_render[current.calls[phase]]=wall;
        current.wall[phase]+=wall;current.cpu[phase]+=cpu;++current.calls[phase];
    }
    bool seal() noexcept {
        if(!enabled()||sealed)return false;
        sealed=true;
        try {
            wchar_t dir[32768]{};auto n=DWORD(0);
            if(!n||n>=32768)return false;
            if(compact_enabled())return compact.seal(std::filesystem::path(dir));
            std::ofstream out(std::filesystem::path(dir)/L"frame-samples.csv",std::ios::trunc);
            if(!out)return false;
            out<<"# bounded_completed_intervals="<<samples.size()<<",overflow="<<overflow<<",allocation_failed="<<failed<<",last_partial_interval_discarded=1\n";
            out<<"end_unix_ms,cadence_ms,render_thread_cpu_ms,eye_render_first_ms,eye_render_second_ms,foreign_thread_calls,variant_begin,variant_end,log_total_ms,log_lock_wait_ms,log_write_ms,log_flush_ms,log_debug_ms,log_calls,log_flushes";
            for(unsigned p=0;p<Phases;++p)out<<",phase_"<<p<<"_ms,phase_"<<p<<"_calls,phase_"<<p<<"_cpu_ms,phase_"<<p<<"_foreign_ms,phase_"<<p<<"_foreign_cpu_ms";
            out<<'\n'<<std::fixed<<std::setprecision(6);
            for(const auto& s:samples){
                out<<double(s.end_utc_100ns-116444736000000000ULL)/10000.0<<','<<s.cadence<<','<<s.thread_cpu<<','<<s.eye_render[0]<<','<<s.eye_render[1]<<','<<s.foreign_thread_calls<<','<<s.variant_begin<<','<<s.variant_end;
                for(double v:s.log_io)out<<','<<v;out<<','<<s.log_calls<<','<<s.log_flushes;
                for(unsigned p=0;p<Phases;++p)out<<','<<s.wall[p]<<','<<s.calls[p]<<','<<s.cpu[p]<<','<<s.foreign_wall[p]<<','<<s.foreign_cpu[p];
                out<<'\n';
            }
            out.flush();return bool(out);
        }catch(...){return false;}
    }
};
}
