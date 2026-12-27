#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>
#include <atomic>
#include <windows.h>
#include "hand_panel_interaction.h"
#include "log.h"
#include "sim_grip_motion.h"
#include "sim_grip_presence.h"
#include "stock_hand_mesh.h"
#include "stock_sim_name.h"
#include "vr_settings.h"

namespace ts3vr {

inline std::atomic<uint64_t> sim_grip_input_until{0};
inline std::atomic<float> sim_grip_index{.4f};
inline std::array<std::atomic<uint64_t>,2> sim_grip_denied_until{};

inline constexpr uint64_t sim_grip_denial_ms=310;
inline std::atomic<unsigned> sim_grip_tip{0};
inline std::atomic<uint64_t> sim_grip_tip_until{0};

inline float sim_grip_pulse(uint64_t until, uint64_t now) {
    if(until<=now)return 0.f;
    const float t=std::min(1.f,float(until-now)/sim_grip_denial_ms);
    return 4.f*t*(1.f-t);
}

inline float sim_grip_denial(unsigned hand, uint64_t now) {
    return sim_grip_pulse(sim_grip_denied_until[hand].load(),now);
}

// Calibrated against the distal pads of the TS3HAND4 mesh at its render
// scale. A 32 cm torso needs ~41 mm at scale 7.75. Preserve a small gap
// when zoomed out. At life size the hand cannot enclose the entire torso.
inline float sim_grip_index_curl(float scale) {
    const float gap = std::clamp(.32f / std::max(1.f,scale), .009f, .059f);
    return gap>.038f ? .39f-(gap-.038f)*7.2f : .39f+(.038f-gap)*5.f;
}
inline UiVec sim_grip_pads(unsigned hand, float curl) {
    return {hand ? -.075f : .075f, -.0875f+.098f*(curl-.39f), -.0445f};
}
inline std::array<float,5> sim_grip_fingers(const OpenXRControllerHandState& hand, float curl) {
    auto target = stock_hand_curl_target(hand);
    target[0]=.32f;
    target[1]=curl;
    return target;
}

// The XR input edge arrives before the next eye render. Publish just the
// last rendered transform and panel exclusions, never a delayed hand pose.
struct SimGripSpace {
    UiVec origin, x, y, z;
    std::array<bool,2> blocked{};
    uint64_t generation = 0, tick = 0;
    float scale = 0;
    bool available = false, navigating = false;

    StockSimGripFrame axes(UiQuat model) const {
        const auto axis = [&](UiVec v) {
            v = ui_rotate(model,v);
            return ui_unit(x*v.x+y*v.y+z*v.z);
        };
        // Mesh -Y points along Aim and -Z is the back of the hand.
        const UiVec right=axis({1,0,0}), up=axis({0,0,-1});
        return {right.x,right.y,right.z,up.x,up.y,up.z};
    }

