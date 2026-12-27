// Stock 5887A0 tests foreground PROCESS and sleeps10 at5887C3 otherwise.
// HiddenWindow Human-HMD is intentionally not the foreground desktop process.
// Omit ONLY that one backoff after a fresh focused stereo XR frame. Preserve
// the original foreground predicate, every other Sleep call and inactive paths.
using StockBackgroundDelayFn=void(WINAPI*)(DWORD);
StockBackgroundDelayFn original_stock_background_delay=nullptr;
void WINAPI xr_stock_background_delay(DWORD milliseconds){
    static thread_local uint64_t consumed_sequence=0;
    OpenXRControllerSnapshot snapshot{};OpenXRInputSurface surface{};
    const bool owner=milliseconds==10&&
        GetCurrentThreadId()==native_ui_render_thread.load(std::memory_order_relaxed);
    const bool world=owner&&stereo_spatial_gameplay_latched&&stock_eye_render_candidate;
    const bool frontend=owner&&!stereo_spatial_gameplay_latched&&!presenting_stock_loading&&
        !frontend_last_loading&&stereo_world_replay;
    const bool eligible=(world||frontend)&&!stock_eye_render_active&&
        openxr_session_get_latest_controller_snapshot(&snapshot)&&
        snapshot.session_focused&&snapshot.sync_succeeded&&snapshot.sample_complete&&
        snapshot.sequence>consumed_sequence&&
        openxr_session_get_latest_input_surface(&surface)&&
        ((world&&surface.mode==OpenXRInputSurfaceMode::Projection)||
         (frontend&&surface.mode==OpenXRInputSurfaceMode::LocalQuad&&
          !surface.loading_screen&&openxr_session_recent_room_frame(snapshot)))&&
        snapshot.reference_space_generation==surface.reference_space_generation&&
        snapshot.reference_space_generation==openxr_session_get_reference_space_generation();
    if(eligible){
        consumed_sequence=snapshot.sequence;
        static bool logged=false;
        if(!logged){logged=true;Log::instance().write("xr-stock-background-delay","first exact Stock10ms backoff omitted after fresh focused stereo XR frame; foreground predicate and all other waits unchanged");}
        return;
    }
    if(original_stock_background_delay)original_stock_background_delay(milliseconds);
    else Sleep(milliseconds);
}
bool install_xr_stock_background_delay(){
    wchar_t flag[4]{};if(!GetEnvironmentVariableW(L"TS3VR_PERF_XR_BACKGROUND_DELAY",flag,4)||flag[0]!=L'1')return true;
    auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if(!image)return false;
    // Guard the complete actual foreground-PROCESS predicate and exact delay.
    constexpr unsigned char expected[]{0x51,0xff,0x15,0xf8,0x58,0xf9,0x00,0x85,0xc0,0x74,0x16,0x8d,0x0c,0x24,0x51,0x50,0xff,0x15,0x40,0x58,0xf9,0x00,0xff,0x15,0x70,0x51,0xf9,0x00,0x3b,0x04,0x24,0x74,0x08,0x6a,0x0a,0xff,0x15,0x10,0x51,0xf9,0x00,0x59,0xc3};
    if(std::memcmp(image+0x1887a0,expected,sizeof(expected)))return false;
    auto original=*reinterpret_cast<StockBackgroundDelayFn*>(image+0xb95110);
    const auto kernel=GetModuleHandleW(L"kernel32.dll");
    if(!kernel||original!=reinterpret_cast<StockBackgroundDelayFn>(GetProcAddress(kernel,"Sleep")))return false;
    auto* call=image+0x1887c3;DWORD previous=0;
    if(!VirtualProtect(call,6,PAGE_EXECUTE_READWRITE,&previous))return false;
    original_stock_background_delay=original;
    call[0]=0xe8;*reinterpret_cast<int32_t*>(call+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&xr_stock_background_delay)-(call+5));call[5]=0x90;
    FlushInstructionCache(GetCurrentProcess(),call,6);DWORD ignored=0;VirtualProtect(call,6,previous,&ignored);
    Log::instance().write("xr-stock-background-delay","exact5887C3 Sleep10 call installed; defaultOFF; only fresh focused primary stereo render thread; no foreground spoof or global scheduling change");
    return true;
}
