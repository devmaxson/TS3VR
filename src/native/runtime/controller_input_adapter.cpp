#include "stock_sim_name.h"
#include "sim_grip.h"
#include "window_support.h"
#include "d3d9_hooks.h"
#include "vr_text_keyboard.h"
#include "stock_hand_mesh.h"
#include "controller_input_adapter.h"
#include "hand_ui_presentation.h"
#include "cas_grab_navigation.h"
#include "hand_panel_interaction.h"
#include "hand_ui_calibration.h"
#include "god_navigation.h"
#include "god_native_pick.h"
#include "reserved_trigger_release.h"
#include "god_menu.h"

#include "controller_interaction.h"
#include "frontend_ray_hand.h"
#include "placement_rotation_gesture.h"
#include "log.h"
#include "openxr_session.h"
#include "win32_util.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <vector>

namespace ts3vr {
static_assert(!town_wrist_control(kHandSimDetailBody) && !town_placement_control(kHandSimDetailBody));
static_assert(!town_wrist_control(kHandInteractionQueueFirst) && !town_placement_control(kHandInteractionQueueFirst));
namespace {

struct Vec3 {
    float x;
    float y;
    float z;
};

struct Quaternion {
    float x;
    float y;
    float z;
    float w;
};

bool enabled = false;
HWND game_window = nullptr;
ControllerInteractionState interaction_state{};
ControllerInteractionConfig interaction_config{};
bool configured = false;
bool left_mouse_down = false;
bool right_mouse_down = false;
bool stock_pie_transaction_active = false;
PieFirstReply stock_pie_first_reply{};
ControllerHand stock_pie_owner = ControllerHand::None;
ControllerPiePresentationState stock_pie_presentation{},stock_nointeraction_opening{};
InventorySelection inventory_selection{};
OpenXREyeRenderView stock_pie_press_views[2]{};
SpatialPieInputPlane stock_pie_input_plane{};
PieReadingTarget stock_pie_target{};
UiVec stock_pie_world_point{};
SpatialPieFacing stock_pie_facing{};ULONGLONG stock_pie_facing_tick=0;
bool stock_pie_marker_input=false;
float stock_pie_marker_offset_x=0,stock_pie_marker_offset_y=0;
std::array<bool,2> object_window_release{};
uint64_t native_press_hold_until=0,native_press_started=0;
GodPickRequest native_press_request{};
GodPickResult native_press_hit{};
ControllerHand hover_hand = ControllerHand::None;
std::atomic<uint32_t> tooltip_ray_owner{0};std::atomic<unsigned> tooltip_profile{4};ULONGLONG touch_hover_clear_at=0;
std::atomic<uint32_t> puck_hover{0};
std::atomic<bool> world_beam_visible{true};
ControllerHand right_mouse_owner = ControllerHand::None;
ControllerHand next_secondary_owner = ControllerHand::Left;
std::array<float, kControllerInteractionHandCount> previous_pointer_x{};
std::array<float, kControllerInteractionHandCount> previous_pointer_y{};
std::array<bool, kControllerInteractionHandCount> previous_pointer_valid{};
uint64_t last_snapshot_sequence = 0;
uint64_t last_periodic_log_sequence = 0;
ULONGLONG last_snapshot_tick_ms = 0;
bool stale_input_cancelled = false;
bool stock_ui_transaction_active = false;
std::atomic<uint64_t> frontend_pointer{0};
bool frontend_input_active=false;
FrontendRayHand frontend_ray;
std::atomic<unsigned> frontend_ray_owner{2};
bool stock_tool_transaction_active=false;
ControllerHand stock_tool_owner=ControllerHand::None;
struct NearStockDrag {
    bool active=false;
    UiPose hand{};
    bool placement_tool=false;
    uint64_t candidate=0,pressed=0;
    uint32_t scene=0;
    bool carrying=false;
    bool pinch=false,side=false,scenery=false;
    UiQuat projection{};
};
NearStockDrag near_drag{};
std::atomic<unsigned> physical_tool_hand{2};
std::atomic<uint64_t> live_pinch_id{0};
struct PinchCandidate {
    uint64_t id=0,space=0,until=0;
    OpenXRControllerPose pick{};
    unsigned mode=0;
    bool side=false;
};
std::array<PinchCandidate,2> pinch_targets{};
PlacementRotationGesture placement_rotation{};
uint32_t last_placement_epoch=0;
ULONGLONG last_placement_epoch_tick=0;
ControllerHand stock_ui_owner = ControllerHand::None;
uint32_t stock_ui_control_id = 0;
std::mutex cas_grab_mutex;
CasGrabNavigation cas_grab;
std::atomic<bool> cas_grab_owns_input{false};
struct TownToolTooltip {
    UiVec anchor{};
    OpenXRControllerPose aim{};
    uint64_t generation=0;
    unsigned hand=0;
};
std::mutex town_tool_tooltip_mutex;
TownToolTooltip town_tool_tooltip{};
std::atomic<uint64_t> town_tool_tooltip_until{0};
uint32_t town_marker_selection = 0;
ULONGLONG town_marker_selected_at = 0;
std::mutex spatial_ui_surfaces_mutex;
std::vector<ControllerSpatialUiSurface> spatial_ui_surfaces;
std::atomic<int> page_scroll_steps{0};
std::mutex stock_scroll_mutex;
std::vector<ControllerStockScrollRegion> stock_scroll_regions;
struct PendingNavigation {
    uint32_t id=0,hand=0;
    uint64_t generation=0;
    ULONGLONG started=0;
    bool awaiting_first_surface=false;
    bool hover_requested=false;
};
PendingNavigation pending_navigation;
std::mutex stock_time_controls_mutex;
std::vector<ControllerStockUiControlSnapshot> stock_time_controls;


uint32_t remembered_stock_speed = 0x47E97A02;
std::array<uint32_t, kControllerInteractionHandCount> direct_touch_latched_control{};
std::array<bool, kControllerInteractionHandCount> direct_touch_requires_clear{};
std::array<UiVec,2> direct_touch_press_point{};
std::array<ULONGLONG,2> direct_touch_clear_since{};
std::array<GodPickPressGate,2> god_press_gate{};

constexpr float kUiPlaneDistanceMeters = 2.0f;
constexpr float kMinimumForwardDot = 0.02f;
constexpr float kHoverMotionThresholdPixelsSquared = 64.0f;
constexpr ULONGLONG kInputStaleTimeoutMs = 250;
constexpr float kLogicalFingertipMeters = 0.075f;
constexpr float kDirectTouchEnterDepthMeters = 0.015f;
constexpr float kDirectTouchReleaseDepthMeters = 0.030f;
constexpr uint32_t kStockPauseControl = 0x47E97A01;
constexpr uint32_t kStockNormalControl = 0x47E97A02;

bool set_cursor_client(float x, float y,bool notify_move=true);
bool send_primary_click();
bool send_mouse_flag(DWORD flag);
bool activate_hand_surface(uint32_t control,float x,float y,uint32_t hand,UiVec* marker_center=nullptr) {
    if(control==kHandSimHudOpen) {
        if(!sim_browser_available || sim_browser_layer!=SimBrowserLayer::Closed ||
           stock_pie_transaction_active || god_menu_stock_visible)return false;
        const bool open=!sim_hand_hud_open.load();
        set_sim_hand_hud_open(open,GetTickCount64());
        Log::instance().write("sim-hand-hud",open?"expanded":"collapsed");
        return true;
    }
    if((control&0xffff0000u)==0x57490000u){
        uint32_t generation=0;float width=0,height=0;
        {std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
            for(const auto& surface:spatial_ui_surfaces)if(surface.control_id==control){generation=surface.stock_map_generation;width=surface.stock_pixel_width;height=surface.stock_pixel_height;
                if(marker_center)*marker_center={surface.position_x,surface.position_y,surface.position_z};
                break;}}
        RECT client{};if(!GetClientRect(game_window,&client)||client.right<=0||client.bottom<=0||width<=0||height<=0)return false;
        // Managed UIMouseEventArgs uses the Stock UI canvas. Win32 mouse input
        // uses client pixels; these differ in the bounded test environment window.
        // Keep the actual Stock Pie centre aligned with its later native clicks.
        const bool editor = stock_town_editor_input_active();
        if(editor){
            bool forwarding=false;uint32_t scene=0;
            if(!stock_flow_input_active()&&stock_scene_tool_forwarding(forwarding,scene)&&forwarding&&!stock_town_tool_accepts_map_tags())
                return false;
        }
        uint32_t sequence = 0;
        const bool sent = (editor || god_world_info_active || god_automatic_markers_visible) && set_cursor_client(x,y) &&
            stock_world_info_click(control&0xffffu,generation,x*width/client.right,y*height/client.bottom,
                editor ? &sequence : nullptr);
        if (sent && editor) {
            town_marker_selection = sequence;
            town_marker_selected_at = GetTickCount64();
        }
        return sent;
    }
    if(control==kHandPageScrollUp || control==kHandPageScrollDown) {
        page_scroll_steps.fetch_add(control==kHandPageScrollUp?-1:1);
        Log::instance().write("hand-ui-scroll","viewport-only control="+std::to_string(control));
        return true;
    }
    bool opener=false;uint64_t generation=0;
    if(control>=0x1BA48C01 && control<=0x1BA48C08) {
        std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
        for(const auto& surface:spatial_ui_surfaces)if(surface.control_id==control) {
            opener=surface.stock_navigation_opener;generation=surface.reference_space_generation;break;
        }
    }
    // Whole Stock surfaces retain real mouse capture until physical release.
    // Compact authored controls and Direct Touch retain their existing click.
    const bool mode_button=control>=0x8FEFFA02u&&control<=0x8FEFFA04u;
    const bool drag=(control==kStudioViewport||(control>=0x54535080u && control<=0x5453509fu)||mode_button||control==kHandSimDetailBody||hand_interaction_queue_tile(control)||
        town_placement_control(control)) && hand<2;
    god_camera_button(control,GetTickCount64());
    const bool sent=set_cursor_client(x,y,false) && (drag?send_mouse_flag(MOUSEEVENTF_LEFTDOWN):send_primary_click());
    if(sent&&drag)left_mouse_down=true;
    if(sent && sim_category_id(control) && sim_browser_layer==SimBrowserLayer::Categories) {
        sim_browser_focus=control;sim_browser_request_at=GetTickCount64();sim_browser_request=control;
    }
    if(sent && opener) {
        pending_navigation={control,hand,generation,GetTickCount64()};
        Log::instance().write("hand-ui-navigation","requested Stock expand; pending tab="+std::to_string(control));
    }
    return sent;
}

bool finite(float value) {
    return std::isfinite(value);
}

bool normalize_quaternion(Quaternion& value) {
    const float length_squared =
        value.x * value.x + value.y * value.y + value.z * value.z + value.w * value.w;
    if (!finite(length_squared) || length_squared < 0.25f || length_squared > 4.0f) {
        return false;
    }
    const float inverse_length = 1.0f / std::sqrt(length_squared);
    value.x *= inverse_length;
    value.y *= inverse_length;
    value.z *= inverse_length;
    value.w *= inverse_length;
    return true;
}

Quaternion conjugate(const Quaternion& value) {
    return {-value.x, -value.y, -value.z, value.w};
}

Vec3 rotate(const Quaternion& quaternion, const Vec3& vector) {
    const Vec3 q{quaternion.x, quaternion.y, quaternion.z};
    const Vec3 t{
        2.0f * (q.y * vector.z - q.z * vector.y),
        2.0f * (q.z * vector.x - q.x * vector.z),
        2.0f * (q.x * vector.y - q.y * vector.x),
    };
    return {
        vector.x + quaternion.w * t.x + (q.y * t.z - q.z * t.y),
        vector.y + quaternion.w * t.y + (q.z * t.x - q.x * t.z),
        vector.z + quaternion.w * t.z + (q.x * t.y - q.y * t.x),
    };
}

thread_local bool god_reservation_sample_active=false,god_reservation_sample_owned=false;
bool current_god_input_reserved(){return god_reservation_sample_active?god_reservation_sample_owned:god_navigation_input_owned.load();}
struct GodReservationSampleScope {
    bool previous_active=god_reservation_sample_active,previous_owned=god_reservation_sample_owned;
    explicit GodReservationSampleScope(const OpenXRControllerSnapshot& sample){
        god_reservation_sample_owned=controller_god_reservation_for_sample(sample);god_reservation_sample_active=true;
    }
    ~GodReservationSampleScope(){god_reservation_sample_active=previous_active;god_reservation_sample_owned=previous_owned;}
};
bool vr_input_reserved(unsigned hand){return current_god_input_reserved()||sim_grip_reserves_input()||cas_grab_owns_input||hand_panel_blocks_input(hand);}

void cancel_cas_grab() {
    if (!cas_grab_owns_input) return;
    std::lock_guard<std::mutex> lock(cas_grab_mutex);
    cas_grab.cancel();
    cas_grab_owns_input = false;
}
bool world_pick_observation_reserved(unsigned hand){
    static const bool observe_during_god=[](){wchar_t flag[4]{};return GetEnvironmentVariableW(L"TS3VR_FIX_GOD_PICK_OBSERVATION",flag,4)>0&&flag[0]==L'1';}();
    // A God grab reserves actions. Keeping the same native query's camera
    // current is observation, not permission to press or to synthesize a hit.
    return observe_during_god?hand_panel_blocks_input(hand):vr_input_reserved(hand);
}

bool game_window_accepts_vr_input() {
    if (!game_window || !IsWindow(game_window)) return false;
    if (window_support_active()) return window_support_window(game_window);
    const HWND foreground = GetForegroundWindow();
    if (!foreground) return false;
    // Input coordinates are mapped against this exact client area. A modal or
    // error window can share TS3W's PID but must not receive globally injected
    // input using coordinates that belong to the render window.
    return foreground == game_window || IsChild(game_window, foreground) != FALSE;
}

bool client_extent(RECT& client, POINT& origin) {
    if (!game_window || !IsWindow(game_window) || !GetClientRect(game_window, &client)) {
        return false;
    }
    origin = {client.left, client.top};
    return client.right > client.left && client.bottom > client.top &&
        ClientToScreen(game_window, &origin) != FALSE;
}

bool project_controller_to_client(
    const OpenXRControllerPose& pose,
    const OpenXREyeRenderView views[2],
    float& pointer_x,
    float& pointer_y) {
    if (!pose.action_active || !pose.orientation_valid || !pose.position_valid ||
        !pose.orientation_tracked || !pose.position_tracked) {
        return false;
    }

    Quaternion controller_orientation{
        pose.orientation_x, pose.orientation_y, pose.orientation_z, pose.orientation_w};
    Quaternion head_orientation{
        views[0].orientation_x, views[0].orientation_y,
        views[0].orientation_z, views[0].orientation_w};
    if (!normalize_quaternion(controller_orientation) ||
        !normalize_quaternion(head_orientation)) {
        return false;
    }

    const Vec3 head_position{
        (views[0].position_x + views[1].position_x) * 0.5f,
        (views[0].position_y + views[1].position_y) * 0.5f,
        (views[0].position_z + views[1].position_z) * 0.5f,
    };
    const Quaternion inverse_head = conjugate(head_orientation);
    const Vec3 local_origin = rotate(inverse_head, {
        pose.position_x - head_position.x,
        pose.position_y - head_position.y,
        pose.position_z - head_position.z,
    });
    const Vec3 local_direction = rotate(
        inverse_head, rotate(controller_orientation, {0.0f, 0.0f, -1.0f}));
    if (!finite(local_origin.x) || !finite(local_origin.y) || !finite(local_origin.z) ||
        !finite(local_direction.x) || !finite(local_direction.y) || !finite(local_direction.z) ||
        local_direction.z >= -kMinimumForwardDot) {
        return false;
    }

    const float intersection_distance =
        (-kUiPlaneDistanceMeters - local_origin.z) / local_direction.z;
    if (!finite(intersection_distance) || intersection_distance <= 0.0f) return false;
    const float intersection_x = local_origin.x + local_direction.x * intersection_distance;
    const float intersection_y = local_origin.y + local_direction.y * intersection_distance;
    const float tangent_x = intersection_x / kUiPlaneDistanceMeters;
    const float tangent_y = intersection_y / kUiPlaneDistanceMeters;

    const float tangent_left = std::tan((std::min)(views[0].angle_left, views[1].angle_left));
    const float tangent_right = std::tan((std::max)(views[0].angle_right, views[1].angle_right));
    const float tangent_up = std::tan((std::max)(views[0].angle_up, views[1].angle_up));
    const float tangent_down = std::tan((std::min)(views[0].angle_down, views[1].angle_down));
    const float horizontal_extent = tangent_right - tangent_left;
    const float vertical_extent = tangent_up - tangent_down;
    if (!finite(horizontal_extent) || !finite(vertical_extent) ||
        horizontal_extent < 0.1f || vertical_extent < 0.1f) {
        return false;
    }
    const float normalized_x = (tangent_x - tangent_left) / horizontal_extent;
    const float normalized_y = (tangent_up - tangent_y) / vertical_extent;
    RECT client{};
    POINT ignored_origin{};
    if (!client_extent(client, ignored_origin)) return false;
    return controller_interaction_map_normalized_pointer(
        normalized_x, normalized_y,
        static_cast<float>(client.right - client.left),
        static_cast<float>(client.bottom - client.top), &pointer_x, &pointer_y);
}

bool project_controller_to_local_quad(
    const OpenXRControllerPose& pose,
    const OpenXRInputSurface& surface,
    float& pointer_x,
    float& pointer_y) {
    if (surface.mode != OpenXRInputSurfaceMode::LocalQuad ||
        surface.width <= 0.0f || surface.height <= 0.0f ||
        !pose.action_active || !pose.orientation_valid || !pose.position_valid ||
        !pose.orientation_tracked || !pose.position_tracked) {
        return false;
    }

    Quaternion controller_orientation{
        pose.orientation_x, pose.orientation_y, pose.orientation_z, pose.orientation_w};
    Quaternion quad_orientation{
        surface.orientation_x, surface.orientation_y,
        surface.orientation_z, surface.orientation_w};
    if (!normalize_quaternion(controller_orientation) ||
        !normalize_quaternion(quad_orientation)) {
        return false;
    }

    const Quaternion inverse_quad = conjugate(quad_orientation);
    const Vec3 local_origin = rotate(inverse_quad, {
        pose.position_x - surface.position_x,
        pose.position_y - surface.position_y,
        pose.position_z - surface.position_z,
    });
    const Vec3 local_direction = rotate(
        inverse_quad, rotate(controller_orientation, {0.0f, 0.0f, -1.0f}));
    if (!finite(local_origin.x) || !finite(local_origin.y) || !finite(local_origin.z) ||
        !finite(local_direction.x) || !finite(local_direction.y) ||
        !finite(local_direction.z) || local_direction.z >= -kMinimumForwardDot) {
        return false;
    }

    // The quad centre is this coordinate system's origin; its visible plane is z=0.
    const float intersection_distance = -local_origin.z / local_direction.z;
    if (!finite(intersection_distance) || intersection_distance <= 0.0f) return false;
    const float intersection_x = local_origin.x + local_direction.x * intersection_distance;
    const float intersection_y = local_origin.y + local_direction.y * intersection_distance;
    const float normalized_x = intersection_x / surface.width + 0.5f;
    const float normalized_y = 0.5f - intersection_y / surface.height;
    if(surface.corner_radius>0){
        const float x=std::max(0.f,std::abs(intersection_x)-surface.width*.5f+surface.corner_radius);
        const float y=std::max(0.f,std::abs(intersection_y)-surface.height*.5f+surface.corner_radius);
        if(x*x+y*y>surface.corner_radius*surface.corner_radius)return false;
    }
    RECT client{};
    POINT ignored_origin{};
    if (!client_extent(client, ignored_origin)) return false;
    return controller_interaction_map_normalized_pointer(
        normalized_x, normalized_y,
        static_cast<float>(client.right - client.left),
        static_cast<float>(client.bottom - client.top), &pointer_x, &pointer_y);
}

bool project_controller_to_spatial_ui(
    const OpenXRControllerPose& pose,
    uint32_t source_hand,
    uint64_t reference_space_generation,
    float& pointer_x,
    float& pointer_y,
    uint32_t& control_id, bool* inventory_exit=nullptr,uint32_t* tone_aim=nullptr,bool* selector=nullptr,
    float* panel_distance=nullptr,UiPose* panel_plane=nullptr) {
    if (!pose.action_active || !pose.orientation_valid || !pose.position_valid ||
        !pose.orientation_tracked || !pose.position_tracked) {
        return false;
    }
    Quaternion controller_orientation{
        pose.orientation_x, pose.orientation_y, pose.orientation_z, pose.orientation_w};
    if (!normalize_quaternion(controller_orientation)) return false;
    const Vec3 world_direction =
        rotate(controller_orientation, {0.0f, 0.0f, -1.0f});

    std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
    float nearest_distance = (std::numeric_limits<float>::max)();
    bool found = false;
    for (const auto& surface : spatial_ui_surfaces) {
        const bool captured=left_mouse_down&&stock_ui_transaction_active&&stock_ui_owner==static_cast<ControllerHand>(source_hand);
        if(captured&&surface.control_id!=stock_ui_control_id)continue;
        // The studio viewport is a last-resort hit. UI panels win even
        // when they have been moved behind the nominal character depth.
        if(found && surface.control_id==kStudioViewport)continue;
        if (!surface.active || (!surface.ray_enabled&&!captured) ||
            surface.anchor_hand == source_hand ||
            surface.reference_space_generation != reference_space_generation ||
            surface.width <= 0.0f || surface.height <= 0.0f ||
            surface.stock_right <= surface.stock_left ||
            surface.stock_bottom <= surface.stock_top) {
            continue;
        }
        Quaternion orientation{
            surface.orientation_x, surface.orientation_y,
            surface.orientation_z, surface.orientation_w};
        if (!normalize_quaternion(orientation)) continue;
        const Quaternion inverse = conjugate(orientation);
        const Vec3 local_origin = rotate(inverse, {
            pose.position_x - surface.position_x,
            pose.position_y - surface.position_y,
            pose.position_z - surface.position_z,
        });
        const Vec3 local_direction = rotate(inverse, world_direction);
        if (!finite(local_direction.z) || local_origin.z<-.005f || local_direction.z > -kMinimumForwardDot) {
            continue;
        }
        const float distance = -local_origin.z / local_direction.z;
        if (!finite(distance) || distance <= 0.0f || distance >= nearest_distance) continue;
        const auto& authoring=hand_ui_calibration_edit();
        const bool marker=(surface.control_id&0xffff0000u)==0x57490000u;
        if(marker&&!god_world_info_active&&source_hand!=hand_panel_ray_hand())continue;
        if(surface.control_id!=kStudioViewport &&
           !god_surface_in_reach(distance,marker,marker && stock_flow_input_active()))continue;
        // Mere proximity is not Direct Touch ownership; the common ray remains valid.
        const float x = local_origin.x + local_direction.x * distance;
        const float y = local_origin.y + local_direction.y * distance;
        const float normalized_x = x / surface.width + 0.5f;
        const float normalized_y = 0.5f - y / surface.height;
        const bool outside=normalized_x<0 || normalized_x>1 || normalized_y<0 || normalized_y>1;
        if(!captured && outside)continue;
        if(captured && outside && inventory_exit && stock_ui_control_id==kHandSimDetailBody &&
           sim_browser_layer==SimBrowserLayer::Detail && sim_browser_focus==0x1BA48C06 &&
           stock_inventory_dragging()){
            *inventory_exit=true;
            continue;
        }
        const float stock_x = surface.stock_left + normalized_x *
            (surface.stock_right - surface.stock_left);
        const float stock_y = surface.stock_top + normalized_y *
            (surface.stock_bottom - surface.stock_top);
        if(!captured && !surface.on_content(stock_x,stock_y))continue;
        RECT client{};
        POINT origin{};
        if(surface.stock_pixel_width<=0 || surface.stock_pixel_height<=0 ||
           !client_extent(client,origin) ||
           !controller_interaction_map_normalized_pointer(
               stock_x/surface.stock_pixel_width,stock_y/surface.stock_pixel_height,
               static_cast<float>(client.right-client.left),
               static_cast<float>(client.bottom-client.top),&pointer_x,&pointer_y))continue;
        control_id = surface.control_id;
        if(panel_distance)*panel_distance=distance;
        if(panel_plane) {
            panel_plane->p={surface.position_x,surface.position_y,surface.position_z};
            panel_plane->q={orientation.x,orientation.y,orientation.z,orientation.w};
        }
        if(selector)*selector=surface.queue_tone_selector;
        if(tone_aim)*tone_aim=control_id==kHandInteractionQueuePopup ?
            1u+uint32_t(std::clamp(normalized_y,0.f,1.f)*65534.f):0u;
        nearest_distance = distance;
        found = true;
    }
    const auto marker_hand=god_world_info_active?god_world_info_hand.load():hand_panel_ray_hand();
    if(found&&(control_id&0xffff0000u)==0x57490000u&&source_hand==marker_hand)
        god_world_info_hit_distance=nearest_distance;
    return found;
}

bool project_logical_touch_to_spatial_ui(
    const OpenXRControllerPose& pose,
    uint32_t source_hand,
    uint64_t reference_space_generation,
    bool contact_latched,
    float& pointer_x,
    float& pointer_y,
    uint32_t& control_id) {
    if (!pose.action_active || !pose.orientation_valid || !pose.position_valid ||
        !pose.orientation_tracked || !pose.position_tracked) return false;
    Quaternion controller_orientation{
        pose.orientation_x, pose.orientation_y, pose.orientation_z, pose.orientation_w};
    if (!normalize_quaternion(controller_orientation)) return false;
    const Vec3 tip_offset = rotate(
        controller_orientation, {stock_hand_touch_tip(source_hand).x,stock_hand_touch_tip(source_hand).y,stock_hand_touch_tip(source_hand).z});
    const Vec3 tip{
        pose.position_x + tip_offset.x,
        pose.position_y + tip_offset.y,
        pose.position_z + tip_offset.z};

    struct TouchSample {Vec3 tip{};uint64_t tick=0,generation=~0ull;};
    static std::array<TouchSample,2> previous{};
    if(source_hand>=previous.size())return false;
    const auto prior=previous[source_hand];const auto now=GetTickCount64();
    const auto delta=Vec3{tip.x-prior.tip.x,tip.y-prior.tip.y,tip.z-prior.tip.z};
    const bool sweep_valid=prior.tick&&now-prior.tick<150&&prior.generation==reference_space_generation&&
        delta.x*delta.x+delta.y*delta.y+delta.z*delta.z<.15f*.15f;
    previous[source_hand]={tip,now,reference_space_generation};

    std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
    float nearest_depth = (std::numeric_limits<float>::max)();
    bool found = false;
    for (const auto& surface : spatial_ui_surfaces) {
        if (!surface.active || surface.anchor_hand == source_hand ||
            surface.reference_space_generation != reference_space_generation ||
            surface.width <= 0.0f || surface.height <= 0.0f ||
            surface.stock_right <= surface.stock_left ||
            surface.stock_bottom <= surface.stock_top) continue;
        if (is_text_keyboard_control(surface.control_id)||surface.control_id==kTextKeyboardGap||surface.control_id==kLessonBody||surface.control_id==kLessonPractice||surface.control_id==kStudioViewport) continue;
        if (contact_latched && direct_touch_latched_control[source_hand] != 0 &&
            surface.control_id != direct_touch_latched_control[source_hand]) continue;
        Quaternion orientation{
            surface.orientation_x, surface.orientation_y,
            surface.orientation_z, surface.orientation_w};
        if (!normalize_quaternion(orientation)) continue;
        Vec3 local = rotate(conjugate(orientation), {
            tip.x - surface.position_x,
            tip.y - surface.position_y,
            tip.z - surface.position_z});
        if (!hand_ui_direct_touch_contact(
                local.x, local.y, local.z, surface.width, surface.height,
                contact_latched, kDirectTouchEnterDepthMeters,
                kDirectTouchReleaseDepthMeters)) {
            if(contact_latched||!sweep_valid)continue;
            const auto old=rotate(conjugate(orientation),{prior.tip.x-surface.position_x,
                prior.tip.y-surface.position_y,prior.tip.z-surface.position_z});
            float x=0,y=0;
            if(!hand_ui_direct_touch_sweep(old.x,old.y,old.z,local.x,local.y,local.z,
                surface.width,surface.height,x,y))continue;
            local={x,y,0};
        }
        const float depth = std::abs(local.z);
        if (depth >= nearest_depth) continue;
        const float normalized_x = local.x / surface.width + 0.5f;
        const float normalized_y = 0.5f - local.y / surface.height;
        const float stock_x = surface.stock_left + normalized_x *
            (surface.stock_right - surface.stock_left);
        const float stock_y = surface.stock_top + normalized_y *
            (surface.stock_bottom - surface.stock_top);
        if(!contact_latched && !surface.on_content(stock_x,stock_y))continue;
        RECT client{};
        POINT origin{};
        if (surface.stock_pixel_width <= 0.0f || surface.stock_pixel_height <= 0.0f ||
            !client_extent(client, origin) ||
            !controller_interaction_map_normalized_pointer(
                stock_x / surface.stock_pixel_width,
                stock_y / surface.stock_pixel_height,
                static_cast<float>(client.right - client.left),
                static_cast<float>(client.bottom - client.top),
                &pointer_x, &pointer_y)) continue;
        control_id = surface.control_id;
        nearest_depth = depth;
        found = true;
    }
    return found;
}

bool stock_control_client_point(uint32_t control_id, float& pointer_x, float& pointer_y) {
    std::lock_guard<std::mutex> lock(stock_time_controls_mutex);
    const auto found = std::find_if(
        stock_time_controls.begin(), stock_time_controls.end(),
        [&](const auto& control) {
            return control.control_id == control_id && control.enabled &&
                control.stock_pixel_width > 0.0f && control.stock_pixel_height > 0.0f;
        });
    if (found == stock_time_controls.end()) return false;
    RECT client{};
    POINT origin{};
    if (!client_extent(client, origin) ||
        !controller_interaction_map_normalized_pointer(
            found->stock_x / found->stock_pixel_width,
            found->stock_y / found->stock_pixel_height,
            static_cast<float>(client.right - client.left),
            static_cast<float>(client.bottom - client.top),
            &pointer_x, &pointer_y)) return false;
    return true;
}

bool activate_stock_time_control(uint32_t control_id, float& pointer_x, float& pointer_y) {
    return stock_control_client_point(control_id,pointer_x,pointer_y) &&
        set_cursor_client(pointer_x,pointer_y) && send_primary_click();
}

uint32_t selected_stock_speed() {
    std::lock_guard<std::mutex> lock(stock_time_controls_mutex);
    const auto found = std::find_if(
        stock_time_controls.begin(), stock_time_controls.end(),
        [](const auto& control) {
            return control.control_id >= kStockPauseControl &&
                control.control_id <= 0x47E97A05 && control.selected;
        });
    return found == stock_time_controls.end() ? 0u : found->control_id;
}

bool set_cursor_client(float x, float y,bool notify_move) {
    if (window_support_active()) return window_support_cursor(game_window,x,y,notify_move);
    RECT client{};
    POINT origin{};
    if (!client_extent(client, origin)) return false;
    const LONG width = client.right - client.left;
    const LONG height = client.bottom - client.top;
    POINT point{
        origin.x + static_cast<LONG>(std::lround(std::clamp(x, 0.0f, static_cast<float>(width - 1)))),
        origin.y + static_cast<LONG>(std::lround(std::clamp(y, 0.0f, static_cast<float>(height - 1)))),
    };
    const HWND hit=WindowFromPoint(point);
    if(hit!=game_window && !IsChild(game_window,hit))return false;
    if(!SetCursorPos(point.x,point.y))return false;
    // Same-position input still matters after Stock changes its menu tree or
    // picker ownership. Deliver actual coordinates, never a fake displacement.
    if(notify_move)PostMessageW(game_window,WM_MOUSEMOVE,left_mouse_down?MK_LBUTTON:0,
        MAKELPARAM(point.x-origin.x,point.y-origin.y));
    return true;
}

bool cursor_hits_game_client() {
    if (window_support_active()) return window_support_window(game_window);
    POINT point{};if(!GetCursorPos(&point))return false;
    const HWND hit=WindowFromPoint(point);
    return game_window_accepts_vr_input() && (hit==game_window || IsChild(game_window,hit));
}

bool send_mouse_flag(DWORD flag) {
    if (window_support_active()) return window_support_mouse(game_window,flag);
    arm_stock_input_diagnostic(flag);
    // A partly off-screen/covered client must never click the taskbar or a
    // different app. Always permit release of an already injected button.
    if((flag&(MOUSEEVENTF_LEFTDOWN|MOUSEEVENTF_RIGHTDOWN)) && !cursor_hits_game_client())return false;
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flag;
    return SendInput(1, &input, sizeof(input)) == 1;
}

bool send_primary_click() {
    if (window_support_active()) return window_support_mouse(game_window,MOUSEEVENTF_LEFTDOWN)&&window_support_mouse(game_window,MOUSEEVENTF_LEFTUP);
    if(!cursor_hits_game_client())return false;
    // Diagnose actual OS hit ownership, separately from XrSession focus and
    // successful IPC. A preview can share the game PID and still cover it.
    static unsigned destination_logs=0;
    if(destination_logs<32) {
        POINT at{};GetCursorPos(&at);const HWND target=WindowFromPoint(at);DWORD pid=0;
        GetWindowThreadProcessId(target,&pid);wchar_t klass[128]{};GetClassNameW(target,klass,128);
        Log::instance().write("controller-click-destination","game="+std::to_string(reinterpret_cast<uintptr_t>(game_window))+
            " hit="+std::to_string(reinterpret_cast<uintptr_t>(target))+" pid="+std::to_string(pid)+" class="+utf8(klass));
        ++destination_logs;
    }
    INPUT input[2]{};
    input[0].type = INPUT_MOUSE;
    input[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    input[1].type = INPUT_MOUSE;
    input[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    const UINT sent = SendInput(2, input, sizeof(INPUT));
    if (sent == 2) return true;

    // A partial SendInput must never leave Sims or another foreground window
    // with a synthetic primary button held. The adapter treats the stock
    // transaction as unavailable and fails open for the rest of this physical
    // trigger gesture.
    send_mouse_flag(MOUSEEVENTF_LEFTUP);
    return false;
}

bool send_escape() {
    if (window_support_active()) return window_support_key(game_window,VK_ESCAPE);
    INPUT input[2]{};
    input[0].type = INPUT_KEYBOARD;
    input[0].ki.wVk = VK_ESCAPE;
    input[1] = input[0];
    input[1].ki.dwFlags = KEYEVENTF_KEYUP;
    return SendInput(2, input, sizeof(INPUT)) == 2;
}

bool send_stock_placement_rotate(int direction) {
    if (window_support_active()) return direction&&window_support_key(game_window,direction<0?VK_OEM_COMMA:VK_OEM_PERIOD);
    if(!game_window_accepts_vr_input()||!direction)return false;
    INPUT input[2]{};
    input[0].type=INPUT_KEYBOARD;
    input[0].ki.wVk=direction<0?VK_OEM_COMMA:VK_OEM_PERIOD;
    input[1]=input[0];input[1].ki.dwFlags=KEYEVENTF_KEYUP;
    const UINT sent=SendInput(2,input,sizeof(INPUT));
    if(sent==2)return true;
    // An incomplete OS injection cannot leave the Stock rotate key held.
    SendInput(1,&input[1],sizeof(INPUT));
    return false;
}

const char* hand_name(ControllerHand hand) {
    if (hand == ControllerHand::Left) return "left";
    if (hand == ControllerHand::Right) return "right";
    return "none";
}

const char* transition_name(ControllerPrimaryTransition transition) {
    switch (transition) {
        case ControllerPrimaryTransition::Begin: return "begin";
        case ControllerPrimaryTransition::Hold: return "hold";
        case ControllerPrimaryTransition::Commit: return "commit";
        case ControllerPrimaryTransition::Cancel: return "cancel";
        case ControllerPrimaryTransition::BusyIgnored: return "busy-ignored";
        default: return "none";
    }
}

const char* cancel_reason_name(ControllerCancelReason reason) {
    switch (reason) {
        case ControllerCancelReason::ReleasedInDeadzone: return "released-in-deadzone";
        case ControllerCancelReason::SessionNotFocused: return "session-not-focused";
        case ControllerCancelReason::SampleIncomplete: return "sample-incomplete";
        case ControllerCancelReason::TrackingLost: return "tracking-lost";
        case ControllerCancelReason::PointerLost: return "pointer-lost";
        case ControllerCancelReason::ActionLost: return "action-lost";
        case ControllerCancelReason::ReferenceSpaceChanged: return "reference-space-changed";
        default: return "none";
    }
}

void log_transition(
    ControllerHand hand,
    const ControllerHandInteractionOutput& output,
    const ControllerInteractionFrameOutput& frame,
    uint64_t sequence) {
    if (output.primary_transition == ControllerPrimaryTransition::None ||
        output.primary_transition == ControllerPrimaryTransition::Hold) {
        return;
    }
    std::ostringstream detail;
    detail << "sequence=" << sequence << " hand=" << hand_name(hand)
           << " primary=" << transition_name(output.primary_transition)
           << " owner=" << hand_name(frame.owner)
           << " sector=" << frame.selected_sector
           << " committed=" << frame.committed_sector
           << " direction=" << std::fixed << std::setprecision(2)
           << frame.direction_x << ',' << frame.direction_y
           << " reason=" << cancel_reason_name(output.cancel_reason);
    Log::instance().write("controller-input", detail.str());
}

void clear_frontend_pointer() {
    if(frontend_pointer.exchange(0))stock_frontend_target(0);
}
void release_injected_buttons(bool preserve_open_pie=false) {
    if(frontend_input_active)clear_frontend_pointer();
    if (left_mouse_down) {
        // Focus may already belong to another process. Release the synthetic
        // button globally, but never route an Escape key to an unrelated app.
        send_mouse_flag(MOUSEEVENTF_LEFTUP);
        left_mouse_down = false;
    }
    if (right_mouse_down) {
        send_mouse_flag(MOUSEEVENTF_RIGHTUP);
        right_mouse_down = false;
        right_mouse_owner = ControllerHand::None;
    }
    if(!preserve_open_pie){
        stock_pie_transaction_active = false;
        stock_pie_owner = ControllerHand::None;
        stock_pie_presentation.active = false;
    }
    stock_ui_transaction_active = false;
    placement_rotation.reset();
    last_placement_epoch=0;
    last_placement_epoch_tick=0;
    stock_ui_owner = ControllerHand::None;
    stock_ui_control_id = 0;
    stock_tool_transaction_active=false;stock_tool_owner=ControllerHand::None;near_drag={};live_pinch_id=0;physical_tool_hand=2;pinch_targets={};
}

void log_stock_pie_gateway(
    const char* action,
    ControllerHand hand,
    float x,
    float y,
    uint64_t sequence,
    const char* detail_text) {
    std::ostringstream detail;
    detail << "sequence=" << sequence
           << " stock-pie=" << action
           << " hand=" << hand_name(hand)
           << " cursor=" << std::fixed << std::setprecision(2) << x << ',' << y
           << " gateway=stock-pie-hitmask"
           << " detail=" << detail_text;
    Log::instance().write("controller-input", detail.str());
}

void cancel_stalled_interaction(const char* reason) {
    ControllerInteractionFrameInput invalid{};
    invalid.session_focused = false;
    invalid.sample_complete = false;
    const ControllerInteractionFrameOutput output = controller_interaction_update(
        &interaction_state, invalid, interaction_config);
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        log_transition(
            static_cast<ControllerHand>(index), output.hands[index], output,
            last_snapshot_sequence);
    }
    release_injected_buttons();
    stale_input_cancelled = true;
    Log::instance().write("controller-input", std::string(reason) + " fail-open release");
}

void change_presentation_input(const OpenXRControllerSnapshot& snapshot, bool frontend) {
    release_injected_buttons();
    controller_interaction_reset(&interaction_state);
    for(unsigned i=0;i<2;++i) {
        interaction_state.trigger_requires_release[i]=snapshot.hands[i].trigger_pressed;
        interaction_state.back_requires_release[i]=snapshot.hands[i].back_pressed;
    }
    previous_pointer_valid.fill(false);
    if(frontend!=frontend_input_active) {
        const auto preferred=stock_frontend_preferred_hand();
        frontend_ray.reset(static_cast<ControllerHand>(preferred));
        frontend_ray_owner=preferred;
    }
    clear_frontend_pointer();
    frontend_input_active=frontend;
    Log::instance().write("stock-game-flow", frontend ? "controller input follows Stock quad" : "controller input follows stereo surfaces");
}

void frontend_controller_tick(const OpenXRControllerSnapshot& snapshot,const OpenXRInputSurface& surface) {
    ControllerInteractionFrameInput input{};
    input.session_focused=snapshot.session_focused&&game_window_accepts_vr_input();
    input.sample_complete=snapshot.sample_complete;
    input.reference_space_generation=snapshot.reference_space_generation;
    std::array<FrontendRayHand::Input,2> activity{};
    for(unsigned i=0;i<2;++i) {
        const auto& hand=snapshot.hands[i];
        auto& current=input.hands[i];
        current.active=hand.active;
        current.pointer_valid=surface.frontend_interactive && project_controller_to_local_quad(hand.aim,surface,current.pointer_x,current.pointer_y);
        current.tracking_valid=hand.aim.orientation_tracked&&hand.aim.position_tracked;
        current.trigger={surface.frontend_interactive&&hand.trigger_active,hand.trigger_pressed};
        current.back={surface.frontend_back&&hand.back_active,hand.back_pressed};
        const auto buttons=static_cast<uint8_t>((hand.trigger_active&&hand.trigger_pressed?1:0)|
            (hand.secondary_active&&hand.secondary_pressed?2:0)|(hand.back_active&&hand.back_pressed?4:0)|
            (hand.grip_active&&hand.grip_pressed?8:0));
        activity[i]={current.active&&current.tracking_valid,buttons,
            hand.stick_active?std::hypot(hand.stick_x,hand.stick_y):0.f};
    }
    const auto output=controller_interaction_update(&interaction_state,input,interaction_config);
    const auto hover=frontend_ray.update(activity,output.owner,input.session_focused&&input.sample_complete);
    const auto selected=static_cast<unsigned>(hover);
    if(const auto prior=frontend_ray_owner.exchange(selected);prior!=selected)
        Log::instance().write("frontend-ray",std::string("deliberate owner=")+(selected?"right":"left"));
    for(unsigned i=0;i<2;++i) {
        const auto transition=output.hands[i].primary_transition;
        const auto& hand=input.hands[i];
        if(transition==ControllerPrimaryTransition::Begin) {
            left_mouse_down=set_cursor_client(hand.pointer_x,hand.pointer_y)&&send_mouse_flag(MOUSEEVENTF_LEFTDOWN);
            if(left_mouse_down) Log::instance().write("stock-game-flow","physical Stock quad down");
        }
        if(left_mouse_down&&(transition==ControllerPrimaryTransition::Commit||transition==ControllerPrimaryTransition::Cancel)) {
            if(hand.pointer_valid) set_cursor_client(hand.pointer_x,hand.pointer_y);
            send_mouse_flag(MOUSEEVENTF_LEFTUP);left_mouse_down=false;
        }
        if(i==selected&&output.hands[i].back.pressed) send_escape();
    }
    if(!input.session_focused||!input.sample_complete||!activity[selected].tracked) {clear_frontend_pointer();return;}
    const auto& hand=input.hands[selected];
    RECT client{};POINT origin{};
    if(!hand.pointer_valid||!client_extent(client,origin)) {clear_frontend_pointer();return;}
    // Compare with the last pixel actually delivered. Tiny controller
    // movements accumulate, and a menu can change under a steady ray.
    static ULONGLONG delivered_at=0;
    const auto tick=GetTickCount64();
    const auto former=frontend_pointer.load();
    if((!former || unsigned(former>>32)!=selected || tick-delivered_at>=160 ||
        std::lround(hand.pointer_x)!=std::lround(previous_pointer_x[selected]) ||
        std::lround(hand.pointer_y)!=std::lround(previous_pointer_y[selected])) &&
        set_cursor_client(hand.pointer_x,hand.pointer_y,true)){
        previous_pointer_x[selected]=hand.pointer_x;previous_pointer_y[selected]=hand.pointer_y;
        delivered_at=tick;
        const auto coord=[](float v){return 1u+uint32_t(std::clamp(std::lround(v),0l,65533l));};
        stock_frontend_target(coord(hand.pointer_x)|(coord(hand.pointer_y)<<16));
    }
    const auto pack=[](float value){return 1u+static_cast<uint32_t>(std::clamp(value,0.f,1.f)*65534.f);};
    frontend_pointer=uint64_t(pack(hand.pointer_x/client.right)) |
        (uint64_t(pack(hand.pointer_y/client.bottom))<<16) | (uint64_t(hover)<<32);
}

}  // namespace

unsigned controller_input_adapter_frontend_ray_hand() {
    const auto owner=frontend_ray_owner.load();
    return owner<2?owner:stock_frontend_preferred_hand();
}

bool controller_input_adapter_frontend_pointer(float& u,float& v,unsigned* hand) {
    const uint64_t value=frontend_pointer.load();
    if(!value)return false;
    u=((value&0xffff)-1)/65534.f;
    v=(((value>>16)&0xffff)-1)/65534.f;
    const unsigned owner=unsigned(value>>32);
    if(hand)*hand=owner;
    return owner<2;
}

ControllerCasGrabPose controller_input_adapter_cas_grab_pose(uint64_t space_generation) {
    std::lock_guard<std::mutex> lock(cas_grab_mutex);
    if (cas_grab.generation != space_generation) return {};
    return {cas_grab.offset, cas_grab.owner, cas_grab.second};
}

void controller_input_adapter_reset_cas_grab() {
    std::lock_guard<std::mutex> lock(cas_grab_mutex);
    cas_grab = {};
    cas_grab_owns_input = false;
}

void controller_input_adapter_configure(bool value, HWND window) {
    controller_input_adapter_reset_cas_grab();
    tooltip_ray_owner=0;town_tool_tooltip_until=0;puck_hover=0;
    StockTooltipContext tooltip{};stock_tooltip_context(false,tooltip);
    enabled = value;
    game_window = window;
    interaction_config = controller_interaction_default_config();
    controller_interaction_reset(&interaction_state);
    configured = true;
    left_mouse_down = false;
    right_mouse_down = false;
    stock_pie_transaction_active = false;
    stock_pie_owner = ControllerHand::None;
    stock_pie_presentation = {};stock_nointeraction_opening={};
    stock_ui_transaction_active = false;
    placement_rotation.reset();
    last_placement_epoch=0;
    last_placement_epoch_tick=0;
    stock_ui_owner = ControllerHand::None;
    stock_ui_control_id = 0;
    controller_input_adapter_set_spatial_ui_surfaces(nullptr, 0);
    controller_input_adapter_set_stock_time_controls(nullptr, 0);
    remembered_stock_speed = kStockNormalControl;
    direct_touch_latched_control.fill(0);
    direct_touch_requires_clear.fill(true);
    hover_hand = ControllerHand::None;
    right_mouse_owner = ControllerHand::None;
    previous_pointer_valid.fill(false);
    last_snapshot_sequence = 0;
    last_snapshot_tick_ms = GetTickCount64();
    stale_input_cancelled = false;
    Log::instance().write(
        "controller-input",
        std::string("adapter ") + (enabled ? "enabled" : "disabled") +
            " mode=OpenXR-actions-to-stock-Win32-input fail-open=true");
}

uint32_t controller_input_adapter_puck_hover() { return puck_hover.load(); }
bool controller_world_beam_visible(){return world_beam_visible.load(std::memory_order_relaxed);}

uint64_t controller_input_adapter_live_pinch(){return live_pinch_id.load();}
bool controller_input_adapter_physical_tool(unsigned hand){return hand<2 && physical_tool_hand.load()==hand;}
unsigned controller_input_adapter_tooltip_profile(){return tooltip_profile.load();}
uint32_t controller_input_adapter_tooltip_ray_owner(){
    if(GetTickCount64()<sim_grip_tip_until.load() && !god_menu_stock_visible)
        return 0x5453FE10u+std::min(6u,sim_grip_tip.load());
    const auto owner=tooltip_ray_owner.load();
    if(owner)return owner;
    const auto until=town_tool_tooltip_until.load();
    return until&&GetTickCount64()<until&&stock_town_editor_input_active()&&!god_menu_stock_visible
        ? kTownToolTooltipRay : 0;
}

uint32_t controller_input_adapter_world_marker_epoch(uint32_t control){
    if((control&0xffff0000u)!=0x57490000u||god_menu_stock_visible||
       (!stock_town_editor_input_active()&&!god_world_info_active&&!god_automatic_markers_visible))return 0;
    std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
    const auto found=std::find_if(spatial_ui_surfaces.begin(),spatial_ui_surfaces.end(),
        [control](const auto& surface){return surface.active&&surface.control_id==control;});
    return found==spatial_ui_surfaces.end()?0:found->stock_map_generation;
}

bool controller_input_adapter_town_tool_tooltip(uint64_t space_generation, UiVec& anchor) {
    std::lock_guard<std::mutex> lock(town_tool_tooltip_mutex);
    if(controller_input_adapter_tooltip_ray_owner()!=kTownToolTooltipRay||
       town_tool_tooltip.generation!=space_generation)return false;
    anchor=town_tool_tooltip.anchor;
    return true;
}
void controller_input_adapter_set_stock_scroll_regions(const ControllerStockScrollRegion* regions,size_t count){
    std::lock_guard<std::mutex> guard(stock_scroll_mutex);stock_scroll_regions.clear();
    if(regions&&count)stock_scroll_regions.assign(regions,regions+count);
    static size_t logged_count=~size_t(0);if(count!=logged_count){logged_count=count;
        Log::instance().write("stock-ui-scroll-regions","count="+std::to_string(count));}
}


void controller_input_adapter_set_window(HWND window) {
    game_window = window;
}

void begin_stock_pie_presentation(const OpenXRControllerSnapshot& snapshot,uint32_t index,
                                  const OpenXREyeRenderView* views,bool views_available,
                                  float x,float y,ULONGLONG now_ms,bool inventory=false,const GodPickResult* target=nullptr,const UiVec* marker_center=nullptr) {
    if(views_available)std::copy_n(views,2,stock_pie_press_views);
    if(stock_pie_marker_input&&views_available){
        // A marker invokes Stock at its UI action coordinate,
        // which is not the original ray's desktop projection.
        // Freeze a controller-facing input frame at Press and
        // align its neutral point to that exact Stock coordinate.
        // A stationary hand must not select/commit another option.
        const auto& aim=snapshot.hands[index].aim;
        for(auto& v:stock_pie_press_views){v.position_x=aim.position_x;v.position_y=aim.position_y;v.position_z=aim.position_z;
            v.orientation_x=aim.orientation_x;v.orientation_y=aim.orientation_y;v.orientation_z=aim.orientation_z;v.orientation_w=aim.orientation_w;}
        float px=0,py=0;
        if(project_controller_to_client(aim,stock_pie_press_views,px,py)){
            stock_pie_marker_offset_x=x-px;stock_pie_marker_offset_y=y-py;
        }else{stock_pie_marker_offset_x=0;stock_pie_marker_offset_y=0;}
    }
    stock_pie_transaction_active = true;
    stock_pie_first_reply.start(now_ms,!inventory && vr_pie_stick());
    stock_pie_owner = static_cast<ControllerHand>(index);
    stock_pie_presentation.active = true;
    stock_pie_presentation.target_anchored=false;
    stock_pie_target={};
    stock_pie_presentation.scale=vr_pie_scale();
    stock_pie_presentation.ray_contact={};
    stock_pie_presentation.ray_on_option={};
    stock_pie_presentation.inventory_sequence=inventory?inventory_selection.sequence:0;
    stock_pie_presentation.owner = index;
    stock_pie_presentation.pointer_x = x;
    stock_pie_presentation.pointer_y = y;
    RECT press_client{};POINT press_origin{};
    if(client_extent(press_client,press_origin)) {
        stock_pie_presentation.pointer_client_width=static_cast<float>(press_client.right-press_client.left);
        stock_pie_presentation.pointer_client_height=static_cast<float>(press_client.bottom-press_client.top);
    }
    stock_pie_presentation.current_pointer_x =
        x;
    stock_pie_presentation.current_pointer_y =
        y;
    const auto grip=ui_pose(snapshot.hands[index].grip);
    auto anchor=grip.p;
    stock_pie_presentation.anchor_position_x=anchor.x;
    stock_pie_presentation.anchor_position_y=anchor.y;
    stock_pie_presentation.anchor_position_z=anchor.z;
    if(views_available){
        const UiVec eye{(views[0].position_x+views[1].position_x)*.5f,(views[0].position_y+views[1].position_y)*.5f,(views[0].position_z+views[1].position_z)*.5f};
        const auto to=ui_rotate({views[0].orientation_x,views[0].orientation_y,views[0].orientation_z,views[0].orientation_w},{0,0,1});
        const auto opening=ui_euler(0,std::atan2(to.x,to.z)*57.2957795f,0);
        anchor=grip.p+ui_rotate(opening,{0,0,-.12f});
        // Preserve the HMD-accepted message placement independently of
        // this tiny Pie-only presentation adjustment. No new lifetime.
        SpatialPieFacing message_facing;
        const auto mq=message_facing.begin(anchor,eye,std::atan2(to.x,to.z)*57.2957795f,grip.p);
        stock_nointeraction_opening=stock_pie_presentation;
        stock_nointeraction_opening.sequence=snapshot.sequence;
        stock_nointeraction_opening.reference_space_generation=snapshot.reference_space_generation;
        stock_nointeraction_opening.anchor_position_x=anchor.x;stock_nointeraction_opening.anchor_position_y=anchor.y;stock_nointeraction_opening.anchor_position_z=anchor.z;
        stock_nointeraction_opening.anchor_orientation_x=mq.x;stock_nointeraction_opening.anchor_orientation_y=mq.y;stock_nointeraction_opening.anchor_orientation_z=mq.z;stock_nointeraction_opening.anchor_orientation_w=mq.w;
        anchor=inventory?eye+ui_rotate(hand_panel_heading({views[0].orientation_x,views[0].orientation_y,
            views[0].orientation_z,views[0].orientation_w}),{0,-.055f,-.48f})
            :grip.p+ui_rotate(opening,{0,0,-.125f})+UiVec{0,grip.p.y-eye.y>.10f?-.06f:.06f,0};
        stock_pie_facing.follow_viewer=true;
        stock_pie_facing.physical_hand_angles=true;
        auto q=inventory?opening:stock_pie_facing.begin(anchor,eye,std::atan2(to.x,to.z)*57.2957795f,grip.p);
        // The accepted map tag has its own tracking-space position. A
        // physical world pick here would address the lot behind the tag.
        if(!inventory && stock_pie_marker_input && marker_center && vr_pie_at_target() &&
           std::isfinite(ui_length(*marker_center-eye)) && ui_length(*marker_center-eye)>.04f){
            stock_pie_target={*marker_center,snapshot.reference_space_generation};
            anchor=pie_reading_anchor(*marker_center,eye,to*(-1.f));
            q=stock_pie_facing.begin(anchor,eye,std::atan2(to.x,to.z)*57.2957795f,grip.p);
            stock_pie_presentation.target_anchored=true;
        }
        if(!inventory && !stock_pie_marker_input && vr_pie_at_target() && target && target->valid &&
           target->hand==index && target->generation==snapshot.reference_space_generation &&
           now_ms>=target->tick && now_ms-target->tick<180){
            const auto aim=ui_pose(snapshot.hands[index].aim);
            const auto along=target->local-aim.p;
            const auto distance=ui_length(along);
            if(pie_world_anchor_in_reach(distance,god_world_reach())){
                const auto proposed=pie_reading_anchor(target->local,eye,to*(-1.f));
                if(ui_length(eye-proposed)>.08f){
                    q=stock_pie_facing.begin(proposed,eye,std::atan2(to.x,to.z)*57.2957795f,grip.p);
                    stock_pie_world_point=target->world;
                    stock_pie_target={target->local,snapshot.reference_space_generation};
                    anchor=proposed;
                    stock_pie_presentation.target_anchored=true;
                    Log::instance().write("spatial-pie","target anchor from matched native pick");
                }
            }
        }
        stock_pie_facing_tick=now_ms;
        stock_pie_presentation.anchor_position_x=anchor.x;stock_pie_presentation.anchor_position_y=anchor.y;stock_pie_presentation.anchor_position_z=anchor.z;
        stock_pie_presentation.anchor_orientation_x=q.x;stock_pie_presentation.anchor_orientation_y=q.y;
        stock_pie_presentation.anchor_orientation_z=q.z;stock_pie_presentation.anchor_orientation_w=q.w;
    }
    stock_pie_presentation.sequence = snapshot.sequence;
    stock_pie_presentation.presentation_update_sequence =
        snapshot.sequence;
    stock_pie_presentation.reference_space_generation =
        snapshot.reference_space_generation;
}

void controller_input_adapter_tick() {
    if (!configured || !enabled) return;

    OpenXRControllerSnapshot snapshot{};
    OpenXREyeRenderView views[2]{};
    struct PendingInventoryPie {
        ULONGLONG released=0;
        uint64_t generation=0, world=0;
        uint32_t hand=0;
        float x=0,y=0;
        OpenXRControllerHandState pose{};
    };
    static PendingInventoryPie pending_inventory;
    struct PendingWorldDrop {
        GodPickRequest request{};
        uint64_t world=0, object=0;
        ULONGLONG until=0;
    };
    static PendingWorldDrop world_drop;
    static uint64_t opening_phone_press=0;
    static bool stick_ready=false;
    static bool stick_commit=false;
    static UiVec stick_held{};
    const ULONGLONG now_ms = GetTickCount64();
    static RightStickUiState right_ui;
    struct TownWristPress { uint32_t control=0; unsigned hand=0; uint64_t generation=0; };
    static TownWristPress town_wrist_press;
    if (!game_window_accepts_vr_input() && (left_mouse_down || right_mouse_down) &&
        !stale_input_cancelled) {
        cancel_stalled_interaction("foreground lost between XR samples");
    }
    if (!openxr_session_get_latest_controller_snapshot(&snapshot)) {
        puck_hover=0;
        if(now_ms-last_snapshot_tick_ms>=kInputStaleTimeoutMs){
            cancel_cas_grab();town_wrist_press={};town_locations_open=false;
        }
        placement_rotation.reset();
        tooltip_ray_owner=0;StockTooltipContext tooltip{};stock_tooltip_context(false,tooltip);
        if ((left_mouse_down || right_mouse_down || interaction_state.interaction_active) &&
            now_ms - last_snapshot_tick_ms >= kInputStaleTimeoutMs &&
            !stale_input_cancelled) {
            cancel_stalled_interaction("controller snapshot unavailable/stale");
        }
        return;
    }
    if (snapshot.sequence == last_snapshot_sequence) {
        if(now_ms-last_snapshot_tick_ms>=kInputStaleTimeoutMs){
            puck_hover=0;
            placement_rotation.reset();
            cancel_cas_grab();
            town_wrist_press={};town_locations_open=false;
        }
        if ((left_mouse_down || right_mouse_down || interaction_state.interaction_active) &&
            now_ms - last_snapshot_tick_ms >= kInputStaleTimeoutMs &&
            !stale_input_cancelled) {
            cancel_stalled_interaction("controller snapshot stalled");
        }
        return;
    }
    last_snapshot_sequence = snapshot.sequence;
    last_snapshot_tick_ms = now_ms;
    stale_input_cancelled = false;
    OpenXRInputSurface current_surface{};
    const bool frontend=openxr_session_get_latest_input_surface(&current_surface)&&
        current_surface.reference_space_generation==snapshot.reference_space_generation&&
        current_surface.mode==OpenXRInputSurfaceMode::LocalQuad;
    static bool waiting_for_stock=false,previous_loading_screen=false,previous_frontend_interactive=false;
    const bool stock_wait=stock_wait_input_blocked.load();
    if(stock_wait || frontend || !snapshot.session_focused || !sim_browser_available ||
       sim_browser_layer!=SimBrowserLayer::Closed || stock_pie_transaction_active || god_menu_stock_visible)
        set_sim_hand_hud_open(false,0);
    const bool loading_screen=frontend && current_surface.loading_screen;
    const bool interactive=frontend && current_surface.frontend_interactive;
    if (sim_browser_layer!=SimBrowserLayer::Closed &&
        (stock_wait||frontend||!sim_browser_available||!snapshot.session_focused||
         !snapshot.sample_complete||stock_pie_transaction_active||god_menu_stock_visible)) {
        close_sim_browser();pending_navigation={};
    }
    static uint64_t previous_world_input_generation=0;
    const auto world_input_generation=stock_world_input_generation.load();
    const bool new_world=world_input_generation!=previous_world_input_generation;
    if(stock_wait!=waiting_for_stock || frontend!=frontend_input_active || loading_screen!=previous_loading_screen ||
        interactive!=previous_frontend_interactive || new_world)
        change_presentation_input(snapshot,frontend);
    previous_world_input_generation=world_input_generation;
    if(new_world) {
        cancel_cas_grab();
        town_wrist_press={};
        town_locations_open=false;
        town_marker_selection=0;
        town_tool_tooltip_until=0;
        tooltip_ray_owner=0;
        close_sim_browser();sim_browser_available=false;
        right_ui={};
        god_right_stick_mode=RightStickMode::None;
        god_world_info_active=false;
        god_menu_slide=0;
        object_window_release.fill(false);
        direct_touch_requires_clear.fill(true);
    }
    waiting_for_stock=stock_wait;
    previous_loading_screen=loading_screen;
    previous_frontend_interactive=interactive;
    // Resolve physical contact on this XR sample before GodPickPressGate
    // can deliver a ray click to scenery behind a Sim.
    update_sim_grip_input(snapshot,!stock_wait&&!frontend&&!new_world&&
        !stock_pie_transaction_active&&!stock_ui_transaction_active&&!stock_tool_transaction_active&&!god_object_window_visible&&
        sim_browser_layer==SimBrowserLayer::Closed&&!god_menu_stock_visible,now_ms);
    if(stock_wait){
        puck_hover=0;
        cancel_cas_grab();
        town_wrist_press={};
        right_ui.armed=false;
        tooltip_ray_owner=0;
        direct_touch_requires_clear.fill(true);
        return;
    }
    if(frontend){
        puck_hover=0;
        cancel_cas_grab();town_wrist_press={};town_locations_open=false;
        frontend_controller_tick(snapshot,current_surface);return;
    }
    // Visibility only. Soft trigger travel wakes the pointer before the
    // click threshold. Never eat the first click or cancel physical grips.
    static WorldRayTimer idle;
    bool engaged = new_world || interaction_state.reference_space_generation != snapshot.reference_space_generation || stock_pie_transaction_active ||
        stock_ui_transaction_active || stock_tool_transaction_active || left_mouse_down || right_mouse_down;
    for(const auto& hand : snapshot.hands)
        engaged |= hand.trigger_active && (hand.trigger_pressed || hand.trigger_value > .08f);
    const GodReservationSampleScope god_reservation_sample(snapshot);
    static uint64_t independent_sequence=0;
    const auto opened_sequence=stock_independent_window_open_sequence.load();
    const bool new_independent_window=opened_sequence!=independent_sequence;independent_sequence=opened_sequence;
    bool live_pie=stock_pie_window_visible;unsigned stock_depth=0;
    const bool lifecycle_known=stock_pie_lifecycle(live_pie,stock_depth);
    const bool awaiting_begin=stock_pie_first_reply.waiting(now_ms,
        stock_pie_transaction_active && snapshot.session_focused && snapshot.sample_complete &&
        snapshot.reference_space_generation==stock_pie_presentation.reference_space_generation,
        live_pie);
    if(stock_pie_transaction_active&&(god_object_window_visible||new_independent_window||
       (lifecycle_known&&!live_pie&&!awaiting_begin&&!interaction_state.interaction_active))){
        // End retires its presentation owner on observation, not on the next
        // physical Press. Preserve fresh edges; only the old held gesture must
        // release before it can address an independent Stock window.
        for(unsigned h=0;h<2;++h)object_window_release[h]=snapshot.hands[h].trigger_pressed&&interaction_state.previous_trigger[h];
        release_injected_buttons();
        Log::instance().write("pie-lifecycle","retired completed Stock transaction; physical edge history retained");
    }
    // Present begins the next XR frame before this adapter tick. Pair the
    // controller generation with that frame's views, not the previous overlay.
    const bool views_available = openxr_session_get_latest_views(views);
    if(views_available)hand_panel_set_head(
        {(views[0].position_x+views[1].position_x)*.5f,(views[0].position_y+views[1].position_y)*.5f,(views[0].position_z+views[1].position_z)*.5f},
        {views[0].orientation_x,views[0].orientation_y,views[0].orientation_z,views[0].orientation_w});
    if(pending_inventory.released) {
        const auto pending=pending_inventory;
        const auto& hand=snapshot.hands[pending.hand];
        if(!snapshot.session_focused || !snapshot.sample_complete || now_ms-pending.released>700 ||
           pending.generation!=snapshot.reference_space_generation || pending.world!=world_input_generation ||
           hand.trigger_pressed || !hand.aim.orientation_valid || new_independent_window || god_object_window_visible)
            pending_inventory={};
        else if(lifecycle_known && live_pie && views_available && !stock_pie_transaction_active) {
            // The original inventory may open its own Pie on MouseUp. Adopt
            // that observed Pie only after the actual Stock click, preserving
            // normal inventory drags and items without interactions.
            OpenXRControllerSnapshot released=snapshot;
            released.hands[pending.hand]=pending.pose;
            stock_pie_marker_input=true;
            native_press_request={};native_press_hit={};native_press_started=now_ms;native_press_hold_until=0;
            begin_stock_pie_presentation(released,pending.hand,views,true,pending.x,pending.y,now_ms,true);
            pending_inventory={};
            Log::instance().write("stock-inventory-pie","adopted original live inventory Pie after MouseUp");
        }
    }
    const bool town_editor = stock_town_editor_input_active();
    const bool cas_editor = stock_cas_editor_input_active();
    const bool editor = town_editor || cas_editor;
    float town_scene_x=0, town_scene_y=0;
    const bool town_scene_ready=town_editor&&stock_control_client_point(kTownSceneInputPoint,town_scene_x,town_scene_y);
    hand_panel_update(snapshot,stock_pie_transaction_active||stock_tool_transaction_active||
        current_god_input_reserved()||sim_grip_reserves_input()||cas_grab_owns_input,
        cas_editor?HandPanelScope::Cas:stock_flow_input_active()?HandPanelScope::Entry:town_editor?HandPanelScope::Town:HandPanelScope::Gameplay,pinch_target_in_hand);
    if(cas_editor){
        std::array<bool,2> blocked{};
        for(unsigned h=0;h<2;++h)
            blocked[h]=hand_panel_blocks_input(h)||hand_panel_touch_intent(h)||
                (!cas_grab_owns_input&&snapshot.hands[h].trigger_pressed);
        const bool allowed=views_available&&game_window_accepts_vr_input()&&!hand_panel_editing()&&
            !god_menu_stock_visible&&!stock_ui_transaction_active&&!left_mouse_down&&!right_mouse_down;
        std::lock_guard<std::mutex> lock(cas_grab_mutex);
        const auto old_owner=cas_grab.owner;
        cas_grab.update(snapshot,blocked,allowed);
        cas_grab_owns_input=cas_grab.owner>=0;
        if(old_owner!=cas_grab.owner){
            std::ostringstream out;
            out<<"owner="<<old_owner<<"->"<<cas_grab.owner<<" local_m="<<
                cas_grab.offset.x<<','<<cas_grab.offset.y<<','<<cas_grab.offset.z;
            Log::instance().write("cas-grab-navigation",out.str());
        }
    }
    const auto placement_owner=town_editor?town_placement_wrist_owner.load():0u;
    const auto town_back_control=[](uint32_t control){
        return town_wrist_control(control)||town_placement_control(control);
    };
    const auto town_back_available=[&](uint32_t control){
        return town_editor&&(town_placement_control(control)?placement_owner!=0:
            placement_owner==0&&!god_menu_stock_visible);
    };
    static uint32_t previous_placement_owner=0;
    if(placement_owner!=previous_placement_owner){
        previous_placement_owner=placement_owner;
        town_wrist_press={};
        direct_touch_requires_clear.fill(true);
        direct_touch_clear_since.fill(0);
    }
    if(!town_editor||(god_menu_stock_visible&&!placement_owner)||!snapshot.session_focused||!snapshot.sample_complete||
       !game_window_accepts_vr_input()||hand_panel_editing()){
        town_wrist_press={};
        town_locations_open=false;
    }
    if(!town_locations_available)town_locations_open=false;
    static uint64_t world_info_activity=0;
    static int previous_context=0;
    static uint64_t town_marker_request_at=0;
    static bool town_marker_requested=false;
    const int context=town_editor?1:cas_editor?2:stock_lesson_map_active()?3:0;
    if(context!=previous_context) {
        if(previous_context==1||previous_context==3){
            StockWorldInfoStatus status{};
            stock_world_info_request(false,status);
            town_marker_requested=false;
        }
        previous_context=context;
        release_injected_buttons(false);
        town_marker_selection=0;
        town_tool_tooltip_until=0;
        if(right_ui.mode==RightStickMode::WorldInfo) {
            right_ui.close_current(now_ms);
            god_world_info_active=false;
            god_world_info_exit_direction=0;
            god_world_info_transition_tick=now_ms;
            StockWorldInfoStatus status{};
            stock_world_info_request(false,status);
        }
    }
    if((context==1||context==3)&&!town_marker_requested&&now_ms>=town_marker_request_at){
        StockWorldInfoStatus status{};
        town_marker_requested=stock_world_info_request(true,status)&&status.heartbeat;
        town_marker_request_at=now_ms+250;
    }
    static bool menu_owned=false,menu_close_sent=false;static uint64_t menu_close_at=0;
    // Tutorial can open the same native PopupMenu via its highlighted
    // three-dot button. Adopt only a verified native menu after that hit.
    static uint64_t lesson_menu_until=0;
    uint32_t options_owner=0;
    if(menu_owned || now_ms<lesson_menu_until)stock_owned_ui_windows(7,&options_owner,1);
    if(!menu_owned && options_owner && now_ms<lesson_menu_until){
        lesson_menu_until=0;
        right_ui.mode=RightStickMode::Options;
        right_ui.stock_options_seen=false;
        menu_owned=true;
        if(sim_hand_hud_open)set_sim_hand_hud_open(false,now_ms);
    }
    if(menu_owned&&options_owner&&!right_ui.stock_options_seen)
        Log::instance().write("god-menu","Stock PopupMenu owner observed after open request");
    // Sending an action is not completion. Keep the exit presentation/input
    // reservation until Sims disposes its actual PopupMenu owner.
    if(menu_owned&&right_ui.observe_stock_options(options_owner!=0)){
        if(right_ui.awaiting_stock_close)Log::instance().write("god-menu","Stock PopupMenu owner disposed; close completed");
        menu_owned=false;god_menu_slide=0;menu_close_at=0;menu_close_sent=false;
        right_ui.stock_close_complete();if(right_ui.mode==RightStickMode::Options)right_ui.mode=RightStickMode::None;
    }
    if(menu_close_at&&now_ms>=menu_close_at){
        if(!menu_close_sent&&options_owner&&game_window_accepts_vr_input()){
            const bool managed=stock_options_close(options_owner);float x=0,y=0;
            menu_close_sent=managed||activate_stock_time_control(0xA17,x,y)||send_escape();
            Log::instance().write("god-menu",std::string("close requested owner=")+std::to_string(options_owner)+(managed?" via Stock PopupMenu.CloseOptions on Sims Task":" via legacy Stock input"));
        }
        if(now_ms-menu_close_at>2000){
            Log::instance().write("god-menu","Stock close not confirmed; restore interaction without repeated actions");
            menu_close_at=0;menu_close_sent=false;god_menu_slide=0;right_ui.stock_close_complete();
            right_ui.mode=options_owner?RightStickMode::Options:RightStickMode::None;
        }
    }
    const auto& menu_hand=snapshot.hands[1];
    const bool grip_held=snapshot.hands[0].grip_pressed||menu_hand.grip_pressed;
    const bool navigation_grip=grip_held&&current_god_input_reserved();
    const bool menu_allowed=god_native_pick_installed&&snapshot.sample_complete&&snapshot.session_focused&&
        !hand_panel_editing()&&menu_hand.stick_active&&game_window_accepts_vr_input()&&!stock_pie_transaction_active&&
        (!grip_held||navigation_grip);
    const int dir=right_ui.deflection(menu_hand.stick_x,menu_hand.stick_y,menu_allowed,now_ms);
    static StockScrollHold held_scroll{};
    const int scroll_dir=held_scroll.tick(dir,menu_hand.stick_x,menu_hand.stick_y,
        menu_allowed && !grip_held && !stock_ui_transaction_active && !stock_tool_transaction_active &&
        !town_wrist_press.control && !menu_hand.trigger_pressed && !snapshot.hands[0].trigger_pressed,now_ms);
    bool stock_scroll_context=false;
    const bool native_detail_scroll=(sim_browser_layer==SimBrowserLayer::Detail || sim_hand_hud_open) && (scroll_dir==2 || scroll_dir==3);
    if((sim_browser_layer==SimBrowserLayer::Closed || native_detail_scroll) &&
       menu_allowed&&!grip_held&&scroll_dir>=2&&scroll_dir<=5&&
       !(town_editor&&(stock_ui_transaction_active||stock_tool_transaction_active||town_wrist_press.control))){
        const unsigned operative=hand_panel_ray_hand();float x=0,y=0;uint32_t control=0;
        if(operative<2&&project_controller_to_spatial_ui(snapshot.hands[operative].aim,operative,snapshot.reference_space_generation,x,y,control)&&
           control!=kStudioViewport && control!=kTextKeyboardGap && control!=kLessonBody && control!=kLessonPractice && !is_text_keyboard_control(control) &&
           (!native_detail_scroll || control==kHandSimDetailBody || control==kHandSimHudMoodEffects)){
            RECT client{};POINT origin{};
            if(client_extent(client,origin)){
                std::lock_guard<std::mutex> guard(stock_scroll_mutex);
                for(const auto& r:stock_scroll_regions){if(r.pixel_width<=0||r.pixel_height<=0)continue;
                    const float sx=x*r.pixel_width/client.right,sy=y*r.pixel_height/client.bottom;
                    if(sx<r.left||sx>r.right||sy<r.top||sy>r.bottom)continue;
                    // In a detail page, vertical stick directions retain layer navigation.
                    // Left and right scroll the original list under the ray.
                    if(!native_detail_scroll && (r.horizontal?(scroll_dir!=2&&scroll_dir!=3):(scroll_dir!=4&&scroll_dir!=5)))continue;
                    if(!held_scroll.acquire(scroll_dir,operative,control,r.left,r.top,r.right,r.bottom,now_ms))break;
                    stock_scroll_context=true;
                    const bool previous=scroll_dir==2||scroll_dir==4;
                    const float bx=(previous?r.up_x:r.down_x)*client.right/r.pixel_width;
                    const float by=(previous?r.up_y:r.down_y)*client.bottom/r.pixel_height;
                    bool sent=false;
                    if(r.mouse_wheel){INPUT event{};event.type=INPUT_MOUSE;
                        event.mi.dwFlags=MOUSEEVENTF_WHEEL;event.mi.mouseData=DWORD(previous?WHEEL_DELTA:-WHEEL_DELTA);
                        sent=set_cursor_client(x,y)&&(window_support_active()?window_support_mouse(game_window,MOUSEEVENTF_WHEEL,previous?WHEEL_DELTA:-WHEEL_DELTA):SendInput(1,&event,sizeof(event))==1);
                    }else sent=set_cursor_client(bx,by)&&send_primary_click();
                    if(!sent)held_scroll={};
                    if(dir)Log::instance().write("stock-ui-scroll",std::string(r.horizontal?(previous?"left":"right"):(previous?"up":"down"))+
                        (r.mouse_wheel?" real-grid-wheel=":" real-grid-button=")+std::to_string(sent)+" hand="+std::to_string(operative));
                    break;
                }
            }
        }
    }
    if(scroll_dir&&!stock_scroll_context)held_scroll={};
    if(right_ui.mode==RightStickMode::SimPages && sim_browser_layer==SimBrowserLayer::Closed)
        right_ui.close_current(now_ms);
    const bool browser_open=sim_browser_layer!=SimBrowserLayer::Closed;
    static bool browser_back_held=false,browser_consumes_back=false;
    if(!menu_hand.back_pressed)browser_consumes_back=false;
    const bool browser_back=menu_hand.back_pressed&&!browser_back_held && (browser_open||sim_hand_hud_open||sim_queue_popup_window.load());
    browser_back_held=menu_hand.back_pressed;
    const auto dismiss_queue_popup=[&] {
        RECT client{};
        if(!sim_queue_popup_window.load() ||
           !game_window_accepts_vr_input() || !GetClientRect(game_window,&client))return false;
        ControllerSpatialUiSurface toggle{};
        {
            std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
            for(const auto& surface:spatial_ui_surfaces) {
                if(surface.active && surface.control_id==kHandInteractionQueueToggle){
                    toggle=surface;break;
                }
            }
        }
        if(!toggle.active || toggle.stock_pixel_width<=0 || toggle.stock_pixel_height<=0)return false;
        const float x=(toggle.stock_left+toggle.stock_right)*.5f*client.right/toggle.stock_pixel_width;
        // This detached Stock list is dismissed on mouse focus loss. A
        // second click on the native selector may open it again on release.
        // Leave toward its own queue entry, without clicking that action.
        const float y=(toggle.stock_top-(toggle.stock_bottom-toggle.stock_top)*.5f)*
                      client.bottom/toggle.stock_pixel_height;
        return set_cursor_client(x,y);
    };
    if(browser_back) {
        browser_consumes_back=true;
        if(sim_queue_popup_window.load())dismiss_queue_popup();
        else if(sim_hand_hud_open)set_sim_hand_hud_open(false,now_ms);
        else if(sim_browser_layer==SimBrowserLayer::Detail)sim_browser_layer=SimBrowserLayer::Categories;
        else close_sim_browser();
        sim_browser_request=0;pending_navigation={};
    }
    if(dir&&!stock_scroll_context&&!sim_queue_popup_window.load()){
        if(navigation_grip)Log::instance().write("right-stick-ui","direction="+std::to_string(dir)+" while God owns Grip");
        const auto old_mode=right_ui.mode;
        // The preceding lesson requires the open mood drawer. Its usual
        // close-only action must not consume the first instructed flick.
        if(dir==2 && !grip_held && sim_hand_hud_open && !browser_open &&
           !stock_ui_transaction_active && !stock_tool_transaction_active &&
           old_mode==RightStickMode::None && stock_lesson_options_active())
            set_sim_hand_hud_open(false,now_ms);
        if(context==3 && dir==5 && lesson_teaching_tags.load() && !grip_held &&
           !hand_panel_blocks_input(1) && !god_menu_stock_visible && !browser_open) {
            // The game owns map mode during Show Sim. Toggle only the
            // tutorial's display, without closing Stock's tag adapter.
            ++lesson_practice_tags;
        } else if(sim_hand_hud_open && !grip_held) {
            set_sim_hand_hud_open(false,now_ms);
        } else if(browser_back) {
            // Back already consumed this input frame.
        } else if(browser_open && !grip_held) {
            if(dir==5) {
                sim_browser_request=0;pending_navigation={};
                if(sim_browser_layer==SimBrowserLayer::Detail)sim_browser_layer=SimBrowserLayer::Categories;
                else {
                    close_sim_browser();right_ui.close_current(now_ms);
                }
            } else if(sim_browser_layer==SimBrowserLayer::Detail && (dir==2 || dir==3)) {
                page_scroll_steps.fetch_add(dir==2?-1:1);
            } else if(sim_browser_layer==SimBrowserLayer::Categories && !sim_browser_request && !pending_navigation.id) {
                if(dir==2 || dir==3) {
                    const auto next=sim_browser_cards[dir==2?0:2].load();
                    if(next)sim_browser_focus=next;
                } else if(dir==4) {
                    const auto wanted=sim_browser_cards[1].load();
                    if(wanted && wanted==sim_browser_focus)
                        pending_navigation={wanted,1,snapshot.reference_space_generation,now_ms,true};

                }
            }
        } else if(browser_open) {
            // Held grip retains its own movement and calibration semantics.
        } else if(dir==4 && !editor && sim_browser_available && !grip_held &&
                  !stock_ui_transaction_active && !stock_tool_transaction_active && !left_mouse_down &&
                  !right_mouse_down && !hand_panel_blocks_input(1) && old_mode==RightStickMode::None &&
                  !god_menu_stock_visible && !snapshot.hands[0].trigger_pressed &&
                  !snapshot.hands[1].trigger_pressed) {
            sim_browser_focus=0x1BA48C01;
            sim_browser_request=0;
            ++sim_browser_open_id;
            god_world_info_hand=1;
            right_ui.mode=RightStickMode::SimPages;
            sim_browser_layer=SimBrowserLayer::Categories;
            Log::instance().write("sim-browser","opened live categories");
        } else if((old_mode==RightStickMode::Options||old_mode==RightStickMode::WorldInfo)&&right_ui.close_current(now_ms)){
            if(old_mode==RightStickMode::Options){god_menu_slide_tick=now_ms;god_menu_slide=dir;menu_close_at=now_ms+240;menu_close_sent=false;right_ui.awaiting_stock_close=true;}
            else {god_world_info_active=false;god_world_info_exit_direction=dir;god_world_info_transition_tick=now_ms;StockWorldInfoStatus status{};stock_world_info_request(false,status);}
            Log::instance().write("right-stick-ui","close-only mode="+std::to_string(int(old_mode))+" direction="+std::to_string(dir));
        } else if(dir==2&&!god_menu_stock_visible&&!hand_panel_blocks_input(1)){
            float x=0,y=0;if(activate_stock_time_control(0xA16,x,y)){
                town_locations_open=false;
                right_ui.mode=RightStickMode::Options;right_ui.stock_options_seen=false;menu_owned=true;god_menu_slide_tick=now_ms;god_menu_slide=1;
                god_world_info_hand=1;
                Log::instance().write("god-menu","right-stick-left -> verified Stock Puck Options action; neutral-rearm close-only contract");}
        } else if(dir==4&&old_mode==RightStickMode::None&&town_editor&&town_locations_available&&
                  !god_menu_stock_visible&&!grip_held&&!hand_panel_blocks_input(1)&&!stock_ui_transaction_active&&
                  !stock_tool_transaction_active&&!left_mouse_down&&!right_mouse_down&&
                  !snapshot.hands[0].trigger_pressed&&!snapshot.hands[1].trigger_pressed){
            const bool opened=!town_locations_open.load();
            town_locations_open=opened;
            Log::instance().write("town-locations",opened?"opened from right-stick-up":"closed from right-stick-up");
        } else if(dir==5&&!editor&&!god_menu_stock_visible&&!hand_panel_blocks_input(1)){
            StockWorldInfoStatus status{};
            if(stock_world_info_request(true,status)&&status.heartbeat){right_ui.mode=RightStickMode::WorldInfo;
                world_info_activity=now_ms;god_world_info_active=true;god_world_info_hand=1;god_world_info_exit_direction=0;god_world_info_transition_tick=now_ms;
                Log::instance().write("right-stick-ui","open WorldInfo via live Stock MapTags adapter; Map View unchanged");
            } else Log::instance().write("right-stick-ui","WorldInfo unavailable: live Stock adapter not ready; no fake markers or Map View fallback");
        }
    }
    if (town_marker_selection) {
        StockWorldInfoStatus status{};
        if (!town_editor || now_ms - town_marker_selected_at >= 1500) {
            town_marker_selection = 0;
        } else if (stock_world_info_request(false,status,false) && status.click_ack == town_marker_selection) {
            town_marker_selection = 0;
            if (status.click_result == 1)
                Log::instance().write("stock-editor-stereo","Stock town marker selection acknowledged");
        }
    }
    // Use the ordinary live tag adapter, never request the desktop map.
    // Leaving the far detent closes only a set opened automatically.
    static bool overview_open=false,overview_consumed=false;
    static uint64_t next_overview_poll=0;
    const bool overview=context==0 && !editor && !god_build_buy && god_overview.load() && sim_browser_available;
    if(right_ui.mode!=RightStickMode::WorldInfo)overview_open=false;
    if(!overview || new_world){
        if(overview_open){
            right_ui.close_current(now_ms);god_world_info_active=false;
            god_world_info_exit_direction=0;god_world_info_transition_tick=now_ms;
            StockWorldInfoStatus status{};stock_world_info_request(false,status);
        }
        overview_open=false;overview_consumed=false;
    }else if(dir==5 || right_ui.mode==RightStickMode::WorldInfo){
        overview_consumed=true;
    }else if(!overview_consumed && now_ms>=next_overview_poll && !dir && menu_allowed &&
             !browser_open && !grip_held && !stock_tool_transaction_active && !stock_pie_transaction_active &&
             !stock_ui_transaction_active && !god_menu_stock_visible && right_ui.mode==RightStickMode::None){
        next_overview_poll=now_ms+250;
        StockWorldInfoStatus status{};
        if(stock_world_info_request(true,status)&&status.heartbeat){
            overview_open=overview_consumed=true;
            right_ui.mode=RightStickMode::WorldInfo;world_info_activity=now_ms;
            god_world_info_active=true;god_world_info_hand=1;god_world_info_exit_direction=0;
            god_world_info_transition_tick=now_ms;
            Log::instance().write("right-stick-ui","show map tags at maximum zoom");
        }
    }
    if(right_ui.mode==RightStickMode::WorldInfo){
        if(overview||god_world_info_hover||stock_pie_transaction_active||snapshot.hands[0].trigger_pressed||snapshot.hands[1].trigger_pressed)
            world_info_activity=now_ms;
        if(now_ms-world_info_activity>=12000){
            right_ui.close_current(now_ms);god_world_info_active=false;god_world_info_exit_direction=0;god_world_info_transition_tick=now_ms;
            StockWorldInfoStatus status{};stock_world_info_request(false,status);
            Log::instance().write("right-stick-ui","WorldInfo inactivity close after 12s without hover/action; pop/fade only");
        }
    }
    god_right_stick_mode=right_ui.mode!=RightStickMode::None?right_ui.mode:
        (menu_owned&&options_owner?RightStickMode::Options:RightStickMode::None);
    if(hand_panel_editing()||vr_input_reserved(0)||vr_input_reserved(1))pending_navigation={};
    if(pending_navigation.id) {
        // A Stick click can create this request after the frame timestamp was sampled.
        const auto age=now_ms>=pending_navigation.started?now_ms-pending_navigation.started:0;
        const auto& hand=snapshot.hands[pending_navigation.hand];
        if(!snapshot.session_focused || !snapshot.sample_complete || !game_window_accepts_vr_input() ||
           !hand.grip.position_tracked || !hand.grip.orientation_tracked || hand.back_pressed ||
           snapshot.reference_space_generation!=pending_navigation.generation ||
           age>1500) {
            Log::instance().write("hand-ui-navigation","pending navigation cancelled or expired");pending_navigation={};
        } else if(pending_navigation.awaiting_first_surface || age>=100) {
            const bool first=pending_navigation.awaiting_first_surface;
            ControllerSpatialUiSurface target{};
            {std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
                for(const auto& s:spatial_ui_surfaces)
                    if(s.active && s.control_id==pending_navigation.id &&
                       (first ? s.anchor_hand==2 : !s.stock_navigation_opener)){target=s;break;}}
            RECT client{};
            if(GetClientRect(game_window,&client)){
                const float width=float(client.right-client.left),height=float(client.bottom-client.top);
                if(target.active && target.stock_pixel_width>0 && target.stock_pixel_height>0) {
                    const auto id=pending_navigation.id;pending_navigation={};
                    const float x=(target.stock_left+target.stock_right)*.5f*width/target.stock_pixel_width;
                    const float y=(target.stock_top+target.stock_bottom)*.5f*height/target.stock_pixel_height;
                    const bool sent=first ? activate_hand_surface(id,x,y,1) : set_cursor_client(x,y) && send_primary_click();
                    Log::instance().write("hand-ui-navigation",std::string(first?"verified Stock stick tab=":"verified Stock follow-up tab=")+std::to_string(id)+" sent="+std::to_string(sent));
                }else if(first && !target.active && age>=100 && !pending_navigation.hover_requested && width>0 && height>0) {
                    // One ordinary hover wakes the UI owner if input paused between
                    // list updates. Obtain a fresh hit receipt before any click.
                    pending_navigation.hover_requested=true;
                    set_cursor_client(width*.5f,height*.2f);
                }
            }
        }
    }
    const bool physical_ui_interaction=hand_panel_pointers()[0].physical_near||hand_panel_pointers()[1].physical_near||hand_panel_blocks_input(0)||hand_panel_blocks_input(1);
    // A tracking-invalid hand is blocked for its own manipulation safety. It
    // is not a physical UI contact and must not suppress the other hand's
    // legitimate Stock hover. Keep the existing manipulation guard unchanged.
    const auto tooltip_contact=[](unsigned h){const auto& p=hand_panel_pointers()[h];
        return p.valid&&(p.physical_near||hand_panel_blocks_input(h));};
    const bool tooltip_ui_interaction=tooltip_contact(0)||tooltip_contact(1);
    if(tooltip_ui_interaction&&tooltip_ray_owner.exchange(0))touch_hover_clear_at=now_ms+120;
    if(touch_hover_clear_at&&now_ms>=touch_hover_clear_at&&!left_mouse_down&&!right_mouse_down){
        RECT client{};
        // Park inside the world viewport, never at an edge that may activate
        // Stock edge scrolling. This is hover cleanup, not a mouse click.
        bool wall_choices_visible=false;
        {
            std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
            wall_choices_visible=std::any_of(spatial_ui_surfaces.begin(),spatial_ui_surfaces.end(),[](const auto& s){
                return s.active && s.control_id>=0x8FEFFA0C && s.control_id<=0x8FEFFA0E;
            });
        }
        // The original wall chooser dismisses on focus loss. A synthetic
        // tooltip cleanup must not move its live focus to the world viewport.
        if(!cas_editor && !wall_choices_visible && !sim_queue_popup_window.load() &&
           game_window_accepts_vr_input()&&GetClientRect(game_window,&client))
            set_cursor_client((client.right-client.left)*.5f,(client.bottom-client.top)*.2f);
        touch_hover_clear_at=0;
    }
    OpenXRInputSurface input_surface{};
    const bool input_surface_available =
        openxr_session_get_latest_input_surface(&input_surface) &&
        input_surface.reference_space_generation == snapshot.reference_space_generation;

    if(stock_pie_transaction_active&&views_available&&!stock_pie_presentation.inventory_sequence){
        const UiVec eye{(views[0].position_x+views[1].position_x)*.5f,(views[0].position_y+views[1].position_y)*.5f,(views[0].position_z+views[1].position_z)*.5f};
        UiVec anchor{stock_pie_presentation.anchor_position_x,stock_pie_presentation.anchor_position_y,stock_pie_presentation.anchor_position_z};
        // Camera transitions can move the world around the VR origin even
        // without a Grip gesture. Keep the accepted surface point in world
        // coordinates. Map tags already supply a tracking-space position.
        if(stock_pie_presentation.target_anchored && !stock_pie_marker_input &&
           stock_pie_target.generation==snapshot.reference_space_generation){
            god_project_pick(stock_pie_world_point,stock_pie_target.generation,stock_pie_target.point);
        }
        if(stock_pie_presentation.target_anchored &&
           stock_pie_target.resolve(eye,snapshot.reference_space_generation,anchor)){
            stock_pie_presentation.anchor_position_x=anchor.x;
            stock_pie_presentation.anchor_position_y=anchor.y;
            stock_pie_presentation.anchor_position_z=anchor.z;
            stock_pie_input_plane.pose.p=anchor;
        }
        const unsigned owner=stock_pie_presentation.owner;
        const auto hand=owner<2&&snapshot.hands[owner].grip.position_tracked?ui_pose(snapshot.hands[owner].grip).p:anchor;
        const auto q=stock_pie_facing.update(anchor,eye,(vr_pie_stick()||stock_pie_presentation.target_anchored)?stock_pie_facing.start_hand:hand,float(now_ms-stock_pie_facing_tick)*.001f);stock_pie_facing_tick=now_ms;
        stock_pie_presentation.anchor_orientation_x=q.x;stock_pie_presentation.anchor_orientation_y=q.y;
        stock_pie_presentation.anchor_orientation_z=q.z;stock_pie_presentation.anchor_orientation_w=q.w;
        // Publish and select against the identical live plane, including a
        // released Stock submenu. Pose updates never change Stock's pick.
        stock_pie_input_plane.pose.q=q;
    }
    ControllerInteractionFrameInput input{};
    input.session_focused = snapshot.session_focused && game_window_accepts_vr_input();
    input.sample_complete = snapshot.sample_complete;
    input.reference_space_generation = snapshot.reference_space_generation;
    for(unsigned h=0;h<2;++h)if(snapshot.hands[h].trigger_pressed&&!interaction_state.previous_trigger[h]&&!stock_pie_transaction_active)++god_pick_press_serial;
    const bool reference_space_changed =
        interaction_state.generation_initialized &&
        interaction_state.reference_space_generation != snapshot.reference_space_generation;
    float activity[kControllerInteractionHandCount]{};
    std::array<uint32_t, kControllerInteractionHandCount> spatial_ui_control{};
    std::array<UiVec,2> pie_contact{};
    std::array<bool,2> pie_mesh_contact{},pie_ray_contact{};
    GodPickRequest pick_request,previous_pick;{std::lock_guard<std::mutex> lock(god_pick_mutex);previous_pick=god_pick_request;}
    GodPickResult native_hit;
    if(!stock_pie_transaction_active&&!stock_ui_transaction_active&&!stock_tool_transaction_active){
        for(unsigned h=0;h<2;++h)if(snapshot.hands[h].trigger_pressed && !snapshot.hands[h^1].trigger_pressed &&
            !interaction_state.previous_trigger[h] && snapshot.hands[h].aim.position_tracked && snapshot.hands[h].aim.orientation_tracked)
            god_world_info_hand=h;
    }
    god_world_info_hover=0;
    god_world_info_hit_distance=0;
    god_pick_ready_hands=0;
    bool inventory_exit[2]{},tone_selector[2]{};uint32_t tone_aim=0;
    GodStockPickObservation stock_hit,stock_release;
    {std::lock_guard<std::mutex> lock(god_pick_mutex);native_hit=god_pick_result;stock_hit=god_stock_pick_observation;stock_release=god_stock_pick_release;
        if(god_stock_pick_observer_ready&&!god_stock_pick_matches(native_hit,stock_hit,now_ms)){
            const auto correlated=god_correlated_pick(stock_hit,now_ms);if(correlated.valid)native_hit=correlated;
        }}
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        const OpenXRControllerHandState& source = snapshot.hands[index];
        ControllerHandInteractionInput& destination = input.hands[index];
        destination.active = source.active;
        destination.tracking_valid = source.aim.orientation_tracked &&
            source.aim.position_tracked;
        float panel_distance=0;UiPose panel_plane{};
        bool near_tool_target=false;
        if(stock_pie_transaction_active){
            destination.pointer_valid=source.grip.position_tracked&&source.grip.orientation_tracked;
            destination.pointer_x=stock_pie_presentation.pointer_x;destination.pointer_y=stock_pie_presentation.pointer_y;
            if(stock_pie_input_plane.sequence==stock_pie_presentation.sequence){
                pie_contact[index]=ui_pose(source.grip).p;
                auto exact=stock_pie_input_plane;exact.visible_regions_only=true;
                // Preserve an existing legitimate sample. Otherwise evaluate the
                // same skinned geometry used by the visible hand, on this plane.
                if(vr_pie_stick()){
                    // One owner and one native pointer. A deliberate stick
                    // deflection takes priority. At rest use the same plane
                    // as the rendered ray, even on a controller without axes.
                    const auto& plane=stock_pie_input_plane;
                    pie_contact[index]=plane.pose.p;
                    destination.pointer_valid=index==stock_pie_presentation.owner &&
                        input.session_focused && input.sample_complete &&
                        !reference_space_changed && destination.tracking_valid;
                    if(index==stock_pie_presentation.owner){
                        if(!destination.pointer_valid){stick_ready=false;stick_commit=false;}
                        else{
                            if(!source.stick_active)stick_ready=false;
                            else if(std::hypot(source.stick_x,source.stick_y)<.2f)stick_ready=true;
                            if(!stick_commit)
                                stick_held=stick_ready?UiVec{source.stick_x,source.stick_y,0}:UiVec{};
                            // Latch the input method through the confirming
                            // release. Never commit the click that opened it.
                            if(!opening_phone_press && source.trigger_pressed)stick_commit=true;
                            if(pie_uses_stick(stick_held)){
                                pie_contact[index]=spatial_pie_stick(plane,stick_held.x,stick_held.y);
                            }else{
                                pie_ray_contact[index]=spatial_pie_ray_contact(
                                    plane,ui_pose(source.aim),god_current_ray_reach(),pie_contact[index]);
                            }
                            if(!source.trigger_pressed)stick_commit=false;
                        }
                    }
                }else if(stock_pie_presentation.target_anchored){
                    destination.pointer_valid=source.aim.position_tracked&&source.aim.orientation_tracked;
                    pie_contact[index]=stock_pie_input_plane.pose.p;
                    pie_ray_contact[index]=destination.pointer_valid && spatial_pie_ray_contact(
                        stock_pie_input_plane,ui_pose(source.aim),god_current_ray_reach(),pie_contact[index]);
                }else if(!spatial_pie_contains(exact,pie_contact[index]))
                    pie_mesh_contact[index]=stock_hand_pie_contact(index,ui_pose(source.grip),stock_pie_input_plane,pie_contact[index]);
                const auto xy=spatial_pie_pointer(stock_pie_input_plane,pie_contact[index]);
                destination.pointer_x=xy.x;destination.pointer_y=xy.y;
                interaction_state.press_origin_x=stock_pie_input_plane.center_x;
                interaction_state.press_origin_y=stock_pie_input_plane.center_y;
            }
         } else if (!stock_tool_transaction_active &&
            (stock_ui_transaction_active ? stock_ui_owner==static_cast<ControllerHand>(index) : index==hand_panel_ray_hand()) &&
            project_controller_to_spatial_ui(
                source.aim, index, snapshot.reference_space_generation,
                destination.pointer_x, destination.pointer_y,
                spatial_ui_control[index],&inventory_exit[index],&tone_aim,&tone_selector[index],&panel_distance,&panel_plane)) {
            destination.pointer_valid = true;
            // Keep a close tool target as the wrist turns across the distant
            // catalogue. Do not steal a touch, pin, dialog or captured UI drag.
            if(spatial_ui_control[index]==0x54535080u && (vr_direct_grabs() & GrabBuildBuyObjects) && !editor && !browser_open &&
               !stock_ui_transaction_active && !left_mouse_down && !live_pie &&
               !god_menu_stock_visible && !god_object_window_visible &&
               god_native_pick_ready && !hand_panel_touch_intent(index) &&
               !hand_panel_editing() && !vr_input_reserved(index) &&
               (god_object_in_front_of_catalog(native_hit,stock_hit,ui_pose(source.aim),index,
                                              snapshot.reference_space_generation,now_ms,panel_distance) ||
                // A fixed distance from the controller cannot tell on which
                // side of a tilted panel the fingers are. Test both the pad
                // and the proposed Stock point against the actual hit plane.
                (source.trigger_pressed &&
                 ((!god_press_gate[index].previous && pinch_target_at(snapshot,index,&panel_plane)) ||
                  (pinch_targets[index].id && now_ms<=pinch_targets[index].until))))){
                bool tools=false;
                uint32_t scene=0;
                if(stock_scene_tool_forwarding(tools,scene) && tools) {
                    near_tool_target=true;
                    spatial_ui_control[index]=0;
                }
            }
        } else if (stock_ui_transaction_active && stock_ui_owner==static_cast<ControllerHand>(index) && left_mouse_down) {
            // A captured Stock drag cannot jump onto another panel or the
            // world when its source disappears or tracking leaves its plane.
            destination.pointer_valid=false;
            // Keep the original mouse capture. Only an actual inventory
            // drag can cross into the native pick viewport. No second down,
            // no item creation, no simulation or placement override.
            const bool transfer=inventory_exit[index] && !editor && god_native_pick_ready &&
                input.session_focused && input.sample_complete && !reference_space_changed &&
                !god_menu_stock_visible && !god_object_window_visible && !hand_panel_guards_world(index);
            spatial_ui_control[index]=transfer?0:stock_ui_control_id;
            inventory_exit[index]=transfer;
        } else if (input_surface_available &&
            input_surface.mode == OpenXRInputSurfaceMode::LocalQuad) {
            destination.pointer_valid = project_controller_to_local_quad(
                source.aim, input_surface, destination.pointer_x, destination.pointer_y);
        } else {
            destination.pointer_valid = views_available && input_surface_available &&
                input_surface.mode == OpenXRInputSurfaceMode::Projection &&
                project_controller_to_client(
                    source.aim, stock_pie_transaction_active?stock_pie_press_views:views, destination.pointer_x, destination.pointer_y);
        }
        // The native camera supplies the actual controller ray. Deliver its
        // mouse event through the Stock world viewport, not a projection of
        // the hand onto the legacy desktop HUD (which may consume the click).
        // Spatial Stock UI has already won ownership above and is unaffected.
        if(cas_editor && !spatial_ui_control[index] && !stock_ui_transaction_active && !stock_pie_transaction_active)
            destination.pointer_valid=false;
        if(!cas_editor&&god_native_pick_ready&&!stock_pie_transaction_active&&spatial_ui_control[index]==0&&destination.tracking_valid&&source.aim.action_active){
            if(town_editor){
                // In Town, the desktop map survives behind the spatial UI.
                // Route the projected controller ray through a verified Scene
                // hit so a desktop-only marker cannot intercept its event.
                destination.pointer_x=town_scene_x;destination.pointer_y=town_scene_y;
                destination.pointer_valid=town_scene_ready;
            }else{
                RECT client{};POINT origin{};if(client_extent(client,origin)){destination.pointer_x=(client.right-client.left)*.5f;destination.pointer_y=(client.bottom-client.top)*.5f;destination.pointer_valid=true;}
            }
        }
        if(inventory_exit[index] && destination.pointer_valid){
            // SceneMgrWindow only delivers DragOver for a *changed* pixel.
            // Keep the aim in a small central client region clear of the HUD.
            // Use the same coordinates for the GPU pick and native drag.
            const auto pose=ui_pose(source.aim);
            const auto point=pose.p+ui_rotate(pose.q,{0,0,-1})*.6f;
            destination.pointer_x+=std::clamp(point.x*110.f,-85.f,85.f);
            destination.pointer_y+=std::clamp((1.45f-point.y)*155.f,-65.f,65.f);
        }
        if(stock_tool_transaction_active && near_drag.active && destination.pointer_valid &&
           stock_tool_owner==static_cast<ControllerHand>(index)){
            // Convert actual hand travel to a small viewport displacement so
            // SceneMgrWindow sees its own drag threshold. The native pick uses
            // the same pixel and the unmodified tracked ray on every frame.
            const auto travel=ui_relative(near_drag.hand,ui_pose(source.aim)).p;
            if(ui_length(travel)>.008f){
                const auto pixels=[](float metres){
                    return near_drag.placement_tool?god_tool_drag_pixels(metres):
                        std::clamp(metres*820.f,-36.f,36.f);
                };
                destination.pointer_x+=pixels(travel.x);
                const float vertical=std::abs(travel.y)>std::abs(travel.z)?-travel.y:travel.z;
                destination.pointer_y+=pixels(vertical);
            }
        }
        if(browser_open && !spatial_ui_control[index] && !stock_ui_transaction_active) {
            destination.pointer_valid=false;
            if(source.trigger_pressed)object_window_release[index]=true;
        }
        // A captured Stock tool still owns the hand when a controller turn
        // places a catalogue behind the object. Preserve the release and pick.
        const bool tool_capture=stock_tool_transaction_active &&
            stock_tool_owner==static_cast<ControllerHand>(index);
        // A ray over empty panel padding can guard the world even though
        // there is no UI hit. Only a fresh, physical target may pass it.
        // Actual touch and captured UI input continue to take precedence.
        const bool guarded_ray=!tool_capture && !near_tool_target && hand_panel_guards_world(index);
        auto pick_pose=source.aim;
        auto& contact=pinch_targets[index];
        const bool eligible=!editor && !browser_open && !stock_ui_transaction_active &&
            (!guarded_ray || (!hand_panel_touch_intent(index) && !hand_panel_editing() &&
             !god_menu_stock_visible && !god_object_window_visible && !left_mouse_down)) &&
            !stock_pie_transaction_active && !live_pie && !spatial_ui_control[index] && !vr_input_reserved(index) &&
            destination.pointer_valid && input.session_focused && input.sample_complete &&
            source.grip.position_tracked && source.grip.orientation_tracked && !reference_space_changed;
        if(!eligible || !source.trigger_pressed || (contact.id && !direct_object_enabled(vr_direct_grabs(),contact.mode)) ||
           contact.space!=snapshot.reference_space_generation || now_ms>contact.until){
            // A pending physical grip must not turn into a delayed ray click.
            if(contact.id&&!god_press_gate[index].accepted)god_press_gate[index].deadline=0;
            contact={};
        }
        const bool acquiring=eligible && source.trigger_pressed && !god_press_gate[index].previous && !stock_tool_transaction_active;
        const auto& gate=god_press_gate[index];
        const bool side=contact.id && !stock_tool_transaction_active &&
            pinch_side_due(now_ms,gate.deadline,gate.accepted,contact.side,
                god_stock_pick_matches(native_hit,stock_hit,now_ms) &&
                god_pick_contact_reach(native_hit,ui_pose(contact.pick),index,
                    snapshot.reference_space_generation,now_ms,1.f)<1.f) &&
            source.aim.orientation_tracked && stock_hit.id!=contact.id;
        if(acquiring || side || (eligible && tool_capture && near_drag.pinch)){
            SimGripSpace space;
            {std::lock_guard<std::mutex> guard(sim_grip_space_mutex);space=sim_grip_space;}
            if(space.generation==snapshot.reference_space_generation && !space.blocked[index] &&
               now_ms>=space.tick && now_ms-space.tick<sim_grip_fresh_ms){
                const auto model=stock_hand_controller_pose(source);
                const auto pad=model.p+ui_rotate(model.q,sim_grip_pads(index,sim_grip_index_curl(space.scale)));
                if(acquiring || side){
                    StockSimGripSnapshot stock{};
                    const auto projection=ui_pose(source.aim).q;
                    bool tools=false;uint32_t scene=0;
                    if(stock_sim_grip_snapshot(stock) && stock.world==stock_world_session() &&
                        direct_object_enabled(vr_direct_grabs(),stock.pinch_mode) &&
                        stock.movable[index].id && stock_scene_tool_forwarding(tools,scene) &&
                        pinch_tool_matches(stock.pinch_mode,tools) &&
                        (!tools || !stock_inventory_drop_object()) &&
                         (!side || (contact.id==stock.movable[index].id && contact.mode==stock.pinch_mode)) &&
                         pinch_pick_pose(space,pad,&stock.movable[index],pick_pose,side?&projection:nullptr)){
                        if(side){
                            contact.pick=pick_pose;
                            contact.side=true;
                        }else contact={stock.movable[index].id,space.generation,now_ms+360,pick_pose,stock.pinch_mode};
                    }
                }else pinch_pick_pose(space,pad,nullptr,pick_pose,near_drag.side?&near_drag.projection:nullptr);
            }
        }
        const bool panel_guard=guarded_ray && !contact.id;
        if(contact.id && !tool_capture)pick_pose=contact.pick;
        if(god_native_pick_installed&&!sim_grip_holds(index)&&destination.pointer_valid&&spatial_ui_control[index]==0&&
           !panel_guard&&!world_pick_observation_reserved(index)&&!hand_panel_editing()&&
           !stock_pie_transaction_active&&input.session_focused&&input.sample_complete&&
           // Passive UI hover on the other hand must not starve the existing
           // operative World ray. Keep its one native GPU request current before
           // a short legitimate press, without stealing the UI cursor/hover.
           (index==hand_panel_ray_hand()||index==god_world_info_hand.load())&&(!pick_request.active||source.trigger_pressed||(previous_pick.active&&previous_pick.hand==index&&!snapshot.hands[pick_request.hand].trigger_pressed))){
            RECT client{};POINT origin{};
            if(client_extent(client,origin)){pick_request.active=true;pick_request.hand=index;pick_request.aim=pick_pose;
                pick_request.x=destination.pointer_x/float(client.right-client.left);pick_request.y=destination.pointer_y/float(client.bottom-client.top);pick_request.generation=snapshot.reference_space_generation;pick_request.press_serial=god_pick_press_serial.load();}
        }
        if((panel_guard||(god_navigation_world_pick_unmapped&&!god_native_pick_ready)) && spatial_ui_control[index]==0 && !stock_pie_transaction_active)destination.pointer_valid=false;
        // A moving world still owns all world actions. Only an actual panel
        // hit by the other tracked hand may pass through that reservation.
        const bool panel_hand=spatial_ui_control[index]!=0 && current_god_input_reserved() &&
            god_single_grip.load()==int(1-index) && !source.grip_pressed &&
            snapshot.hands[1-index].grip_pressed && !sim_grip_reserves_input() &&
            !cas_grab_owns_input && !hand_panel_blocks_input(index);
        const bool reserved=!panel_hand && vr_input_reserved(index);
        if(reserved){destination.pointer_valid=false;destination.tracking_valid=false;}
        if(!source.trigger_pressed)object_window_release[index]=false;
        destination.trigger = {source.trigger_active, source.trigger_pressed && !reserved&&!object_window_release[index]};
        if(god_native_pick_installed){
            const bool world=spatial_ui_control[index]==0&&!stock_ui_transaction_active;
            const bool allowed=world&&destination.pointer_valid&&destination.tracking_valid&&input.session_focused&&input.sample_complete&&!vr_input_reserved(index)&&!reference_space_changed;
            const auto old_pose=ui_pose(native_hit.aim),current_pose=ui_pose(pick_pose);
            const auto old_direction=ui_rotate(old_pose.q,{0,0,-1}),direction=ui_rotate(current_pose.q,{0,0,-1});
            const bool fresh=(!contact.id || (stock_hit.id==contact.id && god_stock_pick_matches(native_hit,stock_hit,now_ms))) &&
                native_hit.valid&&native_hit.hand==index&&native_hit.generation==snapshot.reference_space_generation&&now_ms-native_hit.tick<180&&
                ui_length(old_pose.p-current_pose.p)<.035f&&ui_length(old_direction-direction)<.055f&&
                (!god_stock_pick_observer_ready || god_stock_pick_matches(native_hit,stock_hit,now_ms));
            if (world && source.trigger_pressed && !god_press_gate[index].previous) {
                static unsigned readiness_logs=0;
                if(readiness_logs++<64) {
                    std::ostringstream out;
                    out<<"hand="<<index<<" allowed="<<allowed<<" fresh="<<fresh
                       <<" pinch="<<contact.id<<" panel="<<guarded_ray<<" touch="<<hand_panel_touch_intent(index)
                       <<" reserved="<<vr_input_reserved(index)
                        <<" pointer="<<destination.pointer_x<<','<<destination.pointer_y
                        <<" aim="<<source.aim.position_x<<','<<source.aim.position_y<<','<<source.aim.position_z
                        <<" gpu="<<native_hit.valid<<" gpu_hand="<<native_hit.hand
                        <<" gpu_age="<<(now_ms-native_hit.tick)<<" gpu_world="
                        <<native_hit.world.x<<','<<native_hit.world.y<<','<<native_hit.world.z
                        <<" stock="<<stock_hit.valid<<" id="<<stock_hit.id
                        <<" type="<<stock_hit.type<<" age="<<(now_ms-stock_hit.tick)
                        <<" gap="<<ui_length(native_hit.world-stock_hit.world)
                        <<" stock_world="<<stock_hit.world.x<<','<<stock_hit.world.y<<','<<stock_hit.world.z;
                    Log::instance().write("god-pick-readiness",out.str());
                }
            }
            const bool pressed=god_press_gate[index].update(source.trigger_pressed,allowed,fresh,now_ms);
            // Opt-in observations at real physical edges/admission, not an
            // extra input, retry or alternative picking rule. Existing cached
            // Stock owner/preview metadata only; no Window/managed query.
            static const bool press_diagnostic=[] {wchar_t flag[4]{};
                return DWORD(0)>0&&flag[0]==L'1';}();
            static std::array<bool,2> diagnostic_physical{},diagnostic_admitted{};
            static std::array<unsigned,2> diagnostic_pulse_samples{};
            static unsigned diagnostic_records=0;
            static const ULONGLONG diagnostic_end=GetTickCount64()+1200000;
            if(!source.trigger_pressed)diagnostic_pulse_samples[index]=0;
            const bool diagnostic_pulse=source.trigger_pressed&&diagnostic_pulse_samples[index]<8;
            if(press_diagnostic&&now_ms<diagnostic_end&&diagnostic_records<512&&
               (diagnostic_physical[index]!=source.trigger_pressed||diagnostic_admitted[index]!=pressed||diagnostic_pulse)){
                ++diagnostic_records;
                if(diagnostic_pulse)++diagnostic_pulse_samples[index];
                try{
                    StockPlacementPreviewSnapshot preview{};
                    const bool preview_known=stock_placement_preview_snapshot(preview);
                    bool scene_forwards=false;uint32_t scene_window=0;
                    const bool scene_known=stock_scene_tool_forwarding(scene_forwards,scene_window);
                    float scale=1;UiVec stock_local{};
                    stock_world_input_diagnostic_space(stock_hit.world.x,stock_hit.world.y,stock_hit.world.z,
                        scale,stock_local.x,stock_local.y,stock_local.z);
                    std::ostringstream out;
                    out<<"sequence="<<snapshot.sequence<<" hand="<<index
                        <<" physical="<<source.trigger_pressed<<" admitted="<<pressed
                        <<" world="<<world<<" allowed="<<allowed<<" fresh="<<fresh
                        <<" pick_deadline="<<god_press_gate[index].deadline<<" now_ms="<<now_ms
                        <<" focus="<<input.session_focused<<" complete="<<input.sample_complete
                        <<" foreground_now="<<(GetForegroundWindow()==game_window)
                        <<" input_destination_now="<<game_window_accepts_vr_input()
                        <<" active="<<destination.active<<" tracked="<<destination.tracking_valid
                        <<" aim_active="<<source.aim.action_active<<" trigger_active="<<source.trigger_active
                        <<" aim_valid="<<source.aim.position_valid<<'/'<<source.aim.orientation_valid
                        <<" aim_tracked="<<source.aim.position_tracked<<'/'<<source.aim.orientation_tracked
                        <<" grip_state="<<source.grip_active<<'/'<<source.grip_pressed
                        <<" other_active="<<snapshot.hands[1-index].active
                        <<" other_aim_tracked="<<snapshot.hands[1-index].aim.position_tracked<<'/'<<snapshot.hands[1-index].aim.orientation_tracked
                        <<" other_grip_state="<<snapshot.hands[1-index].grip_active<<'/'<<snapshot.hands[1-index].grip_pressed
                        <<" pointer="<<destination.pointer_valid<<" ui="<<spatial_ui_control[index]
                        <<" panel_guard="<<hand_panel_guards_world(index)<<" reserved="<<vr_input_reserved(index)
                        <<" generation="<<snapshot.reference_space_generation<<" reference_changed="<<reference_space_changed
                        <<" requires_release="<<interaction_state.trigger_requires_release[index]
                        <<" ui_txn="<<stock_ui_transaction_active<<" tool_txn="<<stock_tool_transaction_active
                        <<" tool_owner="<<int(stock_tool_owner)<<" pie_txn="<<stock_pie_transaction_active
                        <<" scene="<<scene_known<<'/'<<scene_forwards<<'/'<<scene_window
                        <<" preview="<<preview_known<<'/'<<preview.held_object<<'/'<<preview.epoch
                        <<" scale="<<scale<<" reach_m="<<god_world_reach()
                        <<" aim="<<source.aim.position_x<<','<<source.aim.position_y<<','<<source.aim.position_z
                        <<" gpu="<<native_hit.valid<<'/'<<native_hit.hand<<'/'<<(now_ms-native_hit.tick)
                        <<" gpu_distance_m="<<ui_length(native_hit.local-current_pose.p)
                        <<" stock="<<stock_hit.valid<<'/'<<stock_hit.type<<'/'<<stock_hit.id<<'/'<<(now_ms-stock_hit.tick)
                        <<" stock_distance_m="<<ui_length(stock_local-current_pose.p)
                        <<" pose_delta="<<ui_length(old_pose.p-current_pose.p)
                        <<" direction_delta="<<ui_length(old_direction-direction)
                        <<" gpu_stock_gap="<<ui_length(native_hit.world-stock_hit.world);
                    Log::instance().write("world-press-decision",out.str());
                }catch(...){} // optional diagnostic must fail open
            }
            diagnostic_physical[index]=source.trigger_pressed;diagnostic_admitted[index]=pressed;
            if(allowed&&fresh)god_pick_ready_hands.fetch_or(1u<<index);
            if(world&&!stock_pie_transaction_active)destination.trigger.pressed=pressed&&!object_window_release[index];
        }
        destination.grip = {source.grip_active, source.grip_pressed};
        const bool marker_hand=town_editor ? index==hand_panel_ray_hand() :
            god_world_info_active ? index==god_world_info_hand.load() :
            god_automatic_markers_visible&&index==hand_panel_ray_hand();
        if(destination.pointer_valid&&marker_hand&&
           (spatial_ui_control[index]&0xffff0000u)==0x57490000u)
            god_world_info_hover=spatial_ui_control[index];
        destination.secondary = {source.secondary_active, source.secondary_pressed};
        destination.back = {source.back_active, source.back_pressed && !(index==1 && browser_consumes_back)};
        if (destination.pointer_valid && previous_pointer_valid[index]) {
            const float delta_x = destination.pointer_x - previous_pointer_x[index];
            const float delta_y = destination.pointer_y - previous_pointer_y[index];
            activity[index] = delta_x * delta_x + delta_y * delta_y;
        }
        if (destination.pointer_valid && !previous_pointer_valid[index]) {
            previous_pointer_x[index] = destination.pointer_x;
            previous_pointer_y[index] = destination.pointer_y;
        }
        previous_pointer_valid[index] = destination.pointer_valid;
    }

