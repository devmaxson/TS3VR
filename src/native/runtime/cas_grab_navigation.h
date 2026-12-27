#pragma once

#include "hand_panel_interaction.h"

namespace ts3vr {

struct CasGrabNavigation {
    UiVec offset{};
    int owner = -1;
    int second = -1;
    uint64_t generation = UINT64_MAX;
    std::array<bool, 2> released{};
    UiVec previous_position{};
    float previous_span=0.f;

    void cancel() {
        owner = second = -1;
        released = {};
    }

    void update(const OpenXRControllerSnapshot& sample,
                const std::array<bool, 2>& blocked, bool allowed) {
        if (generation != sample.reference_space_generation) {
            *this = {};
            generation = sample.reference_space_generation;
        }
        if (!allowed || !sample.sample_complete || !sample.session_focused) {
            cancel();
            return;
        }
        std::array<UiVec,2> positions{};
        std::array<bool,2> pressed{},fresh{};
        for(unsigned i=0;i<2;++i){
            const auto& hand=sample.hands[i];
            const auto& grip=hand.grip;
            positions[i]=ui_pose(grip).p;
            const bool tracked=hand.active&&hand.grip_active&&grip.action_active&&
                grip.position_valid&&grip.position_tracked&&std::isfinite(ui_dot(positions[i],positions[i]));
            pressed[i]=tracked&&!blocked[i]&&hand.grip_pressed;
            fresh[i]=pressed[i]&&released[i];
            released[i]=tracked&&!blocked[i]&&!hand.grip_pressed;
        }
        const int oldOwner=owner,oldSecond=second;
        if(second>=0&&!pressed[second])second=-1;
        if(owner>=0&&!pressed[owner]){owner=second;second=-1;}
        for(unsigned i=0;i<2;++i){
            if(!fresh[i])continue;
            if(owner<0)owner=int(i);
            else if(owner!=int(i)&&second<0)second=int(i);
        }
        if(owner<0)return;
        const UiVec center=second>=0?(positions[owner]+positions[second])*.5f:positions[owner];
        const float span=second>=0?ui_length(positions[owner]-positions[second]):0.f;
        if(owner!=oldOwner||second!=oldSecond){
            previous_position=center;previous_span=span;
            return;
        }
        const auto delta=previous_position-center;
        const float zoom=second>=0&&span>.08f&&previous_span>.08f?previous_span-span:0.f;
        previous_position=center;previous_span=span;
        if(ui_length(delta)>.45f||std::abs(zoom)>.45f){
            cancel();return;
        }
        // A two-hand grasp translates by its midpoint and dollies by its
        // change in span. Acquiring or releasing the second hand is neutral.
        offset=offset+delta+UiVec{0,0,zoom};
        offset.x=std::clamp(offset.x,-.65f,.65f);
        offset.y=std::clamp(offset.y,-.45f,.45f);
        offset.z=std::clamp(offset.z,-.95f,.75f);
    }
};

}  // namespace ts3vr
