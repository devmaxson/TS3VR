#include "openxr_session.h"
#include "game_build.h"
#include "stock_sim_name.h"
#include "vr_settings.h"
#include "d3d9_hooks.h"
#include "frame_metrics.h"
#include "quest_timeline.h"
#include "world_trace.h"
#include "runtime_trace.h"
#include "controller_pose_filter.h"
#include "sim_grip_presence.h"
#include <chrono>
#include "controller_input_adapter.h"

#include "d3d9on12_bridge.h"
#include "log.h"
#include "win32_util.h"

#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <dxgi.h>

#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include "vk_transport.h"
#include "vk_requirements.h"
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <memory>
#include <iomanip>
#include <string>
#include <vector>

namespace ts3vr {
namespace {

struct EyeSwapchain {
    XrSwapchain handle = XR_NULL_HANDLE;
    int32_t width = 0;
    int32_t height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    bool waitingForImage = false;
    uint32_t acquiredIndex = 0;
    std::vector<XrSwapchainImageVulkanKHR> images;
};

HMODULE loader = nullptr;
ID3D11Device* graphics_device = nullptr;
ID3D11DeviceContext* graphics_context = nullptr;
XrInstance instance = XR_NULL_HANDLE;
XrSystemId system_id = XR_NULL_SYSTEM_ID;
XrSession session = XR_NULL_HANDLE;
XrSpace local_space = XR_NULL_HANDLE;
XrSessionState session_state = XR_SESSION_STATE_UNKNOWN;
bool session_running = false;
bool session_stop_pending = false;
bool initialization_failed = false;
ULONGLONG next_system_retry = 0;
uint64_t submitted_frames = 0;
std::vector<EyeSwapchain> eyes;
#include "game_vk.inl"
std::vector<XrView> views;
OpenXREyeRenderView latest_render_views[2]{};
std::mutex publishedViewMutex;
std::atomic<bool> latest_render_views_valid{false};
OpenXRInputSurface latest_input_surface{};
thread_local SubmittedFrontendRoom submitted_room{};
bool latest_input_surface_valid = false;
OpenXREyeRenderView rendered_views[2]{};
bool rendered_views_valid = false;
uint64_t latest_view_sequence = 0;
uint64_t rendered_view_sequence = 0;
XrFrameState active_frame_state{XR_TYPE_FRAME_STATE};
bool active_frame = false;
bool active_frame_views_valid = false;
uint64_t active_frame_view_sequence = 0;
std::atomic<uint64_t> reference_space_generation{0};
XrTime pending_reference_space_change_time = 0;
bool reference_space_change_pending = false;
LARGE_INTEGER performance_frequency{};
LARGE_INTEGER active_frame_begin_counter{};
uint64_t timing_sample_count = 0;
double timing_render_sum_ms = 0.0;
double timing_render_min_ms = 0.0;
double timing_render_max_ms = 0.0;
double timing_wait_sum_ms = 0.0;
double timing_wait_min_ms = 0.0;
double timing_wait_max_ms = 0.0;
XrTime previous_predicted_display_time = 0;
bool pose_sequence_mismatch_logged = false;
constexpr uint32_t controller_hand_count = 2;
constexpr float controller_press_threshold = 0.55f;
constexpr float controller_release_threshold = 0.45f;
XrPath controller_hand_paths[controller_hand_count]{};
XrActionSet controller_action_set = XR_NULL_HANDLE;
XrAction controller_aim_pose_action = XR_NULL_HANDLE;
XrAction controller_grip_pose_action = XR_NULL_HANDLE;
XrAction controller_trigger_value_action = XR_NULL_HANDLE;
XrAction controller_primary_click_action = XR_NULL_HANDLE;
XrAction controller_grip_value_action = XR_NULL_HANDLE;
XrAction controller_grip_click_action = XR_NULL_HANDLE;
XrAction controller_secondary_click_action = XR_NULL_HANDLE;
XrAction controller_stick_action=XR_NULL_HANDLE;
XrAction controller_trigger_touch_action=XR_NULL_HANDLE,controller_thumb_touch_action=XR_NULL_HANDLE;
XrAction controller_back_click_action = XR_NULL_HANDLE;
XrAction controller_ui_haptic_action=XR_NULL_HANDLE;
PFN_xrApplyHapticFeedback p_apply_haptic=nullptr;
XrSpace controller_aim_spaces[controller_hand_count]{};
XrSpace controller_grip_spaces[controller_hand_count]{};
bool controller_action_system_available = false;
bool controller_actions_attached = false;
bool controller_input_enabled = false;
bool controller_trigger_latched[controller_hand_count]{};
bool controller_grip_latched[controller_hand_count]{};
bool controller_sync_failure_logged = false;
bool controller_sample_failure_logged = false;
std::mutex controller_snapshot_mutex;
OpenXRControllerSnapshot latest_controller_snapshot{};
bool latest_controller_snapshot_valid = false;
uint64_t controller_snapshot_sequence = 0;

PFN_xrGetInstanceProcAddr p_get_instance_proc_addr = nullptr;
PFN_xrEnumerateInstanceExtensionProperties p_enumerate_extensions = nullptr;
PFN_xrCreateInstance p_create_instance = nullptr;
PFN_xrDestroyInstance p_destroy_instance = nullptr;
PFN_xrGetSystem p_get_system = nullptr;
PFN_xrGetD3D11GraphicsRequirementsKHR p_get_d3d11_requirements = nullptr;
PFN_xrCreateSession p_create_session = nullptr;
PFN_xrDestroySession p_destroy_session = nullptr;
PFN_xrEnumerateViewConfigurationViews p_enumerate_view_configuration_views = nullptr;
PFN_xrEnumerateSwapchainFormats p_enumerate_swapchain_formats = nullptr;
PFN_xrCreateSwapchain p_create_swapchain = nullptr;
PFN_xrEnumerateSwapchainImages p_enumerate_swapchain_images = nullptr;
PFN_xrDestroySwapchain p_destroy_swapchain = nullptr;
PFN_xrCreateReferenceSpace p_create_reference_space = nullptr;
PFN_xrDestroySpace p_destroy_space = nullptr;
PFN_xrPollEvent p_poll_event = nullptr;
PFN_xrBeginSession p_begin_session = nullptr;
PFN_xrEndSession p_end_session = nullptr;
PFN_xrWaitFrame p_wait_frame = nullptr;
PFN_xrBeginFrame p_begin_frame = nullptr;
PFN_xrEndFrame p_end_frame = nullptr;
PFN_xrLocateViews p_locate_views = nullptr;
PFN_xrAcquireSwapchainImage p_acquire_swapchain_image = nullptr;
PFN_xrWaitSwapchainImage p_wait_swapchain_image = nullptr;
PFN_xrReleaseSwapchainImage p_release_swapchain_image = nullptr;
PFN_xrStringToPath p_string_to_path = nullptr;
PFN_xrCreateActionSet p_create_action_set = nullptr;
PFN_xrDestroyActionSet p_destroy_action_set = nullptr;
PFN_xrCreateAction p_create_action = nullptr;
PFN_xrDestroyAction p_destroy_action = nullptr;
PFN_xrSuggestInteractionProfileBindings p_suggest_interaction_profile_bindings = nullptr;
PFN_xrAttachSessionActionSets p_attach_session_action_sets = nullptr;
PFN_xrSyncActions p_sync_actions = nullptr;
PFN_xrGetCurrentInteractionProfile read_profile=nullptr;
XrPath lesson_paths[4]{};
unsigned lesson_hands[2]{4,4};
ULONGLONG next_profile_check=0;
PFN_xrGetActionStatePose p_get_action_state_pose = nullptr;
PFN_xrGetActionStateFloat p_get_action_state_float = nullptr;
PFN_xrGetActionStateVector2f p_get_action_state_vector = nullptr;
PFN_xrGetActionStateBoolean p_get_action_state_boolean = nullptr;
PFN_xrCreateActionSpace p_create_action_space = nullptr;
PFN_xrLocateSpace p_locate_space = nullptr;

template <typename T>
bool load_instance_function(const char* name, T& output) {
    PFN_xrVoidFunction function = nullptr;
    const XrResult result = p_get_instance_proc_addr(instance, name, &function);
    output = reinterpret_cast<T>(function);
    return XR_SUCCEEDED(result) && output != nullptr;
}

bool load_core_functions() {
    return load_instance_function("xrDestroyInstance", p_destroy_instance) &&
           load_instance_function("xrGetSystem", p_get_system) &&
           load_instance_function("xrCreateSession", p_create_session) &&
           load_instance_function("xrDestroySession", p_destroy_session) &&
           load_instance_function("xrEnumerateViewConfigurationViews", p_enumerate_view_configuration_views) &&
           load_instance_function("xrEnumerateSwapchainFormats", p_enumerate_swapchain_formats) &&
           load_instance_function("xrCreateSwapchain", p_create_swapchain) &&
           load_instance_function("xrEnumerateSwapchainImages", p_enumerate_swapchain_images) &&
           load_instance_function("xrDestroySwapchain", p_destroy_swapchain) &&
           load_instance_function("xrCreateReferenceSpace", p_create_reference_space) &&
           load_instance_function("xrDestroySpace", p_destroy_space) &&
           load_instance_function("xrPollEvent", p_poll_event) &&
           load_instance_function("xrBeginSession", p_begin_session) &&
           load_instance_function("xrEndSession", p_end_session) &&
           load_instance_function("xrWaitFrame", p_wait_frame) &&
           load_instance_function("xrBeginFrame", p_begin_frame) &&
           load_instance_function("xrEndFrame", p_end_frame) &&
           load_instance_function("xrLocateViews", p_locate_views) &&
           load_instance_function("xrAcquireSwapchainImage", p_acquire_swapchain_image) &&
           load_instance_function("xrWaitSwapchainImage", p_wait_swapchain_image) &&
           load_instance_function("xrReleaseSwapchainImage", p_release_swapchain_image);
}

void publish_controller_snapshot(OpenXRControllerSnapshot snapshot) {
    std::lock_guard<std::mutex> lock(controller_snapshot_mutex);
    static ControllerPoseFilter filter;
    static ULONGLONG last=GetTickCount64();const auto now=GetTickCount64();
    const auto sample=std::chrono::steady_clock::now();
    static auto previous=sample;
    const unsigned released=(sim_grip_release_until[0]>now ? 1u : 0u) |
                            (sim_grip_release_until[1]>now ? 2u : 0u);
    filter.update(snapshot,float(now-last)*.001f,released,std::chrono::duration<float>(sample-previous).count());
    previous=sample;last=now;
    snapshot.sequence = ++controller_snapshot_sequence;
    latest_controller_snapshot = snapshot;
    latest_controller_snapshot_valid = true;
}

void publish_inactive_controller_snapshot(
    XrTime predicted_display_time = 0,
    bool session_is_focused = false) {
    std::fill_n(controller_trigger_latched, controller_hand_count, false);
    std::fill_n(controller_grip_latched, controller_hand_count, false);
    OpenXRControllerSnapshot snapshot{};
    snapshot.action_system_available = controller_action_system_available;
    snapshot.session_focused = session_is_focused;
    snapshot.predicted_display_time = predicted_display_time;
    snapshot.reference_space_generation = reference_space_generation;
    publish_controller_snapshot(snapshot);
}

bool load_controller_functions() {
    const bool loaded =
        load_instance_function("xrStringToPath", p_string_to_path) &&
        load_instance_function("xrCreateActionSet", p_create_action_set) &&
        load_instance_function("xrDestroyActionSet", p_destroy_action_set) &&
        load_instance_function("xrCreateAction", p_create_action) &&
        load_instance_function("xrDestroyAction", p_destroy_action) &&
        load_instance_function(
            "xrSuggestInteractionProfileBindings",
            p_suggest_interaction_profile_bindings) &&
        load_instance_function("xrAttachSessionActionSets", p_attach_session_action_sets) &&
        load_instance_function("xrSyncActions", p_sync_actions) &&
        load_instance_function("xrGetActionStatePose", p_get_action_state_pose) &&
        load_instance_function("xrGetActionStateVector2f", p_get_action_state_vector) &&
        load_instance_function("xrGetActionStateFloat", p_get_action_state_float) &&
        load_instance_function("xrGetActionStateBoolean", p_get_action_state_boolean) &&
        load_instance_function("xrCreateActionSpace", p_create_action_space) &&
        load_instance_function("xrLocateSpace", p_locate_space);
    if (!loaded) {
        Log::instance().write(
            "xr-input", "one or more core action functions unavailable; controllers disabled");
    }
    if(loaded)load_instance_function("xrApplyHapticFeedback",p_apply_haptic);
    return loaded;
}

void destroy_unattached_controller_actions() {
    if (controller_actions_attached) return;
    XrAction* actions[] = {
        &controller_ui_haptic_action,
        &controller_trigger_touch_action,
        &controller_thumb_touch_action, &controller_stick_action,
        &controller_back_click_action,
        &controller_secondary_click_action,
        &controller_grip_click_action,
        &controller_grip_value_action,
        &controller_primary_click_action,
        &controller_trigger_value_action,
        &controller_grip_pose_action,
        &controller_aim_pose_action,
    };
    for (XrAction* action : actions) {
        if (*action != XR_NULL_HANDLE && p_destroy_action) {
            p_destroy_action(*action);
        }
        *action = XR_NULL_HANDLE;
    }
    if (controller_action_set != XR_NULL_HANDLE && p_destroy_action_set) {
        p_destroy_action_set(controller_action_set);
    }
    controller_action_set = XR_NULL_HANDLE;
    controller_action_system_available = false;
}

bool controller_string_to_path(const char* text, XrPath& output) {
    output = XR_NULL_PATH;
    const XrResult result = p_string_to_path(instance, text, &output);
    if (XR_FAILED(result)) {
        Log::instance().write(
            "xr-input", "xrStringToPath(" + std::string(text) + ")=" +
                std::to_string(result));
        return false;
    }
    return true;
}

bool create_controller_action(
    const char* name,
    const char* localized_name,
    XrActionType type,
    XrAction& output) {
    XrActionCreateInfo create_info{XR_TYPE_ACTION_CREATE_INFO};
    create_info.actionType = type;
    strncpy_s(create_info.actionName, name, _TRUNCATE);
    strncpy_s(create_info.localizedActionName, localized_name, _TRUNCATE);
    create_info.countSubactionPaths = controller_hand_count;
    create_info.subactionPaths = controller_hand_paths;
    const XrResult result = p_create_action(controller_action_set, &create_info, &output);
    if (XR_FAILED(result)) {
        output = XR_NULL_HANDLE;
        Log::instance().write(
            "xr-input", "xrCreateAction(" + std::string(name) + ")=" +
                std::to_string(result));
        return false;
    }
    return true;
}

bool append_controller_binding(
    std::vector<XrActionSuggestedBinding>& bindings,
    XrAction action,
    const char* path_text) {
    XrPath path = XR_NULL_PATH;
    if (!controller_string_to_path(path_text, path)) return false;
    bindings.push_back({action, path});
    return true;
}

void append_controller_pose_bindings(std::vector<XrActionSuggestedBinding>& bindings) {
    append_controller_binding(
        bindings, controller_aim_pose_action, "/user/hand/left/input/aim/pose");
    append_controller_binding(
        bindings, controller_aim_pose_action, "/user/hand/right/input/aim/pose");
    append_controller_binding(
        bindings, controller_grip_pose_action, "/user/hand/left/input/grip/pose");
    append_controller_binding(
        bindings, controller_grip_pose_action, "/user/hand/right/input/grip/pose");
}

bool suggest_controller_bindings(
    const char* profile_text,
    const std::vector<XrActionSuggestedBinding>& bindings) {
    XrPath profile = XR_NULL_PATH;
    if (!controller_string_to_path(profile_text, profile) || bindings.empty()) return false;
    auto with_feedback=bindings;
    if(controller_ui_haptic_action){
        append_controller_binding(with_feedback,controller_ui_haptic_action,"/user/hand/left/output/haptic");
        append_controller_binding(with_feedback,controller_ui_haptic_action,"/user/hand/right/output/haptic");}
    XrInteractionProfileSuggestedBinding suggested{
        XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    suggested.interactionProfile = profile;
    suggested.countSuggestedBindings = static_cast<uint32_t>(with_feedback.size());
    suggested.suggestedBindings = with_feedback.data();
    XrResult result = p_suggest_interaction_profile_bindings(instance, &suggested);
    if(XR_FAILED(result)&&with_feedback.size()!=bindings.size()){
        suggested.countSuggestedBindings=static_cast<uint32_t>(bindings.size());suggested.suggestedBindings=bindings.data();
        result=p_suggest_interaction_profile_bindings(instance,&suggested);
    }
    Log::instance().write(
        "xr-input", "xrSuggestInteractionProfileBindings(" +
            std::string(profile_text) + ")=" + std::to_string(result) +
            " bindings=" + std::to_string(bindings.size()));
    return XR_SUCCEEDED(result);
}

uint32_t suggest_controller_profiles() {
    uint32_t accepted = 0;
    std::vector<XrActionSuggestedBinding> bindings;

    append_controller_pose_bindings(bindings);
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/left/input/trigger/value");
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/right/input/trigger/value");
    append_controller_binding(
        bindings, controller_grip_value_action,
        "/user/hand/left/input/squeeze/value");
    append_controller_binding(
        bindings, controller_grip_value_action,
        "/user/hand/right/input/squeeze/value");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/left/input/x/click");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/right/input/a/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/left/input/y/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/right/input/b/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/left/input/menu/click");
    for(const auto side:{"left","right"})if(controller_stick_action)append_controller_binding(bindings,controller_stick_action,(std::string("/user/hand/")+side+"/input/thumbstick").c_str());
    const auto core_touch_bindings=bindings;
    for(const auto side:{"left","right"}){
        const auto prefix=std::string("/user/hand/")+side+"/input/";
        if(controller_trigger_touch_action)append_controller_binding(bindings,controller_trigger_touch_action,(prefix+"trigger/touch").c_str());
        if(controller_thumb_touch_action){for(const auto component:{"thumbstick/touch","thumbrest/touch"})append_controller_binding(bindings,controller_thumb_touch_action,(prefix+component).c_str());
            append_controller_binding(bindings,controller_thumb_touch_action,(prefix+(std::string(side)=="left"?"x/touch":"a/touch")).c_str());
            append_controller_binding(bindings,controller_thumb_touch_action,(prefix+(std::string(side)=="left"?"y/touch":"b/touch")).c_str());}}
    bool touch_ok=suggest_controller_bindings("/interaction_profiles/oculus/touch_controller",bindings);
    if(!touch_ok)touch_ok=suggest_controller_bindings("/interaction_profiles/oculus/touch_controller",core_touch_bindings);
    accepted+=touch_ok?1u:0u;

    bindings.clear();
    append_controller_pose_bindings(bindings);
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/left/input/trigger/value");
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/right/input/trigger/value");
    append_controller_binding(
        bindings, controller_primary_click_action,
        "/user/hand/left/input/trigger/click");
    append_controller_binding(
        bindings, controller_primary_click_action,
        "/user/hand/right/input/trigger/click");
    append_controller_binding(
        bindings, controller_grip_value_action,
        "/user/hand/left/input/squeeze/value");
    append_controller_binding(
        bindings, controller_grip_value_action,
        "/user/hand/right/input/squeeze/value");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/left/input/a/click");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/right/input/a/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/left/input/b/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/right/input/b/click");
    for(const auto side:{"left","right"})if(controller_stick_action)append_controller_binding(bindings,controller_stick_action,(std::string("/user/hand/")+side+"/input/thumbstick").c_str());
    accepted += suggest_controller_bindings(
        "/interaction_profiles/valve/index_controller", bindings) ? 1u : 0u;

