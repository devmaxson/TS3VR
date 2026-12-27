#include "../src/native/runtime/controller_interaction.h"
#include "../src/native/runtime/frontend_ray_hand.h"
#include "../src/native/runtime/placement_rotation_gesture.h"
#include "../src/native/runtime/reserved_trigger_release.h"

#include "../src/native/runtime/sim_grip_motion.h"

#include <cmath>
#include <iostream>
#include <type_traits>

namespace {

using namespace ts3vr;

int g_failures = 0;

#define CHECK(expression)                                                           \
    do {                                                                            \
        if (!(expression)) {                                                        \
            std::cerr << __FILE__ << ':' << __LINE__ << ": check failed: "         \
                      << #expression << '\n';                                      \
            ++g_failures;                                                          \
        }                                                                           \
    } while (false)

void test_sim_contact_and_throw() {
    CHECK(sim_grip_distance({0,.42f,0}) == 0);
    CHECK(sim_grip_distance({0,-.39f,0}) == 0);
    CHECK(sim_grip_distance({.6f,0,0}) > .55f);
    CHECK(sim_grip_distance({0,1.1f,0}) > .6f);
    for (float scale : {1.f, 7.746f, 65.f}) {
        SimGripMotion motion;
        for (unsigned i=0; i<=6; ++i) motion.sample({scale*.044f*i,0,0}, i*20, false);
        const auto delta = motion.release(scale);
        CHECK(delta.x > 0 && delta.x <= 14.001f);
        CHECK(delta.y == 0 && delta.z == 0);
        motion.sample({90,0,0}, 140, true);
        motion.sample({90,0,0}, 160, false);
        CHECK(ui_length(motion.release(scale)) == 0);
    }
    for (auto velocity : {UiVec{.5f,0,0}, UiVec{0,-2,0}, UiVec{30,0,0}}) {
        SimGripMotion motion;
        for (unsigned i=0; i<=6; ++i) motion.sample(velocity * (i*.02f), i*20, false);
        CHECK(ui_length(motion.release(1)) == 0);
    }
    SimGripMotion slow;
    for (unsigned i=0; i<=10; ++i) slow.sample({.05f*std::min(i,4u),0,0}, i*20, false);
    CHECK(ui_length(slow.release(1)) == 0);
    slow.sample({3,0,0}, 350, false);
    CHECK(ui_length(slow.release(1)) == 0);
}

ControllerInteractionFrameInput valid_frame() {
    ControllerInteractionFrameInput input{};
    input.session_focused = true;
    input.sample_complete = true;
    input.reference_space_generation = 1;
    for (ControllerHandInteractionInput& hand : input.hands) {
        hand.active = true;
        hand.tracking_valid = true;
        hand.pointer_valid = true;
        hand.trigger.active = true;
        hand.grip.active = true;
        hand.secondary.active = true;
        hand.back.active = true;
    }
    return input;
}

void arm_triggers(
    ControllerInteractionState& state,
    ControllerInteractionFrameInput& input,
    const ControllerInteractionConfig& config) {
    controller_interaction_update(&state, input, config);
}

void test_left_and_right_are_equal_owners() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    for (uint32_t owner_index = 0; owner_index < 2; ++owner_index) {
        ControllerInteractionState state{};
        controller_interaction_reset(&state);
        ControllerInteractionFrameInput input = valid_frame();
        arm_triggers(state, input, config);

        input.hands[owner_index].pointer_x = 20.0f;
        input.hands[owner_index].pointer_y = 40.0f;
        input.hands[owner_index].trigger.pressed = true;
        const ControllerInteractionFrameOutput output =
            controller_interaction_update(&state, input, config);
        CHECK(output.interaction_active);
        CHECK(output.owner == static_cast<ControllerHand>(owner_index));
        CHECK(output.hands[owner_index].primary_transition ==
              ControllerPrimaryTransition::Begin);
        CHECK(output.press_origin_x == 20.0f);
        CHECK(output.press_origin_y == 40.0f);
    }
}

