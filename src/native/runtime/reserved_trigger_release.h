#pragma once
#include "controller_interaction.h"
#include "openxr_session.h"

namespace ts3vr {
// God reservation currently suppresses the adapter's tracking/pointer fields.
// Observe an ACTUAL physical Trigger-up separately; never interpret the
// suppressed trigger=false as release. This emits no edge, input or action.
inline unsigned observe_god_reserved_trigger_release(ControllerInteractionState& state,
        const OpenXRControllerSnapshot& raw,bool god_reserved,bool input_window_ready,bool reference_changed){
    if(!god_reserved||!input_window_ready||reference_changed||!state.generation_initialized||
       state.reference_space_generation!=raw.reference_space_generation||
       !raw.action_system_available||!raw.sync_succeeded||!raw.sample_complete||!raw.session_focused)return 0;
    unsigned observed=0;
    for(unsigned index=0;index<2;++index){
        const auto& h=raw.hands[index];const auto& a=h.aim;const auto& g=h.grip;
        if(!h.active||!h.trigger_active||h.trigger_pressed||!a.action_active||!g.action_active||
           !a.position_valid||!a.orientation_valid||!a.position_tracked||!a.orientation_tracked||
           !g.position_valid||!g.orientation_valid||!g.position_tracked||!g.orientation_tracked)continue;
        if(state.trigger_requires_release[index])observed|=1u<<index;
        state.trigger_requires_release[index]=false;
    }
    return observed;
}
}
