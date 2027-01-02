#pragma once
#include "hand_panel_interaction.h"
#include <atomic>
#include "god_menu.h"
#include "stock_hand_mesh.h"

namespace ts3vr {
inline std::atomic<bool> god_navigation_input_owned{false};
inline std::atomic<int> god_single_grip{-1};
inline unsigned free_panel_ray(unsigned preferred,int grip){
    return grip==0||grip==1 ? unsigned(1-grip) : preferred;
}
inline bool god_navigation_world_pick_unmapped=false;
inline bool god_navigation_reset_requested=false;
inline int god_snap_turn_degrees=45;
inline bool god_smooth_turn=false;
inline int god_turn_rate=90;
// Inverse world size. The 4c122f8 HMD test accepts the old 75%-near
// detent (.983995, approximately Stock scale 1) as the new near endpoint.
constexpr float god_scale_near=1.f,god_scale_far=60.f;
// 20c8393 HMD run 20260913T132828317Z: every recorded WorldInfo opening
// used scale 60, units/metre 1. The old 160/80 WORLD-unit reaches were
// physically 2.667/1.333 metres. Preserve their physical midpoint at all scales.
constexpr float god_universal_ray_meters=(160.f+80.f)*.5f/60.f;
inline float god_ray_reach(float,float){return god_universal_ray_meters;}
inline std::atomic<float> god_world_ray_meters{god_universal_ray_meters};
// Leave ordinary Live Mode, panels and direct pickup on the calibrated
// ray. The native seating lesson still targets the couch just placed.
inline std::atomic<bool> god_seating_lesson{false};
inline std::atomic<bool> god_build_buy{false},god_overview{false};
inline bool furniture_ray_active(){return god_build_buy.load()||god_seating_lesson.load();}
inline bool overview_at_scale(bool active,float scale){
    // Separate thresholds keep small two-hand tracking fluctuations at
    // the end stop from reopening a manually hidden set of tags.
    return scale>=god_scale_far*(active?.94f:.999f);
}
inline float selected_tag_opacity(float distance){
    const float t=std::clamp((distance-9.f)/6.f,0.f,1.f);
    return t*t*(3-2*t);
}
inline float god_current_ray_reach(){return god_universal_ray_meters;}
// During PlayFlow the player starts well above the town. Allow only an
// actual map pin intersection beyond normal reach. Do not extend world
// picks, other panels or the idle beam across the whole town.
inline bool god_surface_in_reach(float distance,bool pin,bool entry){
    return distance>0.f && std::isfinite(distance) && (distance<=god_current_ray_reach() || (pin && entry));
}
inline float god_marker_reach(float reach,float contact,bool entry_pin){
    if(!(contact>0.f) || !std::isfinite(contact))return reach;
    return entry_pin ? contact : std::min(reach,contact);
}
inline float god_tool_reach(bool tools,float units,float scale){
    const float ratio=units*scale;
    if(!tools||!std::isfinite(ratio)||ratio<=0)return god_universal_ray_meters;
    // At room scale a floor can already be beyond arm reach. Cover a
    // normal lot without extending a distant town-view pick even further.
    return std::clamp(40.f/ratio,god_universal_ray_meters,40.f);
}
inline float god_world_reach(){return god_world_ray_meters.load(std::memory_order_relaxed);}
inline float god_translation_scale(float scale){
    // A held world point follows the same metre-to-world transform as the
    // visible hand. Additional gain breaks that invariant at every scale.
    return scale;
}
inline float god_scale_fraction(float scale){return std::clamp(std::log(scale/god_scale_near)/std::log(god_scale_far/god_scale_near),0.f,1.f);}
inline float god_ray_radius(float scale){
    float t=std::clamp(((1-god_scale_fraction(scale))-.75f)/.25f,0.f,1.f);
    return .0009f*(1+.5f*t*t*(3-2*t));
}
// The Stock neutral index extends along -Y of the hand mesh, aligned with
// controller forward by stock_hand_controller_pose. Keep the proven 10-cm
// fade width, shifted 3 cm beyond that neutral fingertip station by HMD request.
inline float god_ray_fade_end(){return -stock_hand_neutral_tip(1).y+.03f;}
inline float god_ray_fade_start(){return god_ray_fade_end()-.10f;}
inline float god_ray_alpha(float distance,float visible_length,bool panel_hit=false){
    float t=std::clamp((distance-god_ray_fade_start())/.10f,0.f,1.f);float alpha=t*t*(3-2*t);
    if(panel_hit){t=std::clamp((visible_length-distance)/std::max(.00001f,visible_length*.30f),0.f,1.f);alpha*=t*t*(3-2*t);}
    return alpha;
}
inline float god_physical_scale_fraction(float start,float span_delta){
    // Comfortable re-grips cover the range; the near end is deliberately finer.
    // This is a continuous coordinate, never a scale/rotate mode switch.
    const float u=std::max(.2f,std::sqrt(std::clamp(start,0.f,1.f)+.04f)+span_delta*1.25f);
    return std::clamp(u*u-.04f,0.f,1.f);
}
inline float god_fraction_scale(float fraction){return god_scale_near*std::pow(god_scale_far/god_scale_near,std::clamp(fraction,0.f,1.f));}
// Maps physical OpenXR metres to the presentation camera. No Sims objects,
// routes, simulation coordinates or selected Sim are stored here.
struct GodNavigation {
    UiVec offset{};
    float yaw=0,scale=1;
    int owner=-1,second=-1,pending=-1;
    float pending_time=0;
    UiVec pending_span{},scale_pivot{},translation_assist{};
    bool scale_pivot_valid=false;
    bool continuous_turn=false;
    uint64_t scale_intent=0;
    std::array<bool,2> released{{false,false}},stick_released{{false,false}};
    UiVec start_point{},start_offset{},start_span{},filtered_point{};
    UiVec entry_zoom_arm{};
    float start_yaw=0,start_scale=1;
    float span_heading=0;
    bool span_heading_valid=false;
    UiQuat start_rotation{};UiVec velocity{};
    // Last physical head translation in navigation coordinates, including
    // yaw and world scale. Never carry this across a new game / world.
    UiVec physical_offset{};
    UiVec physical_back{0,0,1};
    uint64_t generation=~0ull;
};
// Translate only a measured, deliberate change during the corresponding
// native lesson. A grip acquired this frame or a new reference space is
// not motion. The renderer never advances tutorial state itself.
struct LessonGesture {
    int step=0;
    float sum=0;
    int sample(int active,const GodNavigation& a,const GodNavigation& b){
        if(step!=active){step=active;sum=0;}
        if(!active||active==3||a.owner<0||a.owner!=b.owner||a.second!=b.second||
           a.generation!=b.generation||a.scale<=0||b.scale<=0){sum=0;return 0;}
        const auto delta=b.offset-a.offset;
        float value=0,threshold=0;
        switch(active){
        case 1:
            if(b.second>=0){sum=0;return 0;}
            value=(std::abs(delta.x)>std::abs(delta.z)?delta.x:delta.z)/a.scale;threshold=.025f;break;
        case 2:
        case 4: // The desktop pitch lesson teaches a two-grip horizontal sweep in VR.
            if(b.second<0){sum=0;return 0;}
            value=std::remainder(b.yaw-a.yaw,360.f);threshold=1.6f;break;
        case 5:
            if(b.second<0){sum=0;return 0;}
            value=std::log(b.scale/a.scale);threshold=.035f;break;
        default:return 0;
        }
        if(!std::isfinite(value)){sum=0;return 0;}
        sum+=value;
        if(std::abs(sum)<threshold)return 0;
        const int request=sum>0?active:-active;
        sum=0;return request;
    }
};
// Observe a genuine release in the current synchronized sample without moving
// the God update or mutating its ownership. Invalid tracking/reference or any
// still-held Grip (including a handoff) keeps the previous reservation.
inline bool god_navigation_release_observed(const GodNavigation& n,const OpenXRControllerSnapshot& s){
    if(n.owner<0||n.owner>1||n.generation!=s.reference_space_generation||
       !s.action_system_available||!s.sync_succeeded||!s.sample_complete||!s.session_focused)return false;
    for(const auto& h:s.hands)if(h.grip_pressed)return false;
    for(const int owner:{n.owner,n.second,n.pending}){
        if(owner<0)continue;if(owner>1)return false;
        const auto& h=s.hands[owner];const auto& p=h.grip;
        if(!h.active||!h.grip_active||!p.action_active||!p.position_valid||!p.orientation_valid||
           !p.position_tracked||!p.orientation_tracked)return false;
    }
    return true;
}
bool controller_god_reservation_for_sample(const OpenXRControllerSnapshot& sample);
bool god_project_pick(UiVec world,uint64_t generation,UiVec& point);
inline float god_deadzone(float value){return std::abs(value)<.20f?0:std::copysign((std::abs(value)-.20f)/.80f,value);}
inline UiVec god_rotate(float yaw,UiVec v){return ui_rotate(ui_euler(0,yaw,0),v);}
inline void god_recenter_in_place(GodNavigation& nav,uint64_t generation){
    nav.offset=nav.offset+nav.physical_offset;
    nav.physical_offset={};
    nav.physical_back=god_rotate(nav.yaw,{0,0,1});
    nav.owner=nav.second=nav.pending=-1;
    nav.continuous_turn=false;
    nav.scale_pivot_valid=nav.span_heading_valid=false;
    nav.velocity=nav.translation_assist={};
    nav.released=nav.stick_released={false,false};
    nav.generation=generation;
}
// Bind to the actual button press, before dispatching Stock input. The
// native camera callback can run before the first new puck is drawn.
inline std::atomic<uint64_t> god_mode_guard_until{0},god_portrait_until{0};
inline std::atomic<bool> god_construction_active{false};
// Do not consume the return edge on temporary missing UI frames.
inline bool god_return_to_live(bool& was_building,bool mode_visible,bool building) {
    if(!mode_visible)return false;
    const bool returned=was_building && !building;
    was_building=building;
    return returned;
}
inline void god_camera_button(uint32_t control,uint64_t now){
    if(control>=0x8feffa02u && control<=0x8feffa04u){
        god_portrait_until=0;
        god_mode_guard_until=now+1800;
    }else if((control>=0x54534801u && control<=0x54534808u) || control==0x54535076u){
        god_mode_guard_until=0;
        god_portrait_until=now+1500;
    }
}
inline UiVec god_focus_adjustment(UiVec back,UiVec direction){
    const float range=std::hypot(direction.x,direction.z);
    const float horizontal=std::hypot(back.x,back.z);
    if(!(horizontal>.1f && range>.05f && std::isfinite(range)))return {};
    return {direction.x+back.x*range/horizontal,0,direction.z+back.z*range/horizontal};
}

// Shared by the first household view and finite native focus requests.
// All vectors are in the same level navigation basis, in world units.
// Subtract the tracked eye midpoint once. Both eyes still get their own
// live transformation after placement. Never force the user's pitch.
struct GodFocusPlacement {
    UiVec anchor_delta{}, target_from_eye{};
};
inline GodFocusPlacement god_focus_placement(UiVec back,UiVec direction,UiVec physical){
    const auto radial=god_focus_adjustment(back,direction);
    return {radial-physical,direction-radial};
}

// Twist of the relative rotation about gravity, not Euler yaw of a controller
// forward vector. That vector becomes singular when the controller points up.
inline float god_grip_twist(UiQuat start,UiQuat current){
    auto q=ui_mul(current,ui_inverse(start));if(q.w<0)q={-q.x,-q.y,-q.z,-q.w};
    if(q.w*q.w+q.y*q.y<.01f)return 0;
    return 2*std::atan2(q.y,q.w)*57.2957795f;
}
// Render thread only. Choose a visible PlayFlow pin while the player
// is looking into the town. The sample expires even if the UI disappears.
struct EntryZoomTarget {
    UiVec at{};
    float score=.72f;
    uint64_t generation{},sample_ms{},scene{};
    bool valid{};
    void consider(UiVec pin,UiVec head,UiVec gaze,bool hovered) {
        const auto v=pin-head;
        const float distance=ui_length(v);
        if(!(v.y < -3.f && distance>3.f && std::isfinite(distance)))return;
        const float alignment=ui_dot(v,gaze)/distance;
        if(alignment<=.5f)return;
        const float rank=hovered ? 2.f : alignment;
        if(rank>score){at=pin;score=rank;valid=true;}
    }
    bool ready(uint64_t space,uint64_t presentation,uint64_t now) const {
        return valid && generation==space && scene==presentation && now-sample_ms<150;
    }
};
inline bool god_navigation_update(GodNavigation& n,const OpenXRControllerSnapshot& s,
        const std::array<bool,2>& blocked,UiVec head,float head_yaw,float units,float dt,const UiVec* entry_target=nullptr){
    dt=std::clamp(dt,0.f,.05f);
    if(n.generation!=s.reference_space_generation){n.generation=s.reference_space_generation;n.continuous_turn=false;n.owner=n.second=n.pending=-1;n.scale_pivot_valid=false;n.released={false,false};n.stick_released={false,false};}
    const auto tracked=[&](unsigned h){const auto& p=s.hands[h].grip;return p.action_active&&p.position_tracked&&p.orientation_tracked;};
    if(!s.sample_complete||!s.session_focused){n.owner=n.second=n.pending=-1;n.velocity={};n.released={false,false};n.stick_released={false,false};n.continuous_turn=false;return false;}
    for(unsigned h=0;h<2;++h){if(!s.hands[h].grip_pressed)n.released[h]=true;if(blocked[h]||!tracked(h)){n.released[h]=false;if(n.owner==int(h)||n.second==int(h))n.owner=n.second=n.pending=-1;if(n.pending==int(h))n.pending=-1;}}
    for(unsigned h=0;h<2;++h){
        if(std::hypot(s.hands[h].stick_x,s.hands[h].stick_y)<.18f)n.stick_released[h]=true;
        if(blocked[h] || (god_smooth_turn && (!s.hands[h].stick_active || !tracked(h))))n.stick_released[h]=false;
    }
    if(blocked[0]||blocked[1]||!s.hands[0].stick_active||!tracked(0))n.velocity={};
    const auto before=n;
    const auto point=[&](unsigned h){return ui_pose(s.hands[h].grip).p;};
    const auto rebase=[&](UiVec p){n.start_point=n.filtered_point=p;n.start_offset=n.offset;n.start_yaw=n.yaw;n.start_scale=n.scale;n.translation_assist={};n.entry_zoom_arm={};};
    for(unsigned h=0;h<2;++h)if(!blocked[h]&&tracked(h)&&n.released[h]&&s.hands[h].grip_pressed){
        if(n.owner<0){n.owner=int(h);rebase(point(h));}
        else if(n.owner!=int(h)&&n.second<0&&n.pending<0){n.pending=int(h);n.pending_time=0;n.pending_span=point(h)-point(n.owner);}
        n.released[h]=false;
    }
    if(n.owner>=0){
        if(!s.hands[n.owner].grip_pressed){
            const int next=n.second>=0?n.second:n.pending;
            if(next>=0&&s.hands[next].grip_pressed){n.owner=next;n.second=n.pending=-1;rebase(point(n.owner));}
            else n.owner=n.second=n.pending=-1;
        }else if(n.second>=0&&!s.hands[n.second].grip_pressed){n.second=-1;rebase(point(n.owner));}
    }
    if(n.pending>=0&&n.owner>=0){
        if(!s.hands[n.pending].grip_pressed)n.pending=-1;
        else {n.pending_time+=dt;const auto span=point(n.pending)-point(n.owner);
            // An overlapping hand-over-hand transfer is not itself a scale gesture.
            if(n.pending_time>=.16f){
                n.second=n.pending;n.pending=-1;n.start_span=span;rebase((point(n.owner)+point(n.second))*.5f);++n.scale_intent;
                if(entry_target)n.entry_zoom_arm=*entry_target-n.start_point;
                n.span_heading=std::atan2(span.x,span.z);n.span_heading_valid=std::hypot(span.x,span.z)>.08f;
            }
        }
    }
    const bool turn_blocked=n.owner>=0 || blocked[0] || blocked[1] || !tracked(0) || !s.hands[0].stick_active;
    if (turn_blocked || !god_smooth_turn) n.continuous_turn=false;
    if (turn_blocked && god_smooth_turn) n.stick_released[0]=false;
    if(n.owner>=0){
        UiVec current=point(n.owner);
        // One hand drags a point, not a controller orientation. Two hands add
        // yaw from their connecting line; gravity is never rotated.
        float wanted_yaw=n.yaw,wanted_scale=n.scale;
        if(n.second>=0){const auto span=point(n.second)-current;current=(current+point(n.second))*.5f;
            const float initial=ui_length(n.start_span),length=ui_length(span);
            // Keep a small dead zone for overlapping controllers, but allow
            // the same grab to zoom as soon as the hands spread apart.
            const bool narrow=initial<=.10f;
            if((!narrow && length>.06f) || (narrow && (length>.10f || n.scale!=n.start_scale))){
                const float delta=narrow ? .10f-std::max(.10f,length) : initial-length;
                wanted_scale=god_fraction_scale(god_physical_scale_fraction(god_scale_fraction(n.start_scale),delta));
                ++n.scale_intent; // A confirmed two-hand grab can scale immediately, including at limits.
                n.scale_pivot=current;n.scale_pivot_valid=true;
            }
            // A vertical/coincident span has no observable yaw. Retain the
            // current rotation there, then resume from the first valid heading.
            // Incremental unwrapping also keeps turns across +/-pi continuous.
            if(std::hypot(span.x,span.z)>.08f){
                const float heading=std::atan2(span.x,span.z);
                if(n.span_heading_valid)wanted_yaw-=std::remainder(heading-n.span_heading,6.283185307f)*57.2957795f;
                n.span_heading=heading;n.span_heading_valid=true;
            }else n.span_heading_valid=false;
        }
        // Solve the held world point using the exact shared visible hand pose.
        // Pan, yaw and scale act together on this one midpoint transform.
        const UiVec pivot=n.start_offset+god_rotate(n.start_yaw,n.start_point)*(units*n.start_scale);
        if(ui_length(current-n.filtered_point)>.0001f||std::abs(std::log(wanted_scale/n.scale))>.0001f||std::abs(wanted_yaw-n.yaw)>.001f){
            // Poses are already filtered once before publication and hand draw.
            // A second transform filter would make the visible grip slide.
            n.filtered_point=current;
            n.yaw=wanted_yaw;
            if(n.second>=0)n.scale=wanted_scale;
            n.offset=pivot-god_rotate(n.yaw,current)*(units*n.scale);
            // At the end of a high flyover the hands can be hundreds of
            // game units above town. Zoom towards the pin acquired once
            // at grip confirmation, without steering subsequent turns.
            // Never push the camera farther up after the entry scale.
            if(n.second>=0){
                const float travel=n.start_scale-std::min(n.scale,std::max(n.start_scale,32.f));
                n.offset=n.offset+god_rotate(n.start_yaw,n.entry_zoom_arm)*(units*travel);
            }
        }
    }else if(!blocked[0]&&!blocked[1]){
        const auto& l=s.hands[0];
        const float ax=std::abs(l.stick_x), ay=std::abs(l.stick_y);
        if (std::hypot(ax,ay)<.18f) n.continuous_turn=false;
        if (god_smooth_turn && n.stick_released[0] && ax>.20f && ax>ay) {
            n.continuous_turn=true;
            n.stick_released[0]=false;
        }
        if (n.continuous_turn) {
            // Keep the eye midpoint fixed as the player turns, including away from the tracking origin.
            const auto pivot=n.offset+god_rotate(n.yaw,head)*(units*n.scale);
            n.yaw-=god_deadzone(l.stick_x)*float(god_turn_rate)*dt;
            n.offset=pivot-god_rotate(n.yaw,head)*(units*n.scale);
        } else if(l.stick_active&&n.stick_released[0]&&std::max(ax,ay)>.65f){
            const bool turn=std::abs(l.stick_x)>std::abs(l.stick_y);
            UiVec at=head;
            if(!turn){at=n.scale_pivot_valid&&ui_length(n.scale_pivot-head)<1.5f?n.scale_pivot:head+god_rotate(head_yaw,{0,-.25f,-.5f});
                if(tracked(0)&&tracked(1))at=(point(0)+point(1))*.5f;
                // Lowering the controllers to operate a panel between taps
                // must not lower the camera by that distance times (60 - 1).
                // Keep the vertical pivot until the near stop. Horizontal
                // aiming and a physical two-hand scale still use live poses.
                if(n.scale_pivot_valid && n.scale>god_scale_near)
                    at.y=n.scale_pivot.y;
                n.scale_pivot=at;n.scale_pivot_valid=true;++n.scale_intent;}
            const auto pivot=n.offset+god_rotate(n.yaw,at)*(units*n.scale);
            if(turn)n.yaw-=std::copysign(float(god_snap_turn_degrees),l.stick_x);
            else {float quarter=god_scale_fraction(n.scale)*4;const float nearest=std::round(quarter);
                // A physical gesture ending beside a detent must not make the
                // next tap an almost invisible correction (start scale 1 is one).
                if(std::abs(quarter-nearest)<.08f)quarter=nearest;
                const float target=l.stick_y>0?std::ceil(quarter-.001f)-1:std::floor(quarter+.001f)+1;n.scale=god_fraction_scale(target*.25f);}
            n.offset=pivot-god_rotate(n.yaw,at)*(units*n.scale);n.stick_released[0]=false;
        }
    }
    return ui_length(n.offset-before.offset)>.000001f||std::abs(n.yaw-before.yaw)>.00001f||std::abs(n.scale-before.scale)>.000001f;
}
}
