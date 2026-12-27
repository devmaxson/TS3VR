// D-0132 reverse handoff: an actual new Stock focus owns its original flight.
// Only that finite event moves the VR logical centre. No Source/ActiveLot write.
bool stock_focus_context_enabled(){
    static const bool enabled=[](){wchar_t v[4]{};return !GetEnvironmentVariableW(
        L"TS3VR_FIX_STOCK_FOCUS_CONTEXT",v,4)||v[0]!=L'0';}();return enabled;
}
struct StockFocusContext {
    void* controller=nullptr;
    uint64_t sequence=0,generation=0,last_present=~uint64_t{};
    ULONGLONG tick=0,motion_tick=0;
    SimsVector3 last_position{};
    unsigned stable=0;
    bool portrait=false;
    UiVec back{},physical{};
};
std::mutex stock_focus_context_mutex;
StockFocusContext stock_focus_context;
uint64_t stock_focus_sequence=0;
void cancel_stock_focus_context(){
    std::lock_guard<std::mutex> lock(stock_focus_context_mutex);stock_focus_context={};
}
bool suppress_automatic_stock_focus(){
    return god_construction_active.load() || GetTickCount64()<god_mode_guard_until.load() ||
           sim_grip_holds(0) || sim_grip_holds(1);
}
void begin_stock_focus_context(void* controller){
    if(!stock_focus_context_enabled()||god_stock_context_dispatch_active||suppress_automatic_stock_focus()||
       stock_world_presentation()!=StockWorldPresentation::InWorld||
       !stereo_spatial_gameplay_latched||!god_navigation_ready||
       stock_camera_controller_mode_guard()!=0||stock_camera_map_view_state()!=0)return;
    ULONGLONG motion=0;
    UiVec back{},physical{};
    {std::lock_guard<std::mutex> lock(god_navigation_mutex);
     if(!god_navigation_anchor_valid||god_navigation.owner>=0||god_navigation.second>=0)return;
     motion=god_stock_context_motion_tick;back=god_navigation.physical_back;
     physical=god_navigation.physical_offset;}
    std::lock_guard<std::mutex> lock(stock_focus_context_mutex);
    stock_focus_context={controller,++stock_focus_sequence,openxr_session_get_reference_space_generation(),~uint64_t{},GetTickCount64(),motion};
    stock_focus_context.portrait=stock_focus_context.tick<god_portrait_until.load();
    stock_focus_context.back=back;
    stock_focus_context.physical=physical;
    // A previous grip no longer owns the target once an explicit
    // request has arrived. Cancel only that gesture's pending handoff.
    {
        std::lock_guard<std::mutex> guard(god_navigation_mutex);
        if(motion==god_stock_context_motion_tick)god_stock_context_pending=false;
    }
    if(stock_focus_sequence<=64)Log::instance().write("stock-focus-context",
        "begin sequence="+std::to_string(stock_focus_sequence)+" original-controller-request; own-God-dispatch=false; preserve original interpolation");
}
// The callback's controller is never retained as an owned resource. Re-resolve
// its original owner before reading the exact three existing interpolators.
bool stock_focus_lerp_state(void* expected,bool& active){
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto root=*reinterpret_cast<uintptr_t*>(base+0xDE9400);
        if(root<0x10000)return false;
        const auto manager=*reinterpret_cast<uintptr_t*>(root+0x14);
        if(manager<0x10000)return false;
        const auto controller=*reinterpret_cast<uintptr_t*>(manager+0x8C);
        if(controller!=reinterpret_cast<uintptr_t>(expected)||controller<0x10000||
           *reinterpret_cast<uintptr_t*>(controller)!=base+0xC45CF8)return false;
        active=false;
        const unsigned offsets[]{0x570,0x5F0,0x6B0};
        const uintptr_t tables[]{base+0xC44B34,base+0xC44BB8,base+0xC44B70};
        const float epsilon=*reinterpret_cast<const float*>(base+0xC44B0C);
        for(unsigned i=0;i<3;++i){
            const auto object=controller+offsets[i];
            if(*reinterpret_cast<uintptr_t*>(object)!=tables[i])return false;
            const float elapsed=*reinterpret_cast<const float*>(object+0x70);
            const float duration=*reinterpret_cast<const float*>(object+0x74);
            // Exact original IsActive at963DA0, including inactive NaN cases.
            active=active||(duration>elapsed+epsilon);
        }
        return *reinterpret_cast<uintptr_t*>(manager+0x8C)==controller;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void update_stock_focus_context(const SimsCameraTransform& source){
    if(!stock_focus_context_enabled())return;
    std::lock_guard<std::mutex> focus_lock(stock_focus_context_mutex);
    auto& event=stock_focus_context;if(!event.tick)return;
    const auto now=GetTickCount64();
    if(suppress_automatic_stock_focus()||now-event.tick>60000||
       stock_camera_controller_mode_guard()!=0||stock_camera_map_view_state()!=0){event={};return;}
    bool interpolating=false;
    if(!stock_focus_lerp_state(event.controller,interpolating)){event={};return;}
    for(unsigned i=0;i<3;++i)if(!std::isfinite(source.value[3][i])){event={};return;}
    SimsVector3 position{},target{};const bool have_target=read_stock_camera(position,target);
    std::lock_guard<std::mutex> navigation_lock(god_navigation_mutex);
    // A subsequent real world-grab takes authority; do not fight its movement.
    if(!god_navigation_anchor_valid||god_navigation.owner>=0||god_navigation.second>=0||
       event.motion_tick!=god_stock_context_motion_tick){event={};return;}
    // This event belongs to the original world controller, not an XR pose.
    // Recenter rebases the physical head below; it must not abandon a still
    // running original focus halfway through its trajectory. Revalidate the
    // controller and manual authority above before adopting the new epoch.
    const auto generation=openxr_session_get_reference_space_generation();
    if(event.generation!=generation){
        event.generation=generation;event.stable=0;event.last_present=~uint64_t{};
        event.back=god_navigation.physical_back;
        event.physical=god_navigation.physical_offset;
        if(event.sequence<=64)Log::instance().write("stock-focus-context",
            "rebase sequence="+std::to_string(event.sequence)+" reference-generation="+
            std::to_string(generation)+" same-original-controller; manual-authority-clear");
    }
    UiVec offset{};
    // A native focus can also arrive without a portrait click. Translate
    // its original orbit once using the pose at the request. Leaving the
    // head free to move during the flight preserves positional tracking.
    UiVec local=god_navigation.offset;
    UiVec adjust{};
    if(have_target){
        const UiVec delta{target.x-position.x,target.y-position.y,target.z-position.z};
        const auto axis=[](unsigned row,UiVec d){
            const auto* a=god_navigation_anchor.value[row];
            return a[0]*d.x+a[1]*d.y+a[2]*d.z;
        };
        const UiVec direction{axis(0,delta),delta.y,axis(2,delta)};
        const auto focus=god_focus_placement(event.back,direction,event.physical);
        adjust=direction-focus.target_from_eye;
        const float u=std::min(1.f,float(now-event.tick)/(event.portrait?300.f:150.f));
        local=local-focus.anchor_delta*(u*u*(3.f-2.f*u));
    }
    offset.x=local.x*god_navigation_anchor.value[0][0]+local.y*god_navigation_anchor.value[1][0]+local.z*god_navigation_anchor.value[2][0];
    offset.y=local.x*god_navigation_anchor.value[0][1]+local.y*god_navigation_anchor.value[1][1]+local.z*god_navigation_anchor.value[2][1];
    offset.z=local.x*god_navigation_anchor.value[0][2]+local.y*god_navigation_anchor.value[1][2]+local.z*god_navigation_anchor.value[2][2];
    god_navigation_anchor.value[3][0]=source.value[3][0]-offset.x;
    god_navigation_anchor.value[3][1]=source.value[3][1]-offset.y;
    god_navigation_anchor.value[3][2]=source.value[3][2]-offset.z;
    // HMD-relative pose, navigation rotation and scale remain unchanged.
    if(event.last_present!=presents.load()){
        const float dx=event.last_position.x-source.value[3][0],dy=event.last_position.y-source.value[3][1],dz=event.last_position.z-source.value[3][2];
        event.stable=!interpolating&&dx*dx+dy*dy+dz*dz<.000001f?event.stable+1:0;
        event.last_position={source.value[3][0],source.value[3][1],source.value[3][2]};event.last_present=presents.load();
    }
    if(event.stable>=3&&now-event.tick>=(event.portrait?300u:150u)){
        if(have_target){
            const UiVec d{target.x-position.x,target.y-position.y,target.z-position.z};
            UiVec local_target{d.x*god_navigation_anchor.value[0][0]+d.y*god_navigation_anchor.value[0][1]+d.z*god_navigation_anchor.value[0][2],d.y,
                d.x*god_navigation_anchor.value[2][0]+d.y*god_navigation_anchor.value[2][1]+d.z*god_navigation_anchor.value[2][2]};
            god_stock_target_offset=god_rotate(-god_navigation.yaw,local_target-adjust);
        }
        god_lod_interest_local_valid=false;
        if(event.sequence<=64){std::ostringstream line;line<<"complete sequence="<<event.sequence<<" portrait="<<event.portrait<<" delta="<<adjust.x<<","<<adjust.z<<" source="<<source.value[3][0]<<','<<source.value[3][1]<<','<<source.value[3][2]<<" unchanged-yaw="<<god_navigation.yaw<<" scale="<<god_navigation.scale<<" stock-interpolators-idle=true no-Stock-write";Log::instance().write("stock-focus-context",line.str());}
        event={};
    }
}
