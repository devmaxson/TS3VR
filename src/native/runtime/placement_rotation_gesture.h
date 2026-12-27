#pragma once

#include <cmath>
#include <cstdint>

namespace ts3vr {

// Controller movement is only an input intent. Sims owns the preview and every
// resulting angle, snap, object rule and final placement.
struct PlacementRotationGesture {
    uint64_t held_object = 0;
    uint64_t space_generation = 0;
    uint32_t hand = 2;
    float anchor_yaw = 0.0f;
    bool armed = false;

    void reset() { held_object = 0; space_generation = 0; hand = 2; anchor_yaw = 0.0f; armed = false; }

    // -1: deliberate left turn; +1: deliberate right turn; 0: no Stock input.
    int update(bool eligible, uint64_t stock_held_object, uint32_t operative_hand,
               uint64_t generation, float controller_yaw) {
        if (!eligible || !stock_held_object || operative_hand > 1 ||
            !std::isfinite(controller_yaw)) {
            reset();
            return 0;
        }
        if (!armed || held_object != stock_held_object || hand != operative_hand ||
            space_generation != generation) {
            held_object = stock_held_object;
            hand = operative_hand;
            space_generation = generation;
            anchor_yaw = controller_yaw;
            armed = true;
            return 0;
        }
        const float delta = std::remainder(controller_yaw - anchor_yaw, 6.28318530718f);
        // A discontinuous tracking sample must become a new neutral, not a spin.
        if (std::fabs(delta) > 0.90f) { anchor_yaw = controller_yaw; return 0; }
        // About eleven degrees of deliberate hand yaw; the anchor is consumed
        // after each intent, so stillness and small reverse tremor cannot repeat.
        if (std::fabs(delta) < 0.20f) return 0;
        anchor_yaw = controller_yaw;
        return delta > 0.0f ? 1 : -1;
    }
};

} // namespace ts3vr