void test_actual_trigger_release_during_god_reservation(){
    const auto config=controller_interaction_default_config();
    for(unsigned owner=0;owner<2;++owner){
        ControllerInteractionState state{};controller_interaction_reset(&state);
        auto input=valid_frame();arm_triggers(state,input,config);
        input.hands[owner].tracking_valid=false;input.hands[owner].pointer_valid=false;
        controller_interaction_update(&state,input,config);
        CHECK(state.trigger_requires_release[owner]);
        OpenXRControllerSnapshot raw;raw.reference_space_generation=1;
        raw.action_system_available=raw.sync_succeeded=raw.sample_complete=raw.session_focused=true;
        auto& hand=raw.hands[owner];hand.active=hand.trigger_active=true;
        for(auto* pose:{&hand.aim,&hand.grip})pose->action_active=pose->position_valid=pose->orientation_valid=pose->position_tracked=pose->orientation_tracked=true;
        hand.grip_pressed=true; // God really owns the hand; Trigger is genuinely up.
        const auto denied=[&](OpenXRControllerSnapshot sample,bool reserved=true,bool window=true,bool reference=false){
            auto checked=state;CHECK(observe_god_reserved_trigger_release(checked,sample,reserved,window,reference)==0);
            CHECK(checked.trigger_requires_release[owner]);
        };
        auto invalid=raw;invalid.hands[owner].trigger_pressed=true;denied(invalid); // Filtered false is not a release.
        invalid=raw;invalid.hands[owner].aim.position_tracked=false;denied(invalid);
        invalid=raw;invalid.hands[owner].grip.orientation_valid=false;denied(invalid);
        invalid=raw;invalid.hands[owner].trigger_active=false;denied(invalid);
        invalid=raw;invalid.sync_succeeded=false;denied(invalid);
        invalid=raw;invalid.session_focused=false;denied(invalid);
        invalid=raw;invalid.sample_complete=false;denied(invalid);
        invalid=raw;invalid.reference_space_generation=2;denied(invalid);
        denied(raw,false);denied(raw,true,false);denied(raw,true,true,true);
        const auto previous=state;
        CHECK(observe_god_reserved_trigger_release(state,raw,true,true,false)==(1u<<owner));
        CHECK(!state.trigger_requires_release[owner]&&!state.interaction_active);
        CHECK(state.previous_trigger[owner]==previous.previous_trigger[owner]);
        CHECK(state.grip_requires_release[owner]==previous.grip_requires_release[owner]);
        CHECK(state.secondary_requires_release[owner]==previous.secondary_requires_release[owner]);
        CHECK(state.back_requires_release[owner]==previous.back_requires_release[owner]);
        input=valid_frame();input.hands[owner].trigger.pressed=true;
        const auto output=controller_interaction_update(&state,input,config);
        CHECK(output.interaction_active&&output.owner==static_cast<ControllerHand>(owner));
        CHECK(output.hands[owner].primary_transition==ControllerPrimaryTransition::Begin);
    }
}

void test_initial_held_trigger_requires_release_then_press() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    ControllerInteractionFrameInput input = valid_frame();
    input.hands[0].trigger.pressed = true;

    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(!output.interaction_active);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::None);

    input.hands[0].trigger.pressed = false;
    controller_interaction_update(&state, input, config);
    input.hands[0].trigger.pressed = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.interaction_active);
    CHECK(output.owner == ControllerHand::Left);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Begin);
}

void test_release_in_deadzone_cancels() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    controller_interaction_reset(&state);
    ControllerInteractionFrameInput input = valid_frame();
    arm_triggers(state, input, config);

    input.hands[0].pointer_x = 100.0f;
    input.hands[0].pointer_y = 100.0f;
    input.hands[0].trigger.pressed = true;
    controller_interaction_update(&state, input, config);
    input.hands[0].pointer_x = 120.0f;
    input.hands[0].trigger.pressed = false;
    const ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(!output.interaction_active);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Cancel);
    CHECK(output.hands[0].cancel_reason == ControllerCancelReason::ReleasedInDeadzone);
    CHECK(output.committed_sector == -1);
}

