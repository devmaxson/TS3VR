#pragma once

#include "hand_panel_interaction.h"

namespace ts3vr {

// World Y is vertical. Use a short torso capsule so a finger near a shoulder
// or hip can catch a Sim without turning the controller ray into a lasso.
inline float sim_grip_distance(UiVec delta) {
    delta.y -= std::clamp(delta.y, -.40f, .46f);
    return ui_length(delta);
}

class SimGripMotion {
    struct Sample { UiVec point; uint64_t time; };
    std::array<Sample, 16> samples_{};
    unsigned next_ = 0, count_ = 0;

public:
    void sample(UiVec point, uint64_t now, bool world_moved) {
        if (world_moved) {
            count_ = 0;
            return;
        }
        if (count_) {
            const auto dt = now - samples_[(next_ + 15) % 16].time;
            if (dt > 75) count_ = 0;
            else if (!dt) return;
        }
        samples_[next_] = {point, now};
        next_ = (next_ + 1) % 16;
        count_ = std::min(count_ + 1, 16u);
    }

    // Estimate over the last 90 ms, including still frames. Losing tracking,
    // a camera transform or a single discontinuous sample must never launch.
    UiVec release(float scale) const {
        if (count_ < 3 || !(scale > 0)) return {};
        const Sample& last = samples_[(next_ + 15) % 16];
        const Sample* first = &last;
        unsigned moving = 0;
        for (unsigned i = 1; i < count_; ++i) {
            const auto& older = samples_[(next_ + 15 - i) % 16];
            if (last.time - older.time > 90) break;
            const auto step = ui_length(first->point - older.point) / scale;
            const auto seconds = float(first->time - older.time) * .001f;
            if (step > 9.f * seconds + .012f) return {};
            if (step > .4f * seconds) ++moving;
            first = &older;
        }
        if (moving < 2 || last.time - first->time < 32) return {};
        const auto velocity = (last.point - first->point) * (1000.f / float(last.time - first->time));
        const auto speed = ui_length(velocity);
        if (!(speed > 1.15f * scale) || velocity.y < -.65f * speed) return {};
        // Preserve throw direction at miniature scales. Never magnify the
        // flight beyond a nearby landing simply by zooming out.
        return velocity * std::min(.26f, 14.f / speed);
    }
};

} // namespace ts3vr
