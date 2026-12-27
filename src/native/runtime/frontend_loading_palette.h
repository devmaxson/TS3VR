#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

namespace ts3vr {

inline constexpr unsigned frontend_palette_width = 32;
inline constexpr unsigned frontend_palette_height = 24;
struct FrontendPalettePoint { unsigned x, y; };
inline constexpr FrontendPalettePoint frontend_palette_points[] = {
    {2,3}, {2,6}, {2,9}, {2,12}, {2,15}, {2,18}, {2,21},
    {5,3}, {5,6}, {5,9}, {5,12}, {5,15}, {5,18}, {5,21},
    {8,3}, {8,21}, {23,3}, {23,21},
    {26,3}, {26,6}, {26,9}, {26,12}, {26,15}, {26,18}, {26,21},
    {29,3}, {29,6}, {29,9}, {29,12}, {29,15}, {29,18}, {29,21},
    {12,6}, {15,6}, {18,6}, {11,9}, {20,9}, {10,12}, {21,12},
    {12,15}, {18,15}, {12,18}, {18,18}
};
using FrontendAccent = std::array<float, 4>;
using FrontendSignature = std::array<std::uint32_t, std::size(frontend_palette_points)>;

struct FrontendLoadingProfile {
    std::string_view name;
    FrontendAccent accent;
    FrontendSignature signature;
    bool centerIdentity;
};

inline constexpr FrontendLoadingProfile frontend_loading_profiles[] = {
#include "frontend_loading_signatures.inl"
};

inline const FrontendLoadingProfile* match_frontend_loading_profile(const FrontendSignature& sample) {
    // Match fixed positions in the actual game image. Edge points avoid the
    // changing progress, text and animated logos. The later sparse points are
    // used only for the layouts whose plain border cannot identify a pack.
    const FrontendLoadingProfile* match = nullptr;
    unsigned best = 64000, second = 64000;
    for (const auto& profile : frontend_loading_profiles) {
        const unsigned begin = profile.centerIdentity ? 32u : 0u;
        const unsigned end = profile.centerIdentity ? unsigned(sample.size()) : 32u;
        unsigned distance = 0, close = 0;
        for (auto index = begin; index < end; ++index) {
            unsigned channels = 0;
            for (unsigned shift : {0u, 8u, 16u}) {
                const auto actual = (sample[index] >> shift) & 255u;
                const auto expected = (profile.signature[index] >> shift) & 255u;
                channels += (std::max)(actual, expected) - (std::min)(actual, expected);
            }
            close += channels <= 24;
            distance += (std::min)(channels, 54u);
        }
        const unsigned count = end - begin;
        if (close * 4 < count * 3) continue;
        // The clipped error tolerates an isolated animation or text glyph.
        const unsigned score = distance * 100 / count;
        if (score < best) {
            if (!match || match->name != profile.name) second = best;
            best = score;
            match = &profile;
        } else if (match && match->name != profile.name) {
            second = (std::min)(score, second);
        }
    }
    return best <= 2000 && second - best >= 350 ? match : nullptr;
}

class FrontendAccentFade {
public:
    FrontendAccent at(std::uint64_t now) const {
        const float u = (std::min)(1.f, float(now - changed_) / 650.f);
        const float weight = u * u * (3.f - 2.f * u);
        FrontendAccent result{};
        for (unsigned i = 0; i < 3; ++i) result[i] = from_[i] + (target_[i] - from_[i]) * weight;
        return result;
    }

    void retarget(const FrontendAccent& accent, std::uint64_t now) {
        if (accent == target_) return;
        from_ = at(now);
        target_ = accent;
        changed_ = now;
    }

private:
    FrontendAccent from_{}, target_{};
    std::uint64_t changed_ = 0;
};

} // namespace ts3vr
