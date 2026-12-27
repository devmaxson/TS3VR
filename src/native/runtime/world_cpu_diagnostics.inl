// Included inside the existing hook namespace after presents/eye state exist.
// Optional observation of exact ORIGINAL Lot update callsites, never a selector.
bool world_cpu_detail_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
struct WorldLotCostEvent {
    std::atomic<bool> ready{false};
    uint64_t present=0,cycles=0;uintptr_t object=0,caller=0;DWORD thread=0;int eye=-1;
    unsigned kind=0;bool registered=false,duplicate=false,result=false;
    double start=0,wall=0,cpu=0;float elapsed=0;WorldCpuFacts before{},after{};
};
std::array<WorldLotCostEvent,4096> world_lot_cost_events{};
std::atomic<unsigned> world_lot_calls{0},world_build_calls{0},world_lot_slow_events{0},world_lot_duplicates{0},world_lot_duplicate_table_full{0};
using WorldLotUpdateFn=void(__thiscall*)(void*,float);
WorldLotUpdateFn original_world_lot_all=nullptr;
bool world_lot_all_entry_installed=false;
bool world_lot_is_duplicate(void* self) noexcept {
    struct Entry{uint64_t frame=~uint64_t(0);uintptr_t self=0;};
    static thread_local std::array<Entry,1024> entries{};
    const auto frame=presents.load();const auto address=reinterpret_cast<uintptr_t>(self);const auto first=(address>>4)%entries.size();
    for(unsigned i=0;i<16;++i){auto& e=entries[(first+i)%entries.size()];if(e.frame!=frame){e={frame,address};return false;}if(e.self==address){++world_lot_duplicates;return true;}}
    ++world_lot_duplicate_table_full;return false;
}
void record_world_lot_event(unsigned kind,void* self,const WorldCpuFacts& before,const WorldCpuFacts& after,double start,double wall,double cpu,uint64_t cycles,float elapsed,bool result,uintptr_t caller=0,bool duplicate=false) noexcept {
    if(!world_cpu_detail_enabled()||!stereo_spatial_gameplay_latched)return;
    const auto ordinal=(kind?world_build_calls:world_lot_calls).fetch_add(1,std::memory_order_relaxed);
    const bool changed=before.valid&&after.valid&&(before.stage!=after.stage||before.substage!=after.substage||before.ready!=after.ready||before.request!=after.request);
    if(ordinal>=32&&wall<(kind?1:5)&&!duplicate&&!(kind&&changed))return;
    const auto index=world_lot_slow_events.fetch_add(1,std::memory_order_relaxed);if(index>=world_lot_cost_events.size())return;
    auto& e=world_lot_cost_events[index];e.present=presents.load();e.object=reinterpret_cast<uintptr_t>(self);e.caller=caller;e.thread=GetCurrentThreadId();e.eye=stock_eye_render_active?int(stock_eye_render_index):-1;e.registered=world_lot_from_registered_loop;e.kind=kind;e.duplicate=duplicate;
    e.elapsed=elapsed;e.start=start;e.wall=wall;e.cpu=cpu;e.cycles=cycles;e.result=result;e.before=before;e.after=after;e.ready.store(true,std::memory_order_release);
}
void record_world_build_cost(void* self,const WorldCpuFacts& before,const WorldCpuFacts& after,double start,double wall,double cpu,uint64_t cycles,bool result) noexcept {record_world_lot_event(1,self,before,after,start,wall,cpu,cycles,0,result);}
void __fastcall measure_all_world_lot_updates(void* self,void*,float elapsed){
    FrameMetricScope cost(FramePhase::LotAllUpdate);
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());const auto before=world_cpu_facts(self);
    const bool duplicate=stereo_spatial_gameplay_latched&&world_lot_is_duplicate(self);
    ULONG64 c1=0,c2=0;QueryThreadCycleTime(GetCurrentThread(),&c1);
    const auto start=frame_metric_clock();const auto cpu_start=frame_metric_thread_ticks();
    original_world_lot_all(self,elapsed);
    const auto wall=frame_metric_clock()-start;const auto cpu=(frame_metric_thread_ticks()-cpu_start)/10000.0;QueryThreadCycleTime(GetCurrentThread(),&c2);
    if(stock_eye_render_active)FrameMetrics::add(FramePhase::LotAllEyeUpdate,wall,cpu);
    if(duplicate)FrameMetrics::add(FramePhase::LotDuplicateUpdate,wall,cpu);
    record_world_lot_event(0,self,before,world_cpu_facts(self),start,wall,cpu,c2>=c1?c2-c1:0,elapsed,true,caller,duplicate);
}
template<uintptr_t Rva,FramePhase Phase> void __fastcall measure_lot_void(void* self,void*) {
    FrameMetricScope cost(Phase);
    reinterpret_cast<void(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+Rva)(self);
}
template<uintptr_t Rva,FramePhase Phase> bool __fastcall measure_world_bool(void* self,void*) {
    FrameMetricScope cost(Phase);return reinterpret_cast<bool(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+Rva)(self);
}
bool __fastcall measure_wall_init(void* self,void*,void* lot) {
    FrameMetricScope cost(FramePhase::WallBuildInit);return reinterpret_cast<bool(__thiscall*)(void*,void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x84c320)(self,lot);
}
void __fastcall measure_wall_commit(void* self,void*,bool enable) {
    FrameMetricScope cost(FramePhase::WallBuildCommit);reinterpret_cast<void(__thiscall*)(void*,bool)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x84c550)(self,enable);
}
// Each call keeps its exact original signature/order; wall-only subscopes
// avoid per-component OS thread-time queries. The parent retains CPU timing.
template<uintptr_t Rva,FramePhase Phase> void __fastcall measure_model_void(void* self,void*) {
    FrameMetricScope cost(Phase,false);reinterpret_cast<void(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+Rva)(self);
}
template<uintptr_t Rva,FramePhase Phase> void __fastcall measure_model_float(void* self,void*,float elapsed) {
    FrameMetricScope cost(Phase,false);reinterpret_cast<void(__thiscall*)(void*,float)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+Rva)(self,elapsed);
}
template<uintptr_t Rva,FramePhase Phase> void __fastcall measure_model_arg(void* self,void*,void* value) {
    FrameMetricScope cost(Phase,false);reinterpret_cast<void(__thiscall*)(void*,void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+Rva)(self,value);
}
void __fastcall measure_lot_ae4cb0(void* self,void*,float elapsed){FrameMetricScope cost(FramePhase::LotAE4CB0);reinterpret_cast<void(__thiscall*)(void*,float)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x6e4cb0)(self,elapsed);}
bool install_world_lot_all_entry(){
    auto* target=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x6eb2e0;
    if(target[0]!=0x56||target[1]!=0x8b||target[2]!=0xf1||target[3]!=0xe8||target+8+*reinterpret_cast<const int32_t*>(target+4)!=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x6ea440)return false;
    auto* code=static_cast<unsigned char*>(VirtualAlloc(nullptr,64,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));if(!code)return false;
    std::memcpy(code,target,8);
    // Relocate the ORIGINAL first child call into this exact trampoline, with
    // the same opt-in timing wrapper; neither original work nor its order changes.
    *reinterpret_cast<int32_t*>(code+4)=int32_t(reinterpret_cast<unsigned char*>(&measure_lot_void<0x6ea440,FramePhase::LotAEA440>)-(code+8));
    code[8]=0xe9;*reinterpret_cast<int32_t*>(code+9)=int32_t((target+8)-(code+13));
    DWORD ignored=0;if(!VirtualProtect(code,64,PAGE_EXECUTE_READ,&ignored)){VirtualFree(code,0,MEM_RELEASE);return false;}
    FlushInstructionCache(GetCurrentProcess(),code,13);
    DWORD old=0;if(!VirtualProtect(target,8,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(code,0,MEM_RELEASE);return false;}
    original_world_lot_all=reinterpret_cast<WorldLotUpdateFn>(code);
    target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=int32_t(reinterpret_cast<unsigned char*>(&measure_all_world_lot_updates)-(target+5));target[5]=target[6]=target[7]=0x90;
    VirtualProtect(target,8,old,&ignored);FlushInstructionCache(GetCurrentProcess(),target,8);world_lot_all_entry_installed=true;return true;
}
#include "wall_lifecycle.inl"
void install_world_cpu_children(){
    if(!world_cpu_detail_enabled())return;
    struct Site{unsigned call,target;void* wrapper;};
    const Site sites[]{
        {0x6eb311,0x6da720,reinterpret_cast<void*>(&measure_lot_void<0x6da720,FramePhase::LotADA720>)},
        {0x6eb348,0x6e4980,reinterpret_cast<void*>(&measure_lot_void<0x6e4980,FramePhase::LotAE4980>)},
        {0x6eb362,0x6e4e80,reinterpret_cast<void*>(&measure_lot_void<0x6e4e80,FramePhase::LotAE4E80>)},
        {0x6eb36f,0x6e0fa0,reinterpret_cast<void*>(&measure_lot_void<0x6e0fa0,FramePhase::LotAE0FA0>)},
        {0x6eb376,0x6ea240,reinterpret_cast<void*>(&measure_lot_void<0x6ea240,FramePhase::LotAEA240>)},
        {0x6eb386,0x6e7b60,reinterpret_cast<void*>(&measure_lot_void<0x6e7b60,FramePhase::LotAE7B60>)},
        {0x6eb396,0x6e81f0,reinterpret_cast<void*>(&measure_lot_void<0x6e81f0,FramePhase::LotAE81F0>)},
        {0x6eb3a9,0x6e0bf0,reinterpret_cast<void*>(&measure_lot_void<0x6e0bf0,FramePhase::LotAE0BF0>)},
        {0x6eb3d1,0x6e1b80,reinterpret_cast<void*>(&measure_lot_void<0x6e1b80,FramePhase::LotAE1B80>)},
        {0x6eb3e0,0x6e4cb0,reinterpret_cast<void*>(&measure_lot_ae4cb0)},
        // Original AEA680 stage6: actual WallRenderManager construction/work,
        // not a synthetic readiness publication or a repeated Stock callback.
        {0x6eab3e,0x84c320,reinterpret_cast<void*>(&measure_wall_init)},
        {0x6eab55,0x85abd0,reinterpret_cast<void*>(&measure_lot_void<0x85abd0,FramePhase::WallBuildPrepare>)},
        {0x6eab6c,0x859750,reinterpret_cast<void*>(&measure_wall_lifecycle)},
        {0x6eab80,0x84c550,reinterpret_cast<void*>(&measure_wall_commit)},
        {0x6e4cbd,0x6a3340,reinterpret_cast<void*>(&measure_model_void<0x6a3340,FramePhase::ModelAA3340>)},
        {0x6e4cd4,0x6fd340,reinterpret_cast<void*>(&measure_model_float<0x6fd340,FramePhase::ModelAFD340>)},
        {0x6e4ce3,0x859fc0,reinterpret_cast<void*>(&measure_model_void<0x859fc0,FramePhase::ModelC59FC0>)},
        {0x6e4cf2,0x66b810,reinterpret_cast<void*>(&measure_model_void<0x66b810,FramePhase::ModelA6B810>)},
        {0x6e4d09,0x682b10,reinterpret_cast<void*>(&measure_model_float<0x682b10,FramePhase::ModelA82B10>)},
        {0x6e4d1f,0x6db780,reinterpret_cast<void*>(&measure_model_arg<0x6db780,FramePhase::ModelADB780>)},
        {0x6e4d2a,0x6db8f0,reinterpret_cast<void*>(&measure_model_void<0x6db8f0,FramePhase::ModelADB8F0>)},
        {0x6e4d39,0x76e830,reinterpret_cast<void*>(&measure_model_void<0x76e830,FramePhase::ModelB6E830>)},
        {0x6e4d48,0x64f660,reinterpret_cast<void*>(&measure_model_void<0x64f660,FramePhase::ModelA4F660>)},
        {0x6e4d57,0x80fd60,reinterpret_cast<void*>(&measure_model_void<0x80fd60,FramePhase::ModelC0FD60>)},
        {0x6e4d5e,0x6e3c50,reinterpret_cast<void*>(&measure_model_void<0x6e3c50,FramePhase::ModelAE3C50>)},
        {0x6e4d73,0x965760,reinterpret_cast<void*>(&measure_model_void<0x965760,FramePhase::ModelD65760>)}};
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    for(const auto& s:sites){auto* call=base+s.call;if(call[0]!=0xe8||call+5+*reinterpret_cast<const int32_t*>(call+1)!=base+s.target){Log::instance().write("world-cpu-detail","refused: exact original child call mismatch rva="+std::to_string(s.call));return;}}
    if(!install_world_lot_all_entry()){Log::instance().write("world-cpu-detail","all-entry attribution refused: exact original prologue/allocation gate");return;}
    unsigned installed=0;
    for(const auto& s:sites){auto* call=base+s.call;DWORD old=0;if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&old))continue;*reinterpret_cast<int32_t*>(call+1)=int32_t(static_cast<unsigned char*>(s.wrapper)-(call+5));DWORD ignored=0;VirtualProtect(call,5,old,&ignored);FlushInstructionCache(GetCurrentProcess(),call,5);++installed;}
    Log::instance().write("world-cpu-detail","original child callsites installed="+std::to_string(installed)+"/26 including four original Wall stage6 and twelve original component calls; plus original first child in exact all-entry trampoline and protected DetailedBuild body; all_entry=1; original arguments/order/call count unchanged");
}
void seal_world_cpu_diagnostics() noexcept {
    seal_lot_selection_ledger();
    seal_world_build_budget_candidate();
    seal_selector_camera_lot_context();
    seal_texture_service_diagnostics();
    seal_texture_progress_candidate();
    seal_texture_nested_candidate();
    seal_texture_output_timings();
    seal_stock_dxt_rows_oracle();
    if(!world_cpu_detail_enabled())return;
    seal_wall_lifecycle();
    static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
    try {
        wchar_t directory[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;
        std::ofstream out(std::filesystem::path(directory)/L"world-lot-cost-events.csv");
        out<<"# first32_parent_and_build_calls_plus_slow_or_changed_or_duplicate;bounded4096;all_entry_installed="<<world_lot_all_entry_installed<<",total_gameplay_calls="<<world_lot_calls.load()<<",build_calls="<<world_build_calls.load()<<",eligible_events="<<world_lot_slow_events.load()<<",duplicate_calls="<<world_lot_duplicates.load()<<",duplicate_table_full="<<world_lot_duplicate_table_full.load()<<"\n";
        out<<"kind,present,self,thread,eye,registered_loop_context,caller,duplicate,start_qpc_ms,wall_ms,coarse_thread_cpu_ms,thread_cycles,original_elapsed,result,before_valid,before_lot,before_stage,before_substage,before_request,before_ready,before_other,after_valid,after_lot,after_stage,after_substage,after_request,after_ready,after_other\n"<<std::fixed<<std::setprecision(6);
        for(const auto& e:world_lot_cost_events)if(e.ready.load(std::memory_order_acquire)){
            out<<e.kind<<','<<e.present<<','<<e.object<<','<<e.thread<<','<<e.eye<<','<<e.registered<<','<<e.caller<<','<<e.duplicate<<','<<e.start<<','<<e.wall<<','<<e.cpu<<','<<e.cycles<<','<<e.elapsed<<','<<e.result;
            for(const auto* f:{&e.before,&e.after})out<<','<<f->valid<<','<<f->lot<<','<<f->stage<<','<<f->substage<<','<<f->request<<','<<f->ready<<','<<f->other;
            out<<'\n';
        }
    }catch(...){try{Log::instance().write("world-cpu-detail","optional evidence seal failed; original work unaffected");}catch(...){}}
}
