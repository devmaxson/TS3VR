// The private no-save request stages XR teardown on the same thread as Present.
std::atomic<bool> privateXrQuitting{false};
enum class PrivateQuitStage { Idle, WaitingForStop, WaitingForExit, Finished };
PrivateQuitStage privateQuitStage = PrivateQuitStage::Idle;
DWORD privateQuitOwner = 0;
ULONGLONG privateQuitDeadline = 0;

bool orderly_quit_enabled() {
    static const bool enabled = [] {
        wchar_t flag[2]{};
        return GetEnvironmentVariableW(L"TS3VR_VULKAN_ORDERLY_QUIT", flag, 2) == 1 && flag[0] == L'1';
    }();
    return enabled;
}

void close_quit_frame() {
    if (!active_frame) return;
    XrFrameEndInfo info{XR_TYPE_FRAME_END_INFO};
    info.displayTime = active_frame_state.predictedDisplayTime;
    info.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    const XrResult result = vkTransport.queueCall([&] { return p_end_frame(session, &info); });
    active_frame = active_frame_views_valid = false;
    observeSessionResult(result);
    Log::instance().write("vk-orderly-quit", "last begun frame ended without a layer result=" + std::to_string(result));
}

bool tick_orderly_quit() {
    if (privateQuitStage == PrivateQuitStage::Finished) return true;
    if (privateQuitStage == PrivateQuitStage::Idle) {
        if (!orderly_quit_enabled() || !vkAttached || !instance) return true;
        runtime_trace::stop();
        stop_private_texture_policy();
        privateQuitOwner = GetCurrentThreadId();
        privateXrQuitting.store(true, std::memory_order_release);
        privateQuitDeadline = GetTickCount64() + 2500;
        // No outstanding xrWaitFrame or DXVK submission may race session destruction.
        frame_pipeline::seal();
        if (session) {
            close_quit_frame();
            drain_study_transport();
            vkTransport.copyTrace.close();
        }
        privateQuitStage = PrivateQuitStage::WaitingForExit;
        if (session && session_running && !sessionRetireRequested) {
            auto request = vkReq.fn<PFN_xrRequestExitSession>("xrRequestExitSession");
            const XrResult result = request(session);
            observeSessionResult(result);
            Log::instance().write("vk-orderly-quit", "xrRequestExitSession=" + std::to_string(result));
            if (XR_SUCCEEDED(result) && !sessionRetireRequested) privateQuitStage = PrivateQuitStage::WaitingForStop;
        }
    }
    if (privateQuitOwner != GetCurrentThreadId()) return false;
    if (session && !sessionRetireRequested) poll_events();
    if (session_stop_pending && !sessionRetireRequested) {
        const XrResult result = p_end_session(session);
        observeSessionResult(result);
        if (XR_SUCCEEDED(result)) session_running = false;
        session_stop_pending = false;
        privateQuitStage = PrivateQuitStage::WaitingForExit;
        Log::instance().write("vk-orderly-quit", "xrEndSession after STOPPING=" + std::to_string(result));
        return false;
    }
    if (session && !sessionRetireRequested &&
        (session_running || privateQuitStage == PrivateQuitStage::WaitingForExit) &&
        GetTickCount64() < privateQuitDeadline) return false;

    const bool expired = GetTickCount64() >= privateQuitDeadline;
    Log::instance().write("vk-orderly-quit", "release on render owner runtimeState=" + std::to_string(session_state) +
        " deadlineReached=" + std::to_string(expired));
    // xrDestroySession is legal in any session state once all application use
    // has stopped. This also handles runtime loss and a missing STOPPING event.
    const bool retired = retireSession("private quit");
    if (retired) {
        const XrResult result = vkReq.fn<PFN_xrDestroyInstance>("xrDestroyInstance")(instance);
        Log::instance().write("vk-orderly-quit", "xrDestroyInstance=" + std::to_string(result));
        if (XR_SUCCEEDED(result) || result == XR_ERROR_INSTANCE_LOST) {
            instance = XR_NULL_HANDLE;
            vkReq.xr = XR_NULL_HANDLE;
            vkTransport.close();
            vkAttached = false;
            vkFactory.Reset();
            validatedDevice = nullptr;
        }
    }
    privateQuitStage = PrivateQuitStage::Finished;
    Log::instance().write("vk-orderly-quit", "before Stock quit sessionReleased=" + std::to_string(retired) +
        " instanceReleased=" + std::to_string(instance == XR_NULL_HANDLE));
    return true;
}
