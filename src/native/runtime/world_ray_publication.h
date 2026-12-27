#pragma once
#include "hand_panel_interaction.h"

namespace ts3vr {
// The mask is produced while this eye's original Stock depth is alive. Its
// lifetime follows the copied world image, not the later D3D Present counter.
struct WorldRayFrame {
    UiPose aim{};
    OpenXREyeRenderView view{};
    float reach=0;
    uint64_t frame=~0ull,generation=~0ull,color_generation=0;
    unsigned hand=2;
};
inline bool world_ray_view_matches(const OpenXREyeRenderView& a,const OpenXREyeRenderView& b){
    return a.orientation_x==b.orientation_x&&a.orientation_y==b.orientation_y&&
        a.orientation_z==b.orientation_z&&a.orientation_w==b.orientation_w&&
        a.position_x==b.position_x&&a.position_y==b.position_y&&a.position_z==b.position_z&&
        a.angle_left==b.angle_left&&a.angle_right==b.angle_right&&
        a.angle_up==b.angle_up&&a.angle_down==b.angle_down&&a.width==b.width&&a.height==b.height;
}
inline bool world_ray_publication_matches(const WorldRayFrame& f,uint64_t color,
        uint64_t reference,unsigned hand,const OpenXREyeRenderView& view,const UiPose& aim){
    return color&&f.color_generation==color&&f.generation==reference&&f.hand==hand&&
        f.reach>0&&world_ray_view_matches(f.view,view)&&ui_length(f.aim.p-aim.p)<.00001f&&
        ui_length(ui_rotate(f.aim.q,{0,0,-1})-ui_rotate(aim.q,{0,0,-1}))<.00001f;
}
}
