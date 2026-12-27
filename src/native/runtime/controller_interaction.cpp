#include "controller_interaction.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ts3vr {
namespace {

constexpr uint32_t kControllerInteractionStateVersion = 2;
constexpr float kPi = 3.14159265358979323846f;

uint32_t hand_index(ControllerHand hand) {
    return static_cast<uint32_t>(hand);
}

ControllerHand other_hand(ControllerHand hand) {
    return hand == ControllerHand::Left ? ControllerHand::Right : ControllerHand::Left;
}

bool button_down(const ControllerButtonInput& button) {
    return button.active && button.pressed;
}

ControllerButtonEdges button_edges(
    bool previous,
    bool requires_release,
    const ControllerButtonInput& input) {
    const bool current = button_down(input);
    return {current && !previous && !requires_release, !current && previous, current};
}

bool hand_can_interact(const ControllerHandInteractionInput& hand) {
    return hand.active && hand.tracking_valid && hand.pointer_valid && hand.trigger.active;
}

ControllerCancelReason owner_loss_reason(
    const ControllerInteractionFrameInput& input,
    const ControllerHandInteractionInput& hand,
    bool generation_changed) {
    if (generation_changed) {
        return ControllerCancelReason::ReferenceSpaceChanged;
    }
    if (!input.session_focused) {
        return ControllerCancelReason::SessionNotFocused;
    }
    if (!input.sample_complete) {
        return ControllerCancelReason::SampleIncomplete;
    }
    if (!hand.active || !hand.tracking_valid) {
        return ControllerCancelReason::TrackingLost;
    }
    if (!hand.pointer_valid) {
        return ControllerCancelReason::PointerLost;
    }
    if (!hand.trigger.active) {
        return ControllerCancelReason::ActionLost;
    }
    return ControllerCancelReason::None;
}

void require_fresh_button_edges(ControllerInteractionState* state) {
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        state->trigger_requires_release[index] = true;
        state->grip_requires_release[index] = true;
        state->secondary_requires_release[index] = true;
        state->back_requires_release[index] = true;
    }
}

void require_fresh_hand_button_edges(
    ControllerInteractionState* state,
    uint32_t index,
    const ControllerHandInteractionInput& hand) {
    if (!hand.active || !hand.tracking_valid) {
        state->trigger_requires_release[index] = true;
        state->grip_requires_release[index] = true;
        state->secondary_requires_release[index] = true;
        state->back_requires_release[index] = true;
        return;
    }
    if (!hand.trigger.active) state->trigger_requires_release[index] = true;
    if (!hand.grip.active) state->grip_requires_release[index] = true;
    if (!hand.secondary.active) state->secondary_requires_release[index] = true;
    if (!hand.back.active) state->back_requires_release[index] = true;
}

void observe_valid_button_releases(
    ControllerInteractionState* state,
    uint32_t index,
    const ControllerInteractionFrameInput& input,
    bool generation_changed) {
    const ControllerHandInteractionInput& hand = input.hands[index];
    if (!input.session_focused || !input.sample_complete || generation_changed ||
        !hand.active || !hand.tracking_valid) {
        return;
    }
    if (hand.trigger.active && !button_down(hand.trigger)) {
        state->trigger_requires_release[index] = false;
    }
    if (hand.grip.active && !button_down(hand.grip)) {
        state->grip_requires_release[index] = false;
    }
    if (hand.secondary.active && !button_down(hand.secondary)) {
        state->secondary_requires_release[index] = false;
    }
    if (hand.back.active && !button_down(hand.back)) {
        state->back_requires_release[index] = false;
    }
}

void finish_interaction(ControllerInteractionState* state) {
    state->interaction_active = false;
    state->owner = ControllerHand::None;
    state->direction_x = 0.0f;
    state->direction_y = 0.0f;
    state->selected_sector = -1;
}

}  // namespace

bool controller_interaction_map_normalized_pointer(
    float normalized_x,
    float normalized_y,
    float client_width,
    float client_height,
    float* pointer_x,
    float* pointer_y) {
    if (!pointer_x || !pointer_y || !std::isfinite(normalized_x) ||
        !std::isfinite(normalized_y) || !std::isfinite(client_width) ||
        !std::isfinite(client_height) || client_width < 1.0f || client_height < 1.0f) {
        return false;
    }
    *pointer_x = std::clamp(normalized_x, 0.0f, 1.0f) * (client_width - 1.0f);
    *pointer_y = std::clamp(normalized_y, 0.0f, 1.0f) * (client_height - 1.0f);
    return std::isfinite(*pointer_x) && std::isfinite(*pointer_y);
}

