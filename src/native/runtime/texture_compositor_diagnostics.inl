// Optional bounded observation of ORIGINAL texture-compositor service/admission.
// Calls and arguments retain original order; no resource/state/budget mutation.
bool texture_service_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
struct TextureServiceFacts {
    bool valid=false;uintptr_t manager=0,queue_head=0,core=0;
    uint32_t raw50=0,raw54=0,raw58=0,active68=0,cap=0;unsigned skip8d=255;
    std::array<uintptr_t,4> first_nodes{},first_jobs{};
    std::array<unsigned,4> issued{},ready{},task_issued{};
};
TextureServiceFacts texture_service_facts(void* self) noexcept {
    TextureServiceFacts f{};
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto p=reinterpret_cast<uintptr_t>(self);f.manager=p;
        if(*reinterpret_cast<const uintptr_t*>(p)!=base+0xBF5E50)return f;
        f.core=*reinterpret_cast<const uintptr_t*>(base+0xDCECC8);
        if(f.core)f.skip8d=*reinterpret_cast<const unsigned char*>(f.core+0x8d);
        f.cap=*reinterpret_cast<const uint32_t*>(base+0xD58E60);
        f.raw50=*reinterpret_cast<const uint32_t*>(p+0x50);f.raw54=*reinterpret_cast<const uint32_t*>(p+0x54);f.raw58=*reinterpret_cast<const uint32_t*>(p+0x58);f.active68=*reinterpret_cast<const uint32_t*>(p+0x68);
        const auto head=p+0x6c;auto node=*reinterpret_cast<const uintptr_t*>(head);f.queue_head=node;
        for(unsigned i=0;i<4&&node&&node!=head;++i){
            f.first_nodes[i]=node;f.first_jobs[i]=*reinterpret_cast<const uintptr_t*>(node+0x1c);f.issued[i]=*reinterpret_cast<const unsigned char*>(node+0x22);
            const auto task=*reinterpret_cast<const uintptr_t*>(node+0x18);
            if(task){f.ready[i]=*reinterpret_cast<const unsigned char*>(task+0x96);f.task_issued[i]=*reinterpret_cast<const unsigned char*>(task+0x97);}
            node=*reinterpret_cast<const uintptr_t*>(node);
        }
        f.valid=true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return f;
}
struct TextureServiceEvent {uint64_t present=0,tick=0;uint32_t thread=0,attempts=0,admitted=0;double wall=0,cpu=0,attempt_wall=0,cached_wall=0;TextureServiceFacts before{},after{};bool cached=false;};
std::array<TextureServiceEvent,1024> texture_service_events{};
std::array<std::atomic<bool>,1024> texture_service_ready{};
std::atomic<unsigned> texture_service_reserved{0},texture_service_calls{0};
thread_local TextureServiceEvent* texture_service_current=nullptr;
unsigned texture_service_installed=0;
void __fastcall observe_texture_service(void* self,void*) {
    TextureServiceEvent e{};const bool record=stereo_spatial_gameplay_latched&&texture_service_reserved.load(std::memory_order_relaxed)<texture_service_events.size()&&texture_service_calls.fetch_add(1,std::memory_order_relaxed)%4==0;
    auto* previous=texture_service_current;
    if(record){e.before=texture_service_facts(self);e.present=presents.load();e.tick=GetTickCount64();e.thread=GetCurrentThreadId();texture_service_current=&e;}
    const auto start=record?frame_metric_clock():0;const auto cpu=record?frame_metric_thread_ticks():0;
    reinterpret_cast<void(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x2CD380)(self);
    texture_service_current=previous;
    if(record){e.wall=frame_metric_clock()-start;e.cpu=(frame_metric_thread_ticks()-cpu)/10000.0;e.after=texture_service_facts(self);const auto i=texture_service_reserved.fetch_add(1,std::memory_order_relaxed);if(i<texture_service_events.size()){texture_service_events[i]=e;texture_service_ready[i].store(true,std::memory_order_release);}}
}
bool __fastcall observe_texture_admission(void* self,void*,void* node) {
    auto* const e=texture_service_current;const auto start=e?frame_metric_clock():0;
    const bool result=reinterpret_cast<bool(__thiscall*)(void*,void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x2CC440)(self,node);
    if(e){++e->attempts;e->admitted+=result?1:0;e->attempt_wall+=frame_metric_clock()-start;}
    return result;
}
void __fastcall observe_texture_cached(void* self,void*) {
    // Separate original cached-result service; no fake completion or task pump.
    const auto start=texture_service_enabled()&&stereo_spatial_gameplay_latched?frame_metric_clock():0;
    reinterpret_cast<void(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x2CDD70)(self);
    if(start&&texture_service_reserved.load(std::memory_order_relaxed)<texture_service_events.size()){
        const auto wall=frame_metric_clock()-start;
        if(wall>=1){TextureServiceEvent e{};e.cached=true;e.present=presents.load();e.tick=GetTickCount64();e.thread=GetCurrentThreadId();e.cached_wall=wall;const auto i=texture_service_reserved.fetch_add(1,std::memory_order_relaxed);if(i<texture_service_events.size()){texture_service_events[i]=e;texture_service_ready[i].store(true,std::memory_order_release);}}
    }
}
void install_texture_service_diagnostics(){
    if(!texture_service_enabled())return;
    struct Site{uintptr_t call,target;void* hook;};
    const Site sites[]{{0x2CE0E3,0x2CD380,reinterpret_cast<void*>(&observe_texture_service)},{0x2CD44B,0x2CC440,reinterpret_cast<void*>(&observe_texture_admission)},{0x2CE0EA,0x2CDD70,reinterpret_cast<void*>(&observe_texture_cached)}};
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    for(const auto& s:sites){auto* c=base+s.call;if(c[0]!=0xe8||c+5+*reinterpret_cast<const int32_t*>(c+1)!=base+s.target){Log::instance().write("texture-service","refused exact original call signature/target; untouched");return;}}
    for(const auto& s:sites){auto* c=base+s.call;DWORD old=0;if(!VirtualProtect(c,5,PAGE_EXECUTE_READWRITE,&old))continue;*reinterpret_cast<int32_t*>(c+1)=int32_t(static_cast<unsigned char*>(s.hook)-(c+5));DWORD ignored=0;VirtualProtect(c,5,old,&ignored);FlushInstructionCache(GetCurrentProcess(),c,5);++texture_service_installed;}
    Log::instance().write("texture-service","original callsite observers="+std::to_string(texture_service_installed)+"/3 capacity=1024 cadence=every4originalServiceCalls no_state_or_budget_mutation");
}
void seal_texture_service_diagnostics() noexcept {
    if(!texture_service_enabled())return;static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
    try {wchar_t d[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;std::ofstream out(std::filesystem::path(d)/L"texture-service-events.csv");
        out<<"# bounded1024;every4originalServiceCalls;installed="<<texture_service_installed<<";reserved="<<texture_service_reserved.load()<<";calls="<<texture_service_calls.load()<<";raw_fields_have_no_invented_semantics\n";
        out<<"present,tick,thread,cached,wall_ms,cpu_ms,attempts,admitted,attempt_wall_ms,cached_wall_ms";
        for(const char* side:{"before","after"}){out<<','<<side<<"_valid,"<<side<<"_manager,"<<side<<"_queue_head,"<<side<<"_core,"<<side<<"_skip8d,"<<side<<"_cap,"<<side<<"_active68,"<<side<<"_raw50,"<<side<<"_raw54,"<<side<<"_raw58";for(unsigned i=0;i<4;++i)out<<','<<side<<"_node"<<i<<','<<side<<"_job"<<i<<','<<side<<"_issued"<<i<<','<<side<<"_ready"<<i<<','<<side<<"_task_issued"<<i;}
        out<<'\n'<<std::fixed<<std::setprecision(6);
        for(unsigned i=0;i<texture_service_events.size();++i)if(texture_service_ready[i].load(std::memory_order_acquire)){const auto& e=texture_service_events[i];out<<e.present<<','<<e.tick<<','<<e.thread<<','<<e.cached<<','<<e.wall<<','<<e.cpu<<','<<e.attempts<<','<<e.admitted<<','<<e.attempt_wall<<','<<e.cached_wall;for(const auto* f:{&e.before,&e.after}){out<<','<<f->valid<<','<<f->manager<<','<<f->queue_head<<','<<f->core<<','<<f->skip8d<<','<<f->cap<<','<<f->active68<<','<<f->raw50<<','<<f->raw54<<','<<f->raw58;for(unsigned j=0;j<4;++j)out<<','<<f->first_nodes[j]<<','<<f->first_jobs[j]<<','<<f->issued[j]<<','<<f->ready[j]<<','<<f->task_issued[j];}out<<'\n';}
    }catch(...){try{Log::instance().write("texture-service","optional seal failed; original work preserved");}catch(...){}}
}