void test_return_to_deadzone_before_release_cancels() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    controller_interaction_reset(&state);
    ControllerInteractionFrameInput input = valid_frame();
    arm_triggers(state, input, config);

    input.hands[0].trigger.pressed = true;
    controller_interaction_update(&state, input, config);
    input.hands[0].pointer_x = 50.0f;
    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(output.selected_sector == 0);

    input.hands[0].pointer_x = 0.0f;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.selected_sector == -1);
    input.hands[0].trigger.pressed = false;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Cancel);
    CHECK(output.hands[0].cancel_reason == ControllerCancelReason::ReleasedInDeadzone);
}

void test_direction_commit_and_unbounded_travel() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    controller_interaction_reset(&state);
    ControllerInteractionFrameInput input = valid_frame();
    arm_triggers(state, input, config);

    input.hands[1].trigger.pressed = true;
    controller_interaction_update(&state, input, config);
    input.hands[1].pointer_x = 31.0f;
    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(output.selected_sector == 0);
    CHECK(output.hands[1].primary_transition == ControllerPrimaryTransition::Hold);

    input.hands[1].pointer_x = 100000.0f;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.selected_sector == 0);

    input.hands[1].trigger.pressed = false;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.hands[1].primary_transition == ControllerPrimaryTransition::Commit);
    CHECK(output.committed_sector == 0);
    CHECK(output.direction_x == 100000.0f);
    CHECK(output.direction_y == 0.0f);
    CHECK(output.selected_sector == 0);
    CHECK(!output.interaction_active);
}

void test_normalized_pointer_saturates_without_outer_boundary() {
    float pointer_x = -1.0f;
    float pointer_y = -1.0f;
    CHECK(controller_interaction_map_normalized_pointer(
        -1000.0f, 1000.0f, 1920.0f, 1080.0f, &pointer_x, &pointer_y));
    CHECK(pointer_x == 0.0f);
    CHECK(pointer_y == 1079.0f);

    CHECK(controller_interaction_map_normalized_pointer(
        1000.0f, -1000.0f, 1920.0f, 1080.0f, &pointer_x, &pointer_y));
    CHECK(pointer_x == 1919.0f);
    CHECK(pointer_y == 0.0f);

    CHECK(!controller_interaction_map_normalized_pointer(
        std::nanf(""), 0.5f, 1920.0f, 1080.0f, &pointer_x, &pointer_y));
    // B5 Stock target pixels are normalized before mapping to the actual
    // Win32 client. The 1080-high render target can be presented in a
    // 1032-high window; clamping the raw Stock Y would hit the wrong control.
    CHECK(controller_interaction_map_normalized_pointer(
        347.0f/1920.0f,1059.5f/1080.0f,1920.0f,1032.0f,&pointer_x,&pointer_y));
    CHECK(pointer_y>1011.0f && pointer_y<1013.0f);
    CHECK(pointer_x>346.0f && pointer_x<348.0f);
}

void test_busy_hand_cannot_steal_or_inherit_hold() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    controller_interaction_reset(&state);
    ControllerInteractionFrameInput input = valid_frame();
    arm_triggers(state, input, config);

    input.hands[0].trigger.pressed = true;
    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(output.owner == ControllerHand::Left);

    input.hands[1].trigger.pressed = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.owner == ControllerHand::Left);
    CHECK(output.hands[1].primary_transition == ControllerPrimaryTransition::BusyIgnored);

    input.hands[0].trigger.pressed = false;
    output = controller_interaction_update(&state, input, config);
    CHECK(!output.interaction_active);

    output = controller_interaction_update(&state, input, config);
    CHECK(!output.interaction_active);
    CHECK(output.owner == ControllerHand::None);

    input.hands[1].trigger.pressed = false;
    controller_interaction_update(&state, input, config);
    input.hands[1].trigger.pressed = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.interaction_active);
    CHECK(output.owner == ControllerHand::Right);
}

