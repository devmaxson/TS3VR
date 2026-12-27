#pragma once
#include <array>
#include <filesystem>
#include <string>
#include <vector>
#include <d3d9.h>

namespace ts3vr {
// These are presentation transforms only. There is no Sims state in this store.
struct HandUiAdjustment {
    float x=0,y=0,z=0,pitch=0,yaw=0,roll=0,scale=1;
};
struct HandUiCalibration {
    std::array<HandUiAdjustment,4> surfaces{}; // global back/palm, Sim back/palm
    bool active=false;
    bool debug_rays=false;
    bool skin_editing=false;
    bool pose_editing=false; // explicit F5 mode; internal layout never writes a hand pose
    bool recenter_requested=false;
    float skin_tone=.5f; // vertical coordinate in the installed native SkinToneRamp
    unsigned selected=0;
    unsigned layout_slot=0; // three user-authored layouts; presentation only
    unsigned revision=0;
    std::wstring status;
    struct Element {unsigned panel=0;uint32_t id=0;float x=0,y=0,scale=1;};
    std::vector<Element> elements;
    uint32_t selected_element=0;
};
bool hand_ui_calibration_read(const std::filesystem::path&,HandUiCalibration&);
bool hand_ui_calibration_save(const std::filesystem::path&,const HandUiCalibration&);
const HandUiCalibration& hand_ui_calibration_tick();
IDirect3DTexture9* hand_ui_calibration_texture(IDirect3DDevice9*);
IDirect3DTexture9* hand_ui_calibration_toolbar_texture(IDirect3DDevice9*);
void hand_ui_calibration_action(unsigned action);
void hand_ui_calibration_release();
bool hand_ui_calibration_take_capture();
HandUiCalibration& hand_ui_calibration_edit();
HandUiCalibration::Element& hand_ui_calibration_element(unsigned panel,uint32_t id);
void hand_ui_calibration_mirror(bool copy_only=false);
// Isolated development desktop: same hotkey handler, no global keyboard hook.
void hand_ui_calibration_background_key(DWORD code);
}
