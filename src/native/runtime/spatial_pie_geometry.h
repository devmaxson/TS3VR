#pragma once
#include "hand_panel_interaction.h"

namespace ts3vr {
// Rotation only, around the unchanged Stock-chain anchor. The opening HMD
// yaw and gravity form the dominant, upright base. Limit the additional tilt
// by 25 mm of edge travel at the existing 32-cm selection radius; the active
// hand contributes at most 5 mm of that travel. These are presentation bounds,
// not a new interaction volume or menu rule.
struct SpatialPieFacing {
    float opening_yaw=0,opening_pitch=0,yaw=0,pitch=0,head_gain=.10f;
    UiVec start_hand{};
    bool physical_hand_angles=false; // Pie polish; transient no-interaction opening stays unchanged.
    static float limit(){return std::atan2(.025f,.32f)*57.2957795f;}
    UiVec target(UiVec anchor,UiVec head,UiVec hand)const{
        const auto v=head-anchor;const float horizontal=std::hypot(v.x,v.z);
        float dy=0,dp=0;
        if(ui_length(v)>.08f&&horizontal>.02f){
            dy=std::remainder(std::atan2(v.x,v.z)*57.2957795f-opening_yaw,360.f)*head_gain;
            dp=-std::atan2(v.y,horizontal)*57.2957795f*head_gain;
        }
        const auto local=ui_rotate(ui_inverse(ui_euler(0,opening_yaw,0)),hand-anchor);
        // Angular hand/anchor relationship includes depth. A distant hand
        // cannot tip the instrument like a hand actually using its plane.
        const float span=std::max(.32f,physical_hand_angles?ui_length(local):std::hypot(local.x,local.y));
        const float hand_limit=std::atan2(physical_hand_angles?.008f:.005f,.32f)*57.2957795f;
        dy+=(physical_hand_angles?std::atan2(local.x,span):local.x/span)*hand_limit;
        dp-=(physical_hand_angles?std::atan2(local.y,span):local.y/span)*hand_limit;
        if(physical_hand_angles){
            const auto motion=ui_rotate(ui_inverse(ui_euler(0,opening_yaw,0)),hand-start_hand);
            const float angle=std::min(3.8f,std::hypot(motion.x,motion.y)*26.f);
            const float gain=angle/std::max(.0001f,std::hypot(motion.x,motion.y));
            dy+=motion.x*gain;dp-=motion.y*gain;
        }
        const float length=std::hypot(dy,dp);
        const float gain=length>.00001f?limit()*std::tanh(length/limit())/length:1.f;
        return {dp*gain,dy*gain,0};
    }
    UiQuat begin(UiVec anchor,UiVec head,float base_yaw,UiVec hand){
        start_hand=hand;opening_yaw=base_yaw;opening_pitch=0;
        const auto t=target(anchor,head,hand);yaw=opening_yaw+t.y;pitch=t.x;
        return ui_euler(pitch,yaw,0);
    }
    UiQuat update(UiVec anchor,UiVec head,UiVec hand,float dt){
        const auto t=target(anchor,head,hand);
        const float a=1-std::exp(-std::clamp(dt,0.f,.05f)/(physical_hand_angles?.091f:.28f));
        yaw+=(opening_yaw+t.y-yaw)*a;
        pitch+=(t.x-pitch)*a;
        return ui_euler(pitch,yaw,0);
    }
};
// One plane for native Stock pixels and physical hand displacement. No option
// identity, sector or action is stored in this presentation mapping.
struct SpatialPieInputPlane {
    uint64_t sequence=0;
    UiPose pose{};
    float center_x=0,center_y=0,pixels_x=1,pixels_y=1;
    float stock_x=1,stock_y=1;
    uint64_t stock_identity=0;
    bool visible_regions_only=false;
    unsigned region_count=0;
    struct Region {float left=0,top=0,right=0,bottom=0;};
    std::array<Region,128> regions{};
    float interaction_scale=1.f;
};
// A stick drives the same native pointer as the hand. Submenus only
// accept actual visible regions. No option list or game action is inferred.
inline UiVec spatial_pie_stick(const SpatialPieInputPlane& plane,float x,float y) {
    const auto center=plane.pose.p;
    const float len=std::hypot(x,y);
    if(!std::isfinite(len)||len<.32f||plane.pixels_x<=0||plane.pixels_y<=0||
       plane.stock_x<=0||plane.stock_y<=0)return center;
    x/=len;y/=len;
    float dx=x*100.f,dy=y*100.f;
    if(plane.visible_regions_only){
        float best=.65f;dx=0;dy=0;
        for(unsigned i=0;i<plane.region_count && i<plane.regions.size();++i){
            const auto& r=plane.regions[i];
            const float a=(r.left+r.right)*.5f-plane.center_x*plane.stock_x;
            const float b=plane.center_y*plane.stock_y-(r.top+r.bottom)*.5f;
            const float distance=std::hypot(a,b);
            if(distance<30.f)continue;
            const float score=(x*a+y*b)/distance;
            if(score>best){best=score;dx=a;dy=b;}
        }
    }
    return center+ui_rotate(plane.pose.q,{dx/(plane.pixels_x*plane.stock_x),dy/(plane.pixels_y*plane.stock_y),0});
}
// Exact intersection of the tracked ray and the same displayed plane.
// Keep ownership while pointing off the menu; Stock receives its neutral
// centre for invalid contact and still owns the eventual release.
inline bool spatial_pie_ray_contact(const SpatialPieInputPlane& plane,const UiPose& aim,float reach,UiVec& point){
    const auto normal=ui_rotate(plane.pose.q,{0,0,1});
    const auto forward=ui_rotate(aim.q,{0,0,-1});
    const float den=ui_dot(forward,normal);
    if(!(den<-.02f))return false;
    const float distance=ui_dot(plane.pose.p-aim.p,normal)/den;
    if(!(distance>0 && distance<=reach))return false;
    point=aim.p+forward*distance;
    return std::isfinite(ui_length(point));
}
inline UiVec spatial_pie_pointer(const SpatialPieInputPlane& plane,UiVec hand){
    const auto p=ui_rotate(ui_inverse(plane.pose.q),hand-plane.pose.p);
    UiVec pointer{plane.center_x+p.x*plane.pixels_x,plane.center_y-p.y*plane.pixels_y,0};
    return pointer;
}
// Clip a real hand/plane intersection segment to the unchanged Stock option.
// This is contact geometry, not a radius around the controller or the option.
inline bool spatial_pie_clip_contact(const SpatialPieInputPlane& plane,UiVec a,UiVec b,UiVec& hit){
    const float ax=(plane.center_x+a.x*plane.pixels_x)*plane.stock_x;
    const float ay=(plane.center_y-a.y*plane.pixels_y)*plane.stock_y;
    const float bx=(plane.center_x+b.x*plane.pixels_x)*plane.stock_x;
    const float by=(plane.center_y-b.y*plane.pixels_y)*plane.stock_y;
    for(unsigned i=0;i<plane.region_count;++i){const auto& r=plane.regions[i];float lo=0,hi=1;
        const auto clip=[&](float x,float d,float min,float max){
            if(std::abs(d)<1e-7f)return x>=min&&x<=max;
            float l=(min-x)/d,h=(max-x)/d;if(l>h)std::swap(l,h);lo=std::max(lo,l);hi=std::min(hi,h);return lo<=hi;};
        if(clip(ax,bx-ax,r.left,r.right)&&clip(ay,by-ay,r.top,r.bottom)){
            hit=a+(b-a)*((lo+hi)*.5f);return true;}
    }return false;
}
inline bool spatial_pie_triangle_contact(const SpatialPieInputPlane& plane,const std::array<UiVec,3>& triangle,UiVec& hit){
    UiVec cuts[6]{};unsigned n=0;
    for(unsigned i=0;i<3;++i){const auto a=triangle[i],b=triangle[(i+1)%3];
        if(std::abs(a.z)<1e-7f)cuts[n++]=a;
        if((a.z<0&&b.z>0)||(a.z>0&&b.z<0))cuts[n++]=a+(b-a)*(-a.z/(b.z-a.z));
    }
    if(n==1)return spatial_pie_clip_contact(plane,cuts[0],cuts[0],hit);
    for(unsigned i=1;i<n;++i)if(spatial_pie_clip_contact(plane,cuts[0],cuts[i],hit))return true;
    return false;
}
// A projection is not contact with an infinite plane. Keep a finite physical
// interaction volume, independently of the Stock radial menu's unbounded rays.
inline bool spatial_pie_contains(const SpatialPieInputPlane& plane,UiVec hand){
    const auto p=ui_rotate(ui_inverse(plane.pose.q),hand-plane.pose.p);
    if(!std::isfinite(ui_length(p))||std::abs(p.z)>=.24f||std::hypot(p.x,p.y)>=.32f*plane.interaction_scale)return false;
    if(!plane.visible_regions_only)return true;
    const auto xy=spatial_pie_pointer(plane,hand);
    const float x=xy.x*plane.stock_x,y=xy.y*plane.stock_y;
    for(unsigned i=0;i<plane.region_count;++i){const auto& r=plane.regions[i];
        if(x>=r.left&&x<=r.right&&y>=r.top&&y<=r.bottom)return true;}
    return false;
}
}