    UiVec world(UiVec p) const {
        return origin + x*p.x + y*p.y + z*p.z;
    }
};
inline std::mutex sim_grip_space_mutex;
inline SimGripSpace sim_grip_space;

// Keep the Stock actor's centre in world units. The renderer reprojects it
// for both eyes after navigation; it must never reuse a prior room or world.
struct GripTipAnchor {
    UiVec point{};
    uint64_t world=0, generation=0, actor=0;
};
inline GripTipAnchor grip_tip_anchor;
inline void publish_grip_tip(const StockSimGripSnapshot& stock,uint64_t actor,UiVec contact,
                             uint64_t generation,unsigned message,uint64_t until){
    for(unsigned i=0;i<stock.count;++i){
        const auto& a=stock.actors[i];
        if(a.id==actor){contact={a.x,a.y,a.z};break;}
    }
    if(!std::isfinite(ui_length(contact)))return;
    std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
    grip_tip_anchor={contact,stock.world,generation,actor};
    sim_grip_tip=message;
    sim_grip_tip_until=until;
}
inline bool grip_tip_world_point(uint64_t world,uint64_t generation,unsigned message,uint64_t now,UiVec& point){
    std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
    if(!world || world!=grip_tip_anchor.world || generation!=grip_tip_anchor.generation ||
       now>=sim_grip_tip_until || message!=sim_grip_tip.load())return false;
    point=grip_tip_anchor.point;
    return true;
}

inline bool pinch_tool_matches(unsigned mode,bool forwards) {
    return forwards ? mode==2 || mode==3 : mode==1;
}

// A confirmed finger pickup uses the same scene surfaces as the
// stock click. The stock placement preview decides validity (including
// wall slots, terrain, ceilings and stacked objects). A type-1 plant
// moves its own pick volume with the placement preview. Only this
// exact preview may receive the release through its own geometry.
// The caller also checks Stock's held GUID, current scene and fresh hit.
inline bool pinch_drop_surface(unsigned type,uint64_t id,uint64_t held,bool pinch,bool scenery=false) {
    if(type==1)return scenery && pinch && held && held!=UINT64_MAX && id==held;
    if(type==5)return true; // ScenePickObjectType.Floor
    if(!pinch || !held || id==held || type==9 || type<2)return false;
    return type!=2 || (id && id!=UINT64_MAX);
}

// The existing press window allows one change of projection for narrow
// surfaces. It never grants a second press or extends the first one.
inline bool pinch_side_due(uint64_t now,uint64_t deadline,bool accepted,bool side,
                           bool primary_sample) {
    // At 120 ms Stock can still be reporting the distant ray from before
    // contact. Give a pending straight pick up to half of the same 350 ms
    // press window. A confirmed miss can try the oblique pose as before.
    if(!primary_sample && deadline>now && deadline-now>175)return false;
    return !accepted && !side && deadline && now<=deadline && deadline-now<=230;
}

// Project the single Stock pick through an actual pinch point. The contact
// probe only suggests a target. Stock still has to hit, accept and drag it.
inline bool pinch_pick_pose(const SimGripSpace& space,UiVec pad,const StockSimGripActor* obj,
                            OpenXRControllerPose& aim,const UiQuat* side=nullptr) {
    if(!space.available || space.navigating || !(space.scale>.001f))return false;
    if(obj){
        const UiVec delta=UiVec{obj->x,obj->y,obj->z}-space.world(pad);
        if(!obj->id || !(ui_length(delta)<=std::min(.26f,.068f*space.scale)))return false;
        // Align with the contact's footprint. Keep a small margin above
        // the object's base for thin objects such as a newspaper.
        const auto axis=[&](UiVec basis){return ui_dot(delta,basis)/std::max(.000001f,ui_dot(basis,basis));};
        pad=pad+UiVec{axis(space.x),axis(space.y),axis(space.z)};
    }
    const auto q=side?*side:ui_euler(-88,0,0);
    // Keep the oblique origin local even when the world is zoomed out.
    // The top-down path retains its existing thin-object calibration.
    const float back=side?std::clamp(.65f/space.scale,.035f,.135f):.135f;
    const auto from=pad-ui_rotate(q,{0,0,-back});
    aim.position_x=from.x;aim.position_y=from.y;aim.position_z=from.z;
    aim.orientation_x=q.x;aim.orientation_y=q.y;aim.orientation_z=q.z;aim.orientation_w=q.w;
    return true;
}
// The actor can remain at the last confirmed sample for several stereo
// frames. Expiring its visual before its coordinate space causes a jump
// to the raw hand mid-stroke. Reject both at the same freshness limit.
inline constexpr uint64_t sim_grip_fresh_ms=150;
// Direct contact wins over a *remote* rim or catalogue ray. This is
// only arbitration: pickup still requires a new GPU + Stock hit for
// the very same object, in the same world and tool.
inline bool pinch_clear_of_panel(const UiPose& panel,UiVec pad) {
    return ui_dot(pad-panel.p,ui_rotate(panel.q,{0,0,1}))>.025f;
}
inline bool pinch_target_at(const OpenXRControllerSnapshot& input,unsigned hand,const UiPose* panel) {
    if(hand>=2 || !input.sample_complete || !input.session_focused)return false;
    const auto& source=input.hands[hand];
    if(!source.trigger_pressed || source.grip_pressed || !source.grip.position_tracked ||
       !source.grip.orientation_tracked)return false;
    SimGripSpace space;
    {std::lock_guard<std::mutex> lock(sim_grip_space_mutex);space=sim_grip_space;}
    const auto now=GetTickCount64();
    if(!space.available || space.navigating || space.blocked[hand] ||
       input.reference_space_generation!=space.generation ||
       now<space.tick || now-space.tick>=sim_grip_fresh_ms)return false;
    StockSimGripSnapshot stock{};
    if(!stock_sim_grip_snapshot(stock) || !direct_object_enabled(vr_direct_grabs(),stock.pinch_mode) || !stock.movable[hand].id ||
       stock.world!=stock_world_session())return false;
    const auto model=stock_hand_controller_pose(source);
    const auto pad=model.p+ui_rotate(model.q,sim_grip_pads(hand,sim_grip_index_curl(space.scale)));
    OpenXRControllerPose pick{};
    if(!pinch_pick_pose(space,pad,&stock.movable[hand],pick))return false;
    if(!panel)return true;
    const auto pose=ui_pose(pick);
    const auto hit=pose.p+ui_rotate(pose.q,{0,0,-.135f});
    return pinch_clear_of_panel(*panel,pad)&&pinch_clear_of_panel(*panel,hit);
}
inline bool pinch_target_in_hand(const OpenXRControllerSnapshot& input,unsigned hand) {
    return pinch_target_at(input,hand,nullptr);
}
inline void publish_sim_grip_space(const SimGripSpace& space) {
    std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
    sim_grip_space = space;
}

inline bool sim_grip_reserves_input() {
    return GetTickCount64() < sim_grip_input_until.load();
}

// The personal hand layer normally uses the freshest XR sample. During
// a pinch that can be several samples ahead of the actual Stock actor.
// Pair only the holding mesh with the last acknowledged Move. Do not
// change input, the release velocity, the other hand or the HMD view.
struct SimGripVisual {
    OpenXRControllerPose grip{}, aim{};
    uint64_t generation=0, tick=0;
    int hand=-1;
};
inline std::array<SimGripVisual,2> sim_grip_visual{};

struct SimGripBody {
    UiVec feet{},right{},up{};
    float height=0, blend=0;
    uint64_t tick=0;
    bool selected=false;
    float lift=0.f;
    UiVec projected_feet() const { return feet+UiVec{0,lift,0}; }
};
struct GripRestoration {
    UiVec feet{},right{},up{};
    uint64_t expires=0, generation=0, actor=0;
    uint32_t world=0;
    bool carried_child=false;
    UiVec carrier{};
};

// The renderer animates a carried child's root below the attachment
// slot. Only accept one distinct upright root from the previous stereo
// pair, with the carrier observed separately. No nearest-actor fallback.
struct CarriedRoot {
    uint64_t frame=0,actor=0,expires=0;
    UiVec root{},verified{};
    bool parent=false,found=false,ambiguous=false,ready=false;