void test_tracking_loss_cancels_and_requires_new_edge() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    controller_interaction_reset(&state);
    ControllerInteractionFrameInput input = valid_frame();
    arm_triggers(state, input, config);
    input.hands[0].trigger.pressed = true;
    controller_interaction_update(&state, input, config);

    input.hands[0].tracking_valid = false;
    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Cancel);
    CHECK(output.hands[0].cancel_reason == ControllerCancelReason::TrackingLost);
    CHECK(!output.interaction_active);

    input.hands[0].tracking_valid = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(!output.interaction_active);
    input.hands[0].trigger.pressed = false;
    controller_interaction_update(&state, input, config);
    input.hands[0].trigger.pressed = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Begin);
}

void test_focus_and_generation_loss_cancel() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    for (int case_index = 0; case_index < 2; ++case_index) {
        ControllerInteractionState state{};
        controller_interaction_reset(&state);
        ControllerInteractionFrameInput input = valid_frame();
        arm_triggers(state, input, config);
        input.hands[1].trigger.pressed = true;
        controller_interaction_update(&state, input, config);

        if (case_index == 0) {
            input.session_focused = false;
        } else {
            ++input.reference_space_generation;
        }
        const ControllerInteractionFrameOutput output =
            controller_interaction_update(&state, input, config);
        CHECK(output.hands[1].primary_transition == ControllerPrimaryTransition::Cancel);
        CHECK(output.hands[1].cancel_reason ==
              (case_index == 0 ? ControllerCancelReason::SessionNotFocused
                               : ControllerCancelReason::ReferenceSpaceChanged));
        CHECK(!output.interaction_active);
    }
}

void test_primary_sample_pointer_and_action_loss_cancel_and_rearm() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    for (int loss_case = 0; loss_case < 3; ++loss_case) {
        ControllerInteractionState state{};
        controller_interaction_reset(&state);
        ControllerInteractionFrameInput input = valid_frame();
        arm_triggers(state, input, config);
        input.hands[0].trigger.pressed = true;
        controller_interaction_update(&state, input, config);

        if (loss_case == 0) {
            input.sample_complete = false;
        } else if (loss_case == 1) {
            input.hands[0].pointer_valid = false;
        } else {
            input.hands[0].trigger.active = false;
        }
        ControllerInteractionFrameOutput output =
            controller_interaction_update(&state, input, config);
        CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Cancel);
        const ControllerCancelReason expected = loss_case == 0
            ? ControllerCancelReason::SampleIncomplete
            : (loss_case == 1 ? ControllerCancelReason::PointerLost
                              : ControllerCancelReason::ActionLost);
        CHECK(output.hands[0].cancel_reason == expected);
        CHECK(!output.interaction_active);

        input.sample_complete = true;
        input.hands[0].pointer_valid = true;
        input.hands[0].trigger.active = true;
        output = controller_interaction_update(&state, input, config);
        CHECK(!output.interaction_active);
        CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::None);

        input.hands[0].trigger.pressed = false;
        controller_interaction_update(&state, input, config);
        input.hands[0].trigger.pressed = true;
        output = controller_interaction_update(&state, input, config);
        CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Begin);
    }
}

void test_inactive_focus_sample_cannot_rearm_a_held_trigger() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    controller_interaction_reset(&state);
    ControllerInteractionFrameInput input = valid_frame();
    arm_triggers(state, input, config);

    input.hands[0].trigger.pressed = true;
    controller_interaction_update(&state, input, config);

    input.session_focused = false;
    input.hands[0].trigger.active = false;
    input.hands[0].trigger.pressed = false;
    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Cancel);

    input.session_focused = true;
    input.hands[0].trigger.active = true;
    input.hands[0].trigger.pressed = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(!output.interaction_active);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::None);

    input.hands[0].trigger.pressed = false;
    controller_interaction_update(&state, input, config);
    input.hands[0].trigger.pressed = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].primary_transition == ControllerPrimaryTransition::Begin);
}

