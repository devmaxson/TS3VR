// Opt-in VR experiment: retain the Original incremental builder and its true
// completion test, but shorten ONLY its default20ms slice. Current48 captures
// show repeated20ms stage0/6 bursts and real per-frame compositor backpressure.
// No selector, job, readiness, resource or stage field is written here.
bool world_build_budget_requested() {
    static const bool enabled=[] {
        wchar_t value[4]{};
        return DWORD(0)>0&&value[0]==L'1';
    }();
    return enabled;
}
std::atomic<bool> world_build_budget_installed{false};
volatile LONG* world_build_budget_literal=nullptr;
bool world_build_budget_signature(const unsigned char* base) noexcept {
    // These are the three exact stores into the SAME local elapsed-time
    // budget at AEA6AC/D0/E9. AEB109..126 compares the mode4 elapsed timer
    // against this local; its normal yield and all readiness tests stay intact.
    static const unsigned char normal[]{0xc7,0x44,0x24,0x14,0x14,0,0,0};
    static const unsigned char higher[]{0xc7,0x44,0x24,0x14,0x23,0,0,0};
    static const unsigned char loading[]{0xc7,0x44,0x24,0x14,0xd0,7,0,0};
    __try {
        return base&&std::memcmp(base+0x6ea6ac,normal,sizeof(normal))==0&&
            std::memcmp(base+0x6ea6d0,higher,sizeof(higher))==0&&
            std::memcmp(base+0x6ea6e9,loading,sizeof(loading))==0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
void install_world_build_budget_candidate() {
    if(!world_build_budget_requested())return;
    static std::atomic<bool> attempted{false};
    if(attempted.exchange(true))return;
    if(!stereo_world_replay||!stock_eye_render_candidate||world_request_flat_control()) {
        Log::instance().write("world-build-budget","refused: full Stock VR consumer required; Original unchanged");return;
    }
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if(!world_build_budget_signature(base)) {
        Log::instance().write("world-build-budget","refused: exact Original20/35/2000 local-budget signatures differ; untouched");return;
    }
    auto* instruction=base+0x6ea6ac;
    auto* literal=reinterpret_cast<volatile LONG*>(instruction+4);
    if(reinterpret_cast<uintptr_t>(literal)%alignof(LONG))return;
    DWORD protection=0;
    if(!VirtualProtect(instruction,8,PAGE_EXECUTE_READWRITE,&protection))return;
    const bool applied=InterlockedCompareExchange(literal,8,20)==20;
    if(applied)FlushInstructionCache(GetCurrentProcess(),instruction,8);
    DWORD ignored=0;
    if(!VirtualProtect(instruction,8,protection,&ignored)) {
        if(applied){InterlockedCompareExchange(literal,20,8);FlushInstructionCache(GetCurrentProcess(),instruction,8);}
        VirtualProtect(instruction,8,protection,&ignored);
        Log::instance().write("world-build-budget","refused: protection restoration failed; Original20 restored where owned");return;
    }
    if(!applied) {
        Log::instance().write("world-build-budget","refused: Original literal changed during admission; no overwrite");return;
    }
    world_build_budget_literal=literal;
    world_build_budget_installed.store(true,std::memory_order_release);
    Log::instance().write("world-build-budget","installed=1 default_ms=20->8 higher_branch_ms=35 manager_1b4_zero_ms=2000 original_timer_loop_yield_readiness_unchanged=1 original_queue_order_cap_unchanged=1 optional_profiler_independent=1");
}
void seal_world_build_budget_candidate() noexcept {
    if(!world_build_budget_installed.exchange(false,std::memory_order_acq_rel))return;
    try {
        auto* literal=world_build_budget_literal;
        DWORD protection=0;
        if(!literal||!VirtualProtect(const_cast<LONG*>(literal),sizeof(LONG),PAGE_EXECUTE_READWRITE,&protection)) {
            Log::instance().write("world-build-budget","shutdown_restore=failed original process teardown continues");return;
        }
        const LONG previous=InterlockedCompareExchange(literal,20,8);
        FlushInstructionCache(GetCurrentProcess(),const_cast<LONG*>(literal),sizeof(LONG));
        DWORD ignored=0;const bool protected_again=VirtualProtect(const_cast<LONG*>(literal),sizeof(LONG),protection,&ignored)!=FALSE;
        Log::instance().write("world-build-budget","shutdown_restore="+std::to_string(previous==8&&protected_again)+" observed_previous_ms="+std::to_string(previous)+" no_unowned_literal_overwrite=1");
    } catch(...) {}
}
