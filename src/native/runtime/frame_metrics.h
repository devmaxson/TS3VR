#pragma once
#include "log.h"
#include <windows.h>
#include <array>
#include <algorithm>
#include <mutex>
#include <sstream>
#include <cmath>
#include <atomic>
#include "frame_samples.h"

namespace ts3vr {
// Optional observational counters. CPU wall, thread execution and GPU execution
// are separate; nested buckets overlap and must never be added as a frame total.
enum class FramePhase : unsigned {
    Cadence,GodRender,EyeTotal,EyeList,EyeRender,EyeCopy,EyeRestore,StockUiInterval,Present,
    DrawDiagnostics,DrawOriginal,UiClassify,UiMirror,SceneMirror,UiBufferLock,
    XrWait,XrBegin,XrLocate,XrAcquire,XrClear,XrEnd,BridgeTotal,BridgeFence,
    BridgeUnwrap9,BridgeUnwrap11,BridgeCommands,BridgeReturn,
    CommandBuild,CommandPublish,CommandUploadMetadata,CommandSubmit,CommandRetire,LotSelector,CommandOwners,CommandResources,CommandVertices,CommandNativeResources,CommandComResources,SelectorSort,SelectorRank,SelectorSnapshot,SelectorPrepare,ResourceOwnership,ResourcePath,DriverPresent,HandTotal,HandResolve,HandState,HandAtlas,HandPaint,HandUpload,HandPng,HandDraw,EyePresentation,XrSubmit,SourceRetire,PresentContext,PresentReports,CleanWorldCopy,OverlayDepth,OverlayBegin,OverlayFinish,InputTick,Capture,StockWorldUpdate,StockWorldUpdateOriginal,PersonalSources,UiStates,StockUpdate86D570,StockUpdate87CEA0,StockUpdate43ABC0,StockUpdate418EA0,StockUpdate340100,StockUpdate312F00,OriginalUiEvent,PersonalCapture,PersonalRestore,StockScene2EBB70,StockScene2EB940,StockScene2F3F90,StockLot6EB2E0,LotTraceState,LotTraceCamera,LotAEA440,LotAEA680,LotADA720,LotAE4980,LotAE4E80,LotAE0FA0,LotAEA240,LotAE7B60,LotAE81F0,LotAE0BF0,LotAE1B80,LotAE4CB0,LotEyeUpdate,BridgeGetCompleted,BridgeSetCompletion,BridgeEventWait,XrFlush,XrTargetView,LotAllUpdate,LotAllEyeUpdate,LotDuplicateUpdate,LotBuildOriginal,WallBuildInit,WallBuildPrepare,WallBuildWork,WallBuildCommit,ShaderDisassembly,ShaderConstantDump,ModelAA3340,ModelAFD340,ModelC59FC0,ModelA6B810,ModelA82B10,ModelADB780,ModelADB8F0,ModelB6E830,ModelA4F660,ModelC0FD60,ModelAE3C50,ModelD65760,Count
};
inline bool frame_cadence_only() {
    static const bool enabled=[] {wchar_t value[4]{};return DWORD(0)>0&&value[0]==L'1';}();
    return enabled;
}
inline bool frame_metrics_requested() {
    static const bool enabled=[] {wchar_t value[8]{};
        return DWORD(0)>0&&value[0]==L'1';}();
    return enabled;
}
inline bool frame_metrics_enabled(){return frame_metrics_requested()&&!frame_cadence_only();}
inline bool frame_cadence_metrics_enabled(){return frame_metrics_requested();}
inline double frame_metric_clock() {
    static const double frequency=[] {LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return double(f.QuadPart);}();
    LARGE_INTEGER now{};QueryPerformanceCounter(&now);return 1000.0*double(now.QuadPart)/frequency;
}
inline uint64_t frame_metric_thread_ticks() {
    FILETIME created{},exited{},kernel{},user{};
    if(!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user))return 0;
    ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;
    u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;return k.QuadPart+u.QuadPart;
}
struct FrameMetrics {
    // Explicit benchmark only: alternate the validation implementation at
    // completed telemetry-window boundaries. No Stock/UI state is changed.
    inline static std::atomic<unsigned> selector_parallel_mode{[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1'?1u:0u;}()};
    static bool selector_parallel_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_cadence_metrics_enabled();}
    inline static std::atomic<unsigned> hand_atlas_mode{[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1'?1u:0u;}()};
    static bool hand_atlas_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_cadence_metrics_enabled();}
    inline static std::atomic<unsigned> personal_state_mode{[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1'?1u:0u;}()};
    static bool personal_state_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_cadence_metrics_enabled();}
    inline static std::atomic<unsigned> resource_hint_mode{[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1'?1u:0u;}()};
    static bool resource_hint_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_cadence_metrics_enabled();}
    inline static std::atomic<unsigned> resource_roots_mode{0};
    static bool resource_roots_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
    inline static std::atomic<unsigned> resource_read_mode{0};
    inline static std::atomic<unsigned> ui_uv_mode{0};
    inline static std::atomic<unsigned> ui_texture_mode{0};
    inline static std::atomic<unsigned> ui_upload_mode{0};
    inline static std::atomic<unsigned> ui_batch_mode{0};
    static bool ui_batch_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
    static bool ui_upload_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
    static bool ui_texture_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
    static bool ui_uv_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
    static bool resource_read_ab_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}

    struct Bucket {uint64_t count=0;double wall=0,cpu=0,max=0;std::array<uint64_t,16> histogram{};};
    inline static std::array<Bucket,unsigned(FramePhase::Count)> buckets{};
    inline static std::mutex mutex;
    inline static FrameSamples<unsigned(FramePhase::Count)> samples;
    static void seal_samples() {
        if(!FrameSamples<unsigned(FramePhase::Count)>::enabled())return;
        std::lock_guard<std::mutex> guard(mutex);
        samples.seal();
    }
    inline static double previous=0;
    inline static uint64_t process_ticks=0;
    inline static thread_local double stock_end=0;
    inline static thread_local uint64_t stock_end_cpu=0;
    static void end_stock() {if(frame_metrics_enabled()){stock_end=frame_metric_clock();stock_end_cpu=frame_metric_thread_ticks();}}
    static void begin_present() {if(frame_metrics_enabled()&&stock_end){add(FramePhase::StockUiInterval,frame_metric_clock()-stock_end,(frame_metric_thread_ticks()-stock_end_cpu)/10000.0);stock_end=0;}}
    static void add(FramePhase phase,double wall,double cpu) {
        if(!frame_metrics_enabled()&&!(phase==FramePhase::Cadence&&frame_cadence_metrics_enabled()))return;
        std::lock_guard<std::mutex> guard(mutex);auto& b=buckets[unsigned(phase)];
        if(phase==FramePhase::Cadence){
            if(FrameSamples<unsigned(FramePhase::Count)>::enabled()){
                const auto io=Log::take_thread_io_metrics();samples.log_io(io.total,io.lock_wait,io.write,io.flush,io.debug,io.calls,io.flushes);
            }
            samples.cadence(wall,cpu,((hand_atlas_ab_enabled()?hand_atlas_mode.load(std::memory_order_relaxed)<<1:0)|(personal_state_ab_enabled()?personal_state_mode.load(std::memory_order_relaxed)<<2:0)));
        }
        else samples.add(unsigned(phase),wall,unsigned(FramePhase::EyeRender),cpu);
        ++b.count;b.wall+=wall;b.cpu+=cpu;b.max=(std::max)(b.max,wall);
        const unsigned bin=wall<=.015625?0u:(std::min)(15u,unsigned((std::max)(0.0,std::ceil(std::log2(wall/.015625)))));
        ++b.histogram[bin];
    }
    static unsigned window_ms(){static const unsigned value=[] {wchar_t text[16]{};const auto n=DWORD(0);if(!n)return 10000u;const auto v=std::wcstoul(text,nullptr,10);return v>=1000&&v<=10000?unsigned(v):10000u;}();return value;}
    static void flush() {
        if(!frame_cadence_metrics_enabled())return;
        const double now=frame_metric_clock();
        static double previous_mode=0;
        if(previous==0){previous=now;previous_mode=now;return;}if(now-previous<window_ms())return;
        // Fine observational windows do not speed up the A/B perturbation.
        // Controls always retain their ten-second implementation interval.
        const bool toggle_modes=now-previous_mode>=10000;
        FILETIME c{},e{},k{},u{};ULARGE_INTEGER kt{},ut{};
        GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u);kt.LowPart=k.dwLowDateTime;kt.HighPart=k.dwHighDateTime;ut.LowPart=u.dwLowDateTime;ut.HighPart=u.dwHighDateTime;
        const auto ticks=kt.QuadPart+ut.QuadPart;
        const char* names[]{"cadence","god_render","eye_total","eye_list","eye_render","eye_copy","eye_restore","stock_ui_interval","present",
            "draw_diagnostics","draw_original","ui_classify","ui_mirror","scene_mirror","ui_buffer_lock",
            "xr_wait","xr_begin","xr_locate","xr_acquire","xr_clear","xr_end","bridge_total","bridge_fence",
            "bridge_unwrap9","bridge_unwrap11","bridge_commands","bridge_return",
            "command_build","command_publish","command_upload_metadata","command_submit","command_retire","lot_selector","command_owners","command_resources","command_vertices","command_native_resources","command_com_resources","selector_sort","selector_rank","selector_snapshot","selector_prepare","resource_ownership","resource_path","driver_present","hand_total","hand_resolve","hand_state","hand_atlas","hand_paint","hand_upload","hand_png","hand_draw","eye_presentation","xr_submit","source_retire","present_context","present_reports","clean_world_copy","overlay_depth","overlay_begin","overlay_finish","input_tick","capture","stock_world_update","stock_world_update_original","personal_sources","ui_states","stock_update_86d570","stock_update_87cea0","stock_update_43abc0","stock_update_418ea0","stock_update_340100","stock_update_312f00","original_ui_event","personal_capture","personal_restore","stock_scene_2ebb70","stock_scene_2eb940","stock_scene_2f3f90","stock_lot_6eb2e0","lot_trace_state","lot_trace_camera","lot_aea440","lot_aea680","lot_ada720","lot_ae4980","lot_ae4e80","lot_ae0fa0","lot_aea240","lot_ae7b60","lot_ae81f0","lot_ae0bf0","lot_ae1b80","lot_ae4cb0","lot_eye_update","bridge_get_completed","bridge_set_completion","bridge_event_wait","xr_flush","xr_target_view","lot_all_update","lot_all_eye_update","lot_duplicate_update","lot_build_original","wall_build_init","wall_build_prepare","wall_build_work","wall_build_commit","shader_disassembly","shader_constant_dump","modelaa3340","modelafd340","modelc59fc0","modela6b810","modela82b10","modeladb780","modeladb8f0","modelb6e830","modela4f660","modelc0fd60","modelae3c50","modeld65760"};
        static_assert(std::size(names)==unsigned(FramePhase::Count),"Every frame-cost phase needs an exact label");
        std::lock_guard<std::mutex> guard(mutex);std::ostringstream out;
        out<<"window_ms="<<now-previous<<" tid="<<GetCurrentThreadId()<<" process_cpu_ms="<<(process_ticks?(ticks-process_ticks)/10000.0:0)
           <<" phase=count/wall_avg/thread_cpu_avg/wall_max/p95_upper_ms";
        if(frame_cadence_only())out<<" cadence_only=1";
        samples.write_compact_progress(out);
        if(window_ms()<10000)out<<" mode_age_ms="<<now-previous_mode;
        if(selector_parallel_ab_enabled())out<<" selector_parallel_mode="<<selector_parallel_mode.load(std::memory_order_relaxed);
        if(resource_hint_ab_enabled())out<<" resource_hint_mode="<<resource_hint_mode.load(std::memory_order_relaxed);
        if(hand_atlas_ab_enabled())out<<" hand_atlas_mode="<<hand_atlas_mode.load(std::memory_order_relaxed);
        if(personal_state_ab_enabled())out<<" personal_state_mode="<<personal_state_mode.load(std::memory_order_relaxed);
        if(resource_roots_ab_enabled())out<<" resource_roots_mode="<<resource_roots_mode.load(std::memory_order_relaxed);
        if(ui_uv_ab_enabled())out<<" ui_uv_mode="<<ui_uv_mode.load(std::memory_order_relaxed);
        if(ui_texture_ab_enabled())out<<" ui_texture_mode="<<ui_texture_mode.load(std::memory_order_relaxed);
        if(ui_upload_ab_enabled())out<<" ui_upload_mode="<<ui_upload_mode.load(std::memory_order_relaxed);
        if(ui_batch_ab_enabled())out<<" ui_batch_mode="<<ui_batch_mode.load(std::memory_order_relaxed);
        if(resource_read_ab_enabled())out<<" resource_read_mode="<<resource_read_mode.load(std::memory_order_relaxed);
        for(unsigned i=0;i<unsigned(FramePhase::Count);++i){const auto& b=buckets[i];uint64_t count=0;unsigned bin=0;
            for(;bin<15;++bin){count+=b.histogram[bin];if(count>=b.count*.95)break;}
            // The final histogram bin is an overflow bin, not a 512ms upper
            // bound. Its actual observed maximum remains a truthful bound.
            out<<' '<<names[i]<<'='<<b.count<<'/'<<(b.count?b.wall/b.count:0)<<'/'<<(b.count?b.cpu/b.count:0)<<'/'<<b.max<<'/'<<(b.count?(bin==15?b.max:.015625*std::pow(2.0,bin)):0);}
        Log::instance().write("frame-cost",out.str());buckets={};previous=now;process_ticks=ticks;
        if(toggle_modes&&selector_parallel_ab_enabled())selector_parallel_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&resource_hint_ab_enabled())resource_hint_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&hand_atlas_ab_enabled())hand_atlas_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&personal_state_ab_enabled())personal_state_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&resource_roots_ab_enabled())resource_roots_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes)previous_mode=now;
        if(toggle_modes&&resource_read_ab_enabled())resource_read_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&ui_uv_ab_enabled())ui_uv_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&ui_texture_ab_enabled())ui_texture_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&ui_upload_ab_enabled())ui_upload_mode.fetch_xor(1,std::memory_order_relaxed);
        if(toggle_modes&&ui_batch_ab_enabled())ui_batch_mode.fetch_xor(1,std::memory_order_relaxed);
    }
};
struct FrameMetricScope {
    FramePhase phase;double begin=0;uint64_t cpu_begin=0;bool thread;
    explicit FrameMetricScope(FramePhase p,bool execution=true,bool requested=true):phase(p),thread(execution) {
        if(requested&&frame_metrics_enabled()){begin=frame_metric_clock();if(thread)cpu_begin=frame_metric_thread_ticks();}
    }
    ~FrameMetricScope(){if(begin)FrameMetrics::add(phase,frame_metric_clock()-begin,thread?(frame_metric_thread_ticks()-cpu_begin)/10000.0:0);}
};
}
