#include "ensure_directory.h"
#include "vr_settings.h"
#include "window_support.h"
#include "god_navigation.h"
#include "log.h"

#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>

namespace ts3vr {
namespace {
using Options=VrOptions;
bool valid(const Options& v) {
    return (v.mirrored == 0 || v.mirrored == 1) &&
        v.scale >= 35 && v.scale <= 250 &&
        (v.turn == 30 || v.turn == 45 || v.turn == 60 || v.turn == 90) &&
        (v.eye == 70 || v.eye == 85 || v.eye == 100) &&
        (v.smooth == 0 || v.smooth == 1) && (v.rate == 45 || v.rate == 90 || v.rate == 135) &&
        (v.marker_pulse == 0 || v.marker_pulse == 1) && valid_direct_grabs(v.direct_grabs) &&
        (v.pie_anchor==0||v.pie_anchor==1) && (v.pie_stick==0||v.pie_stick==1) &&
        valid_wrist_angle(v.wrist_angle) && (v.pie_size==92||v.pie_size==75||v.pie_size==85||v.pie_size==100||v.pie_size==115);
}
std::filesystem::path file;
std::mutex settings_mutex;
Options factory{}, current{};
std::atomic<bool> pending{false};
std::atomic<unsigned> direct_grabs{GrabAll};
std::atomic<bool> marker_pulse_enabled{true},pie_at_target{true},pie_stick{true};
std::atomic<int> pie_size_percent{85};
bool recenter_pending = false;
bool* mirror_target = nullptr;
float* scale_target = nullptr;

std::filesystem::path settings_path() {
    wchar_t path[32768]{};
    auto size = DWORD(0);
    if (size && size < std::size(path)) return path;
    if (window_support_active()) {
        size = DWORD(0);
        if (size && size < std::size(path)) return std::filesystem::path(path)/L"TS3VR"/L"vr-settings.ini";
        return Log::instance().path().parent_path()/L"vr-settings.ini";
    }
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,path))) return {};
    return std::filesystem::path(path)/L"TS3VR"/L"vr-settings.ini";
}
int read(const wchar_t* section,const wchar_t* key,int initial) {
    return file.empty() ? initial : int(GetPrivateProfileIntW(section,key,initial,file.c_str()));
}
bool save(const Options& v) {
    if (file.empty()) return false;
    std::error_code error;
    ts3vr::ensure_directory(file.parent_path(),error);
    if (error) return false;
    wchar_t temp[MAX_PATH]{};
    if (!GetTempFileNameW(file.parent_path().c_str(),L"tvr",0,temp)) return false;
    const bool exists = std::filesystem::exists(file,error);
    bool ok = !error && (!exists || CopyFileW(file.c_str(),temp,FALSE));
    auto put = [&](const wchar_t* section,const wchar_t* key,int n) {
        return WritePrivateProfileStringW(section,key,std::to_wstring(n).c_str(),temp) != FALSE;
    };
    ok = ok && put(L"Controls",L"Mirrored",v.mirrored) &&
         put(L"Controls",L"DirectGrabs",v.direct_grabs) &&
         put(L"Interface",L"HandScalePercent",v.scale) &&
         put(L"Interface",L"WristAngle",v.wrist_angle) &&
         put(L"Interface",L"PieStick",v.pie_stick) &&
         put(L"Interface",L"PieAnchor",v.pie_anchor) && put(L"Interface",L"PieSizePercent",v.pie_size) &&
         put(L"Interface",L"SpecialMarkerPulse",v.marker_pulse) && put(L"Navigation",L"SnapTurnDegrees",v.turn) &&
         put(L"Navigation",L"SmoothTurn",v.smooth) && put(L"Navigation",L"TurnRate",v.rate) &&
         put(L"Graphics",L"EyePercent",v.eye);
    if (ok) {
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,temp);
        ok = MoveFileExW(temp,file.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    }
    if (!ok) DeleteFileW(temp);
    return ok;
}
void apply() {
    *mirror_target = current.mirrored != 0;
    *scale_target = current.scale * .01f;
    god_snap_turn_degrees = current.turn;
    god_smooth_turn = current.smooth != 0;
    god_turn_rate = current.rate;
    direct_grabs.store(unsigned(current.direct_grabs), std::memory_order_relaxed);
    marker_pulse_enabled.store(current.marker_pulse != 0, std::memory_order_relaxed);
    pie_stick.store(current.pie_stick==1,std::memory_order_relaxed);
    pie_at_target.store(current.pie_anchor==1,std::memory_order_relaxed);
    hand_panel_tilt_degrees.store(current.wrist_angle,std::memory_order_relaxed);
    pie_size_percent.store(current.pie_size,std::memory_order_relaxed);
    if (recenter_pending) god_navigation_reset_requested = true;
    recenter_pending = false;
}
}
unsigned vr_direct_grabs() { return direct_grabs.load(std::memory_order_relaxed); }
bool vr_marker_pulse_enabled() {
    return marker_pulse_enabled.load(std::memory_order_relaxed);
}
bool vr_pie_stick(){return pie_stick.load(std::memory_order_relaxed);}
bool vr_pie_at_target(){return pie_at_target.load(std::memory_order_relaxed);}
float vr_pie_scale(){return pie_size_percent.load(std::memory_order_relaxed)*.01f;}
int vr_eye_profile_percent() {
    wchar_t profile[8]{};
    if (GetEnvironmentVariableW(L"TS3VR_VULKAN_EYE_PROFILE",profile,8)==5) {
        if (std::wcscmp(profile,L"Eye70")==0) return 70;
        if (std::wcscmp(profile,L"Eye85")==0) return 85;
    }
    return 100;
}
void vr_settings_load(bool& mirrored,float& scale) {
    std::lock_guard<std::mutex> guard(settings_mutex);
    if (mirror_target) return;
    file = settings_path();
    mirror_target = &mirrored;
    scale_target = &scale;
    const int launch_eye=vr_eye_profile_percent();
    factory = {int(mirrored),int(std::lround(scale*100)),45,100,0,0,0,90};
    current = factory;
    // Zero disables every pickup. A malformed INI value must not turn
    // into that explicit choice through GetPrivateProfileInt's conversion.
    wchar_t mask[4]{};
    if (!file.empty() && GetPrivateProfileStringW(L"Controls",L"DirectGrabs",L"",mask,
            DWORD(std::size(mask)),file.c_str()) == 1 && valid_direct_grabs(mask[0]-L'0'))
        current.direct_grabs = mask[0]-L'0';
    current.marker_pulse = read(L"Interface",L"SpecialMarkerPulse",factory.marker_pulse)==0?0:1;
    current.pie_stick=read(L"Interface",L"PieStick",factory.pie_stick)==1?1:0;
    current.pie_anchor=read(L"Interface",L"PieAnchor",factory.pie_anchor)==1?1:0;
    const int tilt=read(L"Interface",L"WristAngle",0);
    if(valid_wrist_angle(tilt))current.wrist_angle=tilt;
    const int pie=read(L"Interface",L"PieSizePercent",factory.pie_size);
    if(pie==92||pie==75||pie==85||pie==100||pie==115)current.pie_size=pie;
    current.mirrored = read(L"Controls",L"Mirrored",factory.mirrored)!=0;
    int size = read(L"Interface",L"HandScalePercent",factory.scale);
    if (size>=35 && size<=250) current.scale=size;
    int turn = read(L"Navigation",L"SnapTurnDegrees",45);
    if (turn==30 || turn==45 || turn==60 || turn==90) current.turn=turn;
    current.smooth = read(L"Navigation",L"SmoothTurn",0)==1;
    const int rate=read(L"Navigation",L"TurnRate",90);
    if (rate==45 || rate==90 || rate==135) current.rate=rate;
    const int eye=read(L"Graphics",L"EyePercent",launch_eye);
    current.eye=(eye==70 || eye==85 || eye==100)?eye:launch_eye;
    current.session_eye = factory.session_eye = current.eye;
    if (current.eye!=launch_eye) SetEnvironmentVariableW(L"TS3VR_VULKAN_EYE_PROFILE",current.eye==70?L"Eye70":current.eye==85?L"Eye85":L"HQ");
    apply();
    Log::instance().write("vr-settings","loaded smooth="+std::to_string(current.smooth)+" rate="+std::to_string(current.rate)+" mirrored="+std::to_string(current.mirrored)+" scale="+std::to_string(scale)+" snap="+std::to_string(current.turn)+" eye="+std::to_string(current.eye)+" marker_pulse="+std::to_string(current.marker_pulse)+" direct_grabs="+std::to_string(current.direct_grabs)+" pie_anchor="+std::to_string(current.pie_anchor)+" pie_size="+std::to_string(current.pie_size)+" pie_stick="+std::to_string(current.pie_stick));
}
void vr_settings_apply_pending() {
    static ULONGLONG next_check=0;
    const auto now=GetTickCount64();
    if (now>=next_check) { next_check=now+180; stock_options_service(); }
    if (!pending.exchange(false)) return;
    std::lock_guard<std::mutex> guard(settings_mutex);
    apply();
}
// The dialog owns its working copy until the stock confirmation event.
// No managed calls or disk I/O take place in the render path.
bool vr_options_exchange(int op, VrOptions& values) {
    try {
        std::lock_guard<std::mutex> guard(settings_mutex);
        auto* data=&values;
        if (!mirror_target) return false;
        if (op==0 || op==1) { *data = op==0?current:factory; return 1; }
        if (op!=2 || !valid(*data) || !save(*data)) return 0;
        const int active = current.session_eye;
        current = *data;
        current.session_eye = active;
        recenter_pending |= current.recenter!=0;
        current.recenter = 0;
        pending = true;
        Log::instance().write("vr-settings","stock confirm smooth="+std::to_string(current.smooth)+" rate="+std::to_string(current.rate)+" mirrored="+std::to_string(current.mirrored)+" scale="+std::to_string(current.scale)+" snap="+std::to_string(current.turn)+" eye="+std::to_string(current.eye)+" marker_pulse="+std::to_string(current.marker_pulse)+" direct_grabs="+std::to_string(current.direct_grabs)+" pie_anchor="+std::to_string(current.pie_anchor)+" pie_size="+std::to_string(current.pie_size)+" pie_stick="+std::to_string(current.pie_stick));
        return 1;
    } catch (...) { return 0; }
}
}