    bool observe(uint64_t index,const GripRestoration& cue,UiVec feet,UiVec right,UiVec up) {
        if(frame!=index || cue.actor!=actor || cue.expires!=expires) {
            ready=frame+1==index && cue.actor==actor && cue.expires==expires &&
                  parent && found && !ambiguous;
            verified=root;
            frame=index;actor=cue.actor;expires=cue.expires;
            found=parent=ambiguous=false;
        }
        if(ui_length(feet-cue.carrier)<.012f){parent=true;return false;}
        const UiVec delta=feet-cue.feet;
        if(!(feet.y-cue.carrier.y>.55f && delta.y>-.39f && delta.y<-.12f &&
             delta.x*delta.x+delta.z*delta.z<.095f &&
             ui_dot(up,cue.up)>.99f && ui_dot(right,cue.right)>.85f))return false;
        if(!found){found=true;root=feet;}
        else if(ui_length(root-feet)>.008f)ambiguous=true;
        return ready && !ambiguous && ui_length(verified-feet)<.065f;
    }
};
inline std::array<GripRestoration,2> grip_restorations{};
inline std::atomic<uint64_t> grip_restoration_until{0};

inline uint64_t publish_grip_restoration(unsigned slot,const StockSimGripSnapshot& snapshot,
                                         uint64_t actor,uint64_t generation,uint64_t now) {
    const auto* p=snapshot.pose;
    const auto until=now+sim_grip_denial_ms;
    if(((snapshot.result==StockSimGripResult::Restored && p[23]==3.f) ||
        ((snapshot.result==StockSimGripResult::Rejected || snapshot.result==StockSimGripResult::Waiting) && p[23]==4.f)) &&
       std::all_of(p,p+9,[](float x){return std::isfinite(x);})){
        std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
        grip_restorations[slot]={{p[0],p[1],p[2]},{p[3],p[4],p[5]},{p[6],p[7],p[8]},
                                 until,generation,actor,snapshot.world,
            p[23]==4.f && p[24]==1.f && p[9]==1.f,{p[10],p[11],p[12]}};
        grip_restoration_until=until;
    }
    return until;
}

using SimGripHistory=std::array<SimGripBody,6>;
inline std::array<SimGripHistory,2> sim_grip_history{};
inline void forget_grip_visual(unsigned h) {
    sim_grip_visual[h].hand=-1;
    sim_grip_history[h]={};
}

inline bool match_grip_visual(OpenXRControllerSnapshot& live, int hand, uint64_t now) {
    std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
    if(hand<0 || hand>1)return false;
    const auto& v=sim_grip_visual[hand];
    if(v.hand!=hand || now<v.tick || now-v.tick>=sim_grip_fresh_ms ||
       v.generation!=live.reference_space_generation || sim_grip_space.navigating)return false;
    auto& h=live.hands[hand];
    if(!h.grip.position_tracked || !h.grip.orientation_tracked || !h.trigger_pressed)return false;
    h.grip=v.grip;
    h.aim=v.aim;
    return true;
}

// Presentation only. Keep the last few confirmed roots: a Stock draw can
// still be using the previous simulation step when its successor is ready.
struct GripFlight {
    SimGripBody body{};
    UiVec end{},right{},up{};
    float span=0,start=0,lift=0;
    uint32_t world=0,sequence=0;
};
inline std::array<GripFlight,2> grip_flights{},previous_grip_flights{};
inline std::atomic<unsigned> grip_flight_mask{0};

inline bool flight_segment(const float (&p)[26],GripFlight& f) {
    for(int i=0;i<24;++i)if(!std::isfinite(p[i]))return false;
    if(p[23]!=2.f || p[10]!=0 || !(p[25]>=0 && p[25]<4096.f) ||
       p[21]<0 || p[21]>65535 || p[20]<=0 || p[20]>72.01f ||
       p[22]<0 || p[22]>.5f || !(p[9]>0))return false;
    f={{{p[0],p[1],p[2]},{p[3],p[4],p[5]},{p[6],p[7],p[8]},p[9],1.f,0,p[24]==1.f,p[25]},
        {p[11],p[12],p[13]},{p[14],p[15],p[16]},{p[17],p[18],p[19]},p[20],p[21],p[22]};
    return ui_length(f.end-f.body.projected_feet())<4.f && ui_dot(f.right,f.body.right)>.5f &&
        ui_dot(f.up,f.body.up)>.5f;
}

// Restrict correction to the matching game draw, on the already committed
// path and for no more than one 72 ms segment. A late frame cannot overshoot.
inline bool flight_local_delta(const GripFlight& f,float clock,UiVec out[4]){
    const float elapsed=std::remainder(clock-f.start,65536.f);
    if(!(f.span>0 && elapsed>=0 && elapsed<=90.f))return false;
    const auto& b=f.body;
    const float t=std::min(1.f,elapsed/f.span);
    const auto x=ui_unit(b.right+(f.right-b.right)*t);
    const auto z=ui_unit(ui_cross(x,b.up+(f.up-b.up)*t));
    const auto y=ui_cross(z,x);
    const auto at=ui_cross(b.right,b.up);
    const auto local=[&](UiVec v){return UiVec{ui_dot(v,b.right),ui_dot(v,b.up),ui_dot(v,at)};};
    out[0]=local(x);out[1]=local(y);out[2]=local(z);
    out[3]=local((f.end-b.projected_feet())*t+UiVec{0,b.lift+4.f*f.lift*t*(1-t),0});
    return true;
}

// Reduce angular stepping at the display cadence. Rotate both rendered
// poses about the same contact; the grab point and raw input stay exact.
struct GripTurn {
    UiQuat previous{};
    double when=0;
    uint64_t generation=0;

    void align(OpenXRControllerHandState& hand,UiVec pad,double now,uint64_t space) {
        const auto model=stock_hand_controller_pose(hand);
        const double elapsed=now-when;
        UiQuat q=model.q;
        if(generation==space && when>0 && elapsed>0 && elapsed<.080){
            const auto rel=ui_mul(previous,ui_inverse(q));
            const float dot=std::min(1.f,std::abs(rel.w));
            if(dot>.92f && dot<.9999999f){
                const float angle=2.f*std::acos(dot);
                const float lag=std::min(float(std::exp(-elapsed/.026)),.055f/angle);
                q=ui_blend(q,previous,lag);
                const auto rotation=ui_mul(q,ui_inverse(model.q));
                const auto target=model.p+ui_rotate(model.q,pad)-ui_rotate(q,pad);
                hand.grip.position_x=target.x;
                hand.grip.position_y=target.y;
                hand.grip.position_z=target.z;
                for(auto* pose:{&hand.grip,&hand.aim}){
                    const auto adjusted=ui_mul(rotation,ui_pose(*pose).q);
                    pose->orientation_x=adjusted.x;
                    pose->orientation_y=adjusted.y;
                    pose->orientation_z=adjusted.z;
                    pose->orientation_w=adjusted.w;
                }
            }
        }
        when=now;generation=space;previous=q;
    }
};

// The Stock singleton follows a low rig slot with a world-vertical
// offset. Carry the upper part of that offset with the head as the
// torso leans. Keep Stock bobbing, colour, spin and the upright gap.
struct GripMarkerTarget {
    UiVec expected{}, shift{}, source{};
    bool ready=false, projected=false;
    void follow(const SimGripBody& body,const UiVec delta[4]){
        const auto z=ui_cross(body.right,body.up);
        const auto world=[&](UiVec v){return body.right*v.x+body.up*v.y+z*v.z;};
        const UiVec vertical{0,1,0};
        const float h=body.height;
        // Age-specific Stock vertical biases; grip height is published
        // by the same age branch in SimGrip. No marker is created here.
        const float bias=h<.2f?.916f:h<.5f?1.176f:h<1.f?1.402f:1.58f;
        const float slot=h<.5f?h:h<1.f?.78f:1.05f;
        const auto axis=world(delta[1]);
        const float tilt=std::clamp(-axis.y,0.f,1.f);
        const float lever=std::min(bias,.54f*h);
        expected=body.feet+body.up*slot+vertical*bias;
        shift=world(delta[3])+(axis-body.up)*slot+
              (axis-vertical)*(lever+(bias-lever)*tilt);
        ready=body.selected && ui_length(shift)>.0005f;
    }
};

// Stock submits the cloud, tail and pictogram at different stages.
// Project all three against the same frozen head, shared by both eyes.
struct GripBubbleTarget {
    UiVec source{}, shift{};
    static constexpr int max_references=6;
    std::array<UiVec,max_references> references{};
    unsigned count=0;

    static float height(const SimGripBody& body) {
        return body.height<.5f ? body.height+.5f : body.height*1.53f;
    }

