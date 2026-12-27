#pragma once
#include "log.h"
#include <windows.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <sstream>
namespace ts3vr {
// Opt-in, bounded CPU wall-time probe. Thread-local buckets avoid render/UI
// synchronization; scopes nest and must not be added as exclusive CPU totals.
enum class PanelCostId {Update,Save,Sources,HitRequests,Overlay,Feedback,Rim,BlendRecord,BlendTree,BlendDraw,BlendFinish,Count};
struct PanelCost {
    struct Bucket {unsigned n=0;double sum=0,max=0;};
    inline static std::atomic<unsigned> state{0};
    static bool enabled(){static const bool on=DWORD(0)>0;static const auto until=GetTickCount64()+1200000;return on&&GetTickCount64()<until;}
    struct Data {std::array<Bucket,static_cast<size_t>(PanelCostId::Count)> b{};ULONGLONG tick=GetTickCount64();unsigned mode=0;};
    static Data& data(){thread_local Data d;return d;}
    static void flush(){if(!enabled())return;auto& d=data();const auto now=GetTickCount64();const unsigned mode=state.load();if(now-d.tick<1000&&mode==d.mode)return;
        const char* names[]{"update","save","sources","hit_requests","overlay","feedback","rim","blend_record","blend_tree","blend_draw","blend_finish"};
        std::ostringstream o;o<<"tick="<<now<<" thread="<<GetCurrentThreadId()<<" state="<<d.mode<<" window_ms="<<now-d.tick;
        for(size_t i=0;i<d.b.size();++i){const auto& b=d.b[i];if(b.n)o<<' '<<names[i]<<'='<<b.n<<'/'<<b.sum/b.n<<'/'<<b.max;}
        Log::instance().write("panel-cost",o.str());d.b={};d.tick=now;d.mode=mode;
    }
    PanelCostId id;LARGE_INTEGER start{};
    explicit PanelCost(PanelCostId i):id(i){if(enabled()){flush();QueryPerformanceCounter(&start);}}
    ~PanelCost(){if(!start.QuadPart)return;LARGE_INTEGER end{},f{};QueryPerformanceCounter(&end);QueryPerformanceFrequency(&f);const double ms=1000.*(end.QuadPart-start.QuadPart)/f.QuadPart;auto& b=data().b[static_cast<size_t>(id)];++b.n;b.sum+=ms;b.max=std::max(b.max,ms);}
};
}
