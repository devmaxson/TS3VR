#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace ts3vr {
// Stock camera distances are world units. HMD translation and a physical near
// plane must use the same calibration and God scale. Never extend the Stock
// near plane or change its far plane; invalid input preserves Stock behavior.
inline float vr_eye_near_clip(float stock_near, float stock_far,
                             float world_units_per_meter, float god_scale) {
    if (!std::isfinite(stock_near) || !std::isfinite(stock_far) ||
        !std::isfinite(world_units_per_meter) || !std::isfinite(god_scale) ||
        stock_near <= 0.0f || stock_far <= stock_near ||
        world_units_per_meter <= 0.0f || god_scale <= 0.0f) {
        return stock_near;
    }
    const double physical_near = .05 * double(world_units_per_meter) * double(god_scale);
    if (!std::isfinite(physical_near) ||
        physical_near > double(std::numeric_limits<float>::max())) {
        return stock_near;
    }
    // The existing perspective extractor requires a near plane above .001.
    return std::min(stock_near, std::max(.002f, float(physical_near)));
}
}
