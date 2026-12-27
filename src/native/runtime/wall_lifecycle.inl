// Bounded, opt-in observation of the ORIGINAL C59750/859750 call only.
// No input pointer survives the synchronous callback; persisted values are numbers.
bool wall_lifecycle_enabled() {
    static const bool enabled=[] {wchar_t v[4]{};
        return DWORD(0)>0&&v[0]==L'1';}();
    return enabled&&world_cpu_detail_enabled();
}
struct WallLifecycleFacts {
    uintptr_t renderer=0,lot=0,input_begin=0,input_end=0,wall_authority=0;
    uint64_t input_hash=0;
    unsigned floor=0,stage=0,substage=0,request=0,count=0;
    bool valid=false,complete=false;
    std::array<uintptr_t,14> outputs{};
};
WallLifecycleFacts wall_lifecycle_facts(void* self) noexcept {
    WallLifecycleFacts f{};
    __try {
        const auto* w=static_cast<const unsigned char*>(self);
        if(!stock_lot_representation_readable(w,0x154))return f;
        const auto* r=*reinterpret_cast<const unsigned char*const*>(w+4);
        if(!stock_lot_representation_readable(r,0x37c))return f;
        f.renderer=reinterpret_cast<uintptr_t>(r);
        f.lot=*reinterpret_cast<const uintptr_t*>(r+0x18);
        f.stage=*reinterpret_cast<const unsigned*>(r+0x24);
        f.substage=*reinterpret_cast<const unsigned*>(r+0x28);
        f.request=*reinterpret_cast<const unsigned*>(r+0x2c);
        f.complete=r[0x1e]!=0;
        f.input_begin=*reinterpret_cast<const uintptr_t*>(w+0x140);
        f.input_end=*reinterpret_cast<const uintptr_t*>(w+0x144);
        f.floor=*reinterpret_cast<const unsigned*>(w+0x150);
        const auto* lot=reinterpret_cast<const unsigned char*>(f.lot);
        if(stock_lot_representation_readable(lot,0x29c))
            f.wall_authority=*reinterpret_cast<const uintptr_t*>(lot+0x298);
        if(f.input_end<f.input_begin||(f.input_end-f.input_begin)%24||
           f.input_end-f.input_begin>4096*24)return f;
        const auto bytes=f.input_end-f.input_begin;
        if(bytes&&!stock_lot_representation_readable(reinterpret_cast<const void*>(f.input_begin),bytes))return f;
        f.count=static_cast<unsigned>(bytes/24);
        f.input_hash=14695981039346656037ull;
        const auto* input=reinterpret_cast<const unsigned char*>(f.input_begin);
        for(size_t i=0;i<bytes;++i){f.input_hash^=input[i];f.input_hash*=1099511628211ull;}
        constexpr size_t offsets[]{0x94,0x230,0x234,0x238,0x23c,0x240,0x244,0x248,0x24c,0x250,0x254,0x258,0x25c,0x260};
        for(size_t i=0;i<f.outputs.size();++i)f.outputs[i]=*reinterpret_cast<const uintptr_t*>(r+offsets[i]);
        f.valid=true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return f;
}
struct WallLifecycleEvent {
    std::atomic<bool> ready{false};
    uint64_t present=0,cycles=0;uintptr_t wall_manager=0;double start=0,wall_ms=0,cpu_ms=0;
    WallLifecycleFacts before{},after{};bool result=false;
};
std::array<WallLifecycleEvent,2048> wall_lifecycle_events{};
std::atomic<unsigned> wall_lifecycle_reserved{0};
bool __fastcall measure_wall_lifecycle(void* self,void*) {
    FrameMetricScope cost(FramePhase::WallBuildWork);
    const auto original=reinterpret_cast<bool(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x859750);
    if(!wall_lifecycle_enabled()||!stereo_spatial_gameplay_latched)return original(self);
    const auto index=wall_lifecycle_reserved.fetch_add(1,std::memory_order_relaxed);
    if(index>=wall_lifecycle_events.size())return original(self);
    auto& e=wall_lifecycle_events[index];e.present=presents.load();e.wall_manager=reinterpret_cast<uintptr_t>(self);
    e.before=wall_lifecycle_facts(self);
    ULONG64 c1=0,c2=0;QueryThreadCycleTime(GetCurrentThread(),&c1);
    e.start=frame_metric_clock();const auto cpu=frame_metric_thread_ticks();
    const bool result=original(self);
    e.wall_ms=frame_metric_clock()-e.start;e.cpu_ms=(frame_metric_thread_ticks()-cpu)/10000.0;
    QueryThreadCycleTime(GetCurrentThread(),&c2);e.cycles=c2>=c1?c2-c1:0;e.result=result;
    e.after=wall_lifecycle_facts(self);e.ready.store(true,std::memory_order_release);return result;
}
void seal_wall_lifecycle() noexcept {
    if(!wall_lifecycle_enabled())return;
    try {
        wchar_t dir[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;
        std::ofstream out(std::filesystem::path(dir)/L"wall-lifecycle.csv");
        out<<"# bounded2048;reserved="<<wall_lifecycle_reserved.load()<<";hash=FNV1a64_raw_original_wall_records24B;no_pointer_retained\n";
        out<<"present,wall_manager,start_qpc_ms,wall_ms,cpu_ms,cycles,result";
        for(const char* side:{"before","after"}) {
            for(const char* name:{"valid","renderer","lot","input_begin","input_end","authority","floor","stage","substage","request","complete","count","input_hash"})out<<','<<side<<'_'<<name;
            for(unsigned i=0;i<14;++i)out<<','<<side<<"_output"<<i;
        }
        out<<'\n'<<std::fixed<<std::setprecision(6);
        for(const auto& e:wall_lifecycle_events)if(e.ready.load(std::memory_order_acquire)) {
            out<<e.present<<','<<e.wall_manager<<','<<e.start<<','<<e.wall_ms<<','<<e.cpu_ms<<','<<e.cycles<<','<<e.result;
            for(const auto* f:{&e.before,&e.after}) {
                out<<','<<f->valid<<','<<f->renderer<<','<<f->lot<<','<<f->input_begin<<','<<f->input_end<<','<<f->wall_authority<<','<<f->floor<<','<<f->stage<<','<<f->substage<<','<<f->request<<','<<f->complete<<','<<f->count<<','<<f->input_hash;
                for(const auto value:f->outputs)out<<','<<value;
            }
            out<<'\n';
        }
    } catch(...) {}
}
