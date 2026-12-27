#pragma once
#include "log.h"
#include "frame_metrics.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <sstream>

namespace ts3vr {
// CPU wall time (including driver stalls), NOT GPU timestamps. Nested buckets
// overlap intentionally. Aggregate once per ten seconds; no per-frame log I/O.
enum class PhaseCostId {HandTotal,HandResolve,HandState,HandAtlas,HandPaint,HandUpload,HandPng,HandDraw,EyePresentation,XrSubmit,Count};
struct PhaseCost {
    struct Bucket {uint64_t n=0;double sum=0,max=0;};
    inline static std::array<Bucket,static_cast<size_t>(PhaseCostId::Count)> buckets{};
    PhaseCostId id;LARGE_INTEGER start{};
    explicit PhaseCost(PhaseCostId phase):id(phase){QueryPerformanceCounter(&start);}
    ~PhaseCost(){LARGE_INTEGER end{},frequency{};QueryPerformanceCounter(&end);QueryPerformanceFrequency(&frequency);
        const double ms=1000.0*(end.QuadPart-start.QuadPart)/frequency.QuadPart;
        auto& b=buckets[static_cast<size_t>(id)];++b.n;b.sum+=ms;b.max=std::max(b.max,ms);
        // Same existing scopes, now correlated to bounded completed intervals.
        // No extra clock or I/O, disabled with fine frame telemetry.
        if(frame_metrics_enabled())FrameMetrics::add(static_cast<FramePhase>(unsigned(FramePhase::HandTotal)+unsigned(id)),ms,0);
    }
    static void flush() {
        static ULONGLONG previous=GetTickCount64();const auto now=GetTickCount64();if(now-previous<10000)return;
        const char* names[]{"hand_total","hand_resolve","hand_state","hand_atlas","hand_paint","hand_upload","hand_png","hand_draw","eye_presentation","xr_submit"};
        std::ostringstream out;out<<"window_ms="<<(now-previous)<<" cpu_wall_ms(count/avg/max)";
        for(size_t i=0;i<buckets.size();++i){const auto& b=buckets[i];out<<' '<<names[i]<<'='<<b.n<<'/'<<(b.n?b.sum/b.n:0)<<'/'<<b.max;}
        Log::instance().write("phase-cost",out.str());buckets={};previous=now;
    }
};
}
