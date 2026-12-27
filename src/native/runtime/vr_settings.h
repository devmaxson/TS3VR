#pragma once
#include <atomic>

namespace ts3vr {
// Only the start of a direct finger pickup is optional. A held transaction
// keeps its original owner through release, even if the settings change.
enum DirectGrab : unsigned {
    GrabSims = 1, GrabLiveObjects = 2, GrabBuildBuyObjects = 4,
    GrabAll = GrabSims | GrabLiveObjects | GrabBuildBuyObjects
};
constexpr bool valid_direct_grabs(int mask) { return (unsigned(mask) & ~unsigned(GrabAll)) == 0; }
constexpr bool direct_object_enabled(unsigned mask, unsigned mode) {
    return mode == 1 ? (mask & GrabLiveObjects) != 0 :
        (mode == 2 || mode == 3) && (mask & GrabBuildBuyObjects) != 0;
}
unsigned vr_direct_grabs();
struct VrOptions { int mirrored, scale, turn, eye, session_eye, recenter, smooth, rate; int marker_pulse=1; int direct_grabs=GrabAll; int pie_anchor=0, pie_size=92, pie_stick=0, wrist_angle=0; };
inline std::atomic<int> hand_panel_tilt_degrees{0};
constexpr bool valid_wrist_angle(int degrees) {
    return degrees >= -20 && degrees <= 20 && degrees % 5 == 0;
}
int vr_eye_profile_percent();
bool vr_pie_at_target();
bool vr_pie_stick();
float vr_pie_scale();
bool vr_marker_pulse_enabled();
void stock_options_service();
bool vr_options_exchange(int operation, VrOptions& data);
void vr_settings_load(bool& mirrored, float& scale);
void vr_settings_apply_pending();
}