ControllerInteractionConfig controller_interaction_default_config() {
    return {30.0f, 0.05f, kControllerInteractionMaxSectors};
}

void controller_interaction_reset(ControllerInteractionState* state) {
    if (state == nullptr) {
        return;
    }

    std::memset(state, 0, sizeof(*state));
    state->state_version = kControllerInteractionStateVersion;
    state->owner = ControllerHand::None;
    state->next_simultaneous_owner = ControllerHand::Left;
    state->selected_sector = -1;
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        state->trigger_requires_release[index] = true;
        state->grip_requires_release[index] = true;
        state->secondary_requires_release[index] = true;
        state->back_requires_release[index] = true;
    }
}

int32_t controller_interaction_select_sector(
    float direction_x,
    float direction_y,
    int32_t previous_sector,
    const ControllerInteractionConfig& config) {
    const uint32_t sector_count =
        std::max(1u, std::min(config.sector_count, kControllerInteractionMaxSectors));
    const float deadzone = std::max(0.0f, config.deadzone_radius);
    const float length_squared =
        direction_x * direction_x + direction_y * direction_y;
    if (length_squared <= deadzone * deadzone) {
        return -1;
    }

    const float inverse_length = 1.0f / std::sqrt(length_squared);
    const float unit_x = direction_x * inverse_length;
    const float unit_y = direction_y * inverse_length;

    int32_t best_sector = 0;
    float best_dot = -2.0f;
    float previous_dot = -2.0f;
    for (uint32_t index = 0; index < sector_count; ++index) {
        const float angle =
            2.0f * kPi * static_cast<float>(index) / static_cast<float>(sector_count);
        const float dot = unit_x * std::cos(angle) + unit_y * std::sin(angle);
        if (dot > best_dot) {
            best_dot = dot;
            best_sector = static_cast<int32_t>(index);
        }
        if (static_cast<int32_t>(index) == previous_sector) {
            previous_dot = dot;
        }
    }

    if (previous_sector >= 0 &&
        previous_sector < static_cast<int32_t>(sector_count) &&
        best_sector != previous_sector) {
        const float hysteresis = std::max(0.0f, config.sector_hysteresis);
        if (best_dot <= previous_dot + hysteresis) {
            return previous_sector;
        }
    }

    return best_sector;
}

