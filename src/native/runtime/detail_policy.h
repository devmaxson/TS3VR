#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace adaptive_lots {
constexpr size_t MaximumLots = 128;
constexpr unsigned MaximumSlots = 6;

struct DetailRadii { float enter, leave, adjacent, nearestBias; };
inline DetailRadii radii(float worldPerMeter, bool street) noexcept {
    const float scale = std::clamp(worldPerMeter, .65f, 2.f);
    if (!street) return {17.f * scale, 24.f * scale, 7.f * scale, 4.f * scale};
    // Reserve costly extra representations for nearby street frontage even in a miniature view.
    // Use the physical distance at normal scale, then widen sublinearly up to one neighbourhood.
    const float footprint = std::clamp(std::sqrt(worldPerMeter), .8f, 2.0f);
    return {59.f * footprint, 72.f * footprint, 9.f * footprint, 4.f * footprint};
}

struct Lot {
    uint64_t id{};
    size_t index{};
    float distance{};
    bool visible{};
};

struct History {
    uint64_t nearest{};
    struct Extra { uint64_t id{}, lastVisible{}; };
    std::array<Extra, MaximumSlots - 1> extras{};
    uint64_t pending{}, pendingSince{}, lastCall{};
};

struct Selection {
    std::array<size_t, 8> ordinary{};
    unsigned count{};
};

inline Selection select(const Lot* lots, size_t count, unsigned slots, float worldPerMeter,
                        uint64_t now, History& history, bool street = false) noexcept {
    Selection selected{};
    if (!count || !slots || slots > MaximumSlots || !std::isfinite(worldPerMeter) || worldPerMeter <= 0) {
        history = {};
        return selected;
    }
    if (now < history.lastCall || now - history.lastCall > 1200) history = {};
    history.lastCall = now;
    const auto range = radii(worldPerMeter, street);
    const auto distance = [&](const Lot& lot) {
        return lot.distance - (lot.id == history.nearest ? range.nearestBias : 0.f);
    };
    const Lot* nearest = std::min_element(lots, lots + count, [&](const Lot& a, const Lot& b) {
        const auto da = distance(a), db = distance(b);
        return da != db ? da < db : a.id < b.id;
    });
    history.nearest = nearest->id;
    selected.ordinary[selected.count++] = nearest->index;

    std::array<History::Extra, MaximumSlots - 1> retained{};
    unsigned retainedCount = 0;
    for (const auto& previous : history.extras) {
        if (!previous.id || selected.count == slots) continue;
        const auto* lot = std::find_if(lots, lots + count, [&](const Lot& v) { return v.id == previous.id; });
        if (lot == lots + count || lot == nearest || lot->distance > range.leave) continue;
        const bool relevant = lot->visible || lot->distance <= range.adjacent;
        if (!relevant && now - previous.lastVisible >= 850) continue;
        retained[retainedCount++] = {lot->id, relevant ? now : previous.lastVisible};
        selected.ordinary[selected.count++] = lot->index;
    }
    const Lot* addition = nullptr;
    if (selected.count < slots) {
        for (const Lot* lot = lots; lot != lots + count; ++lot) {
            if (lot == nearest || lot->distance > range.enter ||
                (!lot->visible && lot->distance > range.adjacent)) continue;
            const bool already = std::any_of(retained.begin(), retained.begin() + retainedCount,
                [&](const auto& v) { return v.id == lot->id; });
            if (already) continue;
            if (!addition || lot->distance < addition->distance ||
                (lot->distance == addition->distance && lot->id < addition->id)) addition = lot;
        }
    }
    if (!addition) {
        history.pending = 0;
    } else if (history.pending != addition->id) {
        history.pending = addition->id;
        history.pendingSince = now;
    } else if (now - history.pendingSince >= 450) {
        retained[retainedCount++] = {addition->id, now};
        selected.ordinary[selected.count++] = addition->index;
        history.pending = 0;
    }
    history.extras = retained;
    return selected;
}
}