void test_sector_hysteresis() {
    ControllerInteractionConfig config = controller_interaction_default_config();
    config.sector_hysteresis = 0.05f;
    const float degrees_to_radians = 3.14159265358979323846f / 180.0f;
    const auto sector_at_degrees = [&](float degrees, int32_t previous) {
        const float angle = degrees * degrees_to_radians;
        return controller_interaction_select_sector(
            100.0f * std::cos(angle), 100.0f * std::sin(angle), previous, config);
    };
    CHECK(sector_at_degrees(14.0f, -1) == 0);
    CHECK(sector_at_degrees(16.0f, 0) == 0);
    CHECK(sector_at_degrees(30.0f, 0) == 1);
}

void test_non_primary_actions_are_semantic_only() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    controller_interaction_reset(&state);
    ControllerInteractionFrameInput input = valid_frame();
    arm_triggers(state, input, config);

    input.hands[0].grip.pressed = true;
    input.hands[0].secondary.pressed = true;
    input.hands[1].back.pressed = true;
    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].grip.pressed);
    CHECK(output.hands[0].secondary.pressed);
    CHECK(output.hands[1].back.pressed);
    CHECK(!output.interaction_active);
    CHECK(output.owner == ControllerHand::None);

    input.hands[0].grip.pressed = false;
    input.hands[0].secondary.pressed = false;
    input.hands[1].back.pressed = false;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].grip.released);
    CHECK(output.hands[0].secondary.released);
    CHECK(output.hands[1].back.released);
    CHECK(!output.interaction_active);
}

void test_non_primary_actions_require_initial_release() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    ControllerInteractionState state{};
    ControllerInteractionFrameInput input = valid_frame();
    input.hands[0].grip.pressed = true;
    input.hands[0].secondary.pressed = true;
    input.hands[0].back.pressed = true;

    ControllerInteractionFrameOutput output =
        controller_interaction_update(&state, input, config);
    CHECK(!output.hands[0].grip.pressed);
    CHECK(!output.hands[0].secondary.pressed);
    CHECK(!output.hands[0].back.pressed);

    input.hands[0].grip.pressed = false;
    input.hands[0].secondary.pressed = false;
    input.hands[0].back.pressed = false;
    controller_interaction_update(&state, input, config);
    input.hands[0].grip.pressed = true;
    input.hands[0].secondary.pressed = true;
    input.hands[0].back.pressed = true;
    output = controller_interaction_update(&state, input, config);
    CHECK(output.hands[0].grip.pressed);
    CHECK(output.hands[0].secondary.pressed);
    CHECK(output.hands[0].back.pressed);
}

void test_non_primary_actions_do_not_reedge_after_global_loss() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    for (int loss_case = 0; loss_case < 3; ++loss_case) {
        ControllerInteractionState state{};
        controller_interaction_reset(&state);
        ControllerInteractionFrameInput input = valid_frame();
        controller_interaction_update(&state, input, config);
        input.hands[1].grip.pressed = true;
        input.hands[1].secondary.pressed = true;
        input.hands[1].back.pressed = true;
        ControllerInteractionFrameOutput output =
            controller_interaction_update(&state, input, config);
        CHECK(output.hands[1].grip.pressed);
        CHECK(output.hands[1].secondary.pressed);
        CHECK(output.hands[1].back.pressed);

        if (loss_case == 0) {
            input.session_focused = false;
        } else if (loss_case == 1) {
            input.sample_complete = false;
        } else {
            ++input.reference_space_generation;
        }
        controller_interaction_update(&state, input, config);

        input.session_focused = true;
        input.sample_complete = true;
        output = controller_interaction_update(&state, input, config);
        CHECK(!output.hands[1].grip.pressed);
        CHECK(!output.hands[1].secondary.pressed);
        CHECK(!output.hands[1].back.pressed);

        input.hands[1].grip.pressed = false;
        input.hands[1].secondary.pressed = false;
        input.hands[1].back.pressed = false;
        controller_interaction_update(&state, input, config);
        input.hands[1].grip.pressed = true;
        input.hands[1].secondary.pressed = true;
        input.hands[1].back.pressed = true;
        output = controller_interaction_update(&state, input, config);
        CHECK(output.hands[1].grip.pressed);
        CHECK(output.hands[1].secondary.pressed);
        CHECK(output.hands[1].back.pressed);
    }
}

