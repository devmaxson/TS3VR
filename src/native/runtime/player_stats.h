#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <atomic>
#include "game_build.h"

namespace ts3vr::player_stats {
// Only a closed set of presentation states. Never emit text from a game window.
enum class Section { Hub, Loading, PlayFlow, Town, Lot, Sim, Pet, World, Live, Build, Buy };
inline constexpr const char* names[]={"hub","loading","playflow","town","lot","sim","pet","world","live","build","buy"};
struct SceneMarker {
    Section last{};
    uint64_t previous=0;
    bool started=false;
    // Leave a breadcrumb even when the game stops before a timing sample.
    // Avoid flooding the disk if a presentation state oscillates.
    bool change(Section next, uint64_t us) noexcept {
        if(unsigned(next)>=11 || (started && (next==last || (us>=previous && us-previous<1000000))))return false;
        last=next; previous=us; started=true; return true;
    }
};
inline std::atomic<Section> puck{Section::World};
struct Window {
    Section section{};
    uint64_t previous=0, sum=0, peak=0, frames=0, slow=0, stalls=0, errors=0;
    bool started=false;
    // The sample is between application Present calls. No claim about display or network latency.
    bool tick(Section next, uint64_t us, bool failed, char (&line)[180]) noexcept {
        if (!started || us<=previous) {
            *this={}; started=true; previous=us; section=next; return false;
        }
        const uint64_t dt=us-previous;
        previous=us;
        if (section!=next) {
            const bool output=sum>=2000000 && flush(line);
            section=next; reset();
            return output; // No transition time attributed to a different scene.
        }
        ++frames; sum+=dt;
        if (dt>peak) peak=dt;
        if(dt>20000)++slow;
        if(dt>50000)++stalls;
        if(failed)++errors;
        if (sum<30000000) return false;
        const bool output=flush(line); reset(); return output;
    }
    void reset() noexcept {sum=peak=frames=slow=stalls=errors=0;}
    bool flush(char (&line)[180]) const noexcept {
        if(!sum||!frames||unsigned(section)>=11)return false;
        return sprintf_s(line,"perf scene=%s n=%llu ms=%llu avg_us=%llu max_us=%llu gt20=%llu gt50=%llu present_errors=%llu",
            names[unsigned(section)],frames,sum/1000,sum/frames,peak,slow,stalls,errors)>0;
    }
};
// Coalesce activity over a short interval. These are independent flags,
// not paired gestures. No coordinates, raw analog values or input history.
struct GripSummary {
    enum Bits:unsigned { One=1,Two=2,Blocked=4,Moved=8,Zoom=16,Pin=32 };
    std::atomic<unsigned> flags{0};
    std::atomic<uint64_t> next{0};
    void observe(bool left,bool right,bool blocked,bool moved,bool zoom,bool pin) noexcept {
        if(!left && !right)return;
        const unsigned mask=(left&&right?Two:One)|(blocked?Blocked:0u)|(moved?Moved:0u)|
                            (zoom?Zoom:0u)|(pin?Pin:0u);
        if((flags.load(std::memory_order_relaxed)&mask)!=mask)flags.fetch_or(mask,std::memory_order_relaxed);
    }
    bool take(uint64_t us,char (&line)[180]) noexcept {
        if(!flags.load(std::memory_order_relaxed))return false;
        auto at=next.load(std::memory_order_relaxed);
        if(us<at || !next.compare_exchange_strong(at,us+2000000,std::memory_order_relaxed))return false;
        const auto mask=flags.exchange(0,std::memory_order_relaxed);
        if(!mask)return false;
        return sprintf_s(line,"grip one=%d two=%d blocked=%d moved=%d zoom=%d pin=%d",
            !!(mask&One),!!(mask&Two),!!(mask&Blocked),!!(mask&Moved),!!(mask&Zoom),!!(mask&Pin))>0;
    }
};
inline GripSummary grip;
inline void sample(Section section, HRESULT hr) noexcept {
    static thread_local Window w;
    static thread_local unsigned failures=0;
    if(FAILED(hr)&&failures<4) { ++failures; start_result("present-error",hr); }
    LARGE_INTEGER tick{};
    static const LONGLONG hz=[](){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart;}();
    if(hz<=0||!QueryPerformanceCounter(&tick))return;
    char line[180];
    const uint64_t us=(tick.QuadPart/hz)*1000000ULL+(tick.QuadPart%hz)*1000000ULL/hz;
    if(w.tick(section,us,FAILED(hr),line))start_event(line);
    if(grip.take(us,line))start_event(line);
    static thread_local SceneMarker marker;
    if(marker.change(section,us) && sprintf_s(line,"scene=%s",names[unsigned(section)])>0)start_event(line);
}
}