    // The verified XR hit remains valid even when Stock is keeping its
    // original mouse focus in the Buy/Build tray. Use it for these visual
    // states without moving the mouse or changing click ownership.
    uint32_t presented_hover=0;
    if(input.session_focused && input.sample_complete && !reference_space_changed &&
       !new_world && !god_menu_stock_visible && !stock_pie_transaction_active) {
        const auto hovered=[&](unsigned h) -> uint32_t {
            const auto id=spatial_ui_control[h];
            const bool mode=id>=0x8FEFFA02u && id<=0x8FEFFA04u;
            const bool category=sim_browser_layer==SimBrowserLayer::Categories && sim_category_id(id);
            return (mode || category || id==entry_create || id==entry_move || id==entry_choose || id==kLessonCard || id==kLessonBody || id==kLessonPractice || id==kLessonTarget || id==0x5453508du || id==kHandSimHudOpen || id==kHandSimHudFirst || sim_hand_wish_page(id-kHandSimHudFirst)) && input.hands[h].pointer_valid &&
                input.hands[h].tracking_valid && !hand_panel_blocks_input(h) ? id : 0;
        };
        const auto primary=hand_panel_ray_hand();
        presented_hover=hovered(primary);
        if(!presented_hover)presented_hover=hovered(1-primary);
    }
    puck_hover=presented_hover;
    const auto typing_hand=hand_panel_ray_hand();
    const auto& typing=input.hands[typing_hand];
    text_keyboard_hover(input.session_focused && input.sample_complete && !reference_space_changed &&
        typing.tracking_valid && typing.pointer_valid && !hand_panel_blocks_input(typing_hand)
        ?spatial_ui_control[typing_hand]:0,snapshot.hands[typing_hand].trigger_pressed);