    bindings.clear();
    append_controller_pose_bindings(bindings);
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/left/input/trigger/value");
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/right/input/trigger/value");
    append_controller_binding(
        bindings, controller_primary_click_action,
        "/user/hand/left/input/trigger/click");
    append_controller_binding(
        bindings, controller_primary_click_action,
        "/user/hand/right/input/trigger/click");
    append_controller_binding(
        bindings, controller_grip_click_action,
        "/user/hand/left/input/squeeze/click");
    append_controller_binding(
        bindings, controller_grip_click_action,
        "/user/hand/right/input/squeeze/click");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/left/input/trackpad/click");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/right/input/trackpad/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/left/input/menu/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/right/input/menu/click");
    // A wand uses the trackpad axis, retaining its independent click.
    const auto wand_without_axis=bindings;
    if(controller_stick_action)for(const auto side:{"left","right"})
        append_controller_binding(bindings,controller_stick_action,(std::string("/user/hand/")+side+"/input/trackpad").c_str());
    bool wand=suggest_controller_bindings("/interaction_profiles/htc/vive_controller",bindings);
    if(!wand&&controller_stick_action)wand=suggest_controller_bindings("/interaction_profiles/htc/vive_controller",wand_without_axis);
    accepted+=wand?1u:0u;

    bindings.clear();
    append_controller_pose_bindings(bindings);
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/left/input/trigger/value");
    append_controller_binding(
        bindings, controller_trigger_value_action,
        "/user/hand/right/input/trigger/value");
    append_controller_binding(
        bindings, controller_grip_click_action,
        "/user/hand/left/input/squeeze/click");
    append_controller_binding(
        bindings, controller_grip_click_action,
        "/user/hand/right/input/squeeze/click");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/left/input/thumbstick/click");
    append_controller_binding(
        bindings, controller_secondary_click_action,
        "/user/hand/right/input/thumbstick/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/left/input/menu/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/right/input/menu/click");
    for(const auto side:{"left","right"})if(controller_stick_action)append_controller_binding(bindings,controller_stick_action,(std::string("/user/hand/")+side+"/input/thumbstick").c_str());
    accepted += suggest_controller_bindings(
        "/interaction_profiles/microsoft/motion_controller", bindings) ? 1u : 0u;

