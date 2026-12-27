// Optional original nested-composition completion continuation. This is separate
// from the parent service candidate; original task methods own every ready bit.
bool texture_nested_requested(){static const bool enabled=[] {wchar_t v[4]{};return (v[0]=L'1', v[1]=0, DWORD(1))>0&&v[0]==L'1';}();return enabled;}
using TextureNestedStepFn=void(__thiscall*)(void*,bool);
TextureNestedStepFn texture_nested_step_original=nullptr;
std::atomic<uint64_t> texture_nested_completions{0},texture_nested_attempts{0};
bool texture_nested_installed=false;
// Only inspect the concrete child/task classes witnessed in the original
// callback chain. Optional diagnosis must fail open on an unknown lifetime.
void* completed_nested_texture_task(void* child) noexcept {
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto p=reinterpret_cast<uintptr_t>(child);
        if(*reinterpret_cast<const uintptr_t*>(p)!=base+0xBE63E8)return nullptr;
        auto* task=*reinterpret_cast<void* const*>(p+0x28);
        if(!task||*reinterpret_cast<const uintptr_t*>(task)!=base+0xBE659C)return nullptr;
        const auto ready=reinterpret_cast<bool(__thiscall*)(void*)>(base+0x1F7490);
        return ready(task)?task:nullptr;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return nullptr;}
}
void __fastcall progress_nested_texture_step(void* child,void*,bool blocking){
    texture_nested_step_original(child,blocking);
    auto* context=texture_progress_current;
    if(!context||blocking)return;
    const auto elapsed=frame_metric_clock()-context->began;
    const auto count=texture_progress_accounting_requested()?context->nested_progressed:context->progressed;
    if(count>=4||elapsed>=4.0){
        if(texture_progress_accounting_diagnostic()&&count>=4&&elapsed<4.0){
            const auto ready=reinterpret_cast<bool(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1F7630);
            if(!ready(child)){auto* nested=completed_nested_texture_task(child);if(nested)observe_texture_progress_limit(2,child,nested,context,elapsed,frame_metric_clock()-context->began);}
        }
        return;
    }
    const auto parent_ready=reinterpret_cast<bool(__thiscall*)(void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x1F7630);
    if(parent_ready(child)||!completed_nested_texture_task(child))return;
    ++texture_nested_attempts;
    // Nested work already reports complete. Re-enter only the SAME original
    // nonblocking child method; it owns dependency checks and parent completion.
    texture_nested_step_original(child,false);
    if(parent_ready(child)){
        ++context->nested_progressed;
        // Root input progress and original nested-child completion are distinct
        // operations. Each retains its existing four-event bound and the SAME
        // 4ms headroom inside the unchanged original 5ms service. Queue order,
        // binding, readiness and resource publication stay entirely Stock-owned.
        if(!texture_progress_accounting_requested())++context->progressed;
        ++texture_nested_completions;
    }
}
void install_texture_nested_candidate(){
    if(!texture_nested_requested())return;
    if(!texture_progress_requested()||texture_progress_installed!=3){Log::instance().write("texture-nested-progress","refused: exact parent service candidate required; original untouched");return;}
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto** slot=reinterpret_cast<void**>(base+0xBE63E8+0x18);
    if(*slot!=base+0x1FB9F0){Log::instance().write("texture-nested-progress","refused: exact original concrete child dispatch mismatch; untouched");return;}
    DWORD old=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_EXECUTE_READWRITE,&old))return;
    texture_nested_step_original=reinterpret_cast<TextureNestedStepFn>(*slot);
    *slot=reinterpret_cast<void*>(&progress_nested_texture_step);
    DWORD ignored=0;VirtualProtect(slot,sizeof(void*),old,&ignored);
    texture_nested_installed=true;
    Log::instance().write("texture-nested-progress","installed=1 concrete_child_only=1 actual_nested_ready_only=1 original_nonblocking_completion=1 shared_original_service_deadline=1 max_total_progress4 no_raw_state_write=1");
}
void seal_texture_nested_candidate() noexcept {
    if(!texture_nested_requested())return;static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
    try{Log::instance().write("texture-nested-progress","installed="+std::to_string(texture_nested_installed)+" observed_attempts="+std::to_string(texture_nested_attempts.load())+" actual_original_parent_completions="+std::to_string(texture_nested_completions.load()));}catch(...){}
}