ControllerInteractionFrameOutput controller_interaction_update(
    ControllerInteractionState* state,
    const ControllerInteractionFrameInput& input,
    const ControllerInteractionConfig& config) {
    ControllerInteractionFrameOutput output{};
    output.owner = ControllerHand::None;
    output.selected_sector = -1;
    output.committed_sector = -1;
    if (state == nullptr) {
        return output;
    }
    if (state->state_version != kControllerInteractionStateVersion) {
        controller_interaction_reset(state);
    }
    output.press_origin_x = state->press_origin_x;
    output.press_origin_y = state->press_origin_y;
    output.direction_x = state->direction_x;
    output.direction_y = state->direction_y;
    output.selected_sector = state->selected_sector;

    const bool generation_changed =
        state->generation_initialized &&
        state->reference_space_generation != input.reference_space_generation;
    if (!state->generation_initialized) {
        state->generation_initialized = true;
    }
    state->reference_space_generation = input.reference_space_generation;

    const bool globally_usable =
        input.session_focused && input.sample_complete && !generation_changed;
    if (!globally_usable) {
        require_fresh_button_edges(state);
    }

    bool trigger_now[kControllerInteractionHandCount]{};
    bool trigger_pressed_edge[kControllerInteractionHandCount]{};
    bool trigger_released_edge[kControllerInteractionHandCount]{};
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        const ControllerHandInteractionInput& hand = input.hands[index];
        if (globally_usable) {
            require_fresh_hand_button_edges(state, index, hand);
        }
        trigger_now[index] = button_down(hand.trigger);
        trigger_pressed_edge[index] =
            trigger_now[index] && !state->previous_trigger[index] &&
            !state->trigger_requires_release[index];
        trigger_released_edge[index] =
            !trigger_now[index] && state->previous_trigger[index];
        output.hands[index].trigger =
            {trigger_pressed_edge[index], trigger_released_edge[index], trigger_now[index]};
        output.hands[index].grip = button_edges(
            state->previous_grip[index], state->grip_requires_release[index], hand.grip);
        output.hands[index].secondary =
            button_edges(
                state->previous_secondary[index],
                state->secondary_requires_release[index], hand.secondary);
        output.hands[index].back = button_edges(
            state->previous_back[index], state->back_requires_release[index], hand.back);
    }

    if (state->interaction_active) {
        const uint32_t owner_index = hand_index(state->owner);
        const ControllerHandInteractionInput& owner_input = input.hands[owner_index];
        const ControllerCancelReason loss_reason =
            owner_loss_reason(input, owner_input, generation_changed);
        if (loss_reason != ControllerCancelReason::None) {
            output.hands[owner_index].primary_transition =
                ControllerPrimaryTransition::Cancel;
            output.hands[owner_index].cancel_reason = loss_reason;
            // OpenXR runtimes publish inactive action levels while focus or
            // tracking is lost. Require an observed valid release for both
            // hands so a physically held trigger cannot become a new press as
            // soon as focus/tracking returns.
            require_fresh_button_edges(state);
            finish_interaction(state);
        } else {
            state->direction_x = owner_input.pointer_x - state->press_origin_x;
            state->direction_y = owner_input.pointer_y - state->press_origin_y;
            state->selected_sector = controller_interaction_select_sector(
                state->direction_x, state->direction_y, state->selected_sector, config);
            output.press_origin_x = state->press_origin_x;
            output.press_origin_y = state->press_origin_y;
            output.direction_x = state->direction_x;
            output.direction_y = state->direction_y;
            output.selected_sector = state->selected_sector;

            if (trigger_released_edge[owner_index]) {
                if (state->selected_sector >= 0) {
                    output.hands[owner_index].primary_transition =
                        ControllerPrimaryTransition::Commit;
                    output.committed_sector = state->selected_sector;
                } else {
                    output.hands[owner_index].primary_transition =
                        ControllerPrimaryTransition::Cancel;
                    output.hands[owner_index].cancel_reason =
                        ControllerCancelReason::ReleasedInDeadzone;
                }
                finish_interaction(state);
            } else {
                output.hands[owner_index].primary_transition =
                    ControllerPrimaryTransition::Hold;
            }

            const ControllerHand other = other_hand(static_cast<ControllerHand>(owner_index));
            const uint32_t other_index = hand_index(other);
            if (trigger_pressed_edge[other_index]) {
                output.hands[other_index].primary_transition =
                    ControllerPrimaryTransition::BusyIgnored;
                output.hands[other_index].interaction_busy = true;
                state->trigger_requires_release[other_index] = true;
            }
        }
    } else {
        bool candidate[kControllerInteractionHandCount]{};
        for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
            candidate[index] = globally_usable && trigger_pressed_edge[index] &&
                               hand_can_interact(input.hands[index]);
        }

        ControllerHand selected = ControllerHand::None;
        if (candidate[0] && candidate[1]) {
            selected = state->next_simultaneous_owner;
            state->next_simultaneous_owner = other_hand(selected);
        } else if (candidate[0]) {
            selected = ControllerHand::Left;
        } else if (candidate[1]) {
            selected = ControllerHand::Right;
        }

        if (selected != ControllerHand::None) {
            const uint32_t selected_index = hand_index(selected);
            const ControllerHandInteractionInput& selected_input = input.hands[selected_index];
            state->owner = selected;
            state->interaction_active = true;
            state->press_origin_x = selected_input.pointer_x;
            state->press_origin_y = selected_input.pointer_y;
            state->direction_x = 0.0f;
            state->direction_y = 0.0f;
            state->selected_sector = -1;
            output.press_origin_x = state->press_origin_x;
            output.press_origin_y = state->press_origin_y;
            output.direction_x = 0.0f;
            output.direction_y = 0.0f;
            output.selected_sector = -1;
            output.hands[selected_index].primary_transition =
                ControllerPrimaryTransition::Begin;

            const ControllerHand other = other_hand(selected);
            const uint32_t other_index = hand_index(other);
            if (candidate[other_index]) {
                output.hands[other_index].primary_transition =
                    ControllerPrimaryTransition::BusyIgnored;
                output.hands[other_index].interaction_busy = true;
                state->trigger_requires_release[other_index] = true;
            }
        } else if (!globally_usable) {
            require_fresh_button_edges(state);
        }
    }

    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        observe_valid_button_releases(state, index, input, generation_changed);
        state->previous_trigger[index] = trigger_now[index];
        state->previous_grip[index] = button_down(input.hands[index].grip);
        state->previous_secondary[index] = button_down(input.hands[index].secondary);
        state->previous_back[index] = button_down(input.hands[index].back);
    }

    output.owner = state->owner;
    output.interaction_active = state->interaction_active;
    if (state->interaction_active) {
        output.press_origin_x = state->press_origin_x;
        output.press_origin_y = state->press_origin_y;
        output.direction_x = state->direction_x;
        output.direction_y = state->direction_y;
        output.selected_sector = state->selected_sector;
    }
    if (state->interaction_active) {
        output.hands[hand_index(state->owner)].owns_interaction = true;
        output.hands[hand_index(other_hand(state->owner))].interaction_busy = true;
    }
    return output;
}

