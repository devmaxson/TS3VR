// Private test control through the registered original Camera API. Never a
// production camera policy. Presentation queues the request; the existing
// owned Stock UI event seam executes it on the same domain as God context.
bool private_camera_lerp_control_requested() {
    static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
    return enabled&&window_support_active();
}
struct PrivateCameraLerpRequest {SimsVector3 position{},target{};std::string id;uint64_t generation=0;ULONGLONG tick=0;};
std::mutex private_camera_lerp_mutex;
PrivateCameraLerpRequest private_camera_lerp_request{};
// FlatControl deliberately never draws the hand overlay which normally records
// the render thread. Only this private control uses the genuine Present caller.
std::atomic<DWORD> private_camera_lerp_render_thread{0};
// Observation admission only: a genuine registered controller call after the
// private fixture's gameplay gate. Never substitutes a stereo/gameplay latch.
std::atomic<bool> private_camera_lerp_observation_armed{false};

bool queue_private_camera_lerp(const SimsVector3& position,const SimsVector3& target,const std::string& id) {
    if(!private_camera_lerp_control_requested()||id.empty()||id.size()>64)return false;
    std::lock_guard<std::mutex> guard(private_camera_lerp_mutex);
    if(private_camera_lerp_request.tick)return false;
    private_camera_lerp_request={position,target,id,openxr_session_get_reference_space_generation(),GetTickCount64()};
    return true;
}
void consume_private_camera_lerp_control() noexcept {
    if(!private_camera_lerp_control_requested())return;
    PrivateCameraLerpRequest request{};
    try {
        {
            std::lock_guard<std::mutex> guard(private_camera_lerp_mutex);
            request=private_camera_lerp_request;private_camera_lerp_request={};
        }
        if(!request.tick)return;
        const auto controller_guard=stock_camera_controller_mode_guard();
        const auto map=stock_camera_map_view_state();
        bool owner_clear=false;
        {std::lock_guard<std::mutex> guard(god_navigation_mutex);owner_clear=god_navigation.owner<0;}
        auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        constexpr unsigned char lerp_signature[]{0x55,0x8B,0xEC,0x83,0xE4,0xF0,0x83,0xEC,0x24};
        constexpr unsigned char finish_signature[]{0xE8,0x6B,0xD5,0x22,0x00,0x85,0xC0,0x74,0x2F};
        SimsVector3 old_position{},old_target{};
        const bool allowed=GetTickCount64()-request.tick<=2000&&
            request.generation==openxr_session_get_reference_space_generation()&&
            controller_guard==0&&map==0&&owner_clear&&!god_stock_context_pending&&base&&
            !memcmp(base+0x33D950,lerp_signature,sizeof(lerp_signature))&&
            !memcmp(base+0x33DE20,finish_signature,sizeof(finish_signature))&&
            read_stock_camera(old_position,old_target);
        if(allowed){
            // Registered ScriptCore bridge and managed metadata both establish
            // Vector3,Vector3,Single,Boolean; no controller-field writes.
            using Lerp=void(__cdecl*)(SimsVector3,SimsVector3,float,bool);
            reinterpret_cast<Lerp>(base+0x33D950)(request.position,request.target,.20f,false);
            reinterpret_cast<void(__cdecl*)()>(base+0x33DE20)();
            private_camera_lerp_observation_armed.store(true,std::memory_order_release);
        }
        if(!god_camera_reset_result_path.empty()){
            std::ofstream response(god_camera_reset_result_path,std::ios::out|std::ios::trunc);
            if(response)response<<request.id<<'\t'<<(allowed?1:0)<<'\t'<<controller_guard<<'\t'<<map<<'\n';
        }
        static unsigned logs=0;
        if(logs++<32)Log::instance().write("private-camera-lerp","id="+request.id+
            " original_api_invoked="+std::to_string(allowed)+" ui_thread="+std::to_string(GetCurrentThreadId())+
            " actual_render_pose_admission_separate=1 no_renderer_or_lot_writes=1");
    }catch(...){
        // Optional control cannot interrupt the original UI event or gameplay.
        // A missing response is a failed test, never an applied camera result.
    }
}
