// Align the existing selector's camera-Lot query with the same HMD interest
// already used by D-0093's normal-state distance/rank. The Original query and
// classifier choose the real Lot/state; no state, cap or readiness is forced.
using SelectorCameraLotQueryFn=void*(__thiscall*)(void*,float,float);
SelectorCameraLotQueryFn selector_camera_lot_original=nullptr;
std::atomic<uint64_t> selector_camera_lot_calls{0},selector_camera_lot_mapped{0},selector_camera_lot_unavailable{0};
bool selector_camera_lot_context_requested() {
    static const bool enabled=[] {
        wchar_t value[4]{};
        return DWORD(0)>0&&value[0]==L'1';
    }();
    return enabled;
}
void* __fastcall selector_camera_lot_query(void* grid,void*,float stock_x,float stock_z) {
    ++selector_camera_lot_calls;
    float x=stock_x,z=stock_z;bool mapped=false;
    try {
        if(stereo_world_replay&&stock_eye_render_candidate&&stock_hmd_view_admission_candidate&&
           stereo_spatial_gameplay_latched&&stereo_reference_pose_valid&&
           stereo_reference_space_generation==openxr_session_get_reference_space_generation()&&
           (!god_navigation_enabled()||god_navigation_ready.load())) {
            void* camera=resolve_stock_world_camera();
            OpenXREyeRenderView views[2]{};SimsCameraTransform stock{};SimsVector4 interest{};
            if(camera&&openxr_session_get_latest_views(views)&&read_stock_render_transform(camera,stock)&&
               build_stock_hmd_lot_interest(camera,stock,views,interest)) {
                x=interest.x;z=interest.z;mapped=true;
            }
        }
    } catch(...) {mapped=false;}
    if(mapped) {
        const auto count=++selector_camera_lot_mapped;
        try {if(count<=4)Log::instance().write("selector-camera-lot","mapped_original_query stock_xz="+
            std::to_string(stock_x)+","+std::to_string(stock_z)+" hmd_xz="+
            std::to_string(x)+","+std::to_string(z)+" original_queries=1 classifier_state_untouched=1");}catch(...){}
    } else {++selector_camera_lot_unavailable;x=stock_x;z=stock_z;}
    // Exactly the one Original call, with the same grid and two float arguments.
    // Its actual cell/lot result is consumed by the unchanged C6C529..C6C59A.
    return selector_camera_lot_original(grid,x,z);
}
bool selector_camera_lot_signatures(const unsigned char* base) noexcept {
    static const unsigned char call[]{0xe8,0x87,0x1c,0x01,0};
    static const unsigned char classify[]{0x3b,0x7c,0x24,0x30,0x75,0x07,0xbe,4,0,0,0,0xeb,0x16,
        0x3b,0x7c,0x24,0x3c,0x75,0x07,0xbe,3,0,0,0,0xeb,9,0x8b,0xcf,0xe8,0xd8,0x52,0xe4,0xff,0x8b,0xf0};
    static const unsigned char state[]{0x8b,0x81,0xc4,0,0,0,0xc3};
    static const unsigned char query[]{0x83,0xec,8,0x53,0x55,0x8b,0xe9,0x80,0xbd,0xb0,0,0,0,0,0x56,0x57};
    __try {
        return base&&std::memcmp(base+0x86c524,call,sizeof(call))==0&&
            std::memcmp(base+0x86c577,classify,sizeof(classify))==0&&
            std::memcmp(base+0x6b1870,state,sizeof(state))==0&&
            std::memcmp(base+0x87e1b0,query,sizeof(query))==0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
void install_selector_camera_lot_context_candidate() {
    if(!selector_camera_lot_context_requested())return;
    static std::atomic<bool> attempted{false};if(attempted.exchange(true))return;
    if(!stereo_world_replay||!stock_eye_render_candidate||!stock_hmd_view_admission_candidate||world_request_flat_control()) {
        Log::instance().write("selector-camera-lot","refused: current single-selector Stock VR consumer required; Original unchanged");return;
    }
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if(!selector_camera_lot_signatures(base)) {
        Log::instance().write("selector-camera-lot","refused: exact call/query/active-camera-classifier/state-getter signatures differ; untouched");return;
    }
    auto* call=base+0x86c524;
    const int64_t delta=static_cast<int64_t>(reinterpret_cast<uintptr_t>(&selector_camera_lot_query))-
        static_cast<int64_t>(reinterpret_cast<uintptr_t>(call+5));
    if(delta<std::numeric_limits<int32_t>::min()||delta>std::numeric_limits<int32_t>::max())return;
    int32_t before=0;std::memcpy(&before,call+1,sizeof(before));const auto replacement=static_cast<int32_t>(delta);
    selector_camera_lot_original=reinterpret_cast<SelectorCameraLotQueryFn>(base+0x87e1b0);
    DWORD protection=0;if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&protection))return;
    std::memcpy(call+1,&replacement,sizeof(replacement));FlushInstructionCache(GetCurrentProcess(),call,5);
    DWORD ignored=0;
    if(!VirtualProtect(call,5,protection,&ignored)) {
        std::memcpy(call+1,&before,sizeof(before));FlushInstructionCache(GetCurrentProcess(),call,5);
        VirtualProtect(call,5,protection,&ignored);
        Log::instance().write("selector-camera-lot","refused: page protection restoration failed; Original call restored");return;
    }
    Log::instance().write("selector-camera-lot","installed=1 call_rva=0x86c524 query_rva=0x87e1b0 single_original_query=1 original_classifier=1 cap_radius_motion_budget_readiness_unchanged=1 source_camera_unwritten=1 optional_profiler_independent=1");
}
void seal_selector_camera_lot_context() noexcept {
    if(!selector_camera_lot_context_requested())return;
    static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
    try {Log::instance().write("selector-camera-lot","sealed calls="+std::to_string(selector_camera_lot_calls.load())+
        " mapped="+std::to_string(selector_camera_lot_mapped.load())+" unavailable_original="+
        std::to_string(selector_camera_lot_unavailable.load())+" original_query_count_per_call=1 no_resource_reference_retained=1");}catch(...){}
}