    // Held transactions have one physical owner. Once released, a valid
    // second hand can enter; no motion impulse is required when the old hand
    // has left. Crossing the occupied plane alone never steals a held gesture.
    std::array<bool,2> pie_valid{};uint64_t current_pie_identity=0;stock_pie_identity(current_pie_identity);
    for(unsigned h=0;h<2;++h)pie_valid[h]=stock_pie_transaction_active&&
        stock_pie_input_plane.sequence==stock_pie_presentation.sequence&&
        stock_pie_input_plane.stock_identity==current_pie_identity&&
        input.hands[h].pointer_valid&&input.hands[h].tracking_valid&&
        ((vr_pie_stick() && pie_uses_stick(stick_held))||pie_ray_contact[h]||
         (!vr_pie_stick() && !stock_pie_presentation.target_anchored))&&
        spatial_pie_contains(stock_pie_input_plane,pie_contact[h]);
    static std::array<bool,2> last_mesh_contact{};static unsigned contact_logs=0;
    // A real trigger outside all panels has no pointer-valid transition.
    // Defocus the active Stock text editor on the physical edge and consume
    // this press until release, even if the ray then crosses a control.
    static bool keyboard_trigger[2]{},dismiss_press[2]{};
    for(unsigned h=0;h<2;++h){
        const auto& hand=snapshot.hands[h];
        const bool down=hand.trigger_active && hand.trigger_pressed;
        const bool edge=down && !keyboard_trigger[h];
        keyboard_trigger[h]=down;
        if(!down)dismiss_press[h]=false;
        if(edge && input.session_focused && input.sample_complete && !reference_space_changed &&
           hand.aim.position_tracked && hand.aim.orientation_tracked && !spatial_ui_control[h] &&
           !stock_ui_transaction_active && !stock_tool_transaction_active && !stock_pie_transaction_active &&
           !vr_input_reserved(h) && hand_panels()[hand_panel_keyboard].valid &&
           hand_panels()[hand_panel_keyboard].input_enabled){
            if(const auto field=stock_text_entry_field()){
                stock_request_blur(field);
                dismiss_press[h]=true;
            }
        }
        if(dismiss_press[h])input.hands[h].trigger.pressed=false;
    }
    stock_pie_presentation.visible_hand_contact=pie_mesh_contact;
    stock_pie_presentation.ray_contact=pie_ray_contact;
    for(unsigned h=0;h<2;++h)
        stock_pie_presentation.ray_on_option[h]=pie_ray_contact[h] && pie_valid[h] &&
            spatial_pie_over_option(stock_pie_input_plane,pie_contact[h]);
    stock_pie_presentation.selection_contact=pie_contact;
    for(unsigned h=0;h<2;++h)if(last_mesh_contact[h]!=pie_mesh_contact[h]){
        last_mesh_contact[h]=pie_mesh_contact[h];if(contact_logs++<96){std::ostringstream log;
            log<<"hand="<<h<<" mesh="<<pie_mesh_contact[h]<<" valid="<<pie_valid[h]<<" pointer="<<input.hands[h].pointer_x<<','<<input.hands[h].pointer_y;
            Log::instance().write("pie-visible-hand-contact",log.str());}}
    static std::array<UiVec,2> pie_entry{};
    static std::array<bool,2> pie_inside{};
    if(!vr_pie_stick() && stock_pie_transaction_active && live_pie && stock_pie_owner!=ControllerHand::None){
        const unsigned old=unsigned(stock_pie_owner),other=1-old;
        const auto other_point=ui_pose(snapshot.hands[other].grip).p;
        const bool press=input.hands[other].trigger.pressed&&!interaction_state.previous_trigger[other];
        const bool deliberate=pie_inside[other]&&ui_length(other_point-pie_entry[other])>.035f;
        if(!input.hands[old].trigger.pressed&&pie_valid[other]&&
           (press||!pie_valid[old]||deliberate)){
            if(interaction_state.interaction_active){interaction_state.interaction_active=false;interaction_state.owner=ControllerHand::None;}
            stock_pie_owner=static_cast<ControllerHand>(other);stock_pie_presentation.owner=other;
            for(unsigned h=0;h<2;++h)pie_entry[h]=ui_pose(snapshot.hands[h].grip).p;
            Log::instance().write("pie-hand-transfer","same root sequence="+std::to_string(stock_pie_presentation.sequence)+" from="+std::to_string(old)+" to="+std::to_string(other)+" press="+std::to_string(press));
        }
        for(unsigned h=0;h<2;++h){if(!pie_inside[h]||!pie_valid[h])pie_entry[h]=ui_pose(snapshot.hands[h].grip).p;pie_inside[h]=pie_valid[h];}
    }else pie_inside={};
    uint64_t hover_object=0;
    if(!stock_pie_transaction_active&&pick_request.active&&god_stock_pick_matches(native_hit,stock_hit,now_ms)&&
       (stock_hit.type==2||stock_hit.type==9)&&stock_hit.id&&stock_hit.id!=UINT64_MAX)hover_object=stock_hit.id;
    // Resolve the current ray first. A ground intersection is not a hover.
    // An idle ray must also reappear on a target without a trigger edge.
    const auto beam_hand=hand_panel_ray_hand();
    if(input.session_focused && input.sample_complete && !reference_space_changed && beam_hand<2){
        const auto& pointing=input.hands[beam_hand];
        const auto& panel=hand_panel_pointers()[beam_hand];
        const auto ui=spatial_ui_control[beam_hand];
        const bool aimed=pointing.pointer_valid && ui && ui!=kStudioViewport;
        const bool frame=panel.valid && panel.panel && !panel.physical_near;
        const bool object=hover_object && pick_request.hand==beam_hand && native_hit.hand==beam_hand;
        engaged |= pointing.tracking_valid && (aimed || frame || object || god_world_info_hover.load()!=0);
    }
    world_beam_visible.store(idle.visible(now_ms,engaged || furniture_ray_active()),std::memory_order_relaxed);
    StockPresentationReceipt receipt{};
    if(stock_presentation_tick(hover_object,hand_panel_take_close(),receipt)){
        hand_panel_save_context(receipt.current,receipt.saved,receipt.save_sequence,receipt.world_session);
        static uint32_t last_save=~0u,last_close=0,last_dev=0;static uint64_t last_highlight=0;
        if(last_save!=receipt.save_sequence||last_close!=receipt.close_sequence||last_dev!=receipt.development_result||last_highlight!=receipt.highlighted){
            Log::instance().write("stock-presentation","save_observer="+std::to_string(receipt.save_observer)+" save="+std::to_string(receipt.save_sequence)+" close="+std::to_string(receipt.close_sequence)+" close_result="+std::to_string(receipt.close_result)+" autoload="+std::to_string(receipt.development_result)+" highlight="+std::to_string(receipt.highlighted));
            last_save=receipt.save_sequence;last_close=receipt.close_sequence;last_dev=receipt.development_result;last_highlight=receipt.highlighted;
        }
    }
    static uint32_t previous_tone=0;
    if(!sim_queue_popup_window.load() || !input.session_focused || !input.sample_complete)tone_aim=0;
    if(previous_tone!=tone_aim){stock_queue_preview(tone_aim);previous_tone=tone_aim;}
    const ControllerInteractionFrameOutput output = controller_interaction_update(
        &interaction_state, input, interaction_config);
    static const bool observe_god_trigger_release=[](){wchar_t flag[4]{};return GetEnvironmentVariableW(L"TS3VR_FIX_GOD_TRIGGER_RELEASE",flag,4)>0&&flag[0]==L'1';}();
    if(observe_god_trigger_release){
        const auto released=observe_god_reserved_trigger_release(interaction_state,snapshot,
            god_navigation_input_owned.load(),input.session_focused,reference_space_changed);
        static unsigned logs=0;if(released&&logs++<16){std::ostringstream out;out<<"sequence="<<snapshot.sequence
            <<" generation="<<snapshot.reference_space_generation<<" actual_tracked_trigger_up_mask="<<released
            <<" synthesized_edges=0";Log::instance().write("god-trigger-release",out.str());}
    }

