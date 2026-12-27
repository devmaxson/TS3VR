bool lot_full_eye_planes_enabled(){
    static const bool enabled=[] {wchar_t v[4]{};
        return GetEnvironmentVariableW(L"TS3VR_FIX_LOT_FULL_EYE_PLANES",v,4)>0&&v[0]==L'1';}();
    return enabled;
}
// Rank-only refinement. The original selector's sphere can overlap an Eye while the actual
// lot bounds AND the current exterior proxy sphere are completely beyond the same side.
struct LotEyeSides {
    struct Plane { float x, y, z, offset; };
    Plane sides[2][4]{};
    bool valid = false;

    void prepare(const SimsCameraTransform& god, const OpenXREyeRenderView (&views)[2]) {
        for (unsigned eye = 0; eye < 2; ++eye) {
            SimsCameraTransform pose{};
            if (!build_stock_eye_transform(god, views, eye, pose)) return;
            const float tangents[2]{std::tan(views[eye].angle_left), std::tan(views[eye].angle_right)};
            if (!std::isfinite(tangents[0]) || !std::isfinite(tangents[1]) ||
                tangents[1] <= tangents[0]) return;
            for (unsigned side = 0; side < 2; ++side) {
                const float sign = side == 0 ? 1.f : -1.f;
                float normal[3]{};
                for (unsigned axis = 0; axis < 3; ++axis)
                    normal[axis] = sign * (pose.value[0][axis] + tangents[side] * pose.value[2][axis]);
                if (!normalize3(normal)) return;
                const float offset = -(normal[0]*pose.value[3][0] + normal[1]*pose.value[3][1] +
                                       normal[2]*pose.value[3][2]);
                if (!std::isfinite(offset)) return;
                sides[eye][side] = {normal[0],normal[1],normal[2],offset};
            }
            const float vertical[2]{std::tan(views[eye].angle_down),std::tan(views[eye].angle_up)};
            if(!std::isfinite(vertical[0])||!std::isfinite(vertical[1])||vertical[1]<=vertical[0])return;
            for(unsigned side=0;side<2;++side){
                const float sign=side==0?1.f:-1.f;float normal[3]{};
                for(unsigned axis=0;axis<3;++axis)normal[axis]=sign*(pose.value[1][axis]+vertical[side]*pose.value[2][axis]);
                if(!normalize3(normal))return;
                const float offset=-(normal[0]*pose.value[3][0]+normal[1]*pose.value[3][1]+normal[2]*pose.value[3][2]);
                if(!std::isfinite(offset))return;
                sides[eye][side+2]={normal[0],normal[1],normal[2],offset};
            }
        }
        valid = true;
    }

    bool outside_both(const unsigned char* lot, const unsigned char* renderer) const {
        if (!valid || !renderer || !selector_work::check(renderer, 0x37c)) return false;
        const auto image_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        if (*reinterpret_cast<const uintptr_t*>(renderer) != image_base + 0xc68f04 ||
            *reinterpret_cast<const unsigned char* const*>(renderer + 0x18) != lot) return false;
        const auto* proxy = *reinterpret_cast<const unsigned char* const*>(renderer + 0x378);
        if (!stock_scene_field_readable(proxy, 0x80)) return false;
        if (*reinterpret_cast<const uintptr_t*>(proxy) != image_base + 0xbf97f8) return false;
        SimsVector3 low{}, high{};
        SimsVector4 sphere{};
        std::memcpy(&low, lot + 0x230, sizeof(low));
        std::memcpy(&high, lot + 0x240, sizeof(high));
        std::memcpy(&sphere, proxy + 0x70, sizeof(sphere));
        const auto finite=[](float x){return std::isfinite(x);};
        if (!finite(low.x) || !finite(low.y) || !finite(low.z) || !finite(high.x) ||
            !finite(high.y) || !finite(high.z) || high.x <= low.x || high.z <= low.z ||
            high.y <= low.y || !finite(sphere.x) || !finite(sphere.y) ||
            !finite(sphere.z) || !finite(sphere.w) || sphere.w <= 0) return false;
        for (const auto& eye : sides) {
            bool outside = false;
            for (unsigned side=0;side<(lot_full_eye_planes_enabled()?4u:2u);++side) {
                const Plane& p=eye[side];
                const float box_edge = p.offset + p.x*(p.x >= 0 ? high.x : low.x) +
                    p.y*(p.y >= 0 ? high.y : low.y) + p.z*(p.z >= 0 ? high.z : low.z);
                const float sphere_edge = p.offset + p.x*sphere.x + p.y*sphere.y + p.z*sphere.z + sphere.w;
                if (box_edge < -0.01f && sphere_edge < -0.01f) outside = true;
            }
            if (!outside) return false;
        }
        return true;
    }
};