    void remember(UiVec head) {
        if(count<references.size() &&
           std::none_of(references.begin(),references.begin()+count,
               [&](UiVec saved){return ui_length(saved-head)<.02f;}))
            references[count++]=head;
    }

    UiVec offset(unsigned index) const {return source+shift-references[index];}

    bool moving() const {
        for(unsigned i=0;i<count;++i)if(ui_length(offset(i))>.0005f)return true;
        return false;
    }

    void follow(const SimGripBody& body,const UiVec delta[4]){
        const auto z=ui_cross(body.right,body.up);
        const auto world=[&](UiVec v){return body.right*v.x+body.up*v.y+z*v.z;};
        const float reach=height(body);
        source=body.feet+body.up*reach;
        shift=world(delta[3])+(world(delta[1])-body.up)*reach;
        count=0;
        remember(source);
    }
};

// Stock may draw a balloon from an earlier confirmed pose after the Sim
// root has advanced. Prefer the current head of either Sim, then consider
// only the short accepted history of the hand still carrying that Sim.
inline int match_grip_bubble(UiVec center,const std::array<GripBubbleTarget,2>& heads) {
    constexpr int stride=GripBubbleTarget::max_references;
    float nearest=.7f*.7f;
    int match=-1;
    for(unsigned h=0;h<heads.size();++h)if(heads[h].count){
        const auto d=center-heads[h].source;
        const float distance=ui_dot(d,d);
        if(distance<nearest){nearest=distance;match=int(h)*stride;}
    }
    if(match>=0)return match;
    for(unsigned h=0;h<heads.size();++h)for(unsigned i=1;i<heads[h].count;++i){
        const auto d=center-heads[h].references[i];
        const float distance=ui_dot(d,d);
        if(distance<nearest){nearest=distance;match=int(h)*stride+int(i);}
    }
    return match;
}

struct GripRenderPair {
    uint64_t frame=~uint64_t{0};
    SimGripSpace space{};
    OpenXRControllerSnapshot input{};
    std::array<SimGripHistory,2> samples{};
    unsigned enabled=0, matched=0,airborne=0;
    float clock=0;
    std::array<GripFlight,2> flights{},previous_flights{},draw_flights{};
    std::array<GripTurn,2> turns{};
    std::array<GripRestoration,2> restorations{};
    std::array<CarriedRoot,2> child_roots{};
    uint64_t tick=0;
    std::array<GripMarkerTarget,2> markers{};
    std::array<GripBubbleTarget,2> bubbles{};
};
inline thread_local GripRenderPair grip_render_pair;

inline void prepare_grip_bubbles(GripRenderPair& pair);
inline void prepare_grip_pair(uint64_t frame) {
    auto& pair=grip_render_pair;
    if(pair.frame==frame)return;
    const auto continuous=pair.frame+1==frame ? pair.matched : 0u;
    pair.frame=frame;
    pair.markers={};
    pair.bubbles={};
    pair.restorations={};
    pair.enabled=pair.matched=pair.airborne=0;
    if(!openxr_session_get_latest_controller_snapshot(&pair.input) ||
       !pair.input.session_focused || !pair.input.sample_complete)return;
    // Scripts can advance between the last XR poll and the Stock draw.
    // Read the acknowledged segment once for both eyes, before locking
    // input. Never touch the bridge from individual mesh or particle draws.
    const auto inflight=grip_flight_mask.load();
    if(inflight){
        pair.draw_flights={};
        for(unsigned slot=0;slot<2;++slot)if(inflight&(1u<<slot)){
            StockSimGripSnapshot stock{};
            auto& newest=pair.draw_flights[slot];
            if(stock_sim_grip_snapshot(stock,slot) && stock.result==StockSimGripResult::Tossing &&
               stock.acknowledged==stock.sequence && flight_segment(stock.pose,newest)){
                newest.world=stock.world;newest.sequence=stock.sequence;
            }else newest={};
        }
    }
    const auto now=GetTickCount64();
    pair.tick=now;
    const auto feedback_world=now<grip_restoration_until.load() ? stock_world_session() : 0u;
    StockSimGripSnapshot rejected[2]{};
    if(feedback_world)for(unsigned i=0;i<2;++i)stock_sim_grip_snapshot(rejected[i],i);
    std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
    if(feedback_world)for(unsigned i=0;i<2;++i){
        const auto& cue=grip_restorations[i];
        if(cue.expires>now && cue.world==feedback_world &&
           cue.generation==pair.input.reference_space_generation){
            auto& current=pair.restorations[i];current=cue;
            const auto& r=rejected[i];
            if(r.world==cue.world && r.requested_actor==cue.actor && r.acknowledged==r.sequence &&
               (r.result==StockSimGripResult::Rejected || r.result==StockSimGripResult::Waiting) && r.pose[23]==4.f){
                const auto* p=r.pose;
                current.feet={p[0],p[1],p[2]};current.right={p[3],p[4],p[5]};current.up={p[6],p[7],p[8]};
                current.carried_child=p[24]==1.f && p[9]==1.f;
                current.carrier={p[10],p[11],p[12]};
            }
        }
    }
    pair.space=sim_grip_space;
    if(!pair.space.available || pair.space.generation!=pair.input.reference_space_generation ||
       now<pair.space.tick || now-pair.space.tick>=sim_grip_fresh_ms)return;
    pair.samples=sim_grip_history;
    pair.airborne=grip_flight_mask.load();
    if(pair.airborne){
        pair.flights=grip_flights;
        pair.previous_flights=previous_grip_flights;
        for(unsigned i=0;i<2;++i){
            auto& fresh=pair.draw_flights[i];
            if(!(inflight&(1u<<i)) || fresh.world!=pair.flights[i].world ||
               fresh.sequence!=pair.flights[i].sequence)fresh={};
        }
        const auto us=std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        pair.clock=float(us%65536000)*.001f;
    }
    for(unsigned h=0;h<2;++h) {
        const auto& hand=pair.input.hands[h];
        const auto& last=pair.samples[h][0];
        if(sim_grip_holds(h) && hand.active && hand.trigger_pressed &&
           hand.grip.position_valid && hand.grip.position_tracked && hand.grip.orientation_tracked &&
           hand.grip.orientation_valid && last.tick && now>=last.tick && now-last.tick<sim_grip_fresh_ms)
        {
            pair.enabled|=1u<<h;
            if(!(continuous&(1u<<h)) || pair.space.navigating || last.blend<1.f)
                pair.turns[h]={};
            else
                pair.turns[h].align(pair.input.hands[h],sim_grip_pads(h,sim_grip_index_curl(pair.space.scale)),
                    std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(),pair.space.generation);
        }
    }
    prepare_grip_bubbles(pair);
}

inline bool grip_root_matches(const SimGripBody& body,UiVec p,UiVec x,UiVec y) {
    return body.height>0 && body.blend>0 && body.blend<=1 &&
        ui_length(p-body.feet)<.002f && ui_length(x-body.right)<.002f && ui_length(y-body.up)<.002f;
}

// Late-latch only the rigid root. All bone movement, expression, clothing
// and occlusion remain the game's, including during a paused simulation.
inline bool grip_local_delta(const SimGripBody& body,const SimGripSpace& space,
                             const OpenXRControllerHandState& hand,unsigned h,UiVec out[4]) {
    const auto pose=stock_hand_controller_pose(hand);
    const auto axes=space.axes(pose.q);
    const auto pad=space.world(pose.p+ui_rotate(pose.q,sim_grip_pads(h,sim_grip_index_curl(space.scale))));
    const auto delta=pad-(body.projected_feet()+body.up*body.height);
    // Bound a matching root in controller metres, including the city view.
    // The sample age and orientation tests still reject unrelated transforms.
    if(!(ui_length(delta)<std::max(.65f,space.scale*.23f)))return false;
    const UiVec right{axes.rx,axes.ry,axes.rz},up{axes.ux,axes.uy,axes.uz};
    // A complete hold has a verified root and a fully rigid target.
    // Avoid dropping a whole frame when a controller turns >60 degrees
    // between scene updates. Partial blends still guard against singular axes.
    if(body.blend<1.f && (ui_dot(body.up,up)<.5f || ui_dot(body.right,right)<.5f))return false;
    const float t=body.blend;
    const auto x=ui_unit(body.right+(right-body.right)*t);
    const auto z=ui_unit(ui_cross(x,body.up+(up-body.up)*t));
    const auto y=ui_cross(z,x);
    const auto old_z=ui_cross(body.right,body.up);
    const auto local=[&](UiVec v){return UiVec{ui_dot(v,body.right),ui_dot(v,body.up),ui_dot(v,old_z)};};
    out[0]=local(x);out[1]=local(y);out[2]=local(z);
    out[3]=local(delta*t+(body.up-y)*body.height+UiVec{0,body.lift,0});
    return true;
}

// A rejected late-latch adjustment must not discard the independently
// acknowledged height. Stock deliberately holds the simulation root near
// the terrain; only the renderer presents the remaining vertical distance.
// This fallback keeps the accepted orientation and is valid only for a
// fresh acknowledged hold, whose actual root is matched by the caller.
inline bool grip_visual_delta(const SimGripBody& body,const SimGripSpace& space,
                              const OpenXRControllerHandState& hand,unsigned h,
                              uint64_t now,UiVec out[4]){
    if(grip_local_delta(body,space,hand,h,out))return true;
    if(!body.tick || now<body.tick || now-body.tick>=sim_grip_fresh_ms ||
       !(body.lift>0.f && body.lift<4096.f))return false;
    const auto back=ui_cross(body.right,body.up);
    out[0]={1,0,0};out[1]={0,1,0};out[2]={0,0,1};
    out[3]={body.right.y*body.lift,body.up.y*body.lift,back.y*body.lift};
    return std::isfinite(ui_length(out[3]));
}

// The Stock cloud and tail precede the skin passes. Use one head
// correction for every part of each actor's bubble in this stereo pair.
inline void prepare_grip_bubbles(GripRenderPair& pair) {
    for(unsigned h=0;h<2;++h) {
        UiVec delta[4];
        const SimGripBody* source=nullptr;
        if(pair.enabled&(1u<<h)){
            for(const auto& body:pair.samples[h]){
                if(body.tick && pair.tick>=body.tick && pair.tick-body.tick<sim_grip_fresh_ms &&
                   body.height>0 && body.blend>0 && body.blend<=1 &&
                   grip_visual_delta(body,pair.space,pair.input.hands[h],h,pair.tick,delta)){
                    source=&body;
                    break;
                }
            }
        }else if(pair.airborne&(1u<<h)){
            for(const auto* flight:{&pair.draw_flights[h],&pair.flights[h]}){
                if(flight->body.height>0 && flight_local_delta(*flight,pair.clock,delta)){
                    source=&flight->body;
                    break;
                }
            }
        }
        if(!source)continue;
        auto& bubble=pair.bubbles[h];
        bubble.follow(*source,delta);
        if(pair.enabled&(1u<<h))for(const auto& body:pair.samples[h]){
            if(body.tick && pair.tick>=body.tick && pair.tick-body.tick<sim_grip_fresh_ms &&
               body.height>0 && body.blend>0 && body.blend<=1)
                bubble.remember(body.feet+body.up*GripBubbleTarget::height(body));
        }
    }
}

class SimGripSlot {
public:
    int owner() const { return owner_; }
    unsigned held_bit() const {
        return owner_>=0 && accepted_ && !cancel_ && !released_ ? 1u<<owner_ : 0u;
    }
    void update(const OpenXRControllerSnapshot& input, const std::array<UiVec, 2>& hands,
                const std::array<bool, 2>& blocked, bool available, bool navigating, float world_per_meter, uint64_t now,
                bool fresh_space = true, const std::array<StockSimGripFrame,2>& frames = {},
                const std::array<UiVec,2>* wrists = nullptr, unsigned slot = 0,
                const SimGripSlot* peer = nullptr) {
        slot_=slot;
        const int occupied=peer ? peer->owner_ : -1;
        if (!available && owner_ < 0 && !terminal_sequence_) {
            armed_ = {};
            return;
        }
        StockSimGripSnapshot snapshot;
        const bool current = stock_sim_grip_snapshot(snapshot,slot_);
        const bool focused = input.session_focused && input.sample_complete && available;
        const auto tracked = [&](unsigned h) {
            const auto& hand = input.hands[h];
            return focused && hand.active && hand.trigger_active && hand.grip.action_active &&
                hand.grip.position_valid && hand.grip.orientation_valid &&
                hand.grip.position_tracked && hand.grip.orientation_tracked;
        };

        if (slot_==0 && current && fresh_space && now >= next_probe_) {
            next_probe_ = now + 90;
            const unsigned mask = (owner_!=0 && occupied!=0 && tracked(0) && !blocked[0] ? 1u : 0u) |
                                  (owner_!=1 && occupied!=1 && tracked(1) && !blocked[1] ? 2u : 0u);
            const float positions[]{hands[0].x, hands[0].y, hands[0].z, hands[1].x, hands[1].y, hands[1].z};
            // Upper bits disable only the optional proximity scans. Zero there
            // keeps the original behaviour with either older bridge.
            const unsigned disabled = GrabAll & ~vr_direct_grabs();
            stock_sim_grip_probes(snapshot.world, mask | (disabled << 2), positions);
        }

        if (terminal_sequence_) {
            GripFlight flight;
            const auto bit=1u<<slot_;
            if(focused && current && snapshot.world==terminal_world_ &&
               snapshot.acknowledged==terminal_sequence_ && snapshot.sequence==terminal_sequence_ &&
               snapshot.result==StockSimGripResult::Tossing && now-terminal_tick_<=2200 &&
               flight_segment(snapshot.pose,flight)){
                std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
                flight.world=terminal_world_;
                flight.sequence=terminal_sequence_;
                const auto& last=grip_flights[slot_];
                if(!(grip_flight_mask.load()&bit))
                    previous_grip_flights[slot_]={};
                else if(last.start!=flight.start)
                    previous_grip_flights[slot_]=last;
                grip_flights[slot_]=flight;
                grip_flight_mask.fetch_or(bit);
            } else if(current || !focused || now-terminal_tick_>2200)grip_flight_mask.fetch_and(~bit);
        }
        if (terminal_sequence_ && current) {
            if (snapshot.world != terminal_world_ || now - terminal_tick_ > 2200) {
                terminal_sequence_ = 0;
            } else if (snapshot.acknowledged == terminal_sequence_ &&
                       snapshot.result != StockSimGripResult::Held && snapshot.result != StockSimGripResult::None &&
                       snapshot.result != terminal_result_) {
                terminal_result_ = snapshot.result;
                if ((terminal_result_ == StockSimGripResult::Restored ||
                     terminal_result_ == StockSimGripResult::SentHome ||
                     terminal_result_ == StockSimGripResult::Rejected)) {
                    const auto until=publish_grip_restoration(slot_,snapshot,terminal_actor_,
                                                              input.reference_space_generation,now);
                    if(occupied!=terminal_owner_)sim_grip_denied_until[terminal_owner_]=until;
                }
                log_event("stock-finished", terminal_result_, terminal_owner_, terminal_actor_,
                          terminal_world_, terminal_sequence_);
                if (terminal_result_ != StockSimGripResult::Tossing) terminal_sequence_ = 0;
            }
        } else if (terminal_sequence_ && now - terminal_tick_ > 2200) {
            terminal_sequence_ = 0;
        }

        if (generation_ != input.reference_space_generation) {
            if (owner_ >= 0) cancel_ = true;
            generation_ = input.reference_space_generation;
            armed_ = {};
        }
        if (!focused) armed_ = {};

        if (owner_ >= 0) {
            unsigned h = static_cast<unsigned>(owner_);
            const unsigned other = 1u-h;
            // Accept only a fresh pinch at the held torso, never a trigger
            // that was already down while either hand moved into range.
            if (accepted_ && !released_ && !cancel_ && fresh_space && tracked(h) &&
                occupied != int(other) && tracked(other) && !blocked[other] && !input.hands[h].back_pressed &&
                !input.hands[other].back_pressed && input.hands[other].stick_y <= .45f &&
                input.hands[other].trigger_pressed && armed_[other] && !previous_trigger_[other] &&
                ui_length(hands[h]-hands[other]) < std::clamp(world_per_meter*.052f,.22f,.72f)) {
                owner_ = static_cast<int>(other);
                h = other;
                transfer_ = true;
                pending_.hand=-1;
                {
                    std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
                    forget_grip_visual(1-other);
                }
                motion_ = {};
                last_frame_ = frames[h];
                last_palm_ = hands[h];
                report("handoff", StockSimGripResult::Held);
                openxr_session_ui_haptic(h,.18f);
            }
            if (fresh_space) stale_since_ = 0;
            else if (!stale_since_) stale_since_ = now;
            if (!tracked(h) || input.hands[h].back_pressed ||
                (stale_since_ && now - stale_since_ > kBridgeTimeout)) cancel_ = true;
            if (!cancel_ && !released_) {
                // A frame readback can briefly stall the renderer while the
                // controller is still tracked. Never throw or move using an
                // old world transform. A release settles at the last palm.
                if (fresh_space) {
                    last_palm_ = hands[h];
                    // Tangential pad travel during a wrist turn is not a throw.
                    motion_.sample(wrists ? (*wrists)[h] : last_palm_, now, navigating);
                    last_frame_ = frames[h];
                } else {
                    motion_ = {};
                }
                if (!input.hands[h].trigger_pressed) {
                    // Freeze the release even when Stock is still processing Move.
                    released_ = true;
                    const auto delta = motion_.release(world_per_meter);
                    release_target_ = last_palm_ + delta;
                    release_op_ = ui_length(delta) > 0 ? StockSimGripOperation::Toss : StockSimGripOperation::Place;
                }
            }
            if (current && snapshot.world != world_) {
                end();
            } else if ((!current && now - last_bridge_ > kBridgeTimeout) ||
                       (current && snapshot.acknowledged != sequence_ && now - last_update_ > kBridgeTimeout)) {
                report("bridge-timeout", StockSimGripResult::None);
                if (accepted_ && !released_) sim_grip_denied_until[h] = now + sim_grip_denial_ms;
                end();
            } else if (current) {
                last_bridge_ = now;

                const bool ready = snapshot.acknowledged == sequence_;
                if (ready && !accepted_) {
                    // Sims cannot put a phone away while the user has time paused.
                    // Share a bounded allowance between pauses and a confirmed
                // stock cancellation of the same solo task. A stale or merely
                // busy interaction still expires at the normal deadline.
                    // Never extend a tracking or transport lease.
                    const bool exitingOrPaused = snapshot.result==StockSimGripResult::Waiting &&
                        snapshot.pose[23]==4.f && (snapshot.pose[22]==1.f || snapshot.pose[22]==2.f);
                    if (exitingOrPaused) {
                        exit_or_pause_ms_=std::min(kExitOrPauseAllowance,exit_or_pause_ms_+(now-pickup_checked_));
                    }
                    if(snapshot.result==StockSimGripResult::Waiting && !cancel_ && !released_){
                        // Don't flash a refusal while a solo action is winding down.
                        const bool paused=exitingOrPaused && snapshot.pose[22]==1.f;
                        if(paused || now-pickup_at_>=250){
                            const unsigned reason=paused?5u:6u;
                            if(last_notice_!=reason){
                                last_notice_=reason;
                                report(paused?"waiting-pause":"waiting-stock",snapshot.result);
                            }
                            publish_grip_tip(snapshot,actor_,contact_at_press_,generation_,reason,now+600);
                        }
                    }
                    pickup_checked_=now;
                    const bool expired=now-pickup_at_ >= kPickupTimeout+exit_or_pause_ms_;
                    if(snapshot.result==StockSimGripResult::Waiting && (cancel_||released_)){
                        end();
                    } else if(snapshot.result==StockSimGripResult::Waiting && !expired){
                        waiting_ = true;
                        if(fresh_space && now-last_update_>=55 && stock_sim_grip_request(world_, actor_,
                            StockSimGripOperation::RetryBegin,contact_at_press_.x,contact_at_press_.y,contact_at_press_.z,sequence_,frames[h],slot_))
                            last_update_=now;
                    } else if (snapshot.result != StockSimGripResult::Held) {
                        report("begin-rejected", snapshot.result);
                        if (!cancel_ && tracked(h)) {
                            sim_grip_denied_until[h]=publish_grip_restoration(slot_,snapshot,actor_,input.reference_space_generation,now);
                            const auto reason=snapshot.pose[23]==4.f ? snapshot.pose[24] : 0.f;
                            publish_grip_tip(snapshot,actor_,contact_at_press_,generation_,
                                (reason>=1 && reason<=4)?unsigned(reason):0,now+1900);
                            Log::instance().write("sim-grip","rejection reason="+std::to_string(sim_grip_tip.load()));
                            openxr_session_ui_haptic(h,.09f);
                        }
                        end();
                    } else {
                        // A late readiness reply after a cancelled pickup cannot
                        // turn the user's withdrawal into a throw.
                        if (waiting_ && (released_ || expired))
                            cancel_ = true;
                        clear_wait_notice();
                        accepted_ = true;
                        // Do not enqueue another command on the Begin acknowledgement.
                        last_update_ = now;
                        report("held", snapshot.result);
                        if (!cancel_ && !released_) openxr_session_ui_haptic(h, .22f);
                    }
                }

                if (owner_ >= 0 && accepted_ && ready && snapshot.result != StockSimGripResult::Held) {
                    report("stock-finished", snapshot.result);
                    if(snapshot.result==StockSimGripResult::Restored && snapshot.pose[23]==3.f){
                        Log::instance().write("sim-grip","restoration source="+std::to_string(int(snapshot.pose[13]))+
                            " last_input_ms="+std::to_string(int(snapshot.pose[14])));
                    }
                    if (!released_) {
                        sim_grip_denied_until[h] =
                            publish_grip_restoration(slot_,snapshot,actor_,input.reference_space_generation,now);
                        if (tracked(h)) openxr_session_ui_haptic(h,.09f);
                    }
                    end();
                }

                if (owner_ >= 0 && accepted_) {
                    if (cancel_) {
                        finish(StockSimGripOperation::Cancel, hands[h], now);
                    } else if (released_) {
                        finish(release_op_, release_target_, now);
                    } else {
                        if (ready && pending_.tick && pending_.hand==owner_) {
                            std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
                            const auto* p=snapshot.pose;
                            auto& history=sim_grip_history[owner_];
                            for(size_t n=history.size()-1;n>0;--n)history[n]=history[n-1];
                            history[0]={{p[0],p[1],p[2]},{p[3],p[4],p[5]},{p[6],p[7],p[8]},p[9],p[10],now,p[24]==1.f,p[25]};
                            sim_grip_visual[owner_]=pending_;
                            if (pending_navigation_) sim_grip_visual[owner_].hand=-1;
                            pending_.hand=-1;
                        }
                        if (fresh_space && now - last_update_ >= 11 &&
                            stock_sim_grip_request(world_, actor_, transfer_ ? StockSimGripOperation::Transfer :
                                StockSimGripOperation::Move, hands[h].x, hands[h].y, hands[h].z,
                                sequence_, last_frame_,slot_)) {
                            pending_={input.hands[h].grip,input.hands[h].aim,generation_,now,
                                      owner_};
                            pending_navigation_=navigating;
                            transfer_ = false;
                            last_update_ = now;
                        }
                    }
                }
            }
        }

        for (unsigned h = 0; h < hands.size(); ++h) {
            const auto& hand = input.hands[h];
            // Bound diagnostics to actual edges near published actors.
            if (slot_==0 && hand.trigger_pressed && !previous_trigger_[h] && current && snapshot.count && contact_logs_ < 12) {
                ++contact_logs_;
                float gap = 1e6f;
                for (unsigned i=0; i<snapshot.count; ++i) {
                    const auto& a = snapshot.actors[i];
                    gap = std::min(gap, sim_grip_distance(hands[h] - UiVec{a.x,a.y,a.z}));
                }
                Log::instance().write("sim-contact", "hand="+std::to_string(h)+" gap="+std::to_string(gap)+
                    " scale="+std::to_string(world_per_meter)+" tracked="+std::to_string(tracked(h))+
                    " panel="+std::to_string(blocked[h])+" armed="+std::to_string(armed_[h]));
            }
            previous_trigger_[h] = hand.trigger_pressed;
            if (!tracked(h) || !fresh_space || blocked[h]) {
                armed_[h] = false;
                continue;
            }
            if (!hand.trigger_pressed) {
                armed_[h] = true;
                continue;
            }
            if (!armed_[h]) continue;
            armed_[h] = false;
            if (!(vr_direct_grabs() & GrabSims) || occupied==int(h) || owner_ >= 0 || terminal_sequence_ || !current || hand.back_pressed || hand.stick_y > .45f)
                continue;

            const float contact = std::clamp(world_per_meter * .045f, .20f, 1.35f);
            float nearest = contact;
            uint64_t target = 0;
            for (unsigned i = 0; i < snapshot.count; ++i) {
                const auto& actor = snapshot.actors[i];
                const float distance = sim_grip_distance(hands[h] - UiVec{actor.x,actor.y,actor.z});
                if (actor.id && distance < nearest) {
                    nearest = distance;
                    target = actor.id;
                }
            }
            if (!target || (peer && (target==peer->actor_ || (peer->terminal_sequence_ && target==peer->terminal_actor_))) ||
                !stock_sim_grip_request(snapshot.world, target, StockSimGripOperation::Begin,
                                                   hands[h].x,hands[h].y,hands[h].z,sequence_,frames[h],slot_)) continue;
            owner_ = static_cast<int>(h);
            world_ = snapshot.world;
            actor_ = target;
            stale_since_ = 0;
            // Validate a retry against the initial contact, even after the
            // hand has moved to lift the Sim.
            contact_at_press_ = hands[h];
            exit_or_pause_ms_ = 0;
            pickup_checked_ = pickup_at_ = last_bridge_ = last_update_ = now;
            last_notice_=0;
            motion_ = {};
            last_palm_ = hands[h];
            last_frame_ = frames[h];
            motion_.sample(wrists ? (*wrists)[h] : last_palm_, now, navigating);
            waiting_ = released_ = accepted_ = cancel_ = false;
            if(now<grip_restoration_until.load()){
                std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
                for(auto& cue:grip_restorations)if(cue.actor==actor_)cue={};
            }
            report("contact", StockSimGripResult::None);
        }

        if (owner_ >= 0) sim_grip_index = sim_grip_index_curl(world_per_meter);

    }