void test_non_primary_actions_do_not_reedge_after_hand_or_action_loss() {
    const ControllerInteractionConfig config = controller_interaction_default_config();
    for (int loss_case = 0; loss_case < 2; ++loss_case) {
        ControllerInteractionState state{};
        controller_interaction_reset(&state);
        ControllerInteractionFrameInput input = valid_frame();
        controller_interaction_update(&state, input, config);
        input.hands[0].grip.pressed = true;
        input.hands[0].secondary.pressed = true;
        input.hands[0].back.pressed = true;
        controller_interaction_update(&state, input, config);

        if (loss_case == 0) {
            input.hands[0].tracking_valid = false;
        } else {
            input.hands[0].grip.active = false;
            input.hands[0].secondary.active = false;
            input.hands[0].back.active = false;
        }
        input.hands[0].grip.pressed = false;
        input.hands[0].secondary.pressed = false;
        input.hands[0].back.pressed = false;
        controller_interaction_update(&state, input, config);

        input.hands[0].tracking_valid = true;
        input.hands[0].grip.active = true;
        input.hands[0].secondary.active = true;
        input.hands[0].back.active = true;
        input.hands[0].grip.pressed = true;
        input.hands[0].secondary.pressed = true;
        input.hands[0].back.pressed = true;
        ControllerInteractionFrameOutput output =
            controller_interaction_update(&state, input, config);
        CHECK(!output.hands[0].grip.pressed);
        CHECK(!output.hands[0].secondary.pressed);
        CHECK(!output.hands[0].back.pressed);

        input.hands[0].grip.pressed = false;
        input.hands[0].secondary.pressed = false;
        input.hands[0].back.pressed = false;
        controller_interaction_update(&state, input, config);
        input.hands[0].grip.pressed = true;
        input.hands[0].secondary.pressed = true;
        input.hands[0].back.pressed = true;
        output = controller_interaction_update(&state, input, config);
        CHECK(output.hands[0].grip.pressed);
        CHECK(output.hands[0].secondary.pressed);
        CHECK(output.hands[0].back.pressed);
    }
}

void test_pause_gesture_is_deliberate_one_shot_and_rearms() {
    PauseGestureState state{};
    const PauseGestureConfig config = pause_gesture_default_config();
    PauseGestureFrameInput input{};
    input.session_focused = true;
    input.sample_complete = true;
    input.reference_space_generation = 1;
    for (auto& hand : input.hands) {
        hand.valid = true;
        hand.grip_active = true;
    }
    pause_gesture_update(&state, input, config); // observes initial release

    input.hands[1].grip_pressed = true;
    input.hands[1].height_above_head = config.minimum_height_above_head - 0.01f;
    input.now_ms = 100;
    CHECK(pause_gesture_update(&state, input, config).transition ==
          PauseGestureTransition::None);
    input.hands[1].height_above_head = config.minimum_height_above_head + 0.01f;
    CHECK(pause_gesture_update(&state, input, config).transition ==
          PauseGestureTransition::None);
    input.now_ms += config.minimum_hold_ms - 1;
    CHECK(pause_gesture_update(&state, input, config).transition ==
          PauseGestureTransition::None);
    ++input.now_ms;
    const auto toggle = pause_gesture_update(&state, input, config);
    CHECK(toggle.transition == PauseGestureTransition::Toggle);
    CHECK(toggle.hand == ControllerHand::Right);
    input.now_ms += 1000;
    CHECK(pause_gesture_update(&state, input, config).transition ==
          PauseGestureTransition::None);
    input.hands[1].grip_pressed = false;
    pause_gesture_update(&state, input, config);
    input.hands[1].grip_pressed = true;
    input.now_ms += 1;
    pause_gesture_update(&state, input, config);
    input.now_ms += config.minimum_hold_ms;
    CHECK(pause_gesture_update(&state, input, config).transition ==
          PauseGestureTransition::Toggle);
}