    if(stock_pie_transaction_active&&now_ms<native_press_hold_until) {
        // Preserve the exact private pick camera until Sims has consumed the
        // matching MouseUp. A fixed 250 ms hold can expire before a busy Stock
        // event thread has read the hit. Never fabricate an acknowledgement.
        const bool delivered=stock_release.tick>=native_press_started&&
            god_stock_pick_matches(native_press_hit,stock_release,now_ms);
        if(!delivered)pick_request=native_press_request;
        else {
            native_press_hold_until=0;
            static unsigned logs=0;
            if(logs++<64)Log::instance().write("god-pick-delivery",
                "Stock MouseUp acknowledged after_ms="+std::to_string(stock_release.tick-native_press_started));
        }
    }
    // Stock dispatches OnDragDrop asynchronously. The next open-inventory
    // frame no longer owns a world ray. Keep the final native pick only
    // while the same inventory object is still in the active hand tool.
    if(world_drop.until){
        if(now_ms<world_drop.until && !pick_request.active && !left_mouse_down &&
           !stock_ui_transaction_active && !stock_pie_transaction_active && !editor &&
           !reference_space_changed && input.sample_complete && input.session_focused &&
           world_drop.world==world_input_generation && world_drop.request.generation==snapshot.reference_space_generation &&
           world_drop.request.press_serial==god_pick_press_serial.load() &&
           stock_inventory_drop_object()==world_drop.object)
            pick_request=world_drop.request;
        else world_drop={};
    }
    {std::lock_guard<std::mutex> lock(god_pick_mutex);god_pick_request=pick_request;}