PauseGestureConfig pause_gesture_default_config() {
    return {0.12f, 250};
}

void pause_gesture_reset(PauseGestureState* state) {
    if (!state) return;
    std::memset(state, 0, sizeof(*state));
    state->initialized = true;
    state->next_simultaneous_owner = ControllerHand::Left;
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        state->requires_release[index] = true;
    }
}

PauseGestureFrameOutput pause_gesture_update(
    PauseGestureState* state,
    const PauseGestureFrameInput& input,
    const PauseGestureConfig& config) {
    PauseGestureFrameOutput output{PauseGestureTransition::None, ControllerHand::None};
    if (!state) return output;
    if (!state->initialized) pause_gesture_reset(state);

    const bool generation_changed =
        state->reference_space_generation != 0 &&
        state->reference_space_generation != input.reference_space_generation;
    state->reference_space_generation = input.reference_space_generation;
    const bool globally_valid =
        input.session_focused && input.sample_complete && !generation_changed;
    if (!globally_valid) {
        for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
            state->requires_release[index] = true;
            state->timing[index] = false;
        }
        return output;
    }

    bool ready[kControllerInteractionHandCount]{};
    for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
        const auto& hand = input.hands[index];
        if (!hand.valid || !hand.grip_active) {
            state->requires_release[index] = true;
            state->timing[index] = false;
            continue;
        }
        if (!hand.grip_pressed) {
            state->requires_release[index] = false;
            state->timing[index] = false;
            continue;
        }
        if (state->requires_release[index] ||
            !std::isfinite(hand.height_above_head) ||
            hand.height_above_head < config.minimum_height_above_head) {
            state->timing[index] = false;
            continue;
        }
        if (!state->timing[index]) {
            state->timing[index] = true;
            state->hold_started_ms[index] = input.now_ms;
        }
        ready[index] = input.now_ms >= state->hold_started_ms[index] &&
            input.now_ms - state->hold_started_ms[index] >= config.minimum_hold_ms;
    }

    if (ready[0] || ready[1]) {
        uint32_t owner = ready[0] && ready[1]
            ? static_cast<uint32_t>(state->next_simultaneous_owner)
            : (ready[0] ? 0u : 1u);
        output.transition = PauseGestureTransition::Toggle;
        output.hand = static_cast<ControllerHand>(owner);
        state->next_simultaneous_owner = output.hand == ControllerHand::Left
            ? ControllerHand::Right : ControllerHand::Left;
        // One deliberate simultaneous/overlapping hold is one gesture. Every
        // currently held Grip must be released before either hand can toggle
        // again, preventing a second-hand toggle on the next XR sample.
        for (uint32_t index = 0; index < kControllerInteractionHandCount; ++index) {
            if (input.hands[index].grip_pressed) state->requires_release[index] = true;
            state->timing[index] = false;
        }
    }
    return output;
}

bool hand_ui_direct_touch_contact(
    float local_x,
    float local_y,
    float local_z,
    float surface_width,
    float surface_height,
    bool contact_latched,
    float enter_depth,
    float release_depth) {
    if (!std::isfinite(local_x) || !std::isfinite(local_y) ||
        !std::isfinite(local_z) || !std::isfinite(surface_width) ||
        !std::isfinite(surface_height) || surface_width <= 0.0f ||
        surface_height <= 0.0f || enter_depth <= 0.0f ||
        release_depth < enter_depth) {
        return false;
    }
    const float depth = contact_latched ? release_depth : enter_depth;
    return std::abs(local_x) <= surface_width * 0.5f &&
        std::abs(local_y) <= surface_height * 0.5f &&
        std::abs(local_z) <= depth;
}

bool hand_ui_direct_touch_sweep(float px,float py,float pz,float x,float y,float z,
    float width,float height,float& hit_x,float& hit_y) {
    if(!(pz>0&&z<=0)||!std::isfinite(px+py+pz+x+y+z)||width<=0||height<=0)return false;
    const float t=pz/(pz-z);hit_x=px+(x-px)*t;hit_y=py+(y-py)*t;
    return std::abs(hit_x)<=width*.5f&&std::abs(hit_y)<=height*.5f;
}

}  // namespace ts3vr