void test_pause_gesture_loss_and_two_hand_arbitration() {
    PauseGestureState state{};
    PauseGestureConfig config = pause_gesture_default_config();
    config.minimum_hold_ms = 0;
    PauseGestureFrameInput input{};
    input.session_focused = true;
    input.sample_complete = true;
    input.reference_space_generation = 1;
    for (auto& hand : input.hands) {
        hand.valid = true;
        hand.grip_active = true;
        hand.height_above_head = 1.0f;
    }
    pause_gesture_update(&state, input, config);
    for (auto& hand : input.hands) hand.grip_pressed = true;
    auto output = pause_gesture_update(&state, input, config);
    CHECK(output.transition == PauseGestureTransition::Toggle);
    CHECK(output.hand == ControllerHand::Left);
    CHECK(pause_gesture_update(&state, input, config).transition ==
          PauseGestureTransition::None);
    input.session_focused = false;
    pause_gesture_update(&state, input, config);
    input.session_focused = true;
    CHECK(pause_gesture_update(&state, input, config).transition ==
          PauseGestureTransition::None);
}

void test_direct_touch_geometry_has_contact_hysteresis() {
    float x=0,y=0;
    CHECK(hand_ui_direct_touch_sweep(-.01f,0,.04f,.01f,0,-.04f,.05f,.04f,x,y));
    CHECK(std::abs(x)<.00001f&&y==0);
    CHECK(!hand_ui_direct_touch_sweep(.03f,0,.04f,.03f,0,-.04f,.05f,.04f,x,y));
    CHECK(!hand_ui_direct_touch_sweep(0,0,-.04f,0,0,.04f,.05f,.04f,x,y));
    CHECK(hand_ui_direct_touch_contact(0.0f, 0.0f, 0.012f,
        0.05f, 0.04f, false, 0.015f, 0.03f));
    CHECK(!hand_ui_direct_touch_contact(0.026f, 0.0f, 0.0f,
        0.05f, 0.04f, false, 0.015f, 0.03f));
    CHECK(!hand_ui_direct_touch_contact(0.0f, 0.0f, 0.020f,
        0.05f, 0.04f, false, 0.015f, 0.03f));
    CHECK(hand_ui_direct_touch_contact(0.0f, 0.0f, 0.020f,
        0.05f, 0.04f, true, 0.015f, 0.03f));
    CHECK(!hand_ui_direct_touch_contact(0.0f, 0.0f, 0.031f,
        0.05f, 0.04f, true, 0.015f, 0.03f));
}

void test_placement_rotation_neutral_and_stock_lifetime() {
    PlacementRotationGesture gesture{};
    CHECK(gesture.update(false, 0, 1, 1, 1.20f) == 0);
    CHECK(gesture.update(true, 101, 1, 1, 1.20f) == 0); // no first-frame rotation
    CHECK(gesture.update(true, 101, 1, 1, 1.25f) == 0); // tracking tremor
    CHECK(gesture.update(true, 101, 1, 1, 1.41f) == 1);
    CHECK(gesture.update(true, 101, 1, 1, 1.41f) == 0); // held pose does not repeat
    CHECK(gesture.update(true, 101, 1, 1, 1.37f) == 0); // small reverse does not undo
    CHECK(gesture.update(true, 101, 1, 1, 1.62f) == 1); // further turn makes one more step
    CHECK(gesture.update(true, 101, 1, 1, 1.40f) == -1);
    CHECK(gesture.update(true, 101, 0, 1, 2.10f) == 0); // new hand starts neutral
    CHECK(gesture.update(true, 202, 0, 1, 2.50f) == 0); // new Stock preview starts neutral
    CHECK(gesture.update(true, 202, 0, 2, 2.80f) == 0); // recenter starts neutral
    CHECK(gesture.update(false, 0, 0, 2, 3.10f) == 0); // Escape/tool/mode/focus ends gesture
    CHECK(gesture.update(true, 303, 0, 2, 3.10f) == 0);
    CHECK(gesture.update(true, 303, 0, 2, -2.82f) == 1); // wrap at pi
}

}  // namespace

