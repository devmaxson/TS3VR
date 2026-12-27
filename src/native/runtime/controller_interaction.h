#pragma once

#include <cstdint>

namespace ts3vr {

constexpr uint32_t kControllerInteractionHandCount = 2;
constexpr uint32_t kControllerInteractionMaxSectors = 12;

// Stock interprets a secondary click over terrain as "move camera here".
// Preserve right-click actions on actual UI controls, never map markers.
constexpr bool secondary_ui_target(uint32_t surface) {
    return surface != 0 && (surface & 0xffff0000u) != 0x57490000u;
}

struct WorldRayTimer {
    uint64_t last = 0;
    bool visible(uint64_t now, bool engaged) {
        if (!last || engaged || now < last) last = now;
        return now - last < 6000;
    }
};

enum class ControllerHand : uint8_t {
    Left = 0,
    Right = 1,
    None = 0xFF,
};

enum class ControllerPrimaryTransition : uint8_t {
    None = 0,
    Begin,
    Hold,
    Commit,
    Cancel,
    BusyIgnored,
};

enum class ControllerCancelReason : uint8_t {
    None = 0,
    ReleasedInDeadzone,
    SessionNotFocused,
    SampleIncomplete,
    TrackingLost,
    PointerLost,
    ActionLost,
    ReferenceSpaceChanged,
};

struct ControllerButtonInput {
    bool active;
    bool pressed;
};

struct ControllerHandInteractionInput {
    bool active;
    bool tracking_valid;
    bool pointer_valid;
    float pointer_x;
    float pointer_y;
    ControllerButtonInput trigger;
    ControllerButtonInput grip;
    ControllerButtonInput secondary;
    ControllerButtonInput back;
};

struct ControllerInteractionFrameInput {
    ControllerHandInteractionInput hands[kControllerInteractionHandCount];
    bool session_focused;
    bool sample_complete;
    uint64_t reference_space_generation;
};

struct ControllerButtonEdges {
    bool pressed;
    bool released;
    bool held;
};

struct ControllerHandInteractionOutput {
    ControllerButtonEdges trigger;
    ControllerButtonEdges grip;
    ControllerButtonEdges secondary;
    ControllerButtonEdges back;
    ControllerPrimaryTransition primary_transition;
    ControllerCancelReason cancel_reason;
    bool owns_interaction;
    bool interaction_busy;
};

struct ControllerInteractionFrameOutput {
    ControllerHandInteractionOutput hands[kControllerInteractionHandCount];
    ControllerHand owner;
    bool interaction_active;
    float press_origin_x;
    float press_origin_y;
    float direction_x;
    float direction_y;
    int32_t selected_sector;
    int32_t committed_sector;
};

struct ControllerInteractionConfig {
    float deadzone_radius;
    float sector_hysteresis;
    uint32_t sector_count;
};

struct ControllerInteractionState {
    uint32_t state_version;
    ControllerHand owner;
    ControllerHand next_simultaneous_owner;
    bool interaction_active;
    bool generation_initialized;
    uint64_t reference_space_generation;
    float press_origin_x;
    float press_origin_y;
    float direction_x;
    float direction_y;
    int32_t selected_sector;
    bool previous_trigger[kControllerInteractionHandCount];
    bool previous_grip[kControllerInteractionHandCount];
    bool previous_secondary[kControllerInteractionHandCount];
    bool previous_back[kControllerInteractionHandCount];
    bool trigger_requires_release[kControllerInteractionHandCount];
    bool grip_requires_release[kControllerInteractionHandCount];
    bool secondary_requires_release[kControllerInteractionHandCount];
    bool back_requires_release[kControllerInteractionHandCount];
};

// B5-only semantic gesture recognizer. It never owns Sims time state or
// dispatches an action; it emits one deliberate toggle request after a valid
// high-hand Grip hold. The runtime routes that request through the same exact
// Stock TimeControl hit used by ray input.
enum class PauseGestureTransition : uint8_t {
    None = 0,
    Toggle,
};

struct PauseGestureHandInput {
    bool valid;
    bool grip_active;
    bool grip_pressed;
    float height_above_head;
};

struct PauseGestureFrameInput {
    PauseGestureHandInput hands[kControllerInteractionHandCount];
    bool session_focused;
    bool sample_complete;
    uint64_t now_ms;
    uint64_t reference_space_generation;
};

struct PauseGestureConfig {
    float minimum_height_above_head;
    uint64_t minimum_hold_ms;
};

struct PauseGestureState {
    bool initialized;
    uint64_t reference_space_generation;
    bool requires_release[kControllerInteractionHandCount];
    bool timing[kControllerInteractionHandCount];
    uint64_t hold_started_ms[kControllerInteractionHandCount];
    ControllerHand next_simultaneous_owner;
};

struct PauseGestureFrameOutput {
    PauseGestureTransition transition;
    ControllerHand hand;
};

ControllerInteractionConfig controller_interaction_default_config();
void controller_interaction_reset(ControllerInteractionState* state);

bool controller_interaction_map_normalized_pointer(
    float normalized_x,
    float normalized_y,
    float client_width,
    float client_height,
    float* pointer_x,
    float* pointer_y);

int32_t controller_interaction_select_sector(
    float direction_x,
    float direction_y,
    int32_t previous_sector,
    const ControllerInteractionConfig& config);

ControllerInteractionFrameOutput controller_interaction_update(
    ControllerInteractionState* state,
    const ControllerInteractionFrameInput& input,
    const ControllerInteractionConfig& config);

PauseGestureConfig pause_gesture_default_config();
void pause_gesture_reset(PauseGestureState* state);
PauseGestureFrameOutput pause_gesture_update(
    PauseGestureState* state,
    const PauseGestureFrameInput& input,
    const PauseGestureConfig& config);

// Geometry-only B5 Direct Touch predicate. The controller adapter supplies a
// model-independent logical fingertip in the surface-local frame, then routes
// an entering contact through the existing Stock UI cursor/click gateway.
bool hand_ui_direct_touch_contact(
    float local_x,
    float local_y,
    float local_z,
    float surface_width,
    float surface_height,
    bool contact_latched,
    float enter_depth,
    float release_depth);

// Continuous fingertip crossing of the actual front face; no enlarged XY
// target. Bridges a skipped contact sample without accepting reverse entry.
bool hand_ui_direct_touch_sweep(float previous_x, float previous_y, float previous_z,
    float current_x, float current_y, float current_z, float width, float height,
    float& hit_x, float& hit_y);

}  // namespace ts3vr
