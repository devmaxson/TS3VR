#pragma once
#include "openxr_session.h"
#include "panel_contour.h"
#include <array>
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>

namespace ts3vr {
// Larger former Palm content is a personal workspace; hand calibration data
// and forced diagnostic hand stations remain available to developer F8.
bool hand_panel_personal_role(unsigned id);

struct UiVec { float x=0,y=0,z=0; };
struct UiQuat { float x=0,y=0,z=0,w=1; };
inline UiVec operator+(UiVec a,UiVec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline UiVec operator-(UiVec a,UiVec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline UiVec operator*(UiVec a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float ui_dot(UiVec a,UiVec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline UiVec ui_cross(UiVec a,UiVec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float ui_length(UiVec a){return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);}
inline UiVec ui_unit(UiVec a){return a*(1/std::max(.00001f,ui_length(a)));}
inline UiQuat ui_inverse(UiQuat q){return {-q.x,-q.y,-q.z,q.w};}
inline UiQuat ui_mul(UiQuat a,UiQuat b){return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};}
inline UiQuat ui_axis_rotation(UiVec axis,float radians){axis=ui_unit(axis);const float s=std::sin(radians*.5f);return {axis.x*s,axis.y*s,axis.z*s,std::cos(radians*.5f)};}
inline UiQuat ui_from_to(UiVec from,UiVec to){
    from=ui_unit(from);to=ui_unit(to);const float dot=std::clamp(ui_dot(from,to),-1.f,1.f);
    if(dot<-.999f)return {}; // A crossed pair has no stable orientation.
    const auto axis=ui_cross(from,to);const float w=1.f+dot;
    const float inv=1.f/std::sqrt(std::max(.00001f,ui_dot(axis,axis)+w*w));
    return {axis.x*inv,axis.y*inv,axis.z*inv,w*inv};
}
inline UiVec ui_rotate(UiQuat q,UiVec v){UiVec t{2*(q.y*v.z-q.z*v.y),2*(q.z*v.x-q.x*v.z),2*(q.x*v.y-q.y*v.x)};return {v.x+q.w*t.x+q.y*t.z-q.z*t.y,v.y+q.w*t.y+q.z*t.x-q.x*t.z,v.z+q.w*t.z+q.x*t.y-q.y*t.x};}
inline UiQuat ui_euler(float pitch,float yaw,float roll){constexpr float r=.00872664626f;return ui_mul(ui_mul({0,std::sin(yaw*r),0,std::cos(yaw*r)},{std::sin(pitch*r),0,0,std::cos(pitch*r)}),{0,0,std::sin(roll*r),std::cos(roll*r)});}
inline UiVec ui_to_euler(UiQuat q){const float m12=2*(q.y*q.z-q.w*q.x),m02=2*(q.x*q.z+q.w*q.y),m22=1-2*(q.x*q.x+q.y*q.y),m10=2*(q.x*q.y+q.w*q.z),m11=1-2*(q.x*q.x+q.z*q.z);constexpr float d=57.2957795f;const float pitch=std::asin(std::clamp(-m12,-1.f,1.f));if(std::abs(m12)>.999999f)return {std::copysign(90.f,-m12),std::atan2(-2*(q.x*q.z-q.w*q.y),1-2*(q.y*q.y+q.z*q.z))*d,0};return {pitch*d,std::atan2(m02,m22)*d,std::atan2(m10,m11)*d};}
inline UiQuat ui_mirror_x(UiQuat q){return {q.x,-q.y,-q.z,q.w};} // M R M, det(R)=+1
struct UiPose {UiVec p;UiQuat q;};
inline UiQuat ui_blend(UiQuat a,UiQuat b,float t){
    if(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w<0)b={-b.x,-b.y,-b.z,-b.w};
    UiQuat q{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};
    const float n=std::max(.00001f,std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w));return {q.x/n,q.y/n,q.z/n,q.w/n};
}
inline UiPose ui_pose(const OpenXRControllerPose& p){return {{p.position_x,p.position_y,p.position_z},{p.orientation_x,p.orientation_y,p.orientation_z,p.orientation_w}};}
inline UiPose ui_relative(UiPose parent,UiPose child){return {ui_rotate(ui_inverse(parent.q),child.p-parent.p),ui_mul(ui_inverse(parent.q),child.q)};}
inline UiPose ui_compose(UiPose a,UiPose b){return {a.p+ui_rotate(a.q,b.p),ui_mul(a.q,b.q)};}
struct UiPanel {
    uint32_t stock_owner=0;bool stock_closable=false;
    bool shared_modal=false,entry_choices=false;
    // Opposite faces share the same tracked sample. Each has a control
    // slot and an independent queue row.
    UiPose back[2]{},palm[2]{}; bool back_valid[2]{},palm_side=false;
    const UiPose& slot(unsigned side,bool inner)const{return inner?palm[side]:back[side];}
    const UiPose& anchor()const{return slot(hand,palm_side);}
    int dock_hand=-1; bool pinned=false;
    UiPose dock,pose;unsigned hand=0;float scale=1,dock_scale=1,curvature=0;
    float left=-.12f,right=.12f,bottom=-.10f,top=.10f;
    // Material curvature basis survives content-bound changes on personal workspaces.
    float curve_width=0,curve_center=0;
    bool valid=false,detached=false,docking=false,placing=false;UiPose placement;float opacity=1;int owner=-1,second=-1;
    bool input_enabled=true;
    // In panel metres, before personal scaling. A visible corner action
    // must win over the resize/grab rim for both hands.
    struct CornerAction {
        float from_right=0,from_bottom=0,half=0;
        bool contains(float x,float y,float right,float bottom,float scale) const {
            return half>0 && scale>0 &&
                std::abs(x-(right-from_right)*scale)<=half*scale &&
                std::abs(y-(bottom+from_bottom)*scale)<=half*scale;
        }
    } action;
    std::shared_ptr<const PanelContour> contour;
    uint64_t locked_at=0,unlocked_at=0; // Transient feedback follows the panel.
};
inline float hand_panel_transition_ease(float progress){
    const float t=std::clamp(progress,0.f,1.f);
    return t*t*(3-2*t);
}
inline float hand_panel_latch_pulse(uint64_t confirmed_at,uint64_t tick){
    if(!confirmed_at || tick<confirmed_at)return 0.f;
    // Immediate confirmation, then fade out over 320 ms. Never persist in a layout.
    return 1.f-hand_panel_transition_ease((float(tick-confirmed_at)-60.f)/320.f);
}
inline float hand_panel_unlock_pulse(const UiPanel& panel,uint64_t tick){
    return panel.pinned?0.f:hand_panel_latch_pulse(panel.unlocked_at,tick);
}
inline float hand_panel_lock_pulse(const UiPanel& panel,uint64_t tick){
    return panel.pinned?hand_panel_latch_pulse(panel.locked_at,tick):0.f;
}
inline uint32_t hand_panel_rim_rgb(float gold){
    gold=std::clamp(gold,0.f,1.f);
    return 0xff0000u|(uint32_t(255.f-47.f*gold)<<8)|uint32_t(255.f-165.f*gold);
}
// Presentation-only continuation. No release gesture closes a Stock window.
// Quiet placement has no extra travel; faster motion smoothly approaches a
// bounded 12 cm tail. The direction comes from the held panel's real motion.
inline UiVec hand_panel_release_travel(UiVec velocity,UiVec drive_velocity,uint64_t age_ms){
    const float speed=ui_length(velocity),drive=ui_length(drive_velocity);
    // A valid release can follow a 78-ms frame in the full Stock renderer.
    // Reject genuinely stale samples, not ordinary slower frame intervals.
    if(age_ms>=250||!std::isfinite(speed)||!std::isfinite(drive)||speed<=.4f||drive<=.4f)return {};
    const float dot=velocity.x*drive_velocity.x+velocity.y*drive_velocity.y+velocity.z*drive_velocity.z;
    if(dot<=0)return {}; // already stopped/reversed hand: no stale follow tail
    float t=std::clamp((std::min(speed,drive)-.4f)/.8f,0.f,1.f);t=t*t*(3-2*t);
    return velocity*(std::min(.12f,speed*.10f)*t/speed);
}
inline float hand_panel_release_blend(float dt){return 1-std::exp(-std::clamp(dt,0.f,.1f)/.10f);}
// Arc length coordinates on a cylindrical sheet; centre stays fixed, edges
// bend toward the player. Same mapping is used by input, rendering and grips.
inline float hand_panel_curve_width(const UiPanel& p){return (p.curve_width>0?p.curve_width:p.right-p.left)*p.scale;}
inline float hand_panel_curve_center(const UiPanel& p){return (p.curve_width>0?p.curve_center:(p.left+p.right)*.5f)*p.scale;}
inline void hand_panel_retain_curve_basis(UiPanel& p){
    if(p.curvature>.001f&&p.curve_width<=0){p.curve_width=p.right-p.left;p.curve_center=(p.left+p.right)*.5f;}
}
inline float hand_panel_curve_angle(const UiPanel& p,float x){return (x-hand_panel_curve_center(p))*p.curvature/std::max(.01f,hand_panel_curve_width(p));}
inline UiVec hand_panel_bend(const UiPanel& p,UiVec v){
    const float k=p.curvature/std::max(.01f,hand_panel_curve_width(p));
    if(std::abs(k)<.0001f)return v;
    const float center=hand_panel_curve_center(p),x=v.x-center;
    return {center+std::sin(x*k)/k,v.y,(1-std::cos(x*k))/k+v.z};
}
inline float hand_panel_strip_width(float arc_width,float curvature_per_metre){
    // Tangent strips meet at their shared angular boundary. Using arc width
    // leaves a slit between neighbouring hit planes, including a tab's centre.
    return std::abs(curvature_per_metre)<.0001f?arc_width:
        2*std::tan(arc_width*curvature_per_metre*.5f)/curvature_per_metre;
}
inline UiVec hand_panel_unbend(const UiPanel& p,UiVec v){
    const float k=p.curvature/std::max(.01f,hand_panel_curve_width(p));
    if(std::abs(k)<.0001f)return v;
    const float center=hand_panel_curve_center(p),x=std::atan2((v.x-center)*k,1-v.z*k)/k;
    return {center+x,v.y,v.z-(1-std::cos(x*k))/k};
}
// Frozen material contacts, not controller axes or moving hit bounds. The
// cylindrical chord needs at most ~9% span compensation over the full 1.4-rad
// range; it is contact fitting, not a second separation-driven bend gesture.
struct PanelCurveGrab {
    UiPanel start;
    UiVec contact[2]{},midpoint{},normal{};
    float chord=0,span=0,sag=0,boundary_follow=0;
};
// The held material pair drives spatial chord rotation, translation and scale.
// Wrist motion supplies the remaining twist about the contact line.
struct PanelTwoHandGrab {
    UiPanel start;
    UiVec contact[2]{},chord{},normal{};
    UiQuat wrist[2]{};
    float distance=0;
    bool resume_material=false;
};
inline PanelTwoHandGrab hand_panel_two_begin(const UiPanel& p,UiVec a,UiVec b,UiQuat qa,UiQuat qb){
    PanelTwoHandGrab g;g.start=p;g.chord=b-a;g.distance=std::max(.0001f,ui_length(g.chord));
    g.normal=ui_rotate(p.pose.q,{0,0,1});g.wrist[0]=qa;g.wrist[1]=qb;
    for(unsigned h=0;h<2;++h)
        g.contact[h]=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),(h?b:a)-p.pose.p))*(1/p.scale);
    return g;
}
inline void hand_panel_two_follow(UiPanel& p,const PanelTwoHandGrab& g,UiVec a,UiVec b,UiQuat qa,UiQuat qb,float follow,float scale_follow){
    const auto chord=b-a;const float distance=ui_length(chord);
    if(distance<.03f||ui_dot(ui_unit(g.chord),ui_unit(chord))<-.95f)return;
    const auto axis=ui_unit(chord);const auto swing=ui_from_to(g.chord,chord);
    auto expected=ui_rotate(swing,g.normal);
    const auto na=ui_rotate(ui_mul(qa,ui_inverse(g.wrist[0])),g.normal);
    const auto nb=ui_rotate(ui_mul(qb,ui_inverse(g.wrist[1])),g.normal);
    auto requested=(na+nb)*.5f;requested=requested-axis*ui_dot(axis,requested);
    expected=expected-axis*ui_dot(axis,expected);
    UiQuat twist{};
    if(ui_length(requested)>.1f&&ui_length(expected)>.1f){
        requested=ui_unit(requested);expected=ui_unit(expected);
        const float angle=std::atan2(ui_dot(axis,ui_cross(expected,requested)),ui_dot(expected,requested));
        twist=ui_axis_rotation(axis,angle);
    }
    const auto target_q=ui_mul(ui_mul(twist,swing),g.start.pose.q);
    const float ratio=distance/g.distance;
    const float wanted_scale=std::clamp(g.start.scale*(!g.resume_material&&std::abs(ratio-1.f)<.025f?1.f:ratio),.2f,2.25f);
    p.scale+=(wanted_scale-p.scale)*scale_follow;
    p.pose.q=ui_blend(p.pose.q,target_q,follow);
    UiPanel geometry=p;geometry.curvature=g.start.curvature;
    const auto ca=hand_panel_bend(geometry,g.contact[0]*p.scale);
    const auto cb=hand_panel_bend(geometry,g.contact[1]*p.scale);
    const auto target_p=(a+b)*.5f-ui_rotate(p.pose.q,(ca+cb)*.5f);
    p.pose.p=p.pose.p+(target_p-p.pose.p)*follow;
}
inline PanelTwoHandGrab hand_panel_two_resume(const UiPanel& p,const PanelCurveGrab& curve,UiQuat qa,UiQuat qb){
    const auto a=p.pose.p+ui_rotate(p.pose.q,hand_panel_bend(p,curve.contact[0]*p.scale));
    const auto b=p.pose.p+ui_rotate(p.pose.q,hand_panel_bend(p,curve.contact[1]*p.scale));
    auto g=hand_panel_two_begin(p,a,b,qa,qb);
    // Keep the actual held material, rather than interpreting an off-surface
    // hand as a new invisible contact with a permanent depth offset.
    g.contact[0]=curve.contact[0];g.contact[1]=curve.contact[1];g.resume_material=true;return g;
}
inline PanelCurveGrab hand_panel_curve_begin(const UiPanel& p,UiVec a,UiVec b){
    PanelCurveGrab g;g.start=p;g.midpoint=(a+b)*.5f;g.normal=ui_rotate(p.pose.q,{0,0,1});
    for(unsigned h=0;h<2;++h)g.contact[h]=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),(h?b:a)-p.pose.p))*(1/p.scale);
    g.span=std::max(.001f,std::abs(g.contact[1].x-g.contact[0].x));
    const auto d=ui_rotate(ui_inverse(p.pose.q),b-a);g.chord=std::max(.001f,std::hypot(d.x,d.z));
    const auto edge_depth=[&](const UiPanel& sheet){
        float depth=0;for(const auto& c:g.contact)depth+=hand_panel_bend(sheet,{c.x*sheet.scale,c.y*sheet.scale,0}).z;
        return depth*.5f;};
    g.sag=edge_depth(p);return g;
}
inline void hand_panel_curve_follow(UiPanel& p,PanelCurveGrab& g,UiVec a,UiVec b,float blend){
    const auto midpoint=(a+b)*.5f,delta=midpoint-g.midpoint;
    // Transforming both contacts back from world coordinates can put the
    // midpoint a few float steps either side of the flat limit. A positive
    // residual otherwise gets inverted to a nonzero bend forever. Use the
    // same flat boundary for the curve solver and the rigid continuation.
    const float measured_sag=g.sag+ui_dot(delta,g.normal);
    const float sag=std::abs(measured_sag)<1e-5f ? 0.f : measured_sag;
    const auto depth_for=[&](float curve){UiPanel sheet=g.start;sheet.curvature=curve;
        float depth=0;for(const auto& c:g.contact)depth+=hand_panel_bend(sheet,{c.x*sheet.scale,c.y*sheet.scale,0}).z;
        return depth*.5f;};
    const float maximum_sag=depth_for(1.4f);
    float wanted=0;
    if(sag>0 && sag>=maximum_sag)wanted=1.4f;
    else if(sag>0){float lo=0,hi=1.4f;for(unsigned n=0;n<18;++n){const float mid=(lo+hi)*.5f;
        if(depth_for(mid)<sag)lo=mid;else hi=mid;}wanted=(lo+hi)*.5f;}
    const auto old=p;
    p.curvature+=(wanted-p.curvature)*blend;
    if(wanted==0&&p.curvature<.002f)p.curvature=0;
    if(wanted==1.4f&&p.curvature>1.398f)p.curvature=1.4f;
    // In the free bend interval the rigid workspace pose and user scale stay
    // at their entry values. The cylinder alone carries the held edges.
    p.pose=g.start.pose;p.scale=g.start.scale;
    const bool outside_flat=sag<0;
    const bool outside_max=sag>maximum_sag;
    if(!outside_flat&&!outside_max){g.boundary_follow=0;return;}
    // Ease the residual contact fit itself as it acquires authority. Otherwise
    // a pre-existing fixed-chord error becomes a discontinuous rigid target at
    // the very first boundary frame, even though the excess depth starts at 0.
    g.boundary_follow+=(1-g.boundary_follow)*blend;
    const float rigid_blend=blend*g.boundary_follow;
    // Residual depth begins at zero at either limit, independently of the
    // curve smoothing tail. Fit the boundary shape, then ease the rigid pose
    // with the same continuous follow instead of waiting and snapping to it.
    UiPanel boundary=g.start;boundary.curvature=outside_max?1.4f:0.f;
    const auto boundary_mid=[&](const UiPanel& sheet){return sheet.pose.p+ui_rotate(sheet.pose.q,
        (hand_panel_bend(sheet,g.contact[0]*sheet.scale)+hand_panel_bend(sheet,g.contact[1]*sheet.scale))*.5f);};
    const auto old_boundary_mid=boundary_mid(boundary);
    const float boundary_depth=outside_max?maximum_sag:0.f;
    const auto boundary_reference=g.midpoint+g.normal*(boundary_depth-g.sag);
    UiPanel unit=boundary;unit.scale=1;
    const auto ca=hand_panel_bend(unit,g.contact[0]),cb=hand_panel_bend(unit,g.contact[1]);
    const auto from=cb-ca,to=ui_rotate(ui_inverse(p.pose.q),b-a);
    if(ui_dot(ui_unit(from),ui_unit(to))<0){p=old;return;}
    const auto align=ui_from_to(from,to);
    const auto target_q=ui_mul(g.start.pose.q,align);
    const float target_scale=std::clamp(ui_length(to)/std::max(.0001f,ui_length(from)),.2f,2.25f);
    const auto target_p=midpoint-ui_rotate(target_q,(ca+cb)*(.5f*target_scale));
    p.pose.q=ui_blend(old.pose.q,target_q,rigid_blend);
    p.scale=old.scale+(target_scale-old.scale)*rigid_blend;
    p.pose.p=old.pose.p+(target_p-old.pose.p)*rigid_blend;
    boundary.pose=p.pose;boundary.scale=p.scale;
    // Advance only by rigid motion actually consumed this frame. The residual
    // remains represented, so a stationary hand settles and reversal is smooth.
    g.midpoint=boundary_reference+boundary_mid(boundary)-old_boundary_mid;
    g.start=boundary;g.normal=ui_rotate(p.pose.q,{0,0,1});
    g.sag=0;for(const auto& c:g.contact)g.sag+=hand_panel_bend(boundary,{c.x*p.scale,c.y*p.scale,0}).z*.5f;
}
struct UiElement {unsigned panel=0;uint32_t id=0;float x=0,y=0,width=0,height=0;};
struct UiPointer {bool valid=false,panel=false,grabbable=false,physical_near=false;UiVec origin,tip;int panel_id=-1;
};
// Semantic groups remain ordinary per-control presentation offsets on disk.
inline uint32_t hand_ui_element_group(uint32_t id){
    if(id==0x8FEFFA0F||id==0x8FEFFA10)return 0x8FEFFA0F;
    if(id>=0x54534801&&id<=0x54534808)return 0x54534801;
    if(id>=0x8FEFFA0C&&id<=0x8FEFFA0E)return 0x8FEFFA0C;
    if(id>=0x47E97A01&&id<=0x47E97A05)return 0x47E97A01;
    return id;
}
struct UiLayoutSnap {bool x=false,y=false;float dx=0,dy=0;};
bool hand_panel_layout_move(unsigned panel,uint32_t id,float dx,float dy,bool individual=false,UiLayoutSnap* snap=nullptr,UiVec motion={});
bool hand_panel_layout_scale(unsigned panel,uint32_t id,float scale,bool individual=false);
uint32_t hand_panel_element_at(unsigned panel,float x,float y,bool individual=false);
float hand_panel_dock_proximity(unsigned panel,UiPose* preview=nullptr);
inline UiPose hand_panel_inside(UiPose back){
    // 32 mm outside the hand centre to 54 mm inside it. Roll about
    // the finger axis so turning the wrist over keeps the labels upright.
    return {back.p+ui_rotate(back.q,{0,0,-.086f}),ui_mul(back.q,{1,0,0,0})};
}
// Both sides keep their original centre. The local X axis follows the
// fingers. Positive angles turn the normal towards the fingertips.
inline UiPose wrist_panel_angle(UiPose face,unsigned side,int degrees){
    if(degrees)face.q=ui_mul(face.q,ui_euler(0,side?-float(degrees):float(degrees),0));
    return face;
}
inline bool hand_panel_front(UiPose face,UiVec head){
    const auto to_eye=ui_rotate(ui_inverse(face.q),head-face.p);
    return to_eye.z>.26f*ui_length(to_eye);
}
UiPanel hand_panel_authoring_toolbar();
bool hand_panel_ray_visible(unsigned hand);
unsigned hand_panel_ray_hand();
void hand_panel_group_spacing(float delta);
UiPose hand_panel_personal_placement(UiPose panel,UiVec head,UiVec local_center={},UiQuat heading={},float minimum_radius=.45f);
void hand_panel_set_head(UiVec head,UiQuat orientation={});
UiPose hand_panel_room();
bool hand_panel_physical_grip(unsigned hand);
void hand_panel_set_modal(bool active,unsigned panel=~0u);
// LOCAL OpenXR metres only. These records contain presentation transforms,
// never Sims selection, inventory, gameplay or world coordinates.
void hand_panel_publish(const std::array<UiPanel,4>&,const std::vector<UiElement>&,
                        bool mirrored,bool editor_back=false);
