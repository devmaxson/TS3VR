#pragma once
#include "hand_panel_interaction.h"
namespace ts3vr {
// One shared presentation pose feeds the visible mesh, ray and hit tests.
// Action values, timestamps and tracking validity are never synthesized.
struct ControllerPoseFilter {
    OpenXRControllerSnapshot previous{};
    bool valid=false;
    void update(OpenXRControllerSnapshot& s,float dt,unsigned released=0,float elapsed=0){
        const auto raw=s;
        const bool reset=!valid||!s.sample_complete||!s.session_focused||s.reference_space_generation!=previous.reference_space_generation;
        dt=std::clamp(dt,.001f,.05f);
        for(unsigned h=0;h<2;++h)for(unsigned kind=0;kind<2;++kind){
            if(kind&&s.hands[h].grip.position_tracked&&s.hands[h].grip.orientation_tracked)continue;
            auto& p=kind?s.hands[h].aim:s.hands[h].grip;
            const auto& old=kind?previous.hands[h].aim:previous.hands[h].grip;
            if(reset||!p.position_tracked||!p.orientation_tracked||!old.position_tracked||!old.orientation_tracked)continue;
            const auto a=ui_pose(old),b=ui_pose(p);auto q=b.q;
            float dot=a.q.x*q.x+a.q.y*q.y+a.q.z*q.z+a.q.w*q.w;
            if(dot<0){q={-q.x,-q.y,-q.z,-q.w};dot=-dot;}
            // Noise-scale motion remains damped; deliberate displacement opens
            // the same filter rapidly. Position and angular noise have separate
            // physical thresholds, rather than translation disabling aim damping.
            const auto response=[](float error,float quiet,float direct){
                const float t=std::clamp((error-quiet)/(direct-quiet),0.f,1.f);
                return t*t*(3-2*t);
            };
            const float position_intent=response(ui_length(b.p-a.p),.0035f,.035f);
            const float angle=2*std::acos(std::clamp(dot,0.f,1.f));
            const float rotation_intent=response(angle,.020f,.10f);
            // After a throw, avoid alternating zero/large clock ticks and
            // keep Grip and Aim on the same short release response.
            const bool free_stroke=(released&(1u<<h)) && !s.hands[h].trigger_pressed &&
                !s.hands[h].grip_pressed && ui_length(b.p-a.p)<.15f;
            const float step=free_stroke?std::clamp(elapsed,.001f,.05f):dt;
            const float position_blend=1-std::exp(-step/(.080f*(1-position_intent)+(free_stroke?.016f:.006f)*position_intent));
            const float blend=1-std::exp(-step/(.115f*(1-rotation_intent)+.006f*rotation_intent));
            const auto pos=a.p+(b.p-a.p)*position_blend;
            q={a.q.x+(q.x-a.q.x)*blend,a.q.y+(q.y-a.q.y)*blend,a.q.z+(q.z-a.q.z)*blend,a.q.w+(q.w-a.q.w)*blend};
            const float norm=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
            p.position_x=pos.x;p.position_y=pos.y;p.position_z=pos.z;
            p.orientation_x=q.x/norm;p.orientation_y=q.y/norm;p.orientation_z=q.z/norm;p.orientation_w=q.w/norm;
        }
        // Apply exactly the Grip stabilization transform to its reported Aim.
        // Mesh/fingertip and functional ray retain the runtime's rigid relation.
        for(unsigned h=0;h<2;++h){const auto& grip=raw.hands[h].grip;auto& aim=s.hands[h].aim;
            if(!grip.position_tracked||!grip.orientation_tracked||!aim.position_tracked||!aim.orientation_tracked)continue;
            const auto filtered=ui_compose(ui_pose(s.hands[h].grip),ui_relative(ui_pose(grip),ui_pose(raw.hands[h].aim)));
            aim.position_x=filtered.p.x;aim.position_y=filtered.p.y;aim.position_z=filtered.p.z;
            aim.orientation_x=filtered.q.x;aim.orientation_y=filtered.q.y;aim.orientation_z=filtered.q.z;aim.orientation_w=filtered.q.w;
        }
        previous=s;valid=s.sample_complete&&s.session_focused;
    }
};
inline UiQuat world_marker_facing(UiVec marker,UiVec player){
    const auto to=player-marker;
    const float yaw=std::atan2(to.x,to.z)*57.2957795f;
    const float pitch=-std::atan2(to.y,std::max(.0001f,std::hypot(to.x,to.z)))*57.2957795f;
    return ui_euler(pitch,yaw,0);
}
}
