#pragma once
#include "hand_panel_interaction.h"
#include <mutex>
#include <atomic>
namespace ts3vr {
// Cover the initial native drag threshold quickly, then keep moving the
// client cursor across a full arm sweep. Native picking still uses the
// tracked ray. A flat clamp after 44 mm loses later tool mouse moves.
inline float god_tool_drag_pixels(float metres){
    if(!std::isfinite(metres))return 0.f;
    const float d=std::abs(metres);
    constexpr float initial=.016f;
    const float pixels=std::min(d,initial)*820.f+std::max(0.f,d-initial)*130.f;
    return std::copysign(std::min(pixels,108.f),metres);
}
struct GodPickRequest {bool active=false;unsigned hand=1;float x=.5f,y=.5f;OpenXRControllerPose aim{};uint64_t generation=0,press_serial=0;};
struct GodPickResult {bool valid=false;unsigned hand=1;UiVec world{},local{};OpenXRControllerPose aim{};uint64_t generation=0,tick=0;};
// Presentation consumes the very same GPU result and pose freshness envelope
// as World input. It never casts a second ray or invents a graphics target.
inline float god_pick_contact_reach(const GodPickResult& hit,const UiPose& aim,
                                   unsigned hand,uint64_t generation,uint64_t now,float reach){
    const auto captured=ui_pose(hit.aim);
    if(hit.valid&&hit.hand==hand&&hit.generation==generation&&now>=hit.tick&&now-hit.tick<180&&
       ui_length(captured.p-aim.p)<.035f&&ui_length(ui_rotate(captured.q,{0,0,-1})-ui_rotate(aim.q,{0,0,-1}))<.055f)
        return std::min(reach,ui_length(hit.local-aim.p));
    return reach;
}
// Actual SceneMgrWindow.GetPickArgs observation, not a synthesized pick.
struct GodStockPickObservation {
    UiVec world{};
    uint64_t tick = 0, generation = 0, id = 0;
    uint32_t type = 0;
    bool valid = false;
};
inline bool god_stock_pick_matches(const GodPickResult& gpu,
                                  const GodStockPickObservation& stock,
                                  uint64_t now) {
    return gpu.valid && stock.valid && stock.type != 0 &&
        gpu.generation == stock.generation && now >= stock.tick &&
        now - stock.tick < 180 && std::isfinite(ui_length(stock.world)) &&
        ui_length(gpu.world - stock.world) < .025f;
}
// Only a fresh, physical object in front of the work strip can take
// priority over it. Never turn a terrain sample into an object grab.
inline bool god_object_in_front_of_catalog(const GodPickResult& gpu,
        const GodStockPickObservation& stock,const UiPose& aim,unsigned hand,
        uint64_t generation,uint64_t now,float panel_distance) {
    if((stock.type!=2 && stock.type!=9) || !stock.id || stock.id==UINT64_MAX ||
       !god_stock_pick_matches(gpu,stock,now) || !std::isfinite(panel_distance))return false;
    constexpr float reach=.16f;
    const float distance=god_pick_contact_reach(gpu,aim,hand,generation,now,reach);
    return distance<reach && distance+.025f<panel_distance;
}
inline GodStockPickObservation god_stock_pick_observation{};
inline GodStockPickObservation god_stock_pick_release{};
inline std::atomic<bool> god_stock_pick_observer_ready{false};
inline std::atomic<uint64_t> god_pick_audit_until{0};
inline std::mutex god_pick_mutex;
inline GodPickRequest god_pick_request;
inline GodPickResult god_pick_result;
// GPU and Stock GetPickArgs are asynchronous observations. Correlate the
// actual Stock point with a recent verified GPU submission, not necessarily
// the newer GPU frame that completed after Stock sampled its cache.
inline std::array<GodPickResult,32> god_pick_history{};
inline unsigned god_pick_history_next=0;
inline GodPickResult god_correlated_pick(const GodStockPickObservation& stock,uint64_t now){
    GodPickResult result{};
    for(const auto& hit:god_pick_history)if(now>=hit.tick&&now-hit.tick<180&&
        god_stock_pick_matches(hit,stock,now)&&(!result.valid||hit.tick>result.tick))result=hit;
    return result;
}
inline std::atomic<uint64_t> god_pick_press_serial{0};
inline std::atomic<unsigned> god_pick_ready_hands{0}; // Exact input gate, capture evidence only.
inline std::atomic<bool> god_native_pick_installed{false},god_native_pick_ready{false};
// Wait briefly for the native asynchronous hit of the pressed hand. A held
// trigger may never become a new action after entering/leaving a UI context.
struct GodPickPressGate {
    bool previous=false,accepted=false;uint64_t deadline=0;
    bool update(bool pressed,bool allowed,bool fresh,uint64_t now){
        if(!pressed){previous=accepted=false;deadline=0;return false;}
        if(!previous){deadline=allowed?now+350:0;accepted=false;}previous=true;
        if(!allowed){deadline=0;accepted=false;return false;}
        if(fresh&&deadline&&now<=deadline)accepted=true;
        return accepted;
    }
};
}
