// Candidate for the observed ready-after-poll head-of-line frame delay.
// One original service invocation keeps its original deadline and queue order.
// Only original resource methods produce readiness; no state or fence writes.
bool texture_progress_requested(){static const bool enabled=[] {wchar_t v[4]{};return (v[0]=L'1', v[1]=0, DWORD(1))>0&&v[0]==L'1';}();return enabled;}
bool texture_progress_accounting_requested(){static const bool enabled=[] {wchar_t v[4]{};return (v[0]=L'0', v[1]=0, DWORD(1))>0&&v[0]==L'1';}();return window_support_active()&&enabled;}
bool texture_progress_accounting_diagnostic(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return window_support_active()&&enabled;}
bool texture_resolved_child_recheck_requested(){static const bool enabled=[] {wchar_t v[4]{};return (v[0]=L'0', v[1]=0, DWORD(1))>0&&v[0]==L'1';}();return enabled;}
struct TextureProgressContext {double began=0;unsigned progressed=0,nested_progressed=0;void* already_stepped=nullptr;void* cap_blocked_task=nullptr;double cap_before_ms=0;void* owner=nullptr;void* tail_seen[2]{};unsigned tail_seen_count=0;bool tail_active=false;};
void progress_bound_nested_children(void* current_root,TextureProgressContext& context);
struct TextureProgressLimitObservation {uint64_t tick=0,present=0;uintptr_t task=0,nested=0;double before_ms=0,after_ms=0;unsigned kind=0,root_or_shared_progress=0,nested_progress=0;uintptr_t created=0,blocking_root=0;};
std::array<TextureProgressLimitObservation,8192> texture_progress_limit_observations{};
std::array<std::atomic<bool>,8192> texture_progress_limit_published{};
std::atomic<unsigned> texture_progress_limit_count{0};
void observe_texture_progress_limit(unsigned kind,void* task,void* nested,TextureProgressContext* context,double before_ms,double after_ms,void* created=nullptr,void* blocking_root=nullptr){
    if(!texture_progress_accounting_diagnostic()||!context)return;
    const auto index=texture_progress_limit_count.fetch_add(1);
    if(index>=texture_progress_limit_observations.size())return;
    texture_progress_limit_observations[index]={GetTickCount64(),presents.load(),reinterpret_cast<uintptr_t>(task),reinterpret_cast<uintptr_t>(nested),before_ms,after_ms,kind,context->progressed,context->nested_progressed,reinterpret_cast<uintptr_t>(created),reinterpret_cast<uintptr_t>(blocking_root)};
    texture_progress_limit_published[index].store(true,std::memory_order_release);
}
// Exact original 5F7E90(false) leaf contract, not a fabricated readiness test.
// Only inspect children still owned by the currently called, already-bound
// original root. A resolved OR failed promise permits the original leaf method
// to retire its pending bit; neither implies a successful asset/GPU output.
void* resolved_original_texture_leaf(void* task) noexcept {
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto p=reinterpret_cast<uintptr_t>(task);
        if(*reinterpret_cast<const uintptr_t*>(p)!=base+0xBE659C)return nullptr;
        const auto first=*reinterpret_cast<const uintptr_t*>(p+0x24);
        const auto last=*reinterpret_cast<const uintptr_t*>(p+0x28);
        if(last<first||(last-first)%sizeof(uintptr_t)||(last-first)>128*sizeof(uintptr_t))return nullptr;
        for(auto at=first;at<last;at+=sizeof(uintptr_t)){
            const auto child=*reinterpret_cast<const uintptr_t*>(at);
            if(!child)continue;
            const auto table=*reinterpret_cast<const uintptr_t*>(child);
            if(table!=base+0xBE62D0&&table!=base+0xBE3588)continue;
            if(*reinterpret_cast<const uintptr_t*>(table+0x18)!=base+0x1F7E90||
               *reinterpret_cast<const uintptr_t*>(table+0x1C)!=base+0x1F7630)continue;
            if(*reinterpret_cast<const unsigned char*>(child+0xA)&0x80)continue;
            if(*reinterpret_cast<const uintptr_t*>(child+0x38)&1)continue;
            if(*reinterpret_cast<const uintptr_t*>(child+0x40)||
               *reinterpret_cast<const uintptr_t*>(child+0x3C)||
               !(*reinterpret_cast<const uintptr_t*>(child+0x34)&1))return reinterpret_cast<void*>(child);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return nullptr;
}
thread_local TextureProgressContext* texture_progress_current=nullptr;
using TextureProgressServiceFn=void(__thiscall*)(void*);
TextureProgressServiceFn texture_progress_service_original=nullptr;
std::atomic<uint64_t> texture_progress_polls{0},texture_progress_ready{0},texture_progress_fallback_skips{0},texture_progress_budget_deferrals{0};
unsigned texture_progress_installed=0;
void __fastcall progress_texture_service(void* self,void*) {
    if(!stereo_spatial_gameplay_latched){texture_progress_service_original(self);return;}
    TextureProgressContext context{};context.began=frame_metric_clock();context.owner=self;
    struct Scope {TextureProgressContext* previous;Scope(TextureProgressContext* p):previous(texture_progress_current){texture_progress_current=p;}~Scope(){texture_progress_current=previous;}} scope(&context);
    texture_progress_service_original(self);
}
bool __fastcall progress_texture_readiness(void* task,void*) {
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto ready=reinterpret_cast<bool(__thiscall*)(void*)>(base+0x1F7490);
    const bool before=ready(task);auto* context=texture_progress_current;
    if(!context||before)return before;
    context->already_stepped=nullptr;
    // Retain headroom inside Stock's measured 5ms deadline. A bounded four
    // successful progressions also prevents a new unlimited same-frame pump.
    const auto elapsed=frame_metric_clock()-context->began;
    if(context->progressed>=4||elapsed>=4.0){
        if(texture_progress_accounting_diagnostic()&&context->progressed>=4&&elapsed<4.0){context->cap_blocked_task=task;context->cap_before_ms=elapsed;}
        return before;
    }
    reinterpret_cast<void(__thiscall*)(void*,bool)>(base+0x1F7D70)(task,false);
    ++texture_progress_polls;context->already_stepped=task;
    bool after=ready(task);
    if(!after&&(texture_progress_accounting_diagnostic()||texture_resolved_child_recheck_requested())){
        auto* resolved=resolved_original_texture_leaf(task);
        if(resolved){
            const auto before_recheck=frame_metric_clock()-context->began;
            observe_texture_progress_limit(3,task,resolved,context,before_recheck,before_recheck);
            // One evidence-gated original recheck only. Keep the SAME shared
            // progress entry gate, queue order and original service deadline.
            // Pending/unknown leaves do not authorize blind extra task pumps.
            if(texture_resolved_child_recheck_requested()&&context->progressed<4&&before_recheck<4.0){
                reinterpret_cast<void(__thiscall*)(void*,bool)>(base+0x1F7D70)(task,false);
                ++texture_progress_polls;after=ready(task);
                observe_texture_progress_limit(after?5:6,task,resolved,context,before_recheck,frame_metric_clock()-context->began);
            }
        }
    }
    if(!after){progress_bound_nested_children(task,*context);return before;}
    if(frame_metric_clock()-context->began>=4.0){++texture_progress_budget_deferrals;return before;}
    context->already_stepped=nullptr;++context->progressed;++texture_progress_ready;
    return after;
}
void __fastcall progress_texture_fallback(void* task,void*,bool blocking) {
    auto* context=texture_progress_current;
    if(context&&!blocking&&context->already_stepped==task){context->already_stepped=nullptr;++texture_progress_fallback_skips;return;}
    reinterpret_cast<void(__thiscall*)(void*,bool)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1F7D70)(task,blocking);
    if(context&&!blocking&&context->cap_blocked_task==task){
        context->cap_blocked_task=nullptr;
        // The caller still owns its original task reference here. This exact
        // original getter reads input-ready byte96; it does NOT mean GPU output
        // or a material is finished. Observation never changes the return path.
        const auto ready=reinterpret_cast<bool(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1F7490);
        if(ready(task))observe_texture_progress_limit(1,task,nullptr,context,context->cap_before_ms,frame_metric_clock()-context->began);
    }
}
void install_texture_progress_candidate(){
    if(!texture_progress_requested())return;
    if(!stereo_world_replay||!stock_eye_render_candidate){Log::instance().write("texture-progress","candidate refused: full Stock VR consumer required; original untouched");return;}
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* service=base+0x2CE0E3;auto* ready=base+0x2CD471;auto* fallback=base+0x2CD5DE;
    auto target=[](unsigned char* p)->unsigned char* {return p[0]==0xe8?p+5+*reinterpret_cast<const int32_t*>(p+1):nullptr;};
    auto* original=target(service);
    const bool observed=texture_service_installed==3&&original==reinterpret_cast<unsigned char*>(&observe_texture_service);
    if((original!=base+0x2CD380&&!observed)||target(ready)!=base+0x1F7490||target(fallback)!=base+0x1F7D70){Log::instance().write("texture-progress","candidate refused: exact original service/readiness/poll target mismatch; untouched");return;}
    texture_progress_service_original=reinterpret_cast<TextureProgressServiceFn>(original);
    struct Site{unsigned char* call;void* hook;};const Site sites[]{{service,reinterpret_cast<void*>(&progress_texture_service)},{ready,reinterpret_cast<void*>(&progress_texture_readiness)},{fallback,reinterpret_cast<void*>(&progress_texture_fallback)}};
    for(const auto& s:sites){DWORD old=0;if(!VirtualProtect(s.call,5,PAGE_EXECUTE_READWRITE,&old))continue;*reinterpret_cast<int32_t*>(s.call+1)=int32_t(static_cast<unsigned char*>(s.hook)-(s.call+5));DWORD ignored=0;VirtualProtect(s.call,5,old,&ignored);FlushInstructionCache(GetCurrentProcess(),s.call,5);++texture_progress_installed;}
    Log::instance().write("texture-progress","candidate installed="+std::to_string(texture_progress_installed)+"/3 exact_original_ready_only=1 duplicate_poll_suppressed=1 same_original_service_and_deadline=1 max_progress4 headroom_ms1 no_raw_state_write=1");
}
void seal_texture_progress_candidate() noexcept {
    if(!texture_progress_requested())return;static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
    try {Log::instance().write("texture-progress","observed polls="+std::to_string(texture_progress_polls.load())+" actual_ready_progress="+std::to_string(texture_progress_ready.load())+" original_fallback_already_performed="+std::to_string(texture_progress_fallback_skips.load())+" budget_deferred="+std::to_string(texture_progress_budget_deferrals.load())+" separate_root_nested_accounting="+std::to_string(texture_progress_accounting_requested()));
        if(texture_progress_accounting_diagnostic()){
            wchar_t dir[32768]{};const auto length=DWORD(0);
            if(length&&length<32768){std::ofstream output(std::filesystem::path(dir)/"texture-progress-limits.tsv");
                const auto total=texture_progress_limit_count.load();const auto count=(std::min)(size_t(total),texture_progress_limit_observations.size());
                size_t published=0;for(size_t i=0;i<count;++i)published+=texture_progress_limit_published[i].load(std::memory_order_acquire)?1:0;
                output<<"# captured="<<published<<" reserved="<<count<<" overflow="<<(total-count)<<" separate="<<texture_progress_accounting_requested()<<" resolved_leaf_recheck="<<texture_resolved_child_recheck_requested()<<" input_ready_is_not_output_complete=1 kind3_resolved_or_failed_plain_leaf_after_original_poll=1 kind5_recheck_input_ready=1 kind6_recheck_still_pending=1\n";
                output<<"tick\tpresent\tkind\ttask\tnested\troot_or_shared_progress\tnested_progress\tbefore_ms\tafter_ms\tcreated\tblocking_root\n";
                for(size_t i=0;i<count;++i)if(texture_progress_limit_published[i].load(std::memory_order_acquire)){const auto& row=texture_progress_limit_observations[i];output<<row.tick<<'\t'<<row.present<<'\t'<<row.kind<<'\t'<<std::hex<<row.task<<'\t'<<row.nested<<std::dec<<'\t'<<row.root_or_shared_progress<<'\t'<<row.nested_progress<<'\t'<<row.before_ms<<'\t'<<row.after_ms<<'\t'<<std::hex<<row.created<<'\t'<<row.blocking_root<<std::dec<<'\n';}
            }
        }
    }catch(...){}
}