    static constexpr uint64_t kBridgeTimeout = 400;
    // Allow time for Stock to put away a phone. Keep the much shorter
    // bridge and tracking watchdogs active during the entire gesture.
    static constexpr uint64_t kPickupTimeout = 8000, kExitOrPauseAllowance = 22000;
private:
    unsigned slot_ = 0;
    std::array<bool,2> armed_{}, previous_trigger_{};
    unsigned contact_logs_ = 0;
    uint64_t generation_ = ~uint64_t{0}, actor_ = 0;
    uint64_t pickup_checked_=0,exit_or_pause_ms_=0;
    uint64_t pickup_at_=0,last_bridge_ = 0, last_update_ = 0, stale_since_ = 0;
    uint32_t world_ = 0, sequence_ = 0;
    uint64_t terminal_actor_ = 0, terminal_tick_ = 0, next_probe_ = 0;
    uint32_t terminal_world_ = 0, terminal_sequence_ = 0;
    StockSimGripResult terminal_result_ = StockSimGripResult::None;
    int owner_ = -1, terminal_owner_ = -1;
    bool accepted_ = false, cancel_ = false, transfer_ = false;
    UiVec contact_at_press_{};
    SimGripMotion motion_;
    SimGripVisual pending_{};
    bool pending_navigation_=false;
    bool released_ = false, waiting_ = false;
    UiVec last_palm_{}, release_target_{};
    StockSimGripFrame last_frame_{};
    StockSimGripOperation release_op_ = StockSimGripOperation::Place;

