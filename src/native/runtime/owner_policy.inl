// The validated Vulkan device belongs to the renderer thread. Window toggles
// are available only inside the existing private test environment fixture.
namespace owner_inputs {
bool enabled{};
uint64_t pageChecks{},pageRejects{},skippedWork{},eyeChecks{},eyeRejects{},eyeUses{};
unsigned lastWindow{};
bool requested() {
    static const bool optedIn=[] {
        wchar_t value[3]{};
        return GetEnvironmentVariableW(L"TS3VR_VULKAN_OWNER_INPUTS",value,3)==1 && value[0]==L'1';
    }();
    return optedIn;
}
void update(uint64_t present) {
    if(!requested())return;
    const bool study=frame_study::configured();
    static bool reported=false;
    if(!reported && upload_transport::activity.matches==64){
        reported=true;Log::instance().write("vulkan-upload","64 original locked byte ranges match; resource-owned CPU read policy active");
    }
    const bool owned=openxr_study_owns_device(active_d3d9_device) && !openxr_private_quit_in_progress();
    enabled=owned && (!study || idle_textures::componentStudy() || !frame_study::window || frame_study::mode==2);
    group_filter::transition(owned && stereo_spatial_gameplay_latched,frame_study::window);
    idle_textures::tick(owned && stereo_spatial_gameplay_latched && god_navigation_ready &&
        stock_camera_controller_mode_guard()==0 && stock_camera_map_view_state()==0,frame_study::window);
    upload_transport::stream=enabled && upload_transport::requested() && (!study || !frame_study::window || frame_study::mode==2);
}
bool pageAudit(){return pageChecks<512;}
}