// Only seed a workspace on first visibility. Keep vertical offsets in
// metres even if the player is looking down at their hands.
inline UiQuat hand_panel_heading(UiQuat view){
    const auto f=ui_rotate(view,{0,0,-1});
    const auto right=ui_rotate(view,{1,0,0});
    const float yaw=std::hypot(f.x,f.z)>.001f?std::atan2(-f.x,-f.z):std::atan2(-right.z,right.x);
    return ui_axis_rotation({0,1,0},yaw);
}
inline constexpr float lesson_eye_height=-.09161953f,lesson_eye_depth=.67546797f;
inline UiPose hand_panel_lesson_pose(UiPose head,float y=lesson_eye_height,float depth=lesson_eye_depth){
    // Use the viewer's heading at open, never a tilted controller or the
    // azimuth from a previous session. The card stays put while reading.
    return ui_compose({head.p,hand_panel_heading(head.q)},{{0,y,-depth},{}});
}
inline UiPose hand_panel_default_pose(UiPose head,UiPose local){
    return ui_compose({head.p,hand_panel_heading(head.q)},local);
}
// Keep the full household strip inside the common view of both eyes.
// Reserve the lower front for the catalogue and the upper right for tips.
inline UiPose hand_panel_side_start(UiPose head,bool left){
    return hand_panel_default_pose(head,left
        ? UiPose{{-.328345f,-.270430f,-.495020f},{-.164659f,.239934f,.068478f,.954270f}}
        : UiPose{{.35f,-.18f,-.85f},ui_euler(0,-22.38f,0)});
}
inline void hand_panel_catalog_start(UiPanel& p,UiPose frame){
    // Measured pivot, not the midpoint of a transient native draw.
    p.scale=p.dock_scale=.49630165f;
    p.pose=ui_compose(frame,{{0,-.408064f,-.500733f},ui_euler(-28.f,0,0)});
    p.dock=p.pose;
}
// Preserve the measured 0.66643 m radius and the custom scale. Move the
// household strip around the eye, leaving the feet and the keys unobstructed.
inline UiPose hand_panel_studio_footer(){
    return {{0,-.325f,-.581812f},ui_euler(-29.2f,0,0)};
}
// Once per keyboard opening, after restoring both personal placements.
// Project the actual four corners, including the saved scale and tilt.
// Positive angles point down. A change of pitch preserves eye distance.
inline bool hand_panel_typing_gap(UiPanel& moving,const UiPanel& fixed,UiPose head,bool move_keys){
    if(!moving.valid || moving.pinned || moving.owner>=0 || moving.placing || !fixed.valid)return false;
    const auto heading=hand_panel_heading(head.q);
    struct Bounds {float left=2.f,right=-2.f,top=2.f,bottom=-2.f;};
    const auto project=[&](const UiPanel& panel,Bounds& b){
        for(float x:{panel.left,panel.right})for(float y:{panel.bottom,panel.top}){
            const auto corner=ui_rotate(panel.pose.q,{x*panel.scale,y*panel.scale,0});
            const auto v=ui_rotate(ui_inverse(heading),panel.pose.p+corner-head.p);
            if(v.z>=-.05f)return false;
            const auto yaw=std::atan2(v.x,-v.z),pitch=std::atan2(-v.y,-v.z);
            b.left=std::min(b.left,yaw);b.right=std::max(b.right,yaw);
            b.top=std::min(b.top,pitch);b.bottom=std::max(b.bottom,pitch);
        }
        return true;
    };
    Bounds a,b;
    if(!project(moving,a)||!project(fixed,b)||a.right<=b.left||b.right<=a.left)return false;
    const float gap=move_keys?.025f:.010f;
    const float below=b.bottom+gap-a.top,above=b.top-gap-a.bottom;
    if(below<=.00001f || above>=-.00001f)return false;
    const float shift=move_keys && a.bottom+below<1.38f ? below : above;
    const auto tilt=ui_axis_rotation(ui_rotate(heading,{1,0,0}),-shift);
    moving.pose.p=head.p+ui_rotate(tilt,moving.pose.p-head.p);
    moving.pose.q=ui_mul(tilt,moving.pose.q);
    return true;
}
inline bool hand_panel_clear_locked_footer(UiPanel& keys,const UiPanel& bar,UiPose head){
    return bar.pinned && hand_panel_typing_gap(keys,bar,head,true);
}
constexpr unsigned hand_panel_editor_first=12;
constexpr unsigned hand_panel_editor_modal=18;
constexpr unsigned hand_panel_editor_notification=19;
constexpr unsigned hand_panel_keyboard=20;
constexpr unsigned hand_panel_vr_settings=21;
constexpr unsigned hand_panel_queue=22;
constexpr bool hand_panel_back_slot(unsigned id){return id<2 || id==hand_panel_queue;}
constexpr unsigned hand_panel_lesson=23;
constexpr unsigned hand_panel_count=hand_panel_lesson+1;
// Single physical rim grip. Measure translation in tracking metres, independent
// of the world scale, panel size, ray length or the controller's orientation.
struct PanelLatch {
    enum class Action { None, Toggle, Pull };
    uint64_t pressed_at=0, last_sample=0;
    bool timing=false, consumed=false;
    float progress=0;
    struct Sample { uint64_t at; float radius; };
    std::array<Sample,32> history{};
    unsigned count=0,next=0;
    Action update(uint64_t now,bool locked,bool trigger,bool rising,float radius){
        // A tracking discontinuity cannot complete a hold or act as a yank.
        if(count && (now<last_sample || now-last_sample>180)){
            // No velocity across a hitch. For a held, still tracked input
            // pause the clock; do not credit unsampled time or require a new
            // trigger edge for a single slow frame. Lost ownership, tracking
            // and focus independently cancel the gesture in panel_update.
            if(now<last_sample || now-last_sample>=1000){timing=false;progress=0;}
            else if(timing)pressed_at+=now-last_sample;
            count=next=0;
        }
        last_sample=now;
        if(!trigger){timing=false;progress=0;}
        else if(rising&&!consumed){timing=true;pressed_at=now;}
        if(timing){
            progress=std::min(1.f,float(now-pressed_at)/1200.f);
            if(progress>=1.f){
                timing=false;consumed=true;progress=0;
                return Action::Toggle;
            }
        }
        // Require an outward stroke, not wrist rotation, a slow drift, a
        // small flick at the end of a long drift, or the return trip.
        if(locked&&!trigger&&!consumed&&radius>=.09f){
            for(unsigned k=0;k<count;++k){
                const auto dt=now-history[k].at;
                const auto travel=radius-history[k].radius;
                if(dt>0 && dt<=130 && travel>=.080f && travel>=.00075f*dt){
                    consumed=true;
                    return Action::Pull;
                }
            }
        }
        history[next]={now,radius};
        next=(next+1)%unsigned(history.size());
        count=std::min(count+1,unsigned(history.size()));
        return Action::None;
    }
};
float hand_panel_latch_progress(unsigned id);
enum class HandPanelScope { Gameplay, Town, Cas, Entry };
using HandObjectContact = bool(*)(const OpenXRControllerSnapshot&,unsigned);
void hand_panel_update(const OpenXRControllerSnapshot& s,bool world_transaction=false,
                       HandPanelScope scope=HandPanelScope::Gameplay,HandObjectContact contact=nullptr);
void hand_panel_reset_editor_workspace(HandPanelScope scope);
void hand_panel_publish_personal(unsigned slot,const UiPanel& panel,bool reanchor_default=false);
const std::array<UiPanel,hand_panel_count>& hand_panels();
const std::vector<UiElement>& hand_panel_elements();
const std::array<UiPointer,2>& hand_panel_pointers();
// Current unbent panel-local border contact, shared by hover/held feedback.
bool hand_panel_border_contact(unsigned panel,unsigned hand,UiVec& local);
bool hand_panel_blocks_input(unsigned hand);
bool hand_panel_guards_world(unsigned hand);
bool hand_panel_touch_intent(unsigned hand);
bool hand_panel_editing();
void hand_panel_edit_element_xy(float dx,float dy);
bool hand_panel_ray(const UiPanel&,UiPose ray,float& x,float& y,float& distance,float margin=0);
float hand_panel_fade(float current,float facing,float dt,bool force=false);
}

namespace ts3vr {uint32_t hand_panel_take_close();void hand_panel_save_context(const wchar_t* current,const wchar_t* saved,uint32_t sequence,uint32_t session=0);}