    void finish(StockSimGripOperation operation, UiVec target, uint64_t now) {
        if (!stock_sim_grip_request(world_,actor_,operation,target.x,target.y,target.z,sequence_,last_frame_,slot_)) return;
        report(operation == StockSimGripOperation::Cancel ? "cancel" :
               operation == StockSimGripOperation::Toss ? "toss" : "place", StockSimGripResult::None);
        grip_flight_mask.fetch_and(~(1u<<slot_));
        if(operation==StockSimGripOperation::Toss)
            sim_grip_release_until[owner_]=now+800;
        terminal_sequence_ = sequence_;
        terminal_actor_ = actor_;
        terminal_world_ = world_;
        terminal_owner_ = owner_;
        terminal_tick_ = now;
        terminal_result_ = StockSimGripResult::None;
        end();
    }

    unsigned last_notice_=0;
    void clear_wait_notice(){
        std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
        if(grip_tip_anchor.actor==actor_ && grip_tip_anchor.world==world_ && sim_grip_tip.load()>=5)
            sim_grip_tip_until=0;
    }
    void end() {
        if(last_notice_)clear_wait_notice();
        pending_.hand=-1;
        {
            std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
            if (owner_>=0) forget_grip_visual(owner_);
        }
        owner_ = -1;
        actor_ = 0;
        accepted_ = cancel_ = transfer_ = false;
    }

