#pragma once
#include "hand_panel_interaction.h"
namespace ts3vr {
// Presentation only. Both Stick and Grip use the current hands, never controller
// wrist rotation or the world-manipulation anchor. Degenerate spans retain basis.
struct ScaleHudPose {
    UiVec anchor{},center{},right{1,0,0},up{0,.5f,-.866f};
    bool valid=false;uint64_t sequence=~0ull,generation=~0ull;
    static float dot(UiVec a,UiVec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static UiVec cross(UiVec a,UiVec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
    static UiVec norm(UiVec a){return a*(1/std::max(.00001f,ui_length(a)));}
    void update(const OpenXRControllerSnapshot& s,UiVec head,float /*dt*/){
        if(sequence==s.sequence)return;sequence=s.sequence;
        if(generation!=s.reference_space_generation){generation=s.reference_space_generation;valid=false;}
        for(const auto& h:s.hands)if(!h.grip.action_active||!h.grip.position_tracked){valid=false;return;}
        const auto a=ui_pose(s.hands[0].grip).p,b=ui_pose(s.hands[1].grip).p,mid=(a+b)*.5f;
        // Hand span is the primary axis. The eye may turn the reading surface
        // around that axis, but cannot billboard it back horizontally.
        auto x=b-a;x.y=0;
        const float span=ui_length(x);
        anchor=mid;
        // The container is at the midpoint. Its visible canvas is offset
        // in the hand plane and along the projected viewing direction.
        // Preserve the last basis only if LookRotation is singular.
        if(span>.00001f || !valid){
            auto toward=head-mid;
            if(span>.00001f)right=x*(1.f/span);
            else if(std::hypot(toward.x,toward.z)>.00001f)
                right=norm({toward.z,0,-toward.x});
            const auto back=cross(right,{0,1,0});
            const auto y=UiVec{0,1,0}*dot(toward,back)-back*toward.y;
            if(ui_length(y)>.00001f)up=norm(y);
            else up={0,1,0};
        }
        center=anchor+up*.100f-cross(right,up)*.050f;
        valid=true;
    }
};

// One presentation state per stereo pair. World motion and stick detents
// keep their own scale curve. Only the displayed fraction is linear.
struct ScaleHudDisplay {
    uint64_t frame=~uint64_t{0},last_ms=0,stick_until=0,previous_intent=0;
    float alpha=0,warning=0,fraction=0,dt=0;
    bool held=false;
    float symbol_scale() const { return .25f+.75f*fraction; }
    // Keep TS3VR's narrow plumbob in its own local aspect ratio. The
    // reference UI scales its entire icon uniformly from 25 to 100%.
    UiVec diamond_radii() const {
        return UiVec{.0216f,.054f,0}*symbol_scale();
    }
    float handle_offset() const { return .196f-.152f*fraction; }

    void advance(uint64_t pair,uint64_t now,uint64_t intent,bool two,float scale,float near_limit,float far_limit){
        if(frame==pair)return;
        frame=pair;
        dt=last_ms&&now>=last_ms?float(now-last_ms)*.001f:.016f;
        last_ms=now;
        if(!two && !held && previous_intent!=intent)stick_until=now+1000;
        if(two)stick_until=0;
        previous_intent=intent;
        held=two;
        const bool show=two||now<stick_until;
        alpha=std::clamp(alpha+(show?4.f:-4.f)*dt,0.f,1.f);
        fraction=far_limit>near_limit?std::clamp((scale-near_limit)/(far_limit-near_limit),0.f,1.f):.5f;
        const float edge=std::min(fraction,1-fraction);
        // An invisible previous endpoint must not tint a fresh stick step.
        warning=alpha>0 ? std::max(warning-dt,std::max(0.f,1-edge/.025f)) : 0.f;
    }
};
}