int main() {
    static_assert(std::is_standard_layout<ts3vr::ControllerInteractionState>::value,
                  "interaction state must stay plain data");
    static_assert(std::is_trivially_copyable<ts3vr::ControllerInteractionState>::value,
                  "interaction state must stay trivially copyable");
    static_assert(std::is_standard_layout<ts3vr::ControllerInteractionFrameInput>::value,
                  "interaction input must stay plain data");

    {
        using H=ts3vr::ControllerHand;
        ts3vr::FrontendRayHand ray;
        std::array<ts3vr::FrontendRayHand::Input,2> hands{{{true,0,0},{true,0,0}}};
        CHECK(ray.update(hands,H::None,true)==H::Right);
        hands[0].stick=.20f;
        CHECK(ray.update(hands,H::None,true)==H::Right);
        hands[0].buttons=1;
        CHECK(ray.update(hands,H::None,true)==H::Left);
        CHECK(ray.update(hands,H::None,true)==H::Left);
        hands[1].stick=.83f;
        CHECK(ray.update(hands,H::Left,true)==H::Left);
        CHECK(ray.update(hands,H::None,true)==H::Left);
        hands[1].stick=.1f;
        CHECK(ray.update(hands,H::None,true)==H::Left);
        hands[1].stick=.81f;
        CHECK(ray.update(hands,H::None,true)==H::Right);
        hands[0].tracked=false;
        ray.update(hands,H::None,true);
        hands[0].tracked=true;
        hands[0].buttons=3;
        CHECK(ray.update(hands,H::None,true)==H::Right);
        hands[0].buttons=1;
        ray.update(hands,H::None,true);
        hands[0].buttons=3;
        CHECK(ray.update(hands,H::None,true)==H::Left);
        ray.reset(H::Left);
        CHECK(ray.update(hands,H::None,true)==H::Left);
    }
    test_sim_contact_and_throw();
    test_left_and_right_are_equal_owners();
    test_actual_trigger_release_during_god_reservation();
    test_initial_held_trigger_requires_release_then_press();
    test_release_in_deadzone_cancels();
    test_return_to_deadzone_before_release_cancels();
    test_direction_commit_and_unbounded_travel();
    test_normalized_pointer_saturates_without_outer_boundary();
    test_busy_hand_cannot_steal_or_inherit_hold();
    test_tracking_loss_cancels_and_requires_new_edge();
    test_focus_and_generation_loss_cancel();
    test_primary_sample_pointer_and_action_loss_cancel_and_rearm();
    test_inactive_focus_sample_cannot_rearm_a_held_trigger();
    test_sector_hysteresis();
    test_non_primary_actions_are_semantic_only();
    test_non_primary_actions_require_initial_release();
    test_non_primary_actions_do_not_reedge_after_global_loss();
    test_non_primary_actions_do_not_reedge_after_hand_or_action_loss();
    test_pause_gesture_is_deliberate_one_shot_and_rearms();
    test_pause_gesture_loss_and_two_hand_arbitration();
    test_direct_touch_geometry_has_contact_hysteresis();
    test_placement_rotation_neutral_and_stock_lifetime();

    CHECK(!secondary_ui_target(0));
    CHECK(!secondary_ui_target(0x57490041u));
    CHECK(secondary_ui_target(0x8feffa03u));
    WorldRayTimer idle;
    CHECK(idle.visible(8000,false));
    CHECK(idle.visible(13999,false));
    CHECK(!idle.visible(14000,false));
    CHECK(idle.visible(15000,true));
    CHECK(idle.visible(25000,true));
    CHECK(!idle.visible(31000,false));

    if (g_failures != 0) {
        std::cerr << g_failures << " controller interaction test(s) failed\n";
        return 1;
    }
    std::cout << "controller interaction tests passed\n";
    return 0;
}
