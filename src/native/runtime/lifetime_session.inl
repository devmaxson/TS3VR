// Session lifetime is owned by the Present thread. The same DXVK device may
// outlive several OpenXR sessions and several real D3D9 Reset calls.
bool sessionRetireRequested = false;
bool xrExitRequested = false;
unsigned consecutiveCreateFailures = 0;
void observeSessionResult(XrResult r) {
    if (r == XR_SESSION_LOSS_PENDING || r == XR_ERROR_SESSION_LOST)
        sessionRetireRequested = true;
    if (r == XR_ERROR_INSTANCE_LOST) {
        xrExitRequested = true;
        sessionRetireRequested = true;
    }
}
bool retireSession(const char* reason) {
    frame_pipeline::closeSession();
    {
        // Old-space consumers see the changed generation before invalidation.
        // xrDestroySession and the input teardown may themselves dispatch work.
        std::lock_guard<std::mutex> lock(publishedViewMutex);
        ++reference_space_generation;
        latest_render_views_valid=false;
    }
    rendered_views_valid=latest_input_surface_valid=false;
    if (controller_input_enabled) publish_inactive_controller_snapshot();
    if (session != XR_NULL_HANDLE) {
        try {
            vkTransport.drain();
            auto destroy = vkReq.fn<PFN_xrDestroySession>("xrDestroySession");
            XrResult r = vkTransport.queueCall([&] { return destroy(session); });
            if (XR_FAILED(r) && r != XR_ERROR_INSTANCE_LOST && r != XR_ERROR_SESSION_LOST) {
                Log::instance().write("vk-lifetime", "xrDestroySession result=" + std::to_string(r));
                return false;
            }
        } catch (const std::exception& e) {
            Log::instance().write("vk-lifetime", e.what());
            return false;
        }
    }
    session = XR_NULL_HANDLE;
    local_space = XR_NULL_HANDLE;
    eyes.clear(); views.clear();
    for (unsigned i=0; i<controller_hand_count; ++i) {
        controller_aim_spaces[i] = controller_grip_spaces[i] = XR_NULL_HANDLE;
        controller_trigger_latched[i] = controller_grip_latched[i] = false;
    }
    controller_actions_attached = false;
    destroy_unattached_controller_actions();
    controller_sync_failure_logged = controller_sample_failure_logged = false;
    session_running = session_stop_pending = false;
    active_frame = active_frame_views_valid = false;
    reference_space_change_pending = false;
    pending_reference_space_change_time = previous_predicted_display_time = 0;
    session_state = XR_SESSION_STATE_UNKNOWN;
    active_frame_view_sequence = rendered_view_sequence = 0;
    sessionRetireRequested = false;
    vkCopyFailed = false;
    reportFreshPair = true;
    vkResolve.Reset();
    release_frontend_room();
    Log::instance().write("vk-lifetime",std::string("retired ")+reason+" generation="+std::to_string(reference_space_generation.load()));
    return true;
}