    bindings.clear();
    append_controller_pose_bindings(bindings);
    append_controller_binding(
        bindings, controller_primary_click_action,
        "/user/hand/left/input/select/click");
    append_controller_binding(
        bindings, controller_primary_click_action,
        "/user/hand/right/input/select/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/left/input/menu/click");
    append_controller_binding(
        bindings, controller_back_click_action,
        "/user/hand/right/input/menu/click");
    accepted += suggest_controller_bindings(
        "/interaction_profiles/khr/simple_controller", bindings) ? 1u : 0u;
    return accepted;
}

bool create_controller_action_space(XrAction action, XrPath hand, XrSpace& output) {
    XrActionSpaceCreateInfo create_info{XR_TYPE_ACTION_SPACE_CREATE_INFO};
    create_info.action = action;
    create_info.subactionPath = hand;
    create_info.poseInActionSpace.orientation.w = 1.0f;
    const XrResult result = p_create_action_space(session, &create_info, &output);
    if (XR_FAILED(result)) {
        output = XR_NULL_HANDLE;
        Log::instance().write(
            "xr-input", "xrCreateActionSpace=" + std::to_string(result));
        return false;
    }
    return true;
}

bool try_create_controller_input() {
    if (!load_controller_functions() ||
        !controller_string_to_path("/user/hand/left", controller_hand_paths[0]) ||
        !controller_string_to_path("/user/hand/right", controller_hand_paths[1])) {
        publish_inactive_controller_snapshot();
        return false;
    }

    XrActionSetCreateInfo set_info{XR_TYPE_ACTION_SET_CREATE_INFO};
    strncpy_s(set_info.actionSetName, "ts3vr_input", _TRUNCATE);
    strncpy_s(set_info.localizedActionSetName, "TS3VR Input", _TRUNCATE);
    const XrResult set_result = p_create_action_set(instance, &set_info, &controller_action_set);
    if (XR_FAILED(set_result)) {
        controller_action_set = XR_NULL_HANDLE;
        Log::instance().write(
            "xr-input", "xrCreateActionSet=" + std::to_string(set_result));
        publish_inactive_controller_snapshot();
        return false;
    }

    const bool actions_created =
        create_controller_action(
            "aim_pose", "Aim Pose", XR_ACTION_TYPE_POSE_INPUT,
            controller_aim_pose_action) &&
        create_controller_action(
            "grip_pose", "Grip Pose", XR_ACTION_TYPE_POSE_INPUT,
            controller_grip_pose_action) &&
        create_controller_action(
            "trigger_value", "Primary Trigger", XR_ACTION_TYPE_FLOAT_INPUT,
            controller_trigger_value_action) &&
        create_controller_action(
            "select_click", "Primary Select", XR_ACTION_TYPE_BOOLEAN_INPUT,
            controller_primary_click_action) &&
        create_controller_action(
            "grip_value", "World Grip", XR_ACTION_TYPE_FLOAT_INPUT,
            controller_grip_value_action) &&
        create_controller_action(
            "grip_click", "World Grip Click", XR_ACTION_TYPE_BOOLEAN_INPUT,
            controller_grip_click_action) &&
        create_controller_action(
            "secondary_click", "Secondary", XR_ACTION_TYPE_BOOLEAN_INPUT,
            controller_secondary_click_action) &&
        create_controller_action(
            "menu_back", "Back", XR_ACTION_TYPE_BOOLEAN_INPUT,
            controller_back_click_action);
    if (!actions_created) {
        destroy_unattached_controller_actions();
        publish_inactive_controller_snapshot();
        return false;
    }

    // Optional pose-only inputs cannot disable B3 or synthesize gameplay presses.
    create_controller_action("trigger_touch","Finger Trigger Touch",XR_ACTION_TYPE_BOOLEAN_INPUT,controller_trigger_touch_action);
    create_controller_action("thumb_touch","Thumb Touch",XR_ACTION_TYPE_BOOLEAN_INPUT,controller_thumb_touch_action);
    create_controller_action("god_thumbstick","God Navigation Stick",XR_ACTION_TYPE_VECTOR2F_INPUT,controller_stick_action);
    if(p_apply_haptic)create_controller_action("ui_haptic","UI Feedback",XR_ACTION_TYPE_VIBRATION_OUTPUT,controller_ui_haptic_action);
    const uint32_t accepted_profiles = suggest_controller_profiles();
    load_instance_function("xrGetCurrentInteractionProfile",read_profile);
    next_profile_check=0;
    const char* profiles[]{"/interaction_profiles/oculus/touch_controller",
        "/interaction_profiles/valve/index_controller","/interaction_profiles/microsoft/motion_controller",
        "/interaction_profiles/htc/vive_controller"};
    for(unsigned n=0;n<4;++n)controller_string_to_path(profiles[n],lesson_paths[n]);
    XrSessionActionSetsAttachInfo attach_info{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach_info.countActionSets = 1;
    attach_info.actionSets = &controller_action_set;
    const XrResult attach_result = p_attach_session_action_sets(session, &attach_info);
    if (XR_FAILED(attach_result)) {
        Log::instance().write(
            "xr-input", "xrAttachSessionActionSets=" + std::to_string(attach_result));
        destroy_unattached_controller_actions();
        publish_inactive_controller_snapshot();
        return false;
    }
    controller_actions_attached = true;
    controller_action_system_available = true;

    uint32_t spaces_created = 0;
    for (uint32_t hand = 0; hand < controller_hand_count; ++hand) {
        spaces_created += create_controller_action_space(
            controller_aim_pose_action, controller_hand_paths[hand],
            controller_aim_spaces[hand]) ? 1u : 0u;
        spaces_created += create_controller_action_space(
            controller_grip_pose_action, controller_hand_paths[hand],
            controller_grip_spaces[hand]) ? 1u : 0u;
    }
    start_result("controller-spaces",static_cast<int>(spaces_created));
    Log::instance().write(
        "xr-input", "controller actions ready profiles=" +
            std::to_string(accepted_profiles) + " spaces=" +
            std::to_string(spaces_created) + "/4");
    publish_inactive_controller_snapshot();
    return true;
}

bool read_controller_pose(
    XrAction action,
    XrPath hand_path,
    XrSpace action_space,
    XrTime predicted_display_time,
    OpenXRControllerPose& output) {
    output = {};
    XrActionStateGetInfo get_info{XR_TYPE_ACTION_STATE_GET_INFO};
    get_info.action = action;
    get_info.subactionPath = hand_path;
    XrActionStatePose state{XR_TYPE_ACTION_STATE_POSE};
    XrResult result = p_get_action_state_pose(session, &get_info, &state);
    if (XR_FAILED(result)) return false;
    output.action_active = state.isActive == XR_TRUE;
    if (!output.action_active) return true;
    if (action_space == XR_NULL_HANDLE) {
        output.action_active = false;
        return false;
    }

    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    result = p_locate_space(
        action_space, local_space, predicted_display_time, &location);
    if (XR_FAILED(result)) {
        output.action_active = false;
        return false;
    }
    output.orientation_valid =
        (location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) != 0;
    output.position_valid =
        (location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
    output.orientation_tracked =
        (location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT) != 0;
    output.position_tracked =
        (location.locationFlags & XR_SPACE_LOCATION_POSITION_TRACKED_BIT) != 0;
    if (output.orientation_valid) {
        output.orientation_x = location.pose.orientation.x;
        output.orientation_y = location.pose.orientation.y;
        output.orientation_z = location.pose.orientation.z;
        output.orientation_w = location.pose.orientation.w;
    }
    if (output.position_valid) {
        output.position_x = location.pose.position.x;
        output.position_y = location.pose.position.y;
        output.position_z = location.pose.position.z;
    }
    return true;
}

bool read_controller_float(
    XrAction action,
    XrPath hand_path,
    float& value,
    bool& active) {
    value = 0.0f;
    active = false;
    XrActionStateGetInfo get_info{XR_TYPE_ACTION_STATE_GET_INFO};
    get_info.action = action;
    get_info.subactionPath = hand_path;
    XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
    const XrResult result = p_get_action_state_float(session, &get_info, &state);
    if (XR_FAILED(result)) return false;
    active = state.isActive == XR_TRUE;
    if (active && std::isfinite(state.currentState)) {
        value = (std::clamp)(state.currentState, 0.0f, 1.0f);
    } else if (active) {
        active = false;
        return false;
    }
    return true;
}

bool read_controller_boolean(
    XrAction action,
    XrPath hand_path,
    bool& value,
    bool& active) {
    value = false;
    active = false;
    XrActionStateGetInfo get_info{XR_TYPE_ACTION_STATE_GET_INFO};
    get_info.action = action;
    get_info.subactionPath = hand_path;
    XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
    const XrResult result = p_get_action_state_boolean(session, &get_info, &state);
    if (XR_FAILED(result)) return false;
    active = state.isActive == XR_TRUE;
    value = active && state.currentState == XR_TRUE;
    return true;
}

bool update_controller_latch(float value, bool active, bool& latched) {
    if (!active) {
        latched = false;
    } else if (!latched && value >= controller_press_threshold) {
        latched = true;
    } else if (latched && value <= controller_release_threshold) {
        latched = false;
    }
    return latched;
}

void sample_controller_input(XrTime predicted_display_time) {
    if (!controller_input_enabled) return;
    if (!controller_action_system_available || !controller_actions_attached ||
        session_state != XR_SESSION_STATE_FOCUSED) {
        publish_inactive_controller_snapshot(
            predicted_display_time,
            session_state == XR_SESSION_STATE_FOCUSED);
        return;
    }

    XrActiveActionSet active_set{};
    active_set.actionSet = controller_action_set;
    active_set.subactionPath = XR_NULL_PATH;
    XrActionsSyncInfo sync_info{XR_TYPE_ACTIONS_SYNC_INFO};
    sync_info.countActiveActionSets = 1;
    sync_info.activeActionSets = &active_set;
    const XrResult sync_result = p_sync_actions(session, &sync_info);
    // XR_SESSION_NOT_FOCUSED is a qualified success code, not an XR_FAILED
    // result. Treat it as an explicit input-loss boundary regardless of the
    // last session-state event observed by this thread.
    if (sync_result == XR_SESSION_NOT_FOCUSED) {
        publish_inactive_controller_snapshot(predicted_display_time);
        return;
    }
    if (XR_FAILED(sync_result)) {
        if (!controller_sync_failure_logged) {
            controller_sync_failure_logged = true;
            Log::instance().write(
                "xr-input", "xrSyncActions=" + std::to_string(sync_result) +
                    "; current controller sample cleared");
        }
        publish_inactive_controller_snapshot(
            predicted_display_time,
            session_state == XR_SESSION_STATE_FOCUSED);
        return;
    }
    if (controller_sync_failure_logged) {
        controller_sync_failure_logged = false;
        Log::instance().write("xr-input", "xrSyncActions recovered");
    }

    OpenXRControllerSnapshot snapshot{};
    // Suggested bindings say nothing about the active device. Sample both
    // hands after sync, including controller switches and reconnects.
    const auto profile_now=GetTickCount64();
    if(profile_now>=next_profile_check){
        next_profile_check=profile_now+1000;
        for(unsigned h=0;h<2;++h){
            XrInteractionProfileState state{XR_TYPE_INTERACTION_PROFILE_STATE};
            unsigned profile=4;
            if(read_profile && XR_SUCCEEDED(read_profile(session,controller_hand_paths[h],&state)) && state.interactionProfile){
                for(unsigned n=0;n<4;++n)if(lesson_paths[n]==state.interactionProfile)profile=n;
            }
            lesson_hands[h]=profile;
        }
    }
    for(unsigned h=0;h<2;++h)snapshot.tutorial_profile[h]=lesson_hands[h];
    snapshot.action_system_available = true;
    snapshot.session_focused = true;
    snapshot.sync_succeeded = true;
    snapshot.sample_complete = true;
    snapshot.predicted_display_time = predicted_display_time;
    snapshot.reference_space_generation = reference_space_generation;
    for (uint32_t hand_index = 0; hand_index < controller_hand_count; ++hand_index) {
        OpenXRControllerHandState& hand = snapshot.hands[hand_index];
        const XrPath hand_path = controller_hand_paths[hand_index];
        if (!read_controller_pose(
                controller_aim_pose_action, hand_path,
                controller_aim_spaces[hand_index], predicted_display_time,
                hand.aim)) {
            snapshot.sample_complete = false;
        }
        if (!read_controller_pose(
                controller_grip_pose_action, hand_path,
                controller_grip_spaces[hand_index], predicted_display_time,
                hand.grip)) {
            snapshot.sample_complete = false;
        }

        float trigger_value = 0.0f;
        bool trigger_value_active = false;
        bool primary_click = false;
        bool primary_click_active = false;
        if (!read_controller_float(
                controller_trigger_value_action, hand_path,
                trigger_value, trigger_value_active)) {
            snapshot.sample_complete = false;
        }
        if (!read_controller_boolean(
                controller_primary_click_action, hand_path,
                primary_click, primary_click_active)) {
            snapshot.sample_complete = false;
        }
        hand.trigger_active = trigger_value_active || primary_click_active;
        hand.trigger_value = (std::max)(
            trigger_value,
            primary_click_active && primary_click ? 1.0f : 0.0f);
        hand.trigger_pressed = update_controller_latch(
            hand.trigger_value, hand.trigger_active,
            controller_trigger_latched[hand_index]);

        float grip_value = 0.0f;
        bool grip_value_active = false;
        bool grip_click = false;
        bool grip_click_active = false;
        if (!read_controller_float(
                controller_grip_value_action, hand_path,
                grip_value, grip_value_active)) {
            snapshot.sample_complete = false;
        }
        if (!read_controller_boolean(
                controller_grip_click_action, hand_path,
                grip_click, grip_click_active)) {
            snapshot.sample_complete = false;
        }
        hand.grip_active = grip_value_active || grip_click_active;
        hand.grip_value = (std::max)(
            grip_value, grip_click_active && grip_click ? 1.0f : 0.0f);
        hand.grip_pressed = update_controller_latch(
            hand.grip_value, hand.grip_active,
            controller_grip_latched[hand_index]);

        if (!read_controller_boolean(
                controller_secondary_click_action, hand_path,
                hand.secondary_pressed, hand.secondary_active)) {
            snapshot.sample_complete = false;
        }
        if (!read_controller_boolean(
                controller_back_click_action, hand_path,
                hand.back_pressed, hand.back_active)) {
            snapshot.sample_complete = false;
        }
        if(controller_stick_action&&p_get_action_state_vector){XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};info.action=controller_stick_action;info.subactionPath=hand_path;XrActionStateVector2f axis{XR_TYPE_ACTION_STATE_VECTOR2F};
            if(XR_SUCCEEDED(p_get_action_state_vector(session,&info,&axis))&&axis.isActive&&std::isfinite(axis.currentState.x)&&std::isfinite(axis.currentState.y)){hand.stick_active=true;hand.stick_x=std::clamp(axis.currentState.x,-1.f,1.f);hand.stick_y=std::clamp(axis.currentState.y,-1.f,1.f);}}
        bool touch_active=false;
        if(controller_trigger_touch_action)read_controller_boolean(controller_trigger_touch_action,hand_path,hand.trigger_touched,touch_active);
        if(controller_thumb_touch_action)read_controller_boolean(controller_thumb_touch_action,hand_path,hand.thumb_touched,touch_active);
        hand.active = hand.aim.action_active || hand.grip.action_active ||
            hand.trigger_active || hand.grip_active || hand.secondary_active ||
            hand.back_active;
    }

    if (!snapshot.sample_complete && !controller_sample_failure_logged) {
        controller_sample_failure_logged = true;
        Log::instance().write(
            "xr-input", "controller sample incomplete; failed fields are inactive");
    } else if (snapshot.sample_complete && controller_sample_failure_logged) {
        controller_sample_failure_logged = false;
        Log::instance().write("xr-input", "controller sampling recovered");
    }
    publish_controller_snapshot(snapshot);
}

bool instrumentFrameWait=false;
bool lateFrameWait=true;
bool ensure_instance() {
    if (instance != XR_NULL_HANDLE) {
        return true;
    }
    HMODULE runtime_module = GetModuleHandleW(L"ts3vr_runtime.dll");
    const auto loader_path = module_directory(runtime_module) / L"openxr_loader.dll";
    loader = LoadLibraryExW(loader_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!loader) {
        Log::instance().write("xr-session", "loader unavailable: " + windows_error());
        return false;
    }
    p_get_instance_proc_addr = reinterpret_cast<PFN_xrGetInstanceProcAddr>(GetProcAddress(loader, "xrGetInstanceProcAddr"));
    p_enumerate_extensions = reinterpret_cast<PFN_xrEnumerateInstanceExtensionProperties>(
        GetProcAddress(loader, "xrEnumerateInstanceExtensionProperties"));
    p_create_instance = reinterpret_cast<PFN_xrCreateInstance>(GetProcAddress(loader, "xrCreateInstance"));
    if (!p_get_instance_proc_addr || !p_enumerate_extensions || !p_create_instance) {
        Log::instance().write("xr-session", "required loader exports unavailable");
        return false;
    }

    uint32_t count = 0;
    p_enumerate_extensions(nullptr, 0, &count, nullptr);
    std::vector<XrExtensionProperties> extensions(count, {XR_TYPE_EXTENSION_PROPERTIES});
    p_enumerate_extensions(nullptr, count, &count, extensions.data());
    runtime_trace::start_vdxr();
    const bool has_vulkan = std::any_of(extensions.begin(), extensions.end(), [](const XrExtensionProperties& value) {
        return std::strcmp(value.extensionName, XR_KHR_VULKAN_ENABLE_EXTENSION_NAME) == 0;
    });
    if (!has_vulkan) {
        Log::instance().write("xr-session", "XR_KHR_vulkan_enable unavailable");
        return false;
    }

    wchar_t flag[2]{};
    lateFrameWait=!(GetEnvironmentVariableW(L"TS3VR_VULKAN_LATE_WAIT",flag,2)==1 && flag[0]==L'0');
    instrumentFrameWait=DWORD(0)==1 && flag[0]==L'1' &&
        std::any_of(extensions.begin(),extensions.end(),[](const auto& value) {
            return !std::strcmp(value.extensionName,XR_KHR_WIN32_CONVERT_PERFORMANCE_COUNTER_TIME_EXTENSION_NAME);
        });
    const char* enabled_extensions[]={XR_KHR_VULKAN_ENABLE_EXTENSION_NAME,XR_KHR_WIN32_CONVERT_PERFORMANCE_COUNTER_TIME_EXTENSION_NAME};
    XrInstanceCreateInfo create_info{XR_TYPE_INSTANCE_CREATE_INFO};
    strncpy_s(create_info.applicationInfo.applicationName, "TS3VR", _TRUNCATE);
    strncpy_s(create_info.applicationInfo.engineName, "TS3VR-DXVK", _TRUNCATE);
    create_info.applicationInfo.applicationVersion = 1;
    create_info.applicationInfo.engineVersion = 1;
    create_info.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
    create_info.enabledExtensionCount = instrumentFrameWait ? 2u : 1u;
    create_info.enabledExtensionNames = enabled_extensions;
    XrResult result = p_create_instance(&create_info, &instance);
    if (result == XR_ERROR_API_VERSION_UNSUPPORTED) {
        create_info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
        result = p_create_instance(&create_info, &instance);
    }
    Log::instance().write("xr-session", "xrCreateInstance(Vulkan)=" + std::to_string(result));
    if (XR_FAILED(result) || !load_core_functions()) {
        instance = XR_NULL_HANDLE;
        return false;
    }
    return true;
}

bool d3d11_adapter_matches(const LUID& required) {
    IDXGIDevice* dxgi_device = nullptr;
    IDXGIAdapter* adapter = nullptr;
    DXGI_ADAPTER_DESC description{};
    HRESULT result = graphics_device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgi_device));
    if (SUCCEEDED(result)) result = dxgi_device->GetAdapter(&adapter);
    if (SUCCEEDED(result)) result = adapter->GetDesc(&description);
    if (adapter) adapter->Release();
    if (dxgi_device) dxgi_device->Release();
    const bool matches = SUCCEEDED(result) && std::memcmp(&required, &description.AdapterLuid, sizeof(LUID)) == 0;
    Log::instance().write("xr-session", "adapter match=" + std::to_string(matches) +
        " feature=" + std::to_string(graphics_device->GetFeatureLevel()));
    return matches;
}