    // B5 model-independent Direct Touch. A logical fingertip derived from the
    // controller Grip pose activates only the other hand's currently visible,
    // Stock-verified surface.  Grip is the hand/body coordinate space; Aim is
    // deliberately reserved for B3's ray and is not guaranteed to share the
    // same pose on a real interaction profile.  The click uses the same exact
    // Sims gateway as ray+Trigger, and one contact cannot repeat until it fully
    // leaves.
    // A stick transition can put a category card under a stationary finger.
    // Rearm touch after the finger clears the new layer, as for a modal change.
    static SimBrowserLayer last_touch_layer=SimBrowserLayer::Closed;
    const SimBrowserLayer touch_layer=sim_browser_layer;
    if(touch_layer!=last_touch_layer || (touch_layer!=SimBrowserLayer::Closed &&
       (std::abs(menu_hand.stick_y)>.5f || std::abs(menu_hand.stick_x)>.5f))) {
        direct_touch_requires_clear.fill(true);
        direct_touch_clear_since.fill(0);
    }
    last_touch_layer=touch_layer;
    const bool browser_moving=touch_layer!=SimBrowserLayer::Closed && now_ms<sim_browser_motion_until.load();
    const bool touch_context_ready=!browser_moving && !output.interaction_active && input.session_focused && input.sample_complete &&
        !stock_pie_transaction_active && !stock_ui_transaction_active && !stock_tool_transaction_active &&
        !hand_panel_blocks_input(0) && !hand_panel_blocks_input(1);
    // A world grab suppresses actions, not observation of physical clearance.
    // Otherwise every held Grip poisons requires_clear, and the first deliberate
    // UI contact after yielding the world can never press its Stock button.
    if (touch_context_ready) {
        for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
            const auto& grip=snapshot.hands[index].grip;
            if(!grip.action_active||!grip.position_valid||!grip.orientation_valid||!grip.position_tracked||!grip.orientation_tracked){
                direct_touch_requires_clear[index]=true;direct_touch_clear_since[index]=0;continue;
            }
            float touch_x = 0.0f;
            float touch_y = 0.0f;
            uint32_t touch_control = 0;
            const bool touching = project_logical_touch_to_spatial_ui(
                snapshot.hands[index].grip, index, snapshot.reference_space_generation,
                direct_touch_latched_control[index] != 0,
                touch_x, touch_y, touch_control);
            const auto touch_pose=ui_pose(snapshot.hands[index].grip);
            const auto fingertip=touch_pose.p+ui_rotate(touch_pose.q,stock_hand_touch_tip(index));
            if (!touching) {
                // A disappearing/resized Stock surface is not a physical release.
                // Require real withdrawal AND a stable clear interval. Finger
                // tremor at an arrow cannot repeatedly toggle its native window.
                if(!direct_touch_clear_since[index])direct_touch_clear_since[index]=now_ms;
                const bool withdrawn=direct_touch_latched_control[index]==0||ui_length(fingertip-direct_touch_press_point[index])>.020f;
                if(withdrawn&&now_ms-direct_touch_clear_since[index]>=100){
                    direct_touch_latched_control[index]=0;direct_touch_requires_clear[index]=false;}
                continue;
            }
            direct_touch_clear_since[index]=0;
            if (direct_touch_latched_control[index] == 0 &&
                !direct_touch_requires_clear[index] &&
                !vr_input_reserved(0) && !vr_input_reserved(1) &&
                !input.hands[index].trigger.pressed &&
                snapshot.hands[index].trigger_value < .20f &&
                !input.hands[index].secondary.pressed &&
                !input.hands[index].back.pressed) {
                // Brushing through the Town household catalogue must not select a lot.
                if(town_editor && touch_control>=0x54535080u && touch_control<=0x5453509fu)continue;
                if(town_back_control(touch_control)&&!town_back_available(touch_control))continue;
                if(!activate_hand_surface(touch_control,touch_x,touch_y,2))continue;
                direct_touch_latched_control[index] = touch_control;
                direct_touch_press_point[index]=fingertip;
                tooltip_ray_owner=0;touch_hover_clear_at=now_ms+120; // release mouse hover after the queued Stock click
                Log::instance().write(
                    "controller-input",
                    "direct-touch Stock UI hand=" + std::string(hand_name(
                        static_cast<ControllerHand>(index))) +
                    " control=" + std::to_string(touch_control) +
                    " cursor=" + std::to_string(touch_x) + "," +
                    std::to_string(touch_y) +
                    " gateway=exact-widget-to-stock-click");
            }
        }
    } else {
        for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
            // A native modal/action transition or Grip reservation does not
            // mean the physical finger left its contact. Preserve that latch.
            direct_touch_clear_since[index] = 0;
            direct_touch_requires_clear[index] = true;
        }
    }

    static bool input_suspended=false;
    if (!input.session_focused || !input.sample_complete) {
        tooltip_ray_owner=0;StockTooltipContext tooltip{};stock_tooltip_context(false,tooltip);
        // An already released Stock submenu outlives a temporary input-focus
        // interruption. Gate input normally; retain only its existing spatial
        // chain, never synthesize a commit or a fresh press on focus return.
        const bool preserve=stock_pie_transaction_active&&lifecycle_known&&live_pie&&
            !interaction_state.interaction_active&&!reference_space_changed;
        if(stock_pie_transaction_active&&!input_suspended)Log::instance().write("pie-lifecycle",preserve?
            "input suspended; live released Stock pie anchor retained":"input loss abandons held Stock transaction");
        release_injected_buttons(preserve);
        input_suspended=true;
    }else input_suspended=false;

    static POINT stock_drag_pixel{};
    const auto needs_stock_mouse_move=[&](uint32_t surface) {
        // Live detail controls, the CAS relationship modal and the CAP coat-layer controls process
        // a native mouse move while they own the held button.
        return surface==kStudioViewport || surface==kHandSimDetailBody || hand_interaction_queue_tile(surface) ||
            (surface>=0x54535080u && surface<=0x5453509fu);
    };
    const auto move_stock_ui_cursor=[&](float x,float y) {
        if(needs_stock_mouse_move(stock_ui_control_id)){
            const POINT pixel{std::lround(x),std::lround(y)};
            if(pixel.x==stock_drag_pixel.x&&pixel.y==stock_drag_pixel.y)return;
            if(set_cursor_client(x,y,true))stock_drag_pixel=pixel;
        }else set_cursor_client(x,y,false);
    };
    const auto release_stock_ui=[&](uint32_t index,bool allow_pie) {
        if(!left_mouse_down)return;
        const auto& input_hand=input.hands[index];
        const bool at_inventory=stock_ui_control_id==kHandSimDetailBody &&
            sim_browser_layer==SimBrowserLayer::Detail && sim_browser_focus==0x1BA48C06;
        if(input_hand.pointer_valid)move_stock_ui_cursor(input_hand.pointer_x,input_hand.pointer_y);
        const bool released=send_mouse_flag(MOUSEEVENTF_LEFTUP);
        left_mouse_down=false;
        if(released && at_inventory && inventory_exit[index] && allow_pie && input_hand.pointer_valid &&
           input.session_focused && input.sample_complete && !reference_space_changed &&
           pick_request.active && pick_request.hand==index){
            if(const auto held=stock_inventory_drop_object())
                world_drop={pick_request,world_input_generation,held,now_ms+750};
        }
        if(released && at_inventory && !inventory_exit[index] && allow_pie && !live_pie && input_hand.pointer_valid &&
           input.session_focused && input.sample_complete && !reference_space_changed)
            pending_inventory={now_ms,snapshot.reference_space_generation,world_input_generation,
                index,input_hand.pointer_x,input_hand.pointer_y,snapshot.hands[index]};
    };
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        const ControllerHand hand = static_cast<ControllerHand>(index);
        const ControllerHandInteractionOutput& hand_output = output.hands[index];
        log_transition(hand, hand_output, output, snapshot.sequence);
        const auto transition=hand_output.primary_transition;
        // Only a physical release over a current Stock surface can finish
        // a carried object. Leave invalid placements to the normal Hand Tool.
        if(near_drag.carrying && stock_tool_transaction_active && stock_tool_owner==hand &&
           (transition==ControllerPrimaryTransition::Commit || transition==ControllerPrimaryTransition::Cancel)){
            const auto& cursor=input.hands[index];
            const bool released=transition==ControllerPrimaryTransition::Commit ||
                hand_output.cancel_reason==ControllerCancelReason::ReleasedInDeadzone;
            bool forwards=false;uint32_t scene=0;StockPlacementPreviewSnapshot held{};
            if(released && !snapshot.hands[index].trigger_pressed && cursor.pointer_valid && cursor.tracking_valid &&
               input.sample_complete && input.session_focused && !reference_space_changed &&
               !editor && !god_menu_stock_visible && !god_object_window_visible && !vr_input_reserved(index) &&
               pinch_drop_surface(stock_hit.type,stock_hit.id,near_drag.candidate,near_drag.pinch,near_drag.scenery) &&
               (!near_drag.pinch || (pick_request.active && pick_request.hand==index)) &&
               god_stock_pick_matches(native_hit,stock_hit,now_ms) &&
               god_pick_contact_reach(native_hit,ui_pose(near_drag.pinch?pick_request.aim:snapshot.hands[index].aim),index,
                                      snapshot.reference_space_generation,now_ms,3.f)<3.f &&
               stock_scene_tool_forwarding(forwards,scene) && forwards && scene==near_drag.scene &&
               stock_placement_preview_snapshot(held) && held.held_object==near_drag.candidate &&
               set_cursor_client(cursor.pointer_x,cursor.pointer_y))
                send_primary_click();
            stock_tool_transaction_active=false;stock_tool_owner=ControllerHand::None;near_drag={};live_pinch_id=0;physical_tool_hand=2;pinch_targets={};
            continue;
        }
        // The same trigger that opens a phone menu cannot select a command
        // on release. The next physical gesture owns the first choice.
        if (opening_phone_press && stock_pie_transaction_active &&
            stock_pie_presentation.sequence==opening_phone_press && stock_pie_owner==hand) {
            if (transition==ControllerPrimaryTransition::Hold) continue;
            if (transition==ControllerPrimaryTransition::Commit ||
                (transition==ControllerPrimaryTransition::Cancel &&
                 hand_output.cancel_reason==ControllerCancelReason::ReleasedInDeadzone)) {
                opening_phone_press=0;
                continue;
            }
            if(transition!=ControllerPrimaryTransition::None)opening_phone_press=0;
        }
        const uint32_t surface=spatial_ui_control[index];
        if(transition==ControllerPrimaryTransition::Begin&&town_back_control(surface)){
            if(town_back_available(surface)&&input.hands[index].pointer_valid)
                town_wrist_press={surface,index,snapshot.reference_space_generation};
            continue;
        }
        if(town_wrist_press.control&&town_wrist_press.hand==index&&
           (transition==ControllerPrimaryTransition::Commit||transition==ControllerPrimaryTransition::Cancel)){
            const auto press=town_wrist_press;
            town_wrist_press={};
            const bool released=transition==ControllerPrimaryTransition::Commit||
                hand_output.cancel_reason==ControllerCancelReason::ReleasedInDeadzone;
            // Deliver one click at the current, native hit-verified button on
            // physical release. Stock still owns tool transitions and world clicks.
            if(released&&town_back_available(press.control)&&!reference_space_changed&&
               press.generation==snapshot.reference_space_generation&&surface==press.control&&
               input.hands[index].pointer_valid&&!snapshot.hands[index].trigger_pressed&&
               !snapshot.hands[index].back_pressed&&!snapshot.hands[index].grip_pressed){
                if(activate_hand_surface(press.control,input.hands[index].pointer_x,input.hands[index].pointer_y,2)){
                    Log::instance().write("town-wrist","Stock command click id="+std::to_string(press.control));
                }
            }
            continue;
        }
        UiVec marker_center{};
        switch (transition) {
            case ControllerPrimaryTransition::Begin:
                if(surface==kLessonPractice){
                    if(input.hands[index].pointer_valid && game_window_accepts_vr_input())
                        ++lesson_practice_next;
                    break;
                }
                if(surface==kTextKeyboardGap||surface==kLessonBody)break;
                if(!is_text_keyboard_control(surface) && hand_panels()[hand_panel_keyboard].input_enabled &&
                    hand_panels()[hand_panel_keyboard].valid){
                    stock_request_blur(stock_text_entry_field());
                    if(!surface||surface==kStudioViewport)break;
                }
                if(surface==kHandSimHudOpen) {
                    if(input.hands[index].pointer_valid && game_window_accepts_vr_input() &&
                       !stock_ui_transaction_active && right_ui.mode==RightStickMode::None)
                        activate_hand_surface(surface,0,0,index);
                    break;
                }
                if (is_text_keyboard_control(spatial_ui_control[index])) {
                    if (input.hands[index].pointer_valid && game_window_accepts_vr_input())
                        text_keyboard_press(game_window,spatial_ui_control[index]);
                    break;
                }
                if(stock_pie_transaction_active&&live_pie){
                    stock_pie_owner=hand;stock_pie_presentation.owner=index;
                    interaction_state.press_origin_x=stock_pie_input_plane.center_x;
                    interaction_state.press_origin_y=stock_pie_input_plane.center_y;
                    Log::instance().write("controller-input","Stock submenu regrab: retain existing radial owner and frozen plane; no world click");
                    break;
                }
                if(god_native_pick_installed && spatial_ui_control[index]==0) {
                    god_pick_audit_until=now_ms+1100;
                    static unsigned delivery_logs=0;
                    if(delivery_logs++<64) {
                        std::ostringstream out;
                        out<<"matched="<<god_stock_pick_matches(native_hit,stock_hit,now_ms)
                            <<" hand="<<index<<" type="<<stock_hit.type<<" id="<<stock_hit.id
                            <<" world="<<stock_hit.world.x<<','<<stock_hit.world.y<<','<<stock_hit.world.z;
                        Log::instance().write("god-pick-delivery",out.str());
                    }
                }
                if(spatial_ui_control[index]==0&&input.hands[index].pointer_valid){
                    bool tools=false;uint32_t scene=0;
                    const bool known_scene=stock_scene_tool_forwarding(tools,scene);
                    const auto pinch=pinch_targets[index];
                    // A shrub is a type-1 pick, outside the ordinary hover
                    // filter. Only admit the exact verified object at the
                    // physical press, never expose other scenery as hover UI.
                    const bool direct_scenery=tools && stock_hit.type==1 && pinch.id &&
                        pinch.id!=UINT64_MAX && pinch.id==stock_hit.id && pick_request.active &&
                        pick_request.hand==index && god_stock_pick_matches(native_hit,stock_hit,now_ms);
                    const bool contacted=pinch.id && (pinch.id==hover_object || direct_scenery) && now_ms<=pinch.until &&
                        pinch.space==snapshot.reference_space_generation && pinch_tool_matches(pinch.mode,tools);
                    const bool near_hit=known_scene && !editor && !browser_open &&
                        !live_pie && !stock_ui_transaction_active && !sim_grip_reserves_input() &&
                        (contacted || hover_object!=0) &&
                        god_native_pick_ready && native_hit.hand==index &&
                        native_hit.generation==snapshot.reference_space_generation &&
                        (contacted || ui_length(native_hit.local-ui_pose(snapshot.hands[index].aim).p)<.16f);
                    const bool near_object=near_hit &&
                        (vr_direct_grabs() & (tools ? GrabBuildBuyObjects : GrabLiveObjects));
                    // A short, genuine ray hit on a Stock draggable must still
                    // receive down / motion / up. Never synthesize a finger
                    // pose or hide the ray for that fallback when disabled.
                    const bool ray_drag=near_hit && !tools && !contacted && hover_object &&
                        receipt.live_drag_candidate==hover_object;
                    if((known_scene && tools)||(near_object && contacted)||ray_drag){
                        const auto held_before_press=tools && near_object ? stock_inventory_drop_object() : 0;
                        if(set_cursor_client(input.hands[index].pointer_x,input.hands[index].pointer_y)&&send_mouse_flag(MOUSEEVENTF_LEFTDOWN)){
                            left_mouse_down=true;stock_tool_transaction_active=true;stock_tool_owner=hand;
                            near_drag={near_object || ray_drag,ui_pose(snapshot.hands[index].aim),tools};
                            near_drag.pinch=contacted && near_object;
                            near_drag.side=near_drag.pinch && pinch.side;
                            near_drag.scenery=near_drag.pinch && direct_scenery;
                            if(near_drag.side)near_drag.projection=ui_pose(pinch.pick).q;
                            if(near_object)physical_tool_hand=index;
                            live_pinch_id=near_drag.pinch && !tools ? pinch.id : 0;
                            if(near_drag.pinch)Log::instance().write("stock-tool-input",near_drag.side?"finger contact, Stock pick matched from hand":"finger contact, Stock pick matched");
                            pinch_targets[index]={};
                            if(tools && near_object && !editor && scene && !held_before_press){
                                near_drag.candidate=contacted?pinch.id:hover_object;
                                near_drag.pressed=now_ms;
                                near_drag.scene=scene;
                            }
                            if(town_editor&&native_hit.valid&&native_hit.hand==index&&
                               native_hit.generation==snapshot.reference_space_generation){
                                std::lock_guard<std::mutex> lock(town_tool_tooltip_mutex);
                                town_tool_tooltip={native_hit.local,snapshot.hands[index].aim,
                                    snapshot.reference_space_generation,index};
                                tooltip_ray_owner=0;
                                town_tool_tooltip_until=now_ms+4500;
                            }
                            Log::instance().write("stock-tool-input","physical down scene="+std::to_string(scene));
                        }
                        break;
                    }
                }
                if (input.hands[index].pointer_valid &&
                    activate_hand_surface(spatial_ui_control[index],input.hands[index].pointer_x,input.hands[index].pointer_y,index,&marker_center)) {
                    if (town_editor && (spatial_ui_control[index]&0xffff0000u)==0x57490000u) {
                        // A marker can replace the active UI before Trigger is
                        // released. The same press must not click its successor.
                        object_window_release[index]=snapshot.hands[index].trigger_pressed;
                        break;
                    }
                    const bool stock_phone=spatial_ui_control[index]==kHandInventoryPhone;
                    if(stock_phone || (surface==kHandSimDetailBody && sim_browser_focus==0x1BA48C06)) {
                        RECT client{}; POINT origin{};
                        if(client_extent(client,origin)){
                            inventory_selection={snapshot.sequence,
                                input.hands[index].pointer_x/(client.right-client.left),
                                input.hands[index].pointer_y/(client.bottom-client.top),stock_phone};
                        }else inventory_selection={};
                    }
                    if (spatial_ui_control[index] != 0 && !stock_phone && (spatial_ui_control[index]&0xffff0000u)!=0x57490000u) {
                        stock_ui_transaction_active = true;
                        stock_ui_owner = hand;
                        stock_ui_control_id = spatial_ui_control[index];
                        if(stock_ui_control_id==kLessonTarget&&stock_lesson_options_active())
                            lesson_menu_until=now_ms+1800;
                        if(needs_stock_mouse_move(stock_ui_control_id))
                            stock_drag_pixel={std::lround(input.hands[index].pointer_x),
                                            std::lround(input.hands[index].pointer_y)};
                        stock_pie_transaction_active = false;
                        stock_pie_owner = ControllerHand::None;
                        stock_pie_presentation.active = false;
                        RECT ui_client{};
                        POINT ui_origin{};
                        POINT ui_cursor{};
                        client_extent(ui_client, ui_origin);
                        GetCursorPos(&ui_cursor);
                        Log::instance().write(
                            "controller-input",
                            "spatial Stock UI press owner=" +
                            std::string(hand_name(hand)) + " control=" +
                            std::to_string(stock_ui_control_id) +
                            " cursor=" +
                            std::to_string(input.hands[index].pointer_x) + "," +
                            std::to_string(input.hands[index].pointer_y) +
                            " policy=exact-widget-to-stock-click client=" +
                            std::to_string(ui_client.right) + "x" +
                            std::to_string(ui_client.bottom) + " origin=" +
                            std::to_string(ui_origin.x) + "," + std::to_string(ui_origin.y) +
                            " os_cursor=" + std::to_string(ui_cursor.x) + "," + std::to_string(ui_cursor.y));
                        break;
                    }
                    // Sims' stock world gateway constructs the real MenuTree
                    // on mouse-up. Complete that click at the physical trigger
                    // press, but keep the VR ownership transaction alive. The
                    // stock Pie can then receive cursor motion while the
                    // physical trigger remains held.
                    stock_pie_marker_input=stock_phone||(spatial_ui_control[index]&0xffff0000u)==0x57490000u;
                    native_press_request=stock_pie_marker_input?GodPickRequest{}:pick_request;
                    native_press_hit=stock_pie_marker_input?GodPickResult{}:native_hit;
                    native_press_started=now_ms;
                    native_press_hold_until=stock_pie_marker_input?0:now_ms+(god_stock_pick_observer_ready?1500:250);
                    begin_stock_pie_presentation(snapshot,index,views,views_available,
                        input.hands[index].pointer_x,input.hands[index].pointer_y,now_ms,stock_phone,
                        god_stock_pick_matches(native_hit,stock_hit,now_ms)?&native_hit:nullptr,
                        stock_pie_marker_input&&!stock_phone?&marker_center:nullptr);
                    stick_ready=false;stick_commit=false;
                    opening_phone_press=(stock_phone||vr_pie_stick())?stock_pie_presentation.sequence:0;
                    log_stock_pie_gateway(
                        "open-request", hand,
                        input.hands[index].pointer_x, input.hands[index].pointer_y,
                        snapshot.sequence, "physical-trigger-press");
                } else {
                    stock_pie_transaction_active = false;
                    stock_pie_owner = ControllerHand::None;
                    stock_pie_presentation.active = false;
                    log_stock_pie_gateway(
                        "open-failed", hand,
                        input.hands[index].pointer_x, input.hands[index].pointer_y,
                        snapshot.sequence, "cursor-or-sendinput-failed");
                }
                break;
            case ControllerPrimaryTransition::Hold:
                if(stock_tool_transaction_active&&stock_tool_owner==hand){
                    // With the mouse held, the original Hand Tool rotates the
                    // picked object in place. Finish its pickup click while the
                    // VR trigger still owns the hand. Only a new matching held
                    // placement in Build/Buy may switch to unbuttoned motion.
                    if(near_drag.candidate && left_mouse_down){
                        StockPlacementPreviewSnapshot held{};
                        if(now_ms-near_drag.pressed>300 || !input.hands[index].pointer_valid ||
                           ui_length(ui_pose(snapshot.hands[index].aim).p-near_drag.hand.p)>.018f)
                            near_drag.candidate=0;
                        else if(stock_placement_preview_snapshot(held) && held.held_object==near_drag.candidate &&
                                send_mouse_flag(MOUSEEVENTF_LEFTUP)){
                            left_mouse_down=false;
                            near_drag.carrying=true;
                        }
                    }
                    if(input.hands[index].pointer_valid)set_cursor_client(input.hands[index].pointer_x,input.hands[index].pointer_y);
                    break;
                }
                if (stock_ui_transaction_active && stock_ui_owner == hand) {
                    if(left_mouse_down&&input.hands[index].pointer_valid){
                        const auto& cursor=input.hands[index];
                        move_stock_ui_cursor(cursor.pointer_x,cursor.pointer_y);
                    }
                    break;
                }
                if (stock_pie_transaction_active && stock_pie_owner == hand &&
                    input.hands[index].pointer_valid) {
                    // PieMenu.OnMouseMove/GetButtonIndex owns the mapping from
                    // this direction to Sims' actual current button set. TS3VR
                    // deliberately does not maintain an action/option table.
                    if (stock_pie_pointer(input.hands[index].pointer_x*stock_pie_input_plane.stock_x,input.hands[index].pointer_y*stock_pie_input_plane.stock_y,false,pie_valid[index])) {
                        constexpr float presentation_motion_epsilon = 0.5f;
                        if (std::abs(
                                input.hands[index].pointer_x -
                                stock_pie_presentation.current_pointer_x) >=
                                presentation_motion_epsilon ||
                            std::abs(
                                input.hands[index].pointer_y -
                                stock_pie_presentation.current_pointer_y) >=
                                presentation_motion_epsilon) {
                            stock_pie_presentation.current_pointer_x =
                                input.hands[index].pointer_x;
                            stock_pie_presentation.current_pointer_y =
                                input.hands[index].pointer_y;
                            stock_pie_presentation.presentation_update_sequence =
                                snapshot.sequence;
                        }
                    }
                }
                break;
            case ControllerPrimaryTransition::Commit:
                if(stock_tool_transaction_active&&stock_tool_owner==hand){
                    if(left_mouse_down)send_mouse_flag(MOUSEEVENTF_LEFTUP);
                    left_mouse_down=false;stock_tool_transaction_active=false;stock_tool_owner=ControllerHand::None;near_drag={};live_pinch_id=0;physical_tool_hand=2;pinch_targets={};
                    Log::instance().write("stock-tool-input","physical up");break;
                }
                if (stock_ui_transaction_active && stock_ui_owner == hand) {
                    release_stock_ui(index,true);
                    Log::instance().write(
                        "controller-input",
                        "spatial Stock UI release owner=" +
                        std::string(hand_name(hand)) + " control=" +
                        std::to_string(stock_ui_control_id) +
                        " duplicate_click=0");
                    stock_ui_transaction_active = false;
                    stock_ui_owner = ControllerHand::None;
                    stock_ui_control_id = 0;
                    break;
                }
                if (stock_pie_transaction_active && stock_pie_owner == hand) {
                    const bool sent = input.hands[index].pointer_valid && stock_pie_pointer(input.hands[index].pointer_x*stock_pie_input_plane.stock_x,input.hands[index].pointer_y*stock_pie_input_plane.stock_y,true,pie_valid[index]);
                    log_stock_pie_gateway(
                        sent ? "commit-request" : "commit-failed", hand,
                        input.hands[index].pointer_x, input.hands[index].pointer_y,
                        snapshot.sequence,
                        "physical-trigger-release-current-sims-option");
                    // Stock may replace the current options with a submenu.
                    // Its observed lifecycle decides closure on the next tick.
                }
                break;
            case ControllerPrimaryTransition::Cancel:
                if(stock_tool_transaction_active&&stock_tool_owner==hand){
                    if(left_mouse_down)send_mouse_flag(MOUSEEVENTF_LEFTUP);
                    left_mouse_down=false;stock_tool_transaction_active=false;stock_tool_owner=ControllerHand::None;near_drag={};live_pinch_id=0;physical_tool_hand=2;pinch_targets={};
                    Log::instance().write("stock-tool-input","physical release/loss");break;
                }
                if (stock_ui_transaction_active && stock_ui_owner == hand) {
                    // A mode/category change can remove the pressed Stock surface.
                    // That is not a second physical press on its replacement.
                    object_window_release[index]=snapshot.hands[index].trigger_pressed;
                    release_stock_ui(index,hand_output.cancel_reason==ControllerCancelReason::ReleasedInDeadzone);
                    stock_ui_transaction_active = false;
                    stock_ui_owner = ControllerHand::None;
                    stock_ui_control_id = 0;
                    break;
                }
                if (stock_pie_transaction_active && stock_pie_owner == hand) {
                    if (hand_output.cancel_reason ==
                        ControllerCancelReason::ReleasedInDeadzone) {
                        // Stock PieMenu.GetButtonIndex treats its own 30-pixel
                        // centre as no selection. Clicking that hit-mask centre
                        // invokes PieMenu.Hide without selecting a MenuItem.
                        const bool sent = stock_pie_pointer(input.hands[index].pointer_x*stock_pie_input_plane.stock_x,input.hands[index].pointer_y*stock_pie_input_plane.stock_y,true,pie_valid[index]);
                        log_stock_pie_gateway(
                            sent ? "cancel-request" : "cancel-failed", hand,
                            output.press_origin_x, output.press_origin_y,
                            snapshot.sequence,
                            "released-in-stock-deadzone");
                    } else {
                        // On focus/action/pose/space loss, injecting another
                        // stock click could select a stale highlighted option.
                        // Drop ownership and rearm only after a real release.
                        log_stock_pie_gateway(
                            "loss-abandon", hand,
                            output.press_origin_x, output.press_origin_y,
                            snapshot.sequence,
                            cancel_reason_name(hand_output.cancel_reason));
                    }
                    if(hand_output.cancel_reason!=ControllerCancelReason::ReleasedInDeadzone){
                        stock_pie_transaction_active=false;stock_pie_owner=ControllerHand::None;stock_pie_presentation.active=false;
                    }
                }
                break;
            default:
                break;
        }
    }

    // Stock owns an open submenu even after the physical release that opened
    // it. Its original hand continues driving MouseMove; neither the other
    // hand's idle hover nor a new trigger is needed to wake its presentation.
    if(stock_pie_transaction_active && stock_pie_owner!=ControllerHand::None &&
       input.session_focused && input.sample_complete) {
        const auto& hand=input.hands[static_cast<unsigned>(stock_pie_owner)];
        if(stock_pie_pointer(hand.pointer_x*stock_pie_input_plane.stock_x,hand.pointer_y*stock_pie_input_plane.stock_y,false,pie_valid[unsigned(stock_pie_owner)])) {
            if(std::abs(hand.pointer_x-stock_pie_presentation.current_pointer_x)>=.5f ||
               std::abs(hand.pointer_y-stock_pie_presentation.current_pointer_y)>=.5f) {
                stock_pie_presentation.current_pointer_x=hand.pointer_x;
                stock_pie_presentation.current_pointer_y=hand.pointer_y;
                stock_pie_presentation.presentation_update_sequence=snapshot.sequence;
            }
        }
    }
    if(!stock_pie_transaction_active&&!stock_ui_transaction_active&&!output.interaction_active&&pick_request.active&&pick_request.hand==hand_panel_ray_hand()){
        bool tools=false;uint32_t scene=0;
        if(stock_scene_tool_forwarding(tools,scene)&&tools){
            static OpenXRControllerPose last{};static uint64_t last_generation=0;
            const auto a=ui_pose(last),b=ui_pose(pick_request.aim);
            if(last_generation!=pick_request.generation||ui_length(a.p-b.p)>.0005f||
               ui_length(ui_rotate(a.q,{0,0,-1})-ui_rotate(b.q,{0,0,-1}))>.0005f){
                const auto& h=input.hands[pick_request.hand];
                if(h.pointer_valid&&set_cursor_client(h.pointer_x,h.pointer_y)){last=pick_request.aim;last_generation=pick_request.generation;}
            }
        }
    }
    if (!stock_pie_transaction_active && !output.interaction_active && !tooltip_ui_interaction) {
        ControllerHand moved = ControllerHand::None;
        if (activity[0] >= kHoverMotionThresholdPixelsSquared ||
            activity[1] >= kHoverMotionThresholdPixelsSquared) {
            moved = activity[0] > activity[1] ? ControllerHand::Left : ControllerHand::Right;
        }
        // A CAS dropdown is an extension of its Stock panel. The projection of
        // a resting controller or a gap between controls isn't a desktop hover.
        // Leave the Stock cursor in the open list until a real hit comes in.
        // Deliberate viewport clicks, CAS navigation and captured drags use
        // separate routes and still receive their original coordinates.
        if(cas_editor){
            const auto ray=hand_panel_ray_hand();
            if(ray<2 && input.hands[ray].pointer_valid && spatial_ui_control[ray] &&
               stock_cas_hover_target(spatial_ui_control[ray],input.hands[ray].pointer_x,input.hands[ray].pointer_y)){
                moved=activity[ray]>=kHoverMotionThresholdPixelsSquared ||
                      tooltip_ray_owner.load()!=spatial_ui_control[ray] ||
                      hover_hand!=static_cast<ControllerHand>(ray)
                    ?static_cast<ControllerHand>(ray):ControllerHand::None;
            }else{
                moved=hover_hand=ControllerHand::None;
                tooltip_ray_owner=0;
            }
        }
        // A real surface transition is hover intent even when its coordinates
        // happen to equal the last control. Never keep a departed surface owner.
        if(!cas_editor && hover_hand!=ControllerHand::None){const auto h=static_cast<unsigned>(hover_hand);
            if(!input.hands[h].pointer_valid||!spatial_ui_control[h])tooltip_ray_owner=0;
            else if(moved==ControllerHand::None&&tooltip_ray_owner.load()!=spatial_ui_control[h])moved=hover_hand;
        }
        // A hand moving through empty world space must not steal a real UI
        // hover from the other hand. A deliberate second UI hit can take over.
        if(!cas_editor&&hover_hand!=ControllerHand::None&&moved!=ControllerHand::None&&moved!=hover_hand&&
           input.hands[unsigned(hover_hand)].pointer_valid&&spatial_ui_control[unsigned(hover_hand)]&&
           !spatial_ui_control[unsigned(moved)])moved=hover_hand;
        if (moved != ControllerHand::None) {
            hover_hand = moved;
            const uint32_t index = static_cast<uint32_t>(moved);
            if (input.hands[index].pointer_valid && input.session_focused &&
                spatial_ui_control[index]!=kHandPageScrollUp && spatial_ui_control[index]!=kHandPageScrollDown &&
                spatial_ui_control[index]!=kHandSimHudOpen &&
                !is_text_keyboard_control(spatial_ui_control[index]) && spatial_ui_control[index]!=kTextKeyboardGap && spatial_ui_control[index]!=kLessonBody && spatial_ui_control[index]!=kLessonPractice ) {
                const bool world_marker=(spatial_ui_control[index]&0xffff0000u)==0x57490000u;
                // A marker owns its tooltip by identity and generation. Its
                // click placeholder cannot identify a Stock window for hover.
                // The expanded Puck closes on mouse-focus transfer. A ray can
                // preview the three wall choices spatially while Stock retains
                // focus. Its verified Stock click moves the cursor on activation.
                const bool wall_choice=spatial_ui_control[index]>=0x8FEFFA0Cu &&
                                       spatial_ui_control[index]<=0x8FEFFA0Eu;
                // On detached lists a passive Win32 focus transfer closes
                // the native menu. Preserve focus until the actual activation.
                // Roll-over on some native Tones selectors opens the menu
                // without a press. Keep the desktop cursor off that control.
                const bool queue_popup=tone_selector[index] || spatial_ui_control[index]==kHandInteractionQueuePopup ||
                                       spatial_ui_control[index]==kHandInteractionQueueToggle;
                if (world_marker || wall_choice || queue_popup ||
                    (sim_queue_popup_window.load()==0 &&
                     set_cursor_client(input.hands[index].pointer_x, input.hands[index].pointer_y))) {
                    // The anchor advances only after a deliberate controller
                    // move. Controller jitter cannot continuously steal a
                    // cursor that the physical mouse moved in between.
                    tooltip_ray_owner=spatial_ui_control[index];touch_hover_clear_at=0;
                    previous_pointer_x[index] = input.hands[index].pointer_x;
                    previous_pointer_y[index] = input.hands[index].pointer_y;
                }
            }
        }
    }

    if(presented_hover==kHandSimHudOpen && !output.interaction_active && !tooltip_ui_interaction)
        tooltip_ray_owner=kHandSimHudOpen;
    else if(tooltip_ray_owner==kHandSimHudOpen)tooltip_ray_owner=0;
    const auto tip_hand=static_cast<unsigned>(hover_hand);
    tooltip_profile=tooltip_ray_owner && tip_hand<2?snapshot.tutorial_profile[tip_hand]:4u;

    const unsigned rotation_hand=hand_panel_ray_hand();
    StockPlacementPreviewSnapshot preview{};
    const bool stock_preview=stock_placement_preview_snapshot(preview);
    // Reuse the game's confirmed placement sample. A ray over a couch,
    // a pressed trigger or just a moving hand is not a pickup.
    const auto lesson_object=stock_preview?preview.held_object:0;
    if(lesson_object!=lesson_held_object.load()){
        lesson_rotated_object=0;
        lesson_held_object=lesson_object;
    }
    static unsigned placement_profile=~0u;
    if(!stock_preview)placement_profile=~0u;
    else if(placement_profile!=snapshot.tutorial_profile[1]){
        placement_profile=snapshot.tutorial_profile[1];
        stock_placement_back_binding(placement_profile);
    }
    if(stock_preview&&preview.epoch!=last_placement_epoch){
        last_placement_epoch=preview.epoch;last_placement_epoch_tick=now_ms;
    }
    bool scene_forwards=false;uint32_t scene_window=0;
    const bool stock_scene=stock_scene_tool_forwarding(scene_forwards,scene_window)&&scene_forwards;
    if(const auto until=town_tool_tooltip_until.load();until){
        std::lock_guard<std::mutex> lock(town_tool_tooltip_mutex);
        const auto h=town_tool_tooltip.hand;
        const auto pressed_pose=ui_pose(town_tool_tooltip.aim);
        const auto current_pose=ui_pose(snapshot.hands[h].aim);
        if(now_ms>=until||!stock_scene||!town_editor||god_menu_stock_visible||tooltip_ray_owner||
           !input.session_focused||!input.sample_complete||!input.hands[h].tracking_valid||
           snapshot.reference_space_generation!=town_tool_tooltip.generation||
           ui_length(pressed_pose.p-current_pose.p)>.06f||
           ui_length(ui_rotate(pressed_pose.q,{0,0,-1})-ui_rotate(current_pose.q,{0,0,-1}))>.10f)
            town_tool_tooltip_until=0;
    }
    const auto& rotation_source=snapshot.hands[rotation_hand<2?rotation_hand:0];
    const auto& rotation_input=input.hands[rotation_hand<2?rotation_hand:0];
    const bool own_placement_drag=rotation_hand<2 && stock_tool_transaction_active &&
        stock_tool_owner==static_cast<ControllerHand>(rotation_hand) && stock_preview;
    const bool rotation_eligible=rotation_hand<2&&stock_preview&&
        now_ms-last_placement_epoch_tick<200&&stock_scene&&
        input.session_focused&&input.sample_complete&&rotation_input.active&&
        rotation_input.tracking_valid&&rotation_input.pointer_valid&&
        rotation_source.grip.orientation_tracked&&rotation_source.grip.position_tracked&&
        !spatial_ui_control[rotation_hand<2?rotation_hand:0]&&
        !hand_panel_guards_world(rotation_hand)&&!hand_panel_editing()&&
        !vr_input_reserved(rotation_hand)&&(!output.interaction_active||own_placement_drag)&&
        (!stock_tool_transaction_active||own_placement_drag)&&!stock_ui_transaction_active&&
        !stock_pie_transaction_active&&!right_mouse_down&&
        !output.hands[0].back.pressed&&!output.hands[1].back.pressed;
    float controller_yaw=0.0f;
    bool yaw_valid=false;
    if(rotation_eligible){
        const auto forward=ui_rotate(ui_pose(rotation_source.grip).q,{0,0,-1});
        yaw_valid=forward.x*forward.x+forward.z*forward.z>.0625f;
        if(yaw_valid)controller_yaw=std::atan2(forward.x,-forward.z);
    }
    static uint64_t logged_held=0;
    static bool logged_eligible=false;
    static bool logged_active=false,logged_pointer=false,logged_scene=false;
    static float logged_yaw=0;
    static unsigned rotation_logs=0;
    if(rotation_logs<32&&(preview.held_object!=logged_held||rotation_eligible!=logged_eligible||
       rotation_input.active!=logged_active||rotation_input.pointer_valid!=logged_pointer||stock_scene!=logged_scene||
       (yaw_valid&&std::abs(controller_yaw-logged_yaw)>.2f))){
        logged_held=preview.held_object;logged_eligible=rotation_eligible;logged_yaw=controller_yaw;
        logged_active=rotation_input.active;logged_pointer=rotation_input.pointer_valid;logged_scene=stock_scene;++rotation_logs;
        Log::instance().write("placement-rotation-guard","stock="+std::to_string(stock_preview)+
            " held="+std::to_string(preview.held_object)+" epoch="+std::to_string(preview.epoch)+
            " scene="+std::to_string(stock_scene)+" focus="+std::to_string(input.session_focused)+
            " hand="+std::to_string(rotation_hand)+" active="+std::to_string(rotation_input.active)+
            " pointer="+std::to_string(rotation_input.pointer_valid)+
            " grip="+std::to_string(rotation_source.grip.orientation_tracked)+
            " ui="+std::to_string(spatial_ui_control[rotation_hand<2?rotation_hand:0])+
            " reserved="+std::to_string(vr_input_reserved(rotation_hand))+
            " interaction="+std::to_string(output.interaction_active)+
            " ui-txn="+std::to_string(stock_ui_transaction_active)+
            " tool-txn="+std::to_string(stock_tool_transaction_active)+
            " pie-txn="+std::to_string(stock_pie_transaction_active)+
            " right-down="+std::to_string(right_mouse_down)+
            " panel-guard="+std::to_string(hand_panel_guards_world(rotation_hand))+
            " edit="+std::to_string(hand_panel_editing())+
            " trigger="+std::to_string(rotation_source.trigger_pressed)+
            " eligible="+std::to_string(rotation_eligible)+" yaw="+std::to_string(controller_yaw));
    }
    const int rotate=placement_rotation.update(rotation_eligible&&yaw_valid,
        preview.held_object,rotation_hand,snapshot.reference_space_generation,controller_yaw);
    if(rotate){
        if(send_stock_placement_rotate(rotate)){
            lesson_rotated_object=preview.held_object;
            Log::instance().write("placement-rotation",
            std::string(rotate<0?"left":"right")+" hand="+std::to_string(rotation_hand)+
            " stock-held="+std::to_string(preview.held_object)+" mode="+std::to_string(preview.mode));
        }else placement_rotation.reset();
    }

    const bool back_requested = input.session_focused &&
        (output.hands[0].back.pressed || output.hands[1].back.pressed);
    uint32_t secondary_count = 0;
    ControllerHand secondary_hand = ControllerHand::None;
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        if (output.hands[index].secondary.pressed && secondary_ui_target(spatial_ui_control[index]) &&
            spatial_ui_control[index]!=kHandSimHudOpen) {
            ++secondary_count;
            secondary_hand = static_cast<ControllerHand>(index);
        }
    }
    if (!output.interaction_active && !back_requested && !right_mouse_down &&
        secondary_count > 0) {
        if (secondary_count == 2) {
            secondary_hand = next_secondary_owner;
            next_secondary_owner = next_secondary_owner == ControllerHand::Left
                ? ControllerHand::Right : ControllerHand::Left;
        }
        const uint32_t index = static_cast<uint32_t>(secondary_hand);
        if(input.hands[index].pointer_valid && input.session_focused &&
           spatial_ui_control[index]>=0x54534801u && spatial_ui_control[index]<=0x54534808u)
            god_camera_button(spatial_ui_control[index],GetTickCount64());
        if (input.hands[index].pointer_valid && input.session_focused && spatial_ui_control[index]!=kHandSimHudOpen &&
            set_cursor_client(input.hands[index].pointer_x, input.hands[index].pointer_y) &&
            send_mouse_flag(MOUSEEVENTF_RIGHTDOWN)) {
            right_mouse_down = true;
            right_mouse_owner = secondary_hand;
        }
    }
    if (right_mouse_down) {
        const uint32_t index = static_cast<uint32_t>(right_mouse_owner);
        const bool owner_invalid = index >= kControllerInteractionHandCount ||
            !input.session_focused || !input.sample_complete || reference_space_changed ||
            output.interaction_active ||
            !input.hands[index].active || !input.hands[index].tracking_valid ||
            !input.hands[index].pointer_valid || !input.hands[index].secondary.active ||
            !secondary_ui_target(spatial_ui_control[index]) || spatial_ui_control[index]==kHandSimHudOpen;
        if (owner_invalid || output.hands[index].secondary.released) {
            send_mouse_flag(MOUSEEVENTF_RIGHTUP);
            right_mouse_down = false;
            right_mouse_owner = ControllerHand::None;
            if (owner_invalid) {
                Log::instance().write(
                    "controller-input",
                    "secondary hold released fail-open after owner/sample/pose/space loss");
            }
        }
    }

    if (!output.interaction_active && back_requested) {
        if(town_locations_open)town_locations_open=false;
        else{
            send_escape();
            Log::instance().write(
                "controller-input", "back edge routed through stock Escape input");
        }
    }
    if (output.hands[0].grip.pressed || output.hands[1].grip.pressed) {
        Log::instance().write(
            "controller-input",
            "grip edge observed; reserved for B4 world-anchor manipulation, no Sims input injected");
    }

    if (snapshot.sequence - last_periodic_log_sequence >= 90) {
        last_periodic_log_sequence = snapshot.sequence;
        std::ostringstream detail;
        detail << "sequence=" << snapshot.sequence
               << " focused=" << input.session_focused
               << " complete=" << input.sample_complete
               << " left_active/pointer=" << input.hands[0].active << '/'
               << input.hands[0].pointer_valid
               << " right_active/pointer=" << input.hands[1].active << '/'
               << input.hands[1].pointer_valid
               << " owner=" << hand_name(output.owner)
               << " injected_left_down=" << left_mouse_down
               << " stock_pie_transaction=" << stock_pie_transaction_active
               << " stock_pie_owner=" << hand_name(stock_pie_owner)
               << " surface=" << (input_surface.mode == OpenXRInputSurfaceMode::LocalQuad
                    ? "local-quad" : input_surface.mode == OpenXRInputSurfaceMode::Projection
                        ? "projection" : "none")
               << " world_pick=requires-desktop-stock-pie-oracle"
               << " stock_input_gateway=Win32+stock-pie-hitmask";
        Log::instance().write("controller-input", detail.str());
    }
}

