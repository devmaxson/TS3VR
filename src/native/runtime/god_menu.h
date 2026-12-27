#pragma once
#include <atomic>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <array>
#include "sim_hand_hud_layout.h"
namespace ts3vr {
// The game's arrow holder is centered on the target, but the selected
// child's centre is displaced into a quadrant. Retain the stock direction
// and offset, converting the downward pixel axis to the upward panel axis.
struct LessonArrowOffset {float x=0, y=0, size=0;};
inline LessonArrowOffset lesson_arrow_offset(float dx,float dy,float width,float height,
                                             float target_width,float target_height) {
    if(!(width>3.f && height>3.f && width<=128.f && height<=128.f &&
         target_width>0.f && target_height>0.f) || !std::isfinite(dx)||!std::isfinite(dy))return {};
    if(!std::isfinite(target_width)||!std::isfinite(target_height))return {};
    const float extent=std::max(width,height);
    const float span=std::min(target_width,target_height);
    const float size=std::min(std::clamp(span*1.1f,.019f,.035f),span*1.25f);
    // The Stock artwork also bobs WITHIN its 68 x 69 child. In synchronized
    // captures the coloured point travels from 4 to 25 pixels past the
    // target centre, with the child's near corner at the centre. Leave room
    // for the far phase instead of pushing the whole quad past the edge.
    // Equal offsets keep the diagonal aimed at the centre of oblong targets.
    const auto along=[&](float value) {
        const float normalized=std::abs(value)/extent;
        const float travel=std::clamp(normalized-.45f,0.f,.45f);
        const float offset=size*(.35f+.10f*travel);
        return std::copysign(std::min(normalized/.40f,1.f)*offset,value);
    };
    return {along(dx),along(-dy),size};
}
enum class RightStickMode { None, Options, WorldInfo, SimPages };
enum class SimBrowserLayer { Closed, Categories, Detail };
inline std::atomic<SimBrowserLayer> sim_browser_layer{SimBrowserLayer::Closed};
inline std::atomic<uint32_t> sim_browser_focus{0},sim_browser_request{0};
inline std::atomic<uint64_t> sim_browser_open_id{0},sim_browser_request_at{0},sim_browser_motion_until{0};
inline std::atomic<bool> sim_browser_available{false};
inline std::array<std::atomic<uint32_t>,3> sim_browser_cards{};
inline std::atomic<uint32_t> sim_queue_popup_window{0};
inline std::atomic<bool> sim_hand_hud_open{false};
inline std::atomic<uint64_t> sim_hand_hud_changed_at{0};
inline void set_sim_hand_hud_open(bool open,uint64_t now) {
    if(!now || sim_hand_hud_open.load()!=open) {
        sim_hand_hud_changed_at=now;
        sim_hand_hud_open=open;
    }
}
inline bool sim_hand_hud_visible(uint64_t now) {
    const auto changed=sim_hand_hud_changed_at.load();
    return sim_hand_hud_open || (changed && now>=changed && now-changed<sim_hand_hud_glide_ms);
}
inline constexpr uint32_t kHandSimHudOpen=0x54535348;
inline constexpr uint32_t kHandSimHudFirst=0x54535390;
inline constexpr uint32_t kHandSimHudMoodEffects=kHandSimHudFirst+7;

inline void close_sim_browser() {
    sim_browser_layer=SimBrowserLayer::Closed;sim_browser_request=0;sim_browser_focus=0;
}
inline bool sim_category_id(uint32_t id){return id>=0x1BA48C01 && id<=0x1BA48C08;}
// Only the actual EditTownPuck command buttons belong to this palette.
// The Stock camera controls and the Options opener use separate routes.
inline constexpr std::array<uint32_t,6> town_tool_commands{
    0x53AFAD25u, 0x53AFAD21u, 0x53AFAD23u, // Select, Move/Rotate, Build/Buy
    0x53AFAD22u, 0x53AFAD42u, 0x36FC9707u  // Bulldoze, household, World Editor
};
constexpr size_t town_tool_index(uint32_t control){
    for(size_t i=0;i<town_tool_commands.size();++i)
        if(town_tool_commands[i]==control)return i;
    return town_tool_commands.size();
}
constexpr bool town_tool_control(uint32_t control){
    return town_tool_index(control)<town_tool_commands.size();
}
inline constexpr std::array<uint32_t,2> town_return_commands{0x53AFAD40u,0x53AFAD41u};
constexpr bool town_return_control(uint32_t control){
    return control==town_return_commands[0]||control==town_return_commands[1];
}
constexpr bool town_wrist_control(uint32_t control){
    return town_tool_control(control)||town_return_control(control);
}
inline std::atomic<bool> stock_wait_input_blocked{false};
inline std::atomic<bool> town_locations_available{false};
inline std::atomic<bool> town_locations_open{false};
enum class TownPlacementPiece {
    Heading, RotateLeft, RotateRight, PositionFirst,
    PositionLast=PositionFirst+8, Accept, Cancel, Count
};
inline std::atomic<uint32_t> town_placement_wrist_owner{0};
inline constexpr uint32_t kTownPlacementFirst=0x54535360;
constexpr bool town_placement_control(uint32_t control){
    return control>=kTownPlacementFirst&&
        control<kTownPlacementFirst+static_cast<uint32_t>(TownPlacementPiece::Count);
}
// Layer selection is edge-only. Only a verified list acquires repeat.
struct StockScrollHold {
    int direction=0;
    uint32_t surface=0;
    unsigned hand=2;
    uint64_t next=0;
    float left=0,top=0,right=0,bottom=0;
    int tick(int edge,float x,float y,bool eligible,uint64_t now) {
        const int axis=std::abs(x)>std::abs(y)?(x<0?2:3):(y>0?4:5);
        if(edge || !eligible || axis!=direction || std::max(std::abs(x),std::abs(y))<.48f)
            *this={};
        if(!eligible)return 0;
        return edge?edge:(now>=next?direction:0);
    }
    bool acquire(int dir,unsigned owner,uint32_t id,float l,float t,float r,float b,uint64_t now) {
        if(direction && (owner!=hand || surface!=id || dir!=direction ||
            std::abs(l-left)>3 || std::abs(t-top)>3 || std::abs(r-right)>3 || std::abs(b-bottom)>3)){
            *this={};return false;
        }
        next=now+(direction?93:345);
        direction=dir;surface=id;hand=owner;
        left=l;top=t;right=r;bottom=b;return true;
    }
};
struct RightStickUiState {
    RightStickMode mode=RightStickMode::None;
    bool armed=false;
    bool awaiting_stock_close=false;
    bool stock_options_seen=false;
    uint64_t closing_until=0;
    int deflection(float x,float y,bool allowed,uint64_t now){
        if(!allowed||awaiting_stock_close){armed=false;return 0;}
        if(std::hypot(x,y)<.2f){if(now>=closing_until)armed=true;return 0;}
        if(!armed||now<closing_until||std::max(std::abs(x),std::abs(y))<=.65f)return 0;
        armed=false;
        return std::abs(x)>std::abs(y)?(x<0?2:3):(y>0?4:5);
    }
    void stock_close_complete(){awaiting_stock_close=false;armed=false;}
    bool observe_stock_options(bool present){
        if(present)stock_options_seen=true;
        return stock_options_seen&&!present;
    }
    bool close_current(uint64_t now){
        if(mode==RightStickMode::None)return false;
        mode=RightStickMode::None;closing_until=now+180;armed=false;return true;
    }
};
inline std::atomic<bool> god_world_info_active{false};
inline std::atomic<bool> god_automatic_markers_visible{false};
inline std::atomic<RightStickMode> god_right_stick_mode{RightStickMode::None};
inline bool right_stick_ray_active(){return god_right_stick_mode.load()!=RightStickMode::None;}
// Stable perceived size, equivalent to a 42 mm UI icon at 1.3 m.
// Actual Stock-world position is retained; no world-scale-dependent cap.
inline float world_info_marker_width(float distance){return distance*(.042f/1.3f); }
inline std::atomic<unsigned> god_world_info_hand{1};
inline std::atomic<uint32_t> god_world_info_hover{0};
inline std::atomic<float> god_world_info_hit_distance{0};
inline std::atomic<int> god_world_info_exit_direction{0};
inline std::atomic<uint64_t> god_world_info_transition_tick{0};
// UI presentation origin only. The actual menu exists/changes through Stock Escape.
inline std::atomic<int> god_menu_slide{0}; // 1 enter; 2..5 exit against L/R/U/D
inline std::atomic<uint64_t> god_menu_slide_tick{0};
inline std::atomic<bool> god_menu_stock_visible{false};
inline std::atomic<bool> god_object_window_visible{false};
// Read-only Stock lifecycle observations, independent of a controller gesture.
inline std::atomic<bool> stock_pie_window_visible{false};
inline std::atomic<unsigned> stock_pie_visible_option_count{0};
inline std::atomic<uint64_t> stock_independent_window_open_sequence{0};
}