#include "frame_pipeline.inl"
#include "lifetime_session.inl"
Microsoft::WRL::ComPtr<IDirect3D9> vkFactory;
IDirect3DDevice9* validatedDevice = nullptr;
std::atomic<DWORD> validatedWorldThread{};
bool create_session_resources() {
    XrResult result=XR_SUCCESS;
    try {
        vkReq.stage=10;
        vkReq.query(p_get_instance_proc_addr,instance,system_id);
        vkReq.validate(vkTransport,vkFactory.Get());
        vkReq.stage=11;
        session=vkReq.session(vkTransport);
    } catch(const std::exception& e){
        if(!consecutiveCreateFailures)start_result("xr-attach-stage",vkReq.stage);
        Log::instance().write("vk-study",e.what());return false;
    }
    start_event("xr-session-created");
    Log::instance().write("xr-session","xrCreateSession=0 Vulkan DXVK");
    XrReferenceSpaceCreateInfo space_info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    space_info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    space_info.poseInReferenceSpace.orientation.w = 1.0f;
    result = p_create_reference_space(session, &space_info, &local_space);
    Log::instance().write("xr-session", "local reference space=" + std::to_string(result));
    if (XR_FAILED(result)) return false;

    uint32_t view_count = 0;
    result = p_enumerate_view_configuration_views(
        instance, system_id, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &view_count, nullptr);
    std::vector<XrViewConfigurationView> view_configs(view_count, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    if (XR_SUCCEEDED(result)) {
        result = p_enumerate_view_configuration_views(
            instance, system_id, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
            view_count, &view_count, view_configs.data());
    }
    if (XR_FAILED(result) || view_count != 2) {
        Log::instance().write("xr-session", "stereo view configuration invalid count=" + std::to_string(view_count));
        return false;
    }

    uint32_t format_count = 0;
    if (p_enumerate_swapchain_formats(session, 0, &format_count, nullptr)!=XR_SUCCESS || !format_count) return false;
    std::vector<int64_t> formats(format_count);
    if (p_enumerate_swapchain_formats(session,format_count,&format_count,formats.data())!=XR_SUCCESS) return false;
    // The Stock per-Eye scene stage contains linear scene values in an
    // A8R8G8B8 D3D9 surface. The Desktop becomes display-bright only in later
    // Stock presentation work. D3D9On12 copies the Eye bytes without a shader
    // conversion, so prefer an OpenXR UNORM swapchain and let the compositor
    // perform the output transfer exactly once. Declaring this source SRGB
    // made both the test environment mirror and prospective HMD output too dark.
    const int64_t preferred[]={VK_FORMAT_B8G8R8A8_SRGB};
    int64_t selected_format = 0;
    for (const int64_t candidate : preferred) {
        if (std::find(formats.begin(), formats.end(), candidate) != formats.end()) {
            selected_format = candidate;
            break;
        }
    }
    if (!selected_format) {
        Log::instance().write("xr-session", "no supported RGBA/BGRA swapchain format");
        return false;
    }

    const int percent=vr_eye_profile_percent();
    const auto eyeDimension = [&](uint32_t recommended, uint32_t maximum) {
        if (percent==100 || !maximum) return recommended;
        return std::clamp<uint32_t>(static_cast<uint32_t>((uint64_t{recommended} * percent + 50) / 100),
                                    1, maximum);
    };
    eyes.resize(view_count);
    views.assign(view_count, {XR_TYPE_VIEW});
    for (uint32_t index = 0; index < view_count; ++index) {
        EyeSwapchain& eye = eyes[index];
        const auto& recommended = view_configs[index];
        eye.width = static_cast<int32_t>(eyeDimension(recommended.recommendedImageRectWidth, recommended.maxImageRectWidth));
        eye.height = static_cast<int32_t>(eyeDimension(recommended.recommendedImageRectHeight, recommended.maxImageRectHeight));
        if (!index) { start_result("eye-width",eye.width);start_result("eye-height",eye.height); }
        if (percent!=100) Log::instance().write("xr-eye-profile", "Eye"+std::to_string(percent)+" index=" + std::to_string(index) +
            " runtime_recommended=" + std::to_string(recommended.recommendedImageRectWidth) + 'x' +
            std::to_string(recommended.recommendedImageRectHeight) +
            " requested=" + std::to_string(eye.width) + 'x' + std::to_string(eye.height));
        eye.format = static_cast<DXGI_FORMAT>(selected_format);
        XrSwapchainCreateInfo swapchain_info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        swapchain_info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        swapchain_info.format = selected_format;
        swapchain_info.sampleCount = 1;
        swapchain_info.width = eye.width;
        swapchain_info.height = eye.height;
        swapchain_info.faceCount = 1;
        swapchain_info.arraySize = 1;
        swapchain_info.mipCount = 1;
        result = p_create_swapchain(session, &swapchain_info, &eye.handle);
        if (XR_FAILED(result)) return false;
        uint32_t image_count = 0;
        if (p_enumerate_swapchain_images(eye.handle,0,&image_count,nullptr)!=XR_SUCCESS || !image_count) return false;
        eye.images.assign(image_count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
        result = p_enumerate_swapchain_images(
            eye.handle, image_count, &image_count,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(eye.images.data()));
        if (XR_FAILED(result)) return false;
    }
    if (controller_input_enabled) {
        // Controller input is optional. Failure here must never reject the
        // already valid graphics session or change stereo submission.
        if (!try_create_controller_input()) start_event("controller-actions-failed");
    } else {
        start_event("controller-input-off");
    }
    Log::instance().write("xr-session", "session resources ready eyes=2 size=" +
        std::to_string(eyes[0].width) + 'x' + std::to_string(eyes[0].height) +
        " format=" + std::to_string(selected_format) +
        " requested_transfer=stock-srgb selected_transfer=srgb");
    return true;
}

void ensure_system_and_session() {
    if (session != XR_NULL_HANDLE || xrExitRequested || sessionRetireRequested || initialization_failed || !vkAttached || !ensure_instance()) {
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (now < next_system_retry) return;
    next_system_retry = now + 5000;
    XrSystemGetInfo system_info{XR_TYPE_SYSTEM_GET_INFO};
    system_info.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    const XrResult result = p_get_system(instance, &system_info, &system_id);
    Log::instance().write("xr-session", "xrGetSystem(HMD)=" + std::to_string(result));
    if (result == XR_ERROR_FORM_FACTOR_UNAVAILABLE) {
        static bool reportedUnavailable=false;
        if(!reportedUnavailable){
            start_result("xr-system-error",result);
            reportedUnavailable=true;
        }
        return;
    }
    if (XR_FAILED(result) || !create_session_resources()) {
        if (!consecutiveCreateFailures) {
            if (XR_FAILED(result)) start_result("xr-system-error",result);
            else start_event("xr-session-resources-failed");
        }
        if (!retireSession("partial initialization")) sessionRetireRequested = true;
        initialization_failed = ++consecutiveCreateFailures >= 3;
    } else consecutiveCreateFailures = 0;
}

void poll_events() {
    XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
    while (p_poll_event(instance, &event) == XR_SUCCESS) {
        const auto* header = reinterpret_cast<const XrEventDataBaseHeader*>(&event);
        if (header->type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            const auto* changed = reinterpret_cast<const XrEventDataSessionStateChanged*>(&event);
            if(changed->session != session) { event={XR_TYPE_EVENT_DATA_BUFFER}; continue; }
            session_state = changed->state;
            if(session_state == XR_SESSION_STATE_EXITING || session_state == XR_SESSION_STATE_LOSS_PENDING) {
                xrExitRequested = session_state == XR_SESSION_STATE_EXITING;
                sessionRetireRequested = true;
                return;
            }
            Log::instance().write("xr-session", "state=" + std::to_string(session_state));
            if (controller_input_enabled && session_state != XR_SESSION_STATE_FOCUSED) {
                publish_inactive_controller_snapshot();
            }
            if (session_state == XR_SESSION_STATE_READY && !session_running && !openxr_private_quit_in_progress()) {
                XrSessionBeginInfo begin_info{XR_TYPE_SESSION_BEGIN_INFO};
                begin_info.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                const XrResult result = p_begin_session(session, &begin_info);
                session_running = XR_SUCCEEDED(result);
                start_result("xr-begin",int(result));
                session_stop_pending = false;
                Log::instance().write("xr-session", "xrBeginSession=" + std::to_string(result));
            } else if (session_state == XR_SESSION_STATE_STOPPING && session_running) {
                // Finish any frame already begun before ending the session. This keeps
                // the wait/begin/end ordering valid when focus/runtime state changes.
                session_stop_pending = true;
            }
        } else if (header->type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
            xrExitRequested = sessionRetireRequested = true;
            return;
        } else if (header->type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
            const auto* changed =
                reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(&event);
            if (changed->session == session && changed->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) {
                pending_reference_space_change_time = changed->changeTime;
                reference_space_change_pending = true;
                Log::instance().write(
                    "xr-session", "local reference space change pending time=" +
                    std::to_string(changed->changeTime) +
                    " pose_valid=" + std::to_string(changed->poseValid));
            }
        }
        event = {XR_TYPE_EVENT_DATA_BUFFER};
    }
}

// Runs on the graphics owner, at an XR frame boundary. If the runtime is
// unavailable, the ordinary five-second system retry remains in force.
void drain_study_transport(){
    vkTransport.drain();
    vkResolve.Reset();
    reportFreshPair=true;
    static uint64_t reported=UINT64_MAX;
    if(reported==vkPairs)return;
    vkTransport.sealTimes();
    Log::instance().write("vk-study","drained queuedPairs="+std::to_string(vkPairs));
    reported=vkPairs;
}
#include "vulkan_orderly_quit.inl"
bool reattachSession(){
    if(!retireSession("session lost or transfer failed") || xrExitRequested)return false;
    next_system_retry=0;
    ensure_system_and_session();
    if(!session)return false;
    poll_events();
    return session_running && !sessionRetireRequested;
}

void submit_active_frame(
    IDirect3DDevice9* source_device,
    bool copy_backbuffer,
    IDirect3DSurface9* const* stereo_sources,
    uint32_t stereo_source_count,
    bool submit_backbuffer_as_quad,
    bool submit_backbuffer_as_projection,
    bool freeze_quad_content) {
    submitted_room={};
    OpenXREyeRenderView submitted_render_views[2]{};
    const bool submitted_render_views_valid = rendered_views_valid;
    const uint64_t submitted_render_view_sequence = rendered_view_sequence;
    if (submitted_render_views_valid) {
        submitted_render_views[0] = rendered_views[0];
        submitted_render_views[1] = rendered_views[1];
    }
    if (!active_frame) return;
    const XrFrameState frame_state = active_frame_state;
    const uint32_t view_count = active_frame_views_valid
        ? static_cast<uint32_t>(views.size()) : 0u;
    XrResult result = XR_SUCCESS;

    std::vector<XrCompositionLayerProjectionView> projection_views(view_count, {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW});
    bool render = frame_state.shouldRender && active_frame_views_valid && view_count == eyes.size();
    const bool pose_sequence_matches = submitted_render_views_valid &&
        submitted_render_view_sequence == active_frame_view_sequence;
    const bool stereo_projection = render && stereo_sources &&
        stereo_source_count == view_count && pose_sequence_matches;
    if (render && stereo_sources && stereo_source_count == view_count &&
        submitted_render_views_valid && !pose_sequence_matches && !pose_sequence_mismatch_logged) {
        pose_sequence_mismatch_logged = true;
        Log::instance().write(
            "xr-session", "stereo frame rejected: rendered pose sequence=" +
            std::to_string(submitted_render_view_sequence) +
            " active frame pose sequence=" + std::to_string(active_frame_view_sequence));
    }
    const bool quad_fallback = render && (submit_backbuffer_as_quad||frontend_loading_available()) &&
        copy_backbuffer && !stereo_projection;
    const bool monoscopic_projection = render && submit_backbuffer_as_projection &&
        copy_backbuffer && !stereo_projection && !quad_fallback;
    // Leave startup dynamic long enough to reach a high-contrast menu/loading
    // image, then keep the exact same source pixels for the isolated HMD A/B.
    const bool static_quad_content = quad_fallback && freeze_quad_content &&
        submitted_frames >= 1800;
    OpenXRInputSurface room_panel{};
    bool room_drawn=false;
    std::vector<uint32_t> image_indices(view_count, 0);
    std::vector<bool> image_waited(view_count, false);
    if (render) {
        for (uint32_t index = 0; index < view_count; ++index) {
            auto& eye = eyes[index];
            FrameMetricScope metrics(FramePhase::XrAcquire);
            if (!eye.waitingForImage) {
                XrSwapchainImageAcquireInfo info{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                result = vkTransport.queueCall([&]{return p_acquire_swapchain_image(eye.handle,&info,&eye.acquiredIndex);});
                observeSessionResult(result);
                if (result != XR_SUCCESS) { render=false; sessionRetireRequested=true; break; }
                eye.waitingForImage = true;
            }
            XrSwapchainImageWaitInfo info{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
            info.timeout = 30'000'000;
            const auto swap_begin = quest_timeline::stamp();
            result = p_wait_swapchain_image(eye.handle,&info);
            if (swap_begin && index < 2) {
                auto& sample = quest_timeline::current;
                (index == 0 ? sample.swap_left : sample.swap_right) = quest_timeline::stamp() - swap_begin;
                sample.swap_result[index] = result;
                sample.flags |= 16u << index;
            }
            observeSessionResult(result);
            if (result != XR_SUCCESS) {
                render=false;
                // A positive timeout keeps the acquired image outstanding.
                // Retry that same image on a subsequent frame, without release.
                if (result != XR_TIMEOUT_EXPIRED) sessionRetireRequested=true;
                break;
            }
            eye.waitingForImage=false; image_waited[index]=true;
            image_indices[index]=eye.acquiredIndex;
        }
        if(render){
            IDirect3DSurface9* room_eyes[2]{};
            if(quad_fallback && !freeze_quad_content && active_frame_views_valid && view_count==2)
                room_drawn=render_frontend_room(source_device,latest_render_views,room_panel,room_eyes);
            if(room_drawn)
                render=vkSubmit(source_device,room_eyes,true,false,image_indices,false);
            else if(source_device && (stereo_projection||quad_fallback||monoscopic_projection) &&
                    !(quad_fallback && suppress_playflow_backbuffer()))
                render=vkSubmit(source_device,stereo_sources,stereo_projection,quad_fallback,image_indices);
            else render=false;
        }
        for (uint32_t index = 0; index < view_count; ++index) {

            if (image_waited[index]) {
                XrSwapchainImageReleaseInfo release_info{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                const auto released=vkTransport.queueCall([&]{return p_release_swapchain_image(eyes[index].handle,&release_info);});
                observeSessionResult(released);
                if (released!=XR_SUCCESS) {render=false;sessionRetireRequested=true;}
            }
            if (stereo_projection) {
                const OpenXREyeRenderView& rendered = submitted_render_views[index];
                projection_views[index].pose.orientation = {
                    rendered.orientation_x, rendered.orientation_y,
                    rendered.orientation_z, rendered.orientation_w};
                projection_views[index].pose.position = {
                    rendered.position_x, rendered.position_y, rendered.position_z};
                projection_views[index].fov = {
                    rendered.angle_left, rendered.angle_right,
                    rendered.angle_up, rendered.angle_down};
            } else {
                projection_views[index].pose = views[index].pose;
                projection_views[index].fov = views[index].fov;
            }
            projection_views[index].subImage.swapchain = eyes[index].handle;
            projection_views[index].subImage.imageRect.extent = {eyes[index].width, eyes[index].height};
            projection_views[index].subImage.imageArrayIndex = 0;
        }
    }

    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    layer.space = local_space;
    layer.viewCount = static_cast<uint32_t>(projection_views.size());
    layer.views = projection_views.data();
    XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    // LOCAL keeps the panel world-stationary during head motion. Runtime
    // recenter changes the LOCAL origin, intentionally establishing a new front.
    quad.space = local_space;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.pose.orientation.w = 1.0f;
    quad.pose.position.z = -2.0f;
    if(room_panel.mode==OpenXRInputSurfaceMode::LocalQuad){
        quad.pose.position={room_panel.position_x,room_panel.position_y,room_panel.position_z};
        quad.pose.orientation={room_panel.orientation_x,room_panel.orientation_y,room_panel.orientation_z,room_panel.orientation_w};
    }
    if (!eyes.empty()) {
        int32_t content_width = eyes[0].width;
        int32_t content_height = eyes[0].height;
        int32_t content_x = 0;
        int32_t content_y = 0;
        IDirect3DSurface9* backbuffer = nullptr;
        D3DSURFACE_DESC backbuffer_description{};
        if (source_device && SUCCEEDED(source_device->GetBackBuffer(
                0, 0, D3DBACKBUFFER_TYPE_MONO, &backbuffer)) && backbuffer &&
            SUCCEEDED(backbuffer->GetDesc(&backbuffer_description))) {
            content_width = (std::min)(
                eyes[0].width, static_cast<int32_t>(backbuffer_description.Width));
            content_height = (std::min)(
                eyes[0].height, static_cast<int32_t>(backbuffer_description.Height));
            content_x = (eyes[0].width - content_width) / 2;
            content_y = (eyes[0].height - content_height) / 2;
        }
        if (backbuffer) backbuffer->Release();
        quad.size.width = 1.8f;
        quad.size.height = quad.size.width *
            static_cast<float>(content_height) / static_cast<float>(content_width);
        quad.subImage.swapchain = eyes[0].handle;
        quad.subImage.imageRect.offset = {content_x, content_y};
        quad.subImage.imageRect.extent = {content_width, content_height};
        quad.subImage.imageArrayIndex = 0;
    }

    latest_input_surface = {};
    latest_input_surface.reference_space_generation = reference_space_generation;
    static bool previous_room=false;

    if(render && room_drawn){
        latest_input_surface=room_panel;
        latest_input_surface.reference_space_generation=reference_space_generation;
        latest_input_surface_valid=true;
    } else if (render && quad_fallback && quad.size.width > 0.0f && quad.size.height > 0.0f) {
        latest_input_surface.mode = OpenXRInputSurfaceMode::LocalQuad;
        latest_input_surface.loading_screen=room_panel.loading_screen;
        latest_input_surface.frontend_interactive=room_panel.frontend_interactive;
        latest_input_surface.frontend_back=room_panel.frontend_back;
        latest_input_surface.position_x = quad.pose.position.x;
        latest_input_surface.position_y = quad.pose.position.y;
        latest_input_surface.position_z = quad.pose.position.z;
        latest_input_surface.orientation_x = quad.pose.orientation.x;
        latest_input_surface.orientation_y = quad.pose.orientation.y;
        latest_input_surface.orientation_z = quad.pose.orientation.z;
        latest_input_surface.orientation_w = quad.pose.orientation.w;
        latest_input_surface.width = quad.size.width;
        latest_input_surface.height = quad.size.height;
        latest_input_surface_valid = true;
    } else if (render && (stereo_projection || monoscopic_projection)) {
        latest_input_surface.mode = OpenXRInputSurfaceMode::Projection;
        if(stereo_projection)get_playflow_input_surface(latest_input_surface);
        latest_input_surface_valid = true;
    } else {
        latest_input_surface_valid = false;
    }
    const XrCompositionLayerBaseHeader* selected_layer = quad_fallback && !room_drawn
        ? reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad)
        : reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
    const XrCompositionLayerBaseHeader* layers[] = {selected_layer};
    XrFrameEndInfo end_info{XR_TYPE_FRAME_END_INFO};
    end_info.displayTime = frame_state.predictedDisplayTime;
    end_info.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end_info.layerCount = render ? 1u : 0u;
    end_info.layers = render ? layers : nullptr;
    frame_pipeline::submitted(frame_state.predictedDisplayTime,render && stereo_projection);
    if (quest_timeline::enabled()) quest_timeline::current.end_begin = quest_timeline::stamp();
    {FrameMetricScope metrics(FramePhase::XrEnd);result = vkTransport.queueCall([&]{return p_end_frame(session, &end_info);});}
    if(XR_FAILED(result)){static unsigned n=0;if(n<4){++n;start_result("xr-end-error",int(result));}}
    observeSessionResult(result);
    if(result==XR_SUCCESS && render){
        if(room_drawn){
            if(session_state==XR_SESSION_STATE_FOCUSED && !room_panel.loading_screen &&
                room_panel.mode==OpenXRInputSurfaceMode::LocalQuad)
                submitted_room={frame_state.predictedDisplayTime,GetTickCount64()};
            frontend_room_submitted();
        }
        if(stereo_projection&&(previous_room||frontend_loading_available())){
            if(previous_room)suspend_frontend_room();
            frontend_world_frame_submitted();
        }
        previous_room=quad_fallback;
    }
    active_frame = false;
    ++submitted_frames;

    LARGE_INTEGER end_counter{};
    QueryPerformanceCounter(&end_counter);
    if (quest_timeline::enabled()) {
        auto& sample = quest_timeline::current;
        sample.session_state = session_state;
        sample.rendered_sequence = submitted_render_view_sequence;
        quest_timeline::publish(result, true, render && stereo_projection, end_counter.QuadPart);
    }
    if (performance_frequency.QuadPart > 0 && active_frame_begin_counter.QuadPart > 0) {
        const double render_ms = 1000.0 * static_cast<double>(
            end_counter.QuadPart - active_frame_begin_counter.QuadPart) /
            static_cast<double>(performance_frequency.QuadPart);
        timing_render_sum_ms += render_ms;
        timing_render_min_ms = timing_sample_count == 0
            ? render_ms : (std::min)(timing_render_min_ms, render_ms);
        timing_render_max_ms = timing_sample_count == 0
            ? render_ms : (std::max)(timing_render_max_ms, render_ms);
        ++timing_sample_count;
    }
    if (submitted_frames == 1 || submitted_frames % 600 == 0) {
        Log::instance().write("xr-session", "submitted=" + std::to_string(submitted_frames) +
            " render=" + std::to_string(render) +
            " mode=" + (quad_fallback
                ? (room_drawn ? "frontend-room" : static_quad_content ? "quad-local-static" : "quad-local") :
                (stereo_projection ? "stereo" :
                    (monoscopic_projection ? "mono-projection" : "diagnostic"))) +
            " rendered_pose_sequence=" + std::to_string(submitted_render_view_sequence) +
            " frame_pose_sequence=" + std::to_string(active_frame_view_sequence) +
            " predicted_display_time=" + std::to_string(frame_state.predictedDisplayTime) +
            " predicted_period=" + std::to_string(frame_state.predictedDisplayPeriod) +
            " render_ms(avg/min/max)=" +
            std::to_string(timing_sample_count ? timing_render_sum_ms / timing_sample_count : 0.0) + "/" +
            std::to_string(timing_render_min_ms) + "/" + std::to_string(timing_render_max_ms) +
            " wait_ms(avg/min/max)=" +
            std::to_string(timing_sample_count ? timing_wait_sum_ms / timing_sample_count : 0.0) + "/" +
            std::to_string(timing_wait_min_ms) + "/" + std::to_string(timing_wait_max_ms) +
            " result=" + std::to_string(result));
        timing_sample_count = 0;
        timing_render_sum_ms = 0.0;
        timing_render_min_ms = 0.0;
        timing_render_max_ms = 0.0;
        timing_wait_sum_ms = 0.0;
        timing_wait_min_ms = 0.0;
        timing_wait_max_ms = 0.0;
    }
}

bool begin_render_frame() {
    quest_timeline::initialize();
    XrFrameWaitInfo wait_info{XR_TYPE_FRAME_WAIT_INFO};
    XrFrameState frame_state{XR_TYPE_FRAME_STATE};
    LARGE_INTEGER wait_begin{};
    LARGE_INTEGER wait_end{};
    QueryPerformanceCounter(&wait_begin);
    XrResult result;
    {FrameMetricScope metrics(FramePhase::XrWait);result = frame_pipeline::enabled ? frame_pipeline::take(session,&wait_info,&frame_state) : p_wait_frame(session,&wait_info,&frame_state);}
    observeSessionResult(result);
    QueryPerformanceCounter(&wait_end);
    if (quest_timeline::enabled()) {
        auto& sample = quest_timeline::current;
        if (!frame_pipeline::enabled) {
            sample = {};
            sample.wait_begin = wait_begin.QuadPart;
            sample.wait_end = wait_end.QuadPart;
            sample.waiter = GetCurrentThreadId();
            sample.wait_result = result;
        }
        sample.take_begin = wait_begin.QuadPart;
        sample.take_end = wait_end.QuadPart;
        sample.predicted = frame_state.predictedDisplayTime;
        sample.period = frame_state.predictedDisplayPeriod;
        sample.session_state = session_state;
    }
    if (XR_FAILED(result)) {
        quest_timeline::publish(result, false, false, wait_end.QuadPart);
        {static unsigned n=0;if(n<4){++n;start_result("xr-wait-error",int(result));}}
        Log::instance().write("xr-session", "xrWaitFrame failed result=" + std::to_string(result));
        if (controller_input_enabled) publish_inactive_controller_snapshot();
        return false;
    }

    if (performance_frequency.QuadPart == 0) QueryPerformanceFrequency(&performance_frequency);
    if (performance_frequency.QuadPart > 0) {
        const double wait_ms = 1000.0 * static_cast<double>(wait_end.QuadPart - wait_begin.QuadPart) /
            static_cast<double>(performance_frequency.QuadPart);
        timing_wait_sum_ms += wait_ms;
        timing_wait_min_ms = timing_sample_count == 0
            ? wait_ms : (std::min)(timing_wait_min_ms, wait_ms);
        timing_wait_max_ms = timing_sample_count == 0
            ? wait_ms : (std::max)(timing_wait_max_ms, wait_ms);
    }

    if (reference_space_change_pending &&
        frame_state.predictedDisplayTime >= pending_reference_space_change_time) {
        reference_space_change_pending = false;
        {
            // An old pair must never become the first pose of the new space.
            std::lock_guard<std::mutex> publish(publishedViewMutex);
            latest_render_views_valid=false;
            ++reference_space_generation;
        }
        Log::instance().write(
            "xr-session", "local reference space change applied generation=" +
            std::to_string(reference_space_generation));
    }

    XrFrameBeginInfo begin_info{XR_TYPE_FRAME_BEGIN_INFO};
    {FrameMetricScope metrics(FramePhase::XrBegin);result = vkTransport.queueCall([&]{return p_begin_frame(session, &begin_info);});}
    observeSessionResult(result);
    if (XR_FAILED(result)) {
        quest_timeline::publish(result, false, false, quest_timeline::stamp());
        {static unsigned n=0;if(n<4){++n;start_result("xr-begin-error",int(result));}}
        Log::instance().write("xr-session", "xrBeginFrame failed result=" + std::to_string(result));
        if (controller_input_enabled) {
            publish_inactive_controller_snapshot(frame_state.predictedDisplayTime);
        }
        return false;
    }
    active_frame_state = frame_state;
    active_frame = true;
    active_frame_views_valid = false;
    active_frame_view_sequence = 0;
    active_frame_begin_counter = wait_end;

    // Sample both hands at the same predicted display time and in the same
    // LOCAL space as the views for this frame. Input failure is deliberately
    // independent from view location and frame submission.
    sample_controller_input(frame_state.predictedDisplayTime);

    XrViewLocateInfo locate_info{XR_TYPE_VIEW_LOCATE_INFO};
    locate_info.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    locate_info.displayTime = frame_state.predictedDisplayTime;
    locate_info.space = local_space;
    XrViewState view_state{XR_TYPE_VIEW_STATE};
    uint32_t view_count = 0;
    {FrameMetricScope metrics(FramePhase::XrLocate);
    result = p_locate_views(
        session, &locate_info, &view_state, static_cast<uint32_t>(views.size()), &view_count, views.data());}
    {
    std::lock_guard<std::mutex> publish(publishedViewMutex);
    if (XR_SUCCEEDED(result) && view_count == 2 && eyes.size() == 2 &&
        (view_state.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) != 0 &&
        (view_state.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) != 0) {
        for (uint32_t index = 0; index < 2; ++index) {
            const XrPosef& pose = views[index].pose;
            const XrFovf& fov = views[index].fov;
            latest_render_views[index] = {
                pose.orientation.x, pose.orientation.y, pose.orientation.z, pose.orientation.w,
                pose.position.x, pose.position.y, pose.position.z,
                fov.angleLeft, fov.angleRight, fov.angleUp, fov.angleDown,
                eyes[index].width, eyes[index].height};
        }
        latest_render_views_valid = true;
        ++latest_view_sequence;
        active_frame_view_sequence = latest_view_sequence;
        active_frame_views_valid = true;
    } else {
        latest_render_views_valid = false;
    }
    }

    if (previous_predicted_display_time != 0 &&
        frame_state.predictedDisplayTime <= previous_predicted_display_time) {
        Log::instance().write(
            "xr-session", "non-monotonic predicted display time previous=" +
            std::to_string(previous_predicted_display_time) + " current=" +
            std::to_string(frame_state.predictedDisplayTime));
    }
    if (quest_timeline::enabled()) {
        auto& sample = quest_timeline::current;
        sample.locate = quest_timeline::stamp();
        sample.tracking = static_cast<uint32_t>(view_state.viewStateFlags);
        sample.generation = reference_space_generation;
        sample.view_sequence = active_frame_view_sequence;
        if (active_frame_views_valid) {
            sample.flags |= quest_timeline::has_pose;
            for (unsigned eye = 0; eye < 2; ++eye) {
                const auto& pose = views[eye].pose;
                const float values[]{pose.orientation.x, pose.orientation.y, pose.orientation.z, pose.orientation.w,
                                     pose.position.x, pose.position.y, pose.position.z};
                std::memcpy(sample.poses + eye * 7, values, sizeof(values));
                sample.dimensions[eye * 2] = static_cast<uint16_t>(eyes[eye].width);
                sample.dimensions[eye * 2 + 1] = static_cast<uint16_t>(eyes[eye].height);
            }
        }
    }
    previous_predicted_display_time = frame_state.predictedDisplayTime;
    return true;
}

}  // namespace

void openxr_session_set_controller_input_enabled(bool enabled) {
    if (instance != XR_NULL_HANDLE || session != XR_NULL_HANDLE) {
        if (enabled != controller_input_enabled) {
            Log::instance().write(
                "xr-input", "late controller-input enable change ignored");
        }
        return;
    }
    controller_input_enabled = enabled;
    if (!enabled) {
        std::lock_guard<std::mutex> lock(controller_snapshot_mutex);
        latest_controller_snapshot = {};
        latest_controller_snapshot_valid = false;
    }
}

bool openxr_study_negotiate(){
    try{
        if(vkNegotiated)return true;
        if(!ensure_instance())return false;
        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        vkstudy::Requirements::xrcheck(p_get_system(instance,&si,&system_id),"early XR system");
        vkReq.query(p_get_instance_proc_addr,instance,system_id);
        vkReq.relay(module_directory(GetModuleHandleW(L"ts3vr_runtime.dll")));
        vkNegotiated=true;return true;
    }catch(const std::exception& e){Log::instance().write("vk-study",e.what());return false;}
}
bool openxr_study_owns_device(IDirect3DDevice9* device){
    return device && vkAttached && validatedDevice==device;
}
bool openxr_vulkan_world_thread(IDirect3DDevice9* device) {
    if (validatedWorldThread.load(std::memory_order_acquire) != GetCurrentThreadId()) return false;
    return openxr_study_owns_device(device) && session && session_running && !session_stop_pending &&
        !sessionRetireRequested && !xrExitRequested && !openxr_private_quit_in_progress();
}
bool openxr_study_attach(IDirect3DDevice9* d){
    try{
        if(openxr_private_quit_in_progress() || xrExitRequested || !d)return false;
        if(vkAttached && validatedDevice!=d) {
            validatedWorldThread.store(0,std::memory_order_release);
            if(!retireSession("D3D9 device replacement"))return false;
            vkTransport.close();vkFactory.Reset();validatedDevice=nullptr;vkAttached=false;
            next_system_retry=0;initialization_failed=false;consecutiveCreateFailures=0;
        }
        if(!vkAttached){
            vkReq.stage=1;
            vkTransport.attach(d);
            vkReq.stage=2;
            Microsoft::WRL::ComPtr<IDirect3D9> factory;vkstudy::hrcheck(d->GetDirect3D(&factory),"GetDirect3D");
            vkReq.validate(vkTransport,factory.Get());vkFactory=factory;validatedDevice=d;vkAttached=true;
            validatedWorldThread.store(GetCurrentThreadId(),std::memory_order_release);
            wchar_t runDir[2048]{}, flag[2]{};
            const auto length=DWORD(0);
            frame_pipeline::record=instrumentFrameWait && length>0 && length<2048 &&
                load_instance_function("xrConvertWin32PerformanceCounterToTimeKHR",frame_pipeline::convert);
            if(frame_pipeline::record)frame_pipeline::folder=runDir;
            frame_pipeline::enabled=frame_pipeline::record || lateFrameWait;
            frame_pipeline::mode=frame_pipeline::record ?
                DWORD(0)==1 && flag[0]==L'1' : lateFrameWait;
            Log::instance().write("vk-frame-wait",std::string("late=")+(frame_pipeline::mode?"1":"0")+
                " diagnostics="+(frame_pipeline::record?"1":"0"));
            Log::instance().write("vk-study",std::string("matched physical device ")+vkTransport.properties.deviceName+" family="+std::to_string(vkTransport.family)+" index="+std::to_string(vkTransport.index));
        }
        if(sessionRetireRequested || initialization_failed) return false;
        ensure_system_and_session();
        return session!=XR_NULL_HANDLE && !sessionRetireRequested && !initialization_failed;
    }catch(const std::exception& e){
        start_result("xr-attach-stage",vkAttached ? 9 : vkReq.stage);
        if(!vkAttached) vkTransport.close();
        Log::instance().write("vk-study",e.what());return false;
    }
}
void openxr_schedule_wait(uint64_t present){
    frame_pipeline::lastPresent=present;
}
bool openxr_private_quit_in_progress(){return privateXrQuitting.load(std::memory_order_acquire);}
bool openxr_prepare_private_quit(){
    try{return tick_orderly_quit();}
    catch(const std::exception& e){
        Log::instance().write("vk-orderly-quit",std::string("XR teardown incomplete: ")+e.what());
        privateQuitStage=PrivateQuitStage::Finished;
        return true;
    }
}
bool openxr_wait_pending(){return frame_pipeline::pending.load();}
bool openxr_finish_queued(){
    if(openxr_private_quit_in_progress() || !frame_pipeline::pending.load() || GetCurrentThreadId()!=frame_pipeline::renderOwner.load())return false;
    frame_pipeline::pending.store(false);
    frame_pipeline::join();
    if(!session_running || xrExitRequested || sessionRetireRequested || session_stop_pending)return false;
    return begin_render_frame();
}
void openxr_seal_wait(){frame_pipeline::seal();}
void openxr_study_drain(){
    frame_pipeline::join();
    if(!vkAttached)return;
    try{
        drain_study_transport();
    }
    catch(const std::exception& e){Log::instance().write("vk-study",e.what());}
}
void openxr_session_tick(
    IDirect3DDevice9* source_device,
    bool copy_backbuffer,
    IDirect3DSurface9* const* stereo_sources,
    uint32_t stereo_source_count,
    bool submit_backbuffer_as_quad,
    bool submit_backbuffer_as_projection,
    bool freeze_quad_content) {
    if(openxr_private_quit_in_progress())return;
    frame_pipeline::join();
    if (sessionRetireRequested && !reattachSession())return;
    ensure_system_and_session();
    if (session == XR_NULL_HANDLE) return;
    poll_events();
    if (sessionRetireRequested || !session_running) return;

    // Managed code can load much later than XR. Only the graphics owner
    // performs the handshake, at a bounded rate, until acknowledged.
    static bool adapter_active=false;
    if (!adapter_active) {
        const auto now=GetTickCount64();
        static const auto started=now;
        static ULONGLONG next=0;
        static bool warned=false;
        if (now>=next) {
            next=now+(warned ? 2000 : 100);
            adapter_active=activate_vr_adapter();
            if (adapter_active) {
                start_event("worldinfo-activated");
                Log::instance().write("world-info","VR protocol accepted");
            } else if (!warned && now-started>=60000) {
                warned=true;
                start_event("worldinfo-not-ready");
            }
        }
    }

    const bool completeStereo=active_frame && rendered_views_valid && stereo_sources && stereo_source_count==2;
    // The frame begun on the previous Present supplied the pose and predicted
    // display time used by the intervening Sims render. Submit that work before
    // waiting/locating the next frame so image, pose metadata, and display time
    // remain one OpenXR frame rather than one prediction apart.
    if (active_frame) {
        submit_active_frame(
            source_device, copy_backbuffer, stereo_sources, stereo_source_count,
            submit_backbuffer_as_quad, submit_backbuffer_as_projection,
            freeze_quad_content);
    }
    if (vkCopyFailed || sessionRetireRequested) {
        sessionRetireRequested=true;
        if(!reattachSession())return;
    }
    if (session_stop_pending) {
        frame_pipeline::closeSession();
        const XrResult result = p_end_session(session);
        session_running = false;
        session_stop_pending = false;
        Log::instance().write("xr-session", "xrEndSession=" + std::to_string(result));
        return;
    }
    static bool testEnabled=[] {wchar_t flag[2]{};return DWORD(0)==1 && flag[0]==L'1';}();
    if(testEnabled && submitted_frames%8==0) {
        wchar_t dir[2048]{};
        if(DWORD(0)>0) {
            auto path=std::filesystem::path(dir)/"retire-real-session.request";
            if(DeleteFileW(path.c_str())) {
                sessionRetireRequested=true;
                Log::instance().write("vk-lifetime","owned request to re-create active session");
                if(!reattachSession())return;
            }
        }
    }
    if(completeStereo && frame_pipeline::enabled && !xrExitRequested && !sessionRetireRequested){
        frame_pipeline::schedule(frame_pipeline::lastPresent);
        if(frame_pipeline::mode && frame_pipeline::worker){
            frame_pipeline::renderOwner.store(GetCurrentThreadId());
            frame_pipeline::pending.store(true);
            return;
        }
    }
    begin_render_frame();
}

bool openxr_session_get_latest_views(OpenXREyeRenderView output[2]) {
    std::lock_guard<std::mutex> lock(publishedViewMutex);
    if (!output || !latest_render_views_valid) return false;
    output[0] = latest_render_views[0];
    output[1] = latest_render_views[1];
    return true;
}

bool openxr_session_get_latest_controller_snapshot(OpenXRControllerSnapshot* output) {
    if (!output) return false;
    if (!controller_input_enabled) {
        *output = {};
        return false;
    }
    std::lock_guard<std::mutex> lock(controller_snapshot_mutex);
    if (!latest_controller_snapshot_valid) {
        *output = {};
        return false;
    }
    *output = latest_controller_snapshot;
    return true;
}

bool openxr_session_recent_room_frame(const OpenXRControllerSnapshot& sample) {
    return session_running && !session_stop_pending && session_state==XR_SESSION_STATE_FOCUSED &&
        submitted_room.fresh(sample,GetTickCount64());
}

bool openxr_session_get_latest_input_surface(OpenXRInputSurface* output) {
    if (!output || !latest_input_surface_valid) {
        if (output) *output = {};
        return false;
    }
    *output = latest_input_surface;
    return true;
}

void openxr_session_mark_rendered_views(const OpenXREyeRenderView input[2]) {
    if (!input || !latest_render_views_valid) return;
    rendered_views[0] = input[0];
    rendered_views[1] = input[1];
    rendered_views_valid = true;
    rendered_view_sequence = latest_view_sequence;
}

uint64_t openxr_session_get_reference_space_generation() {
    return reference_space_generation.load(std::memory_order_acquire);
}

bool openxr_session_ui_haptic(uint32_t hand,float strength){
    if(openxr_private_quit_in_progress())return false;
    frame_pipeline::join();
    if(hand>=2||!p_apply_haptic||!controller_ui_haptic_action||!controller_actions_attached||!session_running||session_state!=XR_SESSION_STATE_FOCUSED)return false;
    XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};info.action=controller_ui_haptic_action;info.subactionPath=controller_hand_paths[hand];
    XrHapticVibration pulse{XR_TYPE_HAPTIC_VIBRATION};pulse.duration=18000000;pulse.frequency=XR_FREQUENCY_UNSPECIFIED;pulse.amplitude=std::clamp(strength,0.f,.35f);
    const auto result=p_apply_haptic(session,&info,reinterpret_cast<const XrHapticBaseHeader*>(&pulse));
    static unsigned logs=0;if(logs++<16)Log::instance().write("ui-haptic","hand="+std::to_string(hand)+" result="+std::to_string(result));
    return XR_SUCCEEDED(result);
}

}  // namespace ts3vr
