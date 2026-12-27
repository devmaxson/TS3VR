#pragma once

#include <cstdint>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct IDirect3DDevice9;
struct IDirect3DSurface9;

namespace ts3vr {

struct OpenXREyeRenderView {
    float orientation_x = 0.0f;
    float orientation_y = 0.0f;
    float orientation_z = 0.0f;
    float orientation_w = 1.0f;
    float position_x = 0.0f;
    float position_y = 0.0f;
    float position_z = 0.0f;
    float angle_left = 0.0f;
    float angle_right = 0.0f;
    float angle_up = 0.0f;
    float angle_down = 0.0f;
    int32_t width = 0;
    int32_t height = 0;
};

struct OpenXRControllerPose {
    float orientation_x = 0.0f;
    float orientation_y = 0.0f;
    float orientation_z = 0.0f;
    float orientation_w = 1.0f;
    float position_x = 0.0f;
    float position_y = 0.0f;
    float position_z = 0.0f;
    bool action_active = false;
    bool orientation_valid = false;
    bool position_valid = false;
    bool orientation_tracked = false;
    bool position_tracked = false;
};

struct OpenXRControllerHandState {
    float stick_x=0,stick_y=0;
    bool stick_active=false;
    OpenXRControllerPose aim{};
    OpenXRControllerPose grip{};
    float trigger_value = 0.0f;
    float grip_value = 0.0f;
    bool trigger_touched = false;
    bool thumb_touched = false;
    bool active = false;
    bool trigger_active = false;
    bool trigger_pressed = false;
    bool grip_active = false;
    bool grip_pressed = false;
    bool secondary_active = false;
    bool secondary_pressed = false;
    bool back_active = false;
    bool back_pressed = false;
};

struct OpenXRControllerSnapshot {
    // Index 0 is /user/hand/left and index 1 is /user/hand/right. Poses are
    // raw OpenXR LOCAL-space poses sampled at predicted_display_time.
    OpenXRControllerHandState hands[2]{};
    // Active interaction profile per hand: Touch, Index, motion controller,
    // Vive. A simple remote has no squeeze or stick and gets no diagram.
    unsigned tutorial_profile[2]{4,4};
    bool action_system_available = false;
    bool session_focused = false;
    bool sync_succeeded = false;
    bool sample_complete = false;
    int64_t predicted_display_time = 0;
    uint64_t sequence = 0;
    uint64_t reference_space_generation = 0;
};

enum class OpenXRInputSurfaceMode : uint8_t {
    None = 0,
    LocalQuad,
    Projection,
};

struct OpenXRInputSurface {
    bool loading_screen=false;
    bool frontend_interactive=false, frontend_back=false;
    // Describes the layer submitted by the most recently completed frame.
    // The startup/UI quad is expressed directly in the same LOCAL space as
    // controller action poses. Projection means the controller adapter must
    // use the current binocular view/FOV mapping instead.
    OpenXRInputSurfaceMode mode = OpenXRInputSurfaceMode::None;
    float position_x = 0.0f;
    float position_y = 0.0f;
    float position_z = 0.0f;
    float orientation_x = 0.0f;
    float orientation_y = 0.0f;
    float orientation_z = 0.0f;
    float orientation_w = 1.0f;
    float width = 0.0f;
    float height = 0.0f;
    uint64_t reference_space_generation = 0;
    float corner_radius = 0.0f; // Metres. Used by the rounded front-end quad.
};

// Only populated by a successfully submitted pair of room eyes. A local
// quad alone is insufficient evidence, including during loading or fallback.
struct SubmittedFrontendRoom {
    int64_t display_time=0;
    uint64_t completed_ms=0;
    bool fresh(const OpenXRControllerSnapshot& sample, uint64_t now_ms) const {
        // The next pose may already have been sampled after xrEndFrame.
        return display_time>0 && sample.predicted_display_time>=display_time &&
            sample.predicted_display_time-display_time<=50000000 &&
            now_ms>=completed_ms && now_ms-completed_ms<=50 &&
            sample.session_focused && sample.sync_succeeded && sample.sample_complete;
    }
};
bool openxr_session_recent_room_frame(const OpenXRControllerSnapshot& sample);

void openxr_session_set_controller_input_enabled(bool enabled);
bool openxr_study_attach(IDirect3DDevice9*);
bool openxr_study_owns_device(IDirect3DDevice9*);
bool openxr_vulkan_world_thread(IDirect3DDevice9*);
bool openxr_study_negotiate();
void openxr_study_drain();
void openxr_schedule_wait(uint64_t);
void openxr_seal_wait();
bool openxr_private_quit_in_progress();
bool openxr_prepare_private_quit();
bool openxr_wait_pending();
bool openxr_finish_queued();
void openxr_session_set_graphics(ID3D11Device* device, ID3D11DeviceContext* context);
void openxr_session_tick(
    IDirect3DDevice9* source_device,
    bool copy_backbuffer,
    IDirect3DSurface9* const* stereo_sources,
    uint32_t stereo_source_count,
    bool submit_backbuffer_as_quad,
    bool submit_backbuffer_as_projection,
    bool freeze_quad_content);
bool openxr_session_get_latest_views(OpenXREyeRenderView output[2]);
bool openxr_session_get_latest_controller_snapshot(OpenXRControllerSnapshot* output);
bool openxr_session_get_latest_input_surface(OpenXRInputSurface* output);
void openxr_session_mark_rendered_views(const OpenXREyeRenderView views[2]);
uint64_t openxr_session_get_reference_space_generation();

// Optional feedback; failure never affects controller input or rendering.
bool openxr_session_ui_haptic(uint32_t hand,float strength=0.18f);
}  // namespace ts3vr
