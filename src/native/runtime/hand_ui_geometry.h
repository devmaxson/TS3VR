#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace ts3vr {
// Shared personal-space depth for hands and UI, independent of Sims God scale.
inline float hand_ui_depth(float eye_distance){return std::clamp(1.f-.02f/std::max(.0201f,eye_distance),0.f,1.f);}
inline std::array<float,2> hand_ui_fit_content(float source_width,float source_height,
        float panel_width,float panel_height,float scale){
    if(!(source_width>0&&source_height>0&&scale>0)||!std::isfinite(source_width+source_height+panel_width+panel_height+scale))return {};
    const float fit=std::max(0.f,std::min({(panel_width-.024f*scale)/source_width,
        (panel_height-.024f*scale)/source_height,scale/850.f}));
    return {source_width*fit,source_height*fit};
}
struct HandUiClipVertex {float x,y,z,u,v;};
// In eye space forward is -Z. Clipping is an ordinary visibility outcome,
// never a renderer failure, and UVs must follow the clipped geometry.
inline std::vector<HandUiClipVertex> hand_ui_clip_near(
    const std::vector<HandUiClipVertex>& polygon,float near_distance=.0201f) {
    std::vector<HandUiClipVertex> out;if(polygon.empty())return out;
    auto previous=polygon.back();bool before=previous.z<=-near_distance;
    for(const auto current:polygon) {
        const bool inside=current.z<=-near_distance;
        if(inside!=before) {
            const float t=(-near_distance-previous.z)/(current.z-previous.z);
            out.push_back({previous.x+(current.x-previous.x)*t,previous.y+(current.y-previous.y)*t,
                -near_distance,previous.u+(current.u-previous.u)*t,previous.v+(current.v-previous.v)*t});
        }
        if(inside)out.push_back(current);
        previous=current;before=inside;
    }
    return out;
}
// Palm +Y follows -Z (thumb); back +Y follows +Z (wristward), so the
// back is read from the other side without reflecting texture coordinates.
// Legacy saved poses migrate in the calibration reader, preserving their pose.
inline std::array<float,4> hand_ui_grip_basis(unsigned hand,bool palm) {
    const float sign=((hand==0)==palm)?1.f:-1.f;
    if(palm)return {-.5f,sign*.5f,-sign*.5f,.5f};
    return {sign*.5f,.5f,.5f,sign*.5f}; // old basis * local Rz(pi)
}

// The stock dorsal calibration contributes -30 degrees on the left and +30 on the right.
// Together with this fixed local basis the unedited slot makes a quarter turn on either hand.
// This attachment is independent of head pose, visibility thresholds and player options.

inline std::array<float,4> hand_ui_surface_basis(unsigned hand,unsigned panel) {
    auto basis=hand_ui_grip_basis(hand,(panel&1)!=0);
    if(panel!=0)return basis;
    constexpr float cos_half_roll=.8660254037844386f;
    constexpr float sin_half_roll=.5f;
    const float sine=hand==0?-sin_half_roll:sin_half_roll;
    const auto [x,y,z,w]=basis;
    return {x*cos_half_roll+y*sine,y*cos_half_roll-x*sine,
            z*cos_half_roll+w*sine,w*cos_half_roll-z*sine};
}
}
