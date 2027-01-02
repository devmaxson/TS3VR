#pragma once

#include <windows.h>
#include "spatial_pie_geometry.h"
#include "panel_contour.h"

#include <atomic>
#include <cstdint>
#include <cstddef>

namespace ts3vr {
bool controller_world_beam_visible();

// Opt-in B3 adapter. When disabled or when OpenXR/controller state is invalid,
// it performs no input injection and leaves Sims' mouse/keyboard path alone.
void controller_input_adapter_configure(bool enabled, HWND game_window);
void controller_input_adapter_set_window(HWND game_window);
void controller_input_adapter_tick();
unsigned controller_input_adapter_frontend_ray_hand();
bool controller_input_adapter_frontend_pointer(float& u,float& v,unsigned* hand=nullptr);
struct ControllerCasGrabPose {
    UiVec offset{};
    int owner = -1;
    int second = -1;
};
ControllerCasGrabPose controller_input_adapter_cas_grab_pose(uint64_t space_generation);
void controller_input_adapter_reset_cas_grab();
constexpr uint32_t kTownToolTooltipRay = 0x54535354;
bool controller_input_adapter_town_tool_tooltip(uint64_t space_generation, UiVec& anchor);
uint32_t controller_input_adapter_world_marker_epoch(uint32_t control);
// Visual viewport commands only: no Sims action/state and no mouse injection.
constexpr uint32_t kHandPageScrollUp=0x54535355;
// The continuous native client area inside an open Sim category.
constexpr uint32_t kHandSimDetailBody = 0x54535356;
constexpr uint32_t kHandInteractionQueueFirst = 0x545353B0;
constexpr unsigned kHandInteractionQueueCapacity = 32;
constexpr uint32_t kHandInteractionQueuePopup = kHandInteractionQueueFirst + kHandInteractionQueueCapacity - 1;
constexpr uint32_t kHandInteractionQueueToggle = kHandInteractionQueuePopup - 1;
constexpr bool hand_interaction_queue_tile(uint32_t control) {
    return control >= kHandInteractionQueueFirst &&
        control < kHandInteractionQueueFirst + kHandInteractionQueueCapacity;
}
constexpr uint32_t kHandInventoryPhone = 0x54535350;
extern std::atomic<uint64_t> stock_world_input_generation;
constexpr uint32_t kHandPageScrollDown=0x54535344;
int controller_input_adapter_take_page_scroll();

// Read-only B5 presentation contract. Sims remains the owner of the live Pie,
// its buttons, selection and commit path. This snapshot exposes only the B3
// transaction owner and its frozen physical press pose so the Eye renderer can
// present Sims' own UI at a stable spatial anchor.
struct InventorySelection {
    uint64_t sequence=0;
    float u=0,v=0;
    bool phone=false;
};
InventorySelection controller_inventory_selection();
struct ControllerPiePresentationState {
    uint64_t inventory_sequence=0;
    bool active = false;
    uint32_t owner = 0;
    // Stock's Pie centre stays at the cursor location used for the completed
    // Press click.  B5 uses it only to crop the Sims-owned presentation.
    float pointer_x = 0.0f;
    float pointer_y = 0.0f;
    // Extent at Press: client coordinates are not Stock render-target pixels
    // when a windowed client is resized. B5 converts only its source crop.
    float pointer_client_width = 0.0f;
    float pointer_client_height = 0.0f;
    // Live cursor coordinates are read-only presentation invalidation input.
    // Sims still owns GetButtonIndex/highlight and the eventual commit.
    float current_pointer_x = 0.0f;
    float current_pointer_y = 0.0f;
    float anchor_position_x = 0.0f;
    float anchor_position_y = 0.0f;
    float anchor_position_z = 0.0f;
    float anchor_orientation_x = 0.0f;
    float anchor_orientation_y = 0.0f;
    float anchor_orientation_z = 0.0f;
    float anchor_orientation_w = 1.0f;
    uint64_t sequence = 0;
    uint64_t presentation_update_sequence = 0;
    uint64_t reference_space_generation = 0;
    std::array<bool,2> visible_hand_contact{};
    std::array<UiVec,2> selection_contact{};
    bool target_anchored=false;
    float scale=1.f;
    std::array<bool,2> ray_contact{},ray_on_option{};
};

void controller_input_adapter_set_pie_input_plane(const SpatialPieInputPlane& plane);

void controller_input_adapter_get_nointeraction_opening(ControllerPiePresentationState* output);
bool controller_input_adapter_get_pie_presentation_state(
    ControllerPiePresentationState* output);

// Read-only B5 presentation surfaces. The renderer can use a different exact
// Stock visual owner, but only interactive copies reach this adapter and their
// Stock rectangle is always the semantic/hit owner's rectangle. Input then
// enters the existing B3 Win32/Sims gateway; this surface never owns state or
// actions.

inline constexpr uint32_t kStudioViewport=0x5453507eu;
inline constexpr uint32_t kLessonCard=0x54535074u;
inline constexpr uint32_t kLessonExit=0x54535075u;
inline constexpr uint32_t kLessonTarget=0x54535076u;
inline constexpr uint32_t kLessonBody=0x54535077u;
inline constexpr uint32_t kLessonPractice=0x54535078u;
// Local navigation uses fresh input edges, never a mouse click on Stock.
inline std::atomic<unsigned> lesson_practice_next{0},lesson_practice_tags{0};
inline std::atomic<bool> lesson_teaching_tags{false};
inline std::atomic<uint64_t> lesson_held_object{0},lesson_rotated_object{0};
struct ControllerSpatialUiSurface {
    bool active = false;
    bool ray_enabled = true; // renderer chooses Touch-first attached hand UI
    uint32_t control_id = 0;
    uint32_t anchor_hand = 0;
    // One bounded user-requested navigation operation: this click exposes the
    // real Stock tabs; the adapter waits for the verified requested tab hit.
    bool stock_navigation_opener = false;
    bool queue_tone_selector = false;
    uint32_t stock_map_generation = 0; // live adapter snapshot, never a gameplay state
    float position_x = 0.0f;
    float position_y = 0.0f;
    float position_z = 0.0f;
    float orientation_x = 0.0f;
    float orientation_y = 0.0f;
    float orientation_z = 0.0f;
    float orientation_w = 1.0f;
    float width = 0.0f;
    float height = 0.0f;
    float opacity = 1.0f;
    float stock_left = 0.0f;
    float stock_top = 0.0f;
    float stock_right = 0.0f;
    float stock_bottom = 0.0f;
    // Stock layout pixels belong to the UI render target, not necessarily the
    // current Win32 client extent (e.g. 1920x1080 -> 1920x1032 windowed).
    float stock_pixel_width = 0.0f;
    float stock_pixel_height = 0.0f;
    uint64_t reference_space_generation = 0;
    unsigned presentation_panel = ~0u;
    std::shared_ptr<const PanelContour> content_mask;
    float stock_pitch=0,material_x=0,material_y=0;
    bool on_content(float stock_x,float stock_y) const {
        return !content_mask || content_mask->sample(material_x+stock_x*stock_pitch,
                                                     material_y-stock_y*stock_pitch).inside;
    }
};

void controller_input_adapter_set_spatial_ui_surfaces(
    const ControllerSpatialUiSurface* surfaces, size_t count);
bool controller_input_adapter_physical_tool(unsigned hand);
uint64_t controller_input_adapter_live_pinch();
uint32_t controller_input_adapter_tooltip_ray_owner();
unsigned controller_input_adapter_tooltip_profile();
uint32_t controller_input_adapter_puck_hover();
// Copied current Stock ItemGrid and its actual scroll-button coordinates.
struct ControllerStockScrollRegion {
    float left=0,top=0,right=0,bottom=0,up_x=0,up_y=0,down_x=0,down_y=0,pixel_width=0,pixel_height=0;
    bool mouse_wheel=false,horizontal=false;
};
void controller_input_adapter_set_stock_scroll_regions(const ControllerStockScrollRegion*,size_t);


// Read-only snapshot of Sims' real TimeControl state and exact verified hit.
// B5's high-hand Grip gesture uses this to request the same Stock action as a
// visible/ray/touch control; selected state always comes back from Sims.
struct ControllerStockUiControlSnapshot {
    uint32_t control_id = 0;
    bool enabled = false;
    bool selected = false;
    float stock_x = 0.0f;
    float stock_y = 0.0f;
    float stock_pixel_width = 0.0f;
    float stock_pixel_height = 0.0f;
};
constexpr uint32_t kTownSceneInputPoint = 0xA18;

void controller_input_adapter_set_stock_time_controls(
    const ControllerStockUiControlSnapshot* controls, size_t count);

}  // namespace ts3vr
