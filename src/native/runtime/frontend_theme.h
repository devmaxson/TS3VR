#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include "frontend_loading_palette.h"

namespace ts3vr {

using FrontendThemeBands=std::array<FrontendAccent,3>;
struct FrontendThemeProfile { std::string_view code; FrontendThemeBands bands; };

inline constexpr FrontendThemeProfile frontend_themes[]={
#include "frontend_theme_colors.inl"
};

inline const FrontendThemeProfile& frontend_theme_for_mask(std::uint32_t active) {
    for (unsigned i=unsigned(std::size(frontend_themes));i-->1;) {
        if (active & (1u<<i)) return frontend_themes[i];
    }
    return frontend_themes[0];
}

inline const FrontendThemeProfile& frontend_theme_for_code(std::string_view code) {
    for(const auto& theme:frontend_themes)if(theme.code==code)return theme;
    return frontend_themes[0];
}

inline bool frontend_theme_from_art(const FrontendSignature& sample, FrontendThemeBands& result) {
    FrontendThemeBands colors{};
    unsigned count[3]{};
    // Use the outer background, away from logo, progress and tips.
    for(unsigned i=0;i<32;++i) {
        const auto px=sample[i];
        const float r=float((px>>16)&255u)/255.f,g=float((px>>8)&255u)/255.f,b=float(px&255u)/255.f;
        const float high=(std::max)({r,g,b}),low=(std::min)({r,g,b});
        if(high<.18f||high-low<.09f)continue;
        const unsigned band=(std::min)(2u,frontend_palette_points[i].y/8u);
        colors[band][0]+=r;colors[band][1]+=g;colors[band][2]+=b;
        ++count[band];
    }
    if(count[0]+count[1]+count[2]<12)return false;
    FrontendAccent average{};unsigned total=count[0]+count[1]+count[2];
    for(unsigned channel=0;channel<3;++channel)
        average[channel]=(colors[0][channel]+colors[1][channel]+colors[2][channel])/float(total);
    for(unsigned band=0;band<3;++band) {
        for(unsigned channel=0;channel<3;++channel)
            colors[band][channel]=count[band]>=3?colors[band][channel]/float(count[band]):average[channel];
        colors[band][3]=.72f;
    }
    result=colors;
    return true;
}

class FrontendThemeFade {
public:
    FrontendThemeBands at(std::uint64_t now) const {
        const float u=(std::min)(1.f,float(now-changed_)/650.f);
        const float weight=u*u*(3.f-2.f*u);
        FrontendThemeBands result{};
        for(unsigned band=0;band<3;++band)
            for(unsigned channel=0;channel<4;++channel)
                result[band][channel]=from_[band][channel]+(target_[band][channel]-from_[band][channel])*weight;
        return result;
    }

    void seed(const FrontendThemeBands& bands) {from_=target_=bands;}
    void retarget(const FrontendThemeBands& bands,std::uint64_t now) {
        if(target_==bands)return;
        from_=at(now);
        target_=bands;
        changed_=now;
    }

private:
    FrontendThemeBands from_{},target_{};
    std::uint64_t changed_=0;
};

} // namespace ts3vr
