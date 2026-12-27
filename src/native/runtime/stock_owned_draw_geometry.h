#pragma once
#include <array>
#include <algorithm>
#include <cmath>
namespace ts3vr {
// The caller already verified the actual owned image/texture identity. Match
// its complete local mesh and atlas domain, not a plausible palette origin.
inline bool stock_owned_anchor_mesh(const std::array<float,4>& xy,
    const std::array<float,4>& uv,const std::array<float,4>& bounds,const std::array<float,4>& image_uv) {
    const std::array<float,4> expected_xy{0,0,bounds[2]-bounds[0],bounds[3]-bounds[1]};
    const std::array<float,4> expected_uv{image_uv[0],image_uv[1],image_uv[0]+image_uv[2],image_uv[1]+image_uv[3]};
    for(unsigned i=0;i<4;++i)if(!std::isfinite(xy[i]+uv[i])||
        std::abs(xy[i]-expected_xy[i])>.01f||std::abs(uv[i]-expected_uv[i])>.0001f)return false;
    return expected_xy[2]>0&&expected_xy[3]>0;
}
// Map published descendant layout relative to the verified anchor through
// THIS draw's actual Stock matrix. D3D9's half-pixel convention is preserved.
inline std::array<float,4> stock_owned_draw_bounds(const std::array<float,4>& bounds,
    const std::array<float,4>& anchor,const std::array<float,16>& matrix,
    float viewport_x,float viewport_y,float viewport_width,float viewport_height) {
    std::array<float,4> result{INFINITY,INFINITY,-INFINITY,-INFINITY};
    for(unsigned corner=0;corner<4;++corner){
        const float x=bounds[(corner&1)?2:0]-anchor[0],y=bounds[(corner&2)?3:1]-anchor[1];
        const float w=x*matrix[3]+y*matrix[7]+matrix[15];if(!std::isfinite(w)||std::abs(w)<.0001f)return bounds;
        const float sx=viewport_x+((x*matrix[0]+y*matrix[4]+matrix[12])/w+1)*viewport_width*.5f+.5f;
        const float sy=viewport_y+(1-(x*matrix[1]+y*matrix[5]+matrix[13])/w)*viewport_height*.5f+.5f;
        if(!std::isfinite(sx+sy))return bounds;
        result[0]=std::min(result[0],sx);result[1]=std::min(result[1],sy);
        result[2]=std::max(result[2],sx);result[3]=std::max(result[3],sy);
    }
    return result;
}
// The Notification frame is a persistent presentation rectangle. Its first
// owned draw may occur mid-Glide; remove only the verified SlideWindow motion
// measured against the UI-owner-published Background layout. The actual draw
// remains untouched in the independent source.
inline std::array<float,4> stock_owned_stationary_frame(
    const std::array<float,4>& drawn_chrome,
    const std::array<float,4>& published_background,
    const std::array<float,4>& drawn_background) {
    const float dx=drawn_background[0]-published_background[0];
    const float dy=drawn_background[1]-published_background[1];
    return {drawn_chrome[0]-dx,drawn_chrome[1]-dy,
        drawn_chrome[2]-dx,drawn_chrome[3]-dy};
}
// Stock can center a native-size Drawable beyond its input Control.Area.
// Ownership still requires the caller's exact native resource/UV match and
// this exact owner-relative palette origin. This is not a larger hit box.
inline bool stock_centered_drawable_origin(const std::array<float,4>& control,
    float width,float height,float origin_x,float origin_y) {
    return width>0&&height>0&&std::isfinite(width+height+origin_x+origin_y)&&
        std::abs(origin_x+.5f+width*.5f-(control[0]+control[2])*.5f)<.01f&&
        std::abs(origin_y+.5f+height*.5f-(control[1]+control[3])*.5f)<.01f;
}
}