    void report(const char* event, StockSimGripResult result) const {
        log_event(event, result, owner_, actor_, world_, sequence_);
    }

    static void log_event(const char* event, StockSimGripResult result, int owner, uint64_t actor,
                          uint32_t world, uint32_t sequence) {
        Log::instance().write("sim-grip", std::string(event) + " hand=" + std::to_string(owner) +
            " sim=" + std::to_string(actor) + " world=" + std::to_string(world) +
            " sequence=" + std::to_string(sequence) + " result=" + std::to_string(static_cast<unsigned>(result)));
    }
};

class SimGripInput {
    std::array<SimGripSlot,2> slots_{};
public:
    void update(const OpenXRControllerSnapshot& input, const std::array<UiVec,2>& hands,
                const std::array<bool,2>& blocked, bool available, bool navigating, float scale, uint64_t now,
                bool fresh=true, const std::array<StockSimGripFrame,2>& frames={},
                const std::array<UiVec,2>* wrists=nullptr) {
        // A transfer takes precedence over a new grab, also after slot 0
        // has already released. Check both the hand and the actor identity.
        const unsigned first = slots_[0].owner()<0 && slots_[1].owner()>=0 ? 1u : 0u;
        for (unsigned i : {first,1u-first})
            slots_[i].update(input,hands,blocked,available,navigating,scale,now,fresh,frames,wrists,i,&slots_[1-i]);
        const bool busy=slots_[0].owner()>=0 || slots_[1].owner()>=0;
        sim_grip_mask=slots_[0].held_bit() | slots_[1].held_bit();
        sim_grip_input_until=busy ? now+SimGripSlot::kBridgeTimeout : 0;
        auto feedback=grip_restoration_until.load();
        if(feedback && now>=feedback)grip_restoration_until.compare_exchange_strong(feedback,0);
    }
};

inline void update_sim_grip_input(const OpenXRControllerSnapshot& input, bool live, uint64_t now) {
    static SimGripInput grip;
    SimGripSpace space;
    {
        std::lock_guard<std::mutex> lock(sim_grip_space_mutex);
        space = sim_grip_space;
    }
    const uint64_t age = now >= space.tick ? now - space.tick : 0;
    // A render stall delays BOTH the frame and input sampling. The first
    // valid XR sample after the stall must wait for rendering to catch up.
    // The Stock lease independently restores a Sim on a stalled sender.
    const bool ready = live && space.available && space.generation == input.reference_space_generation;
    std::array<UiVec,2> pads{}, wrists{};
    std::array<StockSimGripFrame,2> frames{};
    const float curl = sim_grip_index_curl(space.scale);
    for (unsigned h=0; h<2; ++h) {
        const auto pose = stock_hand_controller_pose(input.hands[h]);
        wrists[h] = space.world(pose.p);
        pads[h] = space.world(pose.p + ui_rotate(pose.q, sim_grip_pads(h,curl)));
        frames[h] = space.axes(pose.q);
    }
    grip.update(input, pads, space.blocked, ready, space.navigating, space.scale, now, age < sim_grip_fresh_ms, frames, &wrists);
}

} // namespace ts3vr