void controller_input_adapter_set_pie_input_plane(const SpatialPieInputPlane& plane){stock_pie_input_plane=plane;}

InventorySelection controller_inventory_selection(){return inventory_selection;}
bool controller_input_adapter_get_pie_presentation_state(
    ControllerPiePresentationState* output) {
    if (!output) return false;
    *output = stock_pie_presentation;
    return output->active;
}

void controller_input_adapter_get_nointeraction_opening(ControllerPiePresentationState* output){if(output)*output=stock_nointeraction_opening;}

int controller_input_adapter_take_page_scroll(){return page_scroll_steps.exchange(0);}

void controller_input_adapter_set_spatial_ui_surfaces(
    const ControllerSpatialUiSurface* surfaces, size_t count) {
    std::lock_guard<std::mutex> lock(spatial_ui_surfaces_mutex);
    if (!surfaces || count == 0) {
        spatial_ui_surfaces.clear();
        return;
    }
    // Curved native workspaces publish matching geometry/input strips. Keep
    // every bounded strip (up to 16 stock pieces, 128 strips each), rather than
    // silently making the right side of a curved catalog non-interactive.
    constexpr size_t maximum_surfaces = 4096;
    const size_t accepted = (std::min)(count, maximum_surfaces);
    spatial_ui_surfaces.assign(surfaces, surfaces + accepted);
}

void controller_input_adapter_set_stock_time_controls(
    const ControllerStockUiControlSnapshot* controls, size_t count) {
    std::lock_guard<std::mutex> lock(stock_time_controls_mutex);
    if (!controls || count == 0) {
        stock_time_controls.clear();
        return;
    }
    constexpr size_t maximum_controls = 8;
    stock_time_controls.assign(controls, controls + (std::min)(count, maximum_controls));
}

}  // namespace ts3vr
