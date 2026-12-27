// Optional bounded timings of ORIGINAL texture output work. One original call
// with unchanged arguments/result; no budget, queue, resource or readiness writes.
bool texture_output_timing_enabled(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled&&frame_metrics_enabled();}
struct TextureOutputTaskFacts {
    bool valid=false;uintptr_t task=0,output=0;uint32_t phase74=0,index70=0,generation88=0;
    unsigned terminal94=0,ready96=0,issued97=0,scheduled98=0;
    uint32_t dimension6c=0,dimension70=0,format28=0;bool output_valid=false;
};
TextureOutputTaskFacts texture_output_task_facts(void* task,void* output) noexcept {
    TextureOutputTaskFacts f{};f.task=reinterpret_cast<uintptr_t>(task);f.output=reinterpret_cast<uintptr_t>(output);
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));const auto p=f.task;
        if(!p||*reinterpret_cast<const uintptr_t*>(p)!=base+0xBE659C)return f;
        f.phase74=*reinterpret_cast<const uint32_t*>(p+0x74);f.index70=*reinterpret_cast<const uint32_t*>(p+0x70);f.generation88=*reinterpret_cast<const uint32_t*>(p+0x88);
        f.terminal94=*reinterpret_cast<const unsigned char*>(p+0x94);f.ready96=*reinterpret_cast<const unsigned char*>(p+0x96);f.issued97=*reinterpret_cast<const unsigned char*>(p+0x97);f.scheduled98=*reinterpret_cast<const unsigned char*>(p+0x98);f.valid=true;
        // The caller only reaches 5FDEF0 after the original recordD4 was set.
        if(output&&f.phase74>=2&&f.phase74<=7){const auto o=f.output;const auto resource=*reinterpret_cast<const uintptr_t*>(o+8);if(resource){f.dimension6c=*reinterpret_cast<const uint32_t*>(o+0x6c);f.dimension70=*reinterpret_cast<const uint32_t*>(o+0x70);f.format28=*reinterpret_cast<const uint32_t*>(resource+0x28);f.output_valid=true;}}
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return f;
}
struct TextureOutputQueueFacts {bool valid=false;uintptr_t manager=0,head=0,end=0;uint32_t raw_header[11]{};};
TextureOutputQueueFacts texture_output_queue_facts(void* self) noexcept {
    TextureOutputQueueFacts f{};f.manager=reinterpret_cast<uintptr_t>(self);
    __try {const auto p=f.manager;const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));if(*reinterpret_cast<const uintptr_t*>(p+0x28)!=base+0xBE6B78)return f;for(unsigned i=0;i<11;++i)f.raw_header[i]=*reinterpret_cast<const uint32_t*>(p+i*4);f.head=f.raw_header[2];f.end=f.raw_header[6];f.valid=true;} __except(EXCEPTION_EXECUTE_HANDLER) {}
    return f;
}
struct TextureOutputServiceEvent {uint64_t present=0,tick=0;DWORD thread=0;uint32_t budget=0;double start=0,wall=0,cpu=0;uint64_t cycles=0;TextureOutputQueueFacts before{},after{};};
struct TextureOutputStepEvent {unsigned service=0;uint64_t present=0,tick=0;DWORD thread=0;double start=0,wall=0,cpu=0;uint64_t cycles=0;int result=0;TextureOutputTaskFacts before{},after{};};
std::array<TextureOutputServiceEvent,1024> texture_output_services{};
std::array<TextureOutputStepEvent,8192> texture_output_steps{};
std::array<std::atomic<bool>,1024> texture_output_service_ready{};
std::array<std::atomic<bool>,8192> texture_output_step_ready{};
std::atomic<unsigned> texture_output_calls{0},texture_output_service_reserved{0},texture_output_step_reserved{0};
struct TextureOutputTimingContext {unsigned service=0;};
thread_local TextureOutputTimingContext* texture_output_timing_current=nullptr;
unsigned texture_output_timing_installed=0;
void __fastcall measure_texture_output_service(void* self,void*,uint32_t budget){
    const auto original=reinterpret_cast<void(__thiscall*)(void*,uint32_t)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x208270);
    const bool sample=stereo_spatial_gameplay_latched&&texture_output_service_reserved.load(std::memory_order_relaxed)<texture_output_services.size()&&texture_output_calls.fetch_add(1,std::memory_order_relaxed)%4==0;
    if(!sample){original(self,budget);return;}
    const auto index=texture_output_service_reserved.fetch_add(1,std::memory_order_relaxed);if(index>=texture_output_services.size()){original(self,budget);return;}
    TextureOutputServiceEvent e{};e.present=presents.load();e.tick=GetTickCount64();e.thread=GetCurrentThreadId();e.budget=budget;e.before=texture_output_queue_facts(self);
    TextureOutputTimingContext context{};context.service=index;struct Scope {TextureOutputTimingContext* previous;Scope(TextureOutputTimingContext* p):previous(texture_output_timing_current){texture_output_timing_current=p;}~Scope(){texture_output_timing_current=previous;}} scope(&context);
    ULONG64 c1=0,c2=0;QueryThreadCycleTime(GetCurrentThread(),&c1);e.start=frame_metric_clock();const auto cpu=frame_metric_thread_ticks();
    original(self,budget);
    e.wall=frame_metric_clock()-e.start;e.cpu=(frame_metric_thread_ticks()-cpu)/10000.0;QueryThreadCycleTime(GetCurrentThread(),&c2);e.cycles=c2-c1;e.after=texture_output_queue_facts(self);
    texture_output_services[index]=e;texture_output_service_ready[index].store(true,std::memory_order_release);
}
int __fastcall measure_texture_output_step(void* task,void*,void* output){
    const auto original=reinterpret_cast<int(__thiscall*)(void*,void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1FDEF0);
    auto* context=texture_output_timing_current;if(!context)return original(task,output);
    const auto index=texture_output_step_reserved.fetch_add(1,std::memory_order_relaxed);if(index>=texture_output_steps.size())return original(task,output);
    TextureOutputStepEvent e{};e.service=context->service;e.present=presents.load();e.tick=GetTickCount64();e.thread=GetCurrentThreadId();e.before=texture_output_task_facts(task,output);
    ULONG64 c1=0,c2=0;QueryThreadCycleTime(GetCurrentThread(),&c1);e.start=frame_metric_clock();const auto cpu=frame_metric_thread_ticks();
    e.result=original(task,output);
    e.wall=frame_metric_clock()-e.start;e.cpu=(frame_metric_thread_ticks()-cpu)/10000.0;QueryThreadCycleTime(GetCurrentThread(),&c2);e.cycles=c2-c1;e.after=texture_output_task_facts(task,output);
    texture_output_steps[index]=e;texture_output_step_ready[index].store(true,std::memory_order_release);return e.result;
}
struct TextureOutputSubEvent {unsigned service=0,kind=0;uintptr_t task=0;double wall=0;uint64_t cycles=0;int result=0;};
std::array<TextureOutputSubEvent,8192> texture_output_substeps{};
std::array<std::atomic<bool>,8192> texture_output_substep_ready{};
std::atomic<unsigned> texture_output_substep_reserved{0};
template<class Original> int measure_texture_output_subcall(unsigned kind,void* task,Original original) {
    auto* context=texture_output_timing_current;if(!context)return original();
    const auto i=texture_output_substep_reserved.fetch_add(1,std::memory_order_relaxed);
    if(i>=texture_output_substeps.size())return original();
    TextureOutputSubEvent e{};e.service=context->service;e.kind=kind;e.task=reinterpret_cast<uintptr_t>(task);
    ULONG64 c1=0,c2=0;QueryThreadCycleTime(GetCurrentThread(),&c1);const auto start=frame_metric_clock();
    e.result=original();e.wall=frame_metric_clock()-start;QueryThreadCycleTime(GetCurrentThread(),&c2);e.cycles=c2-c1;
    texture_output_substeps[i]=e;texture_output_substep_ready[i].store(true,std::memory_order_release);return e.result;
}
bool __fastcall measure_texture_output_render(void* task,void*) {
    return measure_texture_output_subcall(1,task,[&] {return reinterpret_cast<bool(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1FC170)(task);})!=0;
}
int __fastcall measure_texture_output_readback(void* task,void*,void* output) {
    struct TaskScope {void* previous;TaskScope(void* p):previous(texture_source_lock_task){texture_source_lock_task=p;}~TaskScope(){texture_source_lock_task=previous;}} scope(task);
    return measure_texture_output_subcall(2,task,[&] {return reinterpret_cast<int(__thiscall*)(void*,void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1FDBF0)(task,output);});
}
int __fastcall measure_texture_output_transfer(void* task,void*,uint32_t code) {
    return measure_texture_output_subcall(3,task,[&] {return reinterpret_cast<int(__thiscall*)(void*,uint32_t)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1FBCE0)(task,code);});
}
void install_texture_output_timings(){
    install_texture_source_lock_probe();
    if(!texture_output_timing_enabled())return;
    struct Site{uintptr_t call,target;void* hook;};const Site sites[]{{0x20864e,0x208270,reinterpret_cast<void*>(&measure_texture_output_service)},{0x208661,0x208270,reinterpret_cast<void*>(&measure_texture_output_service)},{0x2082f8,0x1fdef0,reinterpret_cast<void*>(&measure_texture_output_step)},{0x1fde16,0x1fc170,reinterpret_cast<void*>(&measure_texture_output_render)},{0x1fde3d,0x1fdbf0,reinterpret_cast<void*>(&measure_texture_output_readback)},{0x1fdc8a,0x1fbce0,reinterpret_cast<void*>(&measure_texture_output_transfer)}};
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    for(const auto& s:sites){auto* p=base+s.call;if(p[0]!=0xe8||p+5+*reinterpret_cast<const int32_t*>(p+1)!=base+s.target){Log::instance().write("texture-output-timing","optional timing refused: exact original call target mismatch; untouched");return;}}
    for(const auto& s:sites){auto* p=base+s.call;DWORD old=0;if(!VirtualProtect(p,5,PAGE_EXECUTE_READWRITE,&old))continue;*reinterpret_cast<int32_t*>(p+1)=int32_t(static_cast<unsigned char*>(s.hook)-(p+5));DWORD ignored=0;VirtualProtect(p,5,old,&ignored);FlushInstructionCache(GetCurrentProcess(),p,5);++texture_output_timing_installed;}
    Log::instance().write("texture-output-timing","original call observers installed="+std::to_string(texture_output_timing_installed)+"/6 bounded_services1024_steps8192_substeps8192 cadence_every4 original_arguments_results_call_count_preserved no_budget_state_queue_mutation");
}
void seal_texture_output_timings() noexcept {
    seal_texture_source_lock_probe();
    if(!texture_output_timing_enabled())return;static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
    try {
        wchar_t d[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;const auto directory=std::filesystem::path(d);
        std::ofstream services(directory/L"texture-output-service-events.csv");services<<"# bounded1024;every4;installed="<<texture_output_timing_installed<<";reserved="<<texture_output_service_reserved.load()<<";calls="<<texture_output_calls.load()<<"\n";
        services<<"service,present,tick,thread,budget_ms,start_qpc_ms,wall_ms,coarse_cpu_ms,thread_cycles,before_valid,before_head,before_end,after_valid,after_head,after_end\n"<<std::fixed<<std::setprecision(6);
        for(unsigned i=0;i<texture_output_services.size();++i)if(texture_output_service_ready[i].load(std::memory_order_acquire)){const auto& e=texture_output_services[i];services<<i<<','<<e.present<<','<<e.tick<<','<<e.thread<<','<<e.budget<<','<<e.start<<','<<e.wall<<','<<e.cpu<<','<<e.cycles<<','<<e.before.valid<<','<<e.before.head<<','<<e.before.end<<','<<e.after.valid<<','<<e.after.head<<','<<e.after.end<<'\n';}
        std::ofstream sub(directory/L"texture-output-substep-events.csv");
        sub<<"# bounded8192;within sampled original services;reserved="<<texture_output_substep_reserved.load()<<";kinds1render5FC170_2readback5FDBF0_3transfer5FBCE0;no_extra_original_calls\nservice,kind,task,wall_ms,thread_cycles,result\n"<<std::fixed<<std::setprecision(6);
        for(unsigned i=0;i<texture_output_substeps.size();++i)if(texture_output_substep_ready[i].load(std::memory_order_acquire)){const auto& e=texture_output_substeps[i];sub<<e.service<<','<<e.kind<<','<<e.task<<','<<e.wall<<','<<e.cycles<<','<<e.result<<'\n';}
        std::ofstream steps(directory/L"texture-output-step-events.csv");steps<<"# bounded8192;within sampled original services;reserved="<<texture_output_step_reserved.load()<<";no_extra_original_calls\n";
        steps<<"service,present,tick,thread,start_qpc_ms,wall_ms,coarse_cpu_ms,thread_cycles,result";for(const char* side:{"before","after"})steps<<','<<side<<"_valid,"<<side<<"_task,"<<side<<"_output,"<<side<<"_phase74,"<<side<<"_index70,"<<side<<"_generation88,"<<side<<"_terminal94,"<<side<<"_ready96,"<<side<<"_issued97,"<<side<<"_scheduled98,"<<side<<"_output_valid,"<<side<<"_dimension6c,"<<side<<"_dimension70,"<<side<<"_format28";steps<<'\n'<<std::fixed<<std::setprecision(6);
        for(unsigned i=0;i<texture_output_steps.size();++i)if(texture_output_step_ready[i].load(std::memory_order_acquire)){const auto& e=texture_output_steps[i];steps<<e.service<<','<<e.present<<','<<e.tick<<','<<e.thread<<','<<e.start<<','<<e.wall<<','<<e.cpu<<','<<e.cycles<<','<<e.result;for(const auto* f:{&e.before,&e.after})steps<<','<<f->valid<<','<<f->task<<','<<f->output<<','<<f->phase74<<','<<f->index70<<','<<f->generation88<<','<<f->terminal94<<','<<f->ready96<<','<<f->issued97<<','<<f->scheduled98<<','<<f->output_valid<<','<<f->dimension6c<<','<<f->dimension70<<','<<f->format28;steps<<'\n';}
    }catch(...){try{Log::instance().write("texture-output-timing","optional seal failed; original work preserved");}catch(...){}}
}
