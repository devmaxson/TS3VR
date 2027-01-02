#pragma once
#include <windows.h>
#include <intrin.h>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>
#include <utility>
#include <cwchar>

namespace ts3vr::startup {
// The 32-bit process mask cannot represent a larger group. Never
// reconstruct an unrestricted mask or override a user's narrower one.
inline DWORD_PTR launch_mask(bool hybrid, DWORD count, DWORD_PTR original) noexcept {
    if(!hybrid || count<2 || count>sizeof(DWORD_PTR)*8 || !original ||
       !(original & (original-1))) return 0;
    return original & (DWORD_PTR{0}-original);
}
inline bool intel_hybrid() noexcept {
    int cpu[4]{};
    __cpuid(cpu,0);
    if(cpu[0]<7 || cpu[1]!=0x756e6547 || cpu[3]!=0x49656e69 || cpu[2]!=0x6c65746e)
        return false;
    __cpuidex(cpu,7,0);
    return (cpu[3] & (1<<15))!=0;
}
inline bool restore_launch_mask(DWORD_PTR applied,DWORD_PTR saved) noexcept {
    DWORD_PTR current{},system{};
    return applied && saved && GetProcessAffinityMask(GetCurrentProcess(),&current,&system)
        && current==applied && !(saved & ~system)
        && SetProcessAffinityMask(GetCurrentProcess(),saved)!=FALSE;
}
// Only process-local defaults. A failed VR start must not leave the profile
// or a runtime override behind for subsequent Windows D3D9 initialization.
struct Defaults {
    std::vector<std::wstring> added;
    bool keep = false;
    bool set(const std::wstring& name, const wchar_t* value) {
        SetLastError(ERROR_SUCCESS);
        if (GetEnvironmentVariableW(name.c_str(),nullptr,0) || GetLastError()!=ERROR_ENVVAR_NOT_FOUND) return true;
        added.push_back(name);
        if (SetEnvironmentVariableW(name.c_str(),value)) return true;
        added.pop_back();
        return false;
    }
    ~Defaults() {
        if (!keep) for (const auto& name: added) SetEnvironmentVariableW(name.c_str(),nullptr);
    }
};

inline bool apply_profile(const std::filesystem::path& config, Defaults& defaults) {
    wchar_t section[32768]{};
    const DWORD size=GetPrivateProfileSectionW(L"Profile",section,DWORD(std::size(section)),config.c_str());
    if (!size || size >= std::size(section)-2) return false;
    bool valid=false;
    for (const wchar_t* next=section; *next; next+=std::wcslen(next)+1) {
        const std::wstring setting(next);
        const auto delimiter=setting.find(L'=');
        if (delimiter==std::wstring::npos || delimiter+1==setting.size()) continue;
        const auto key=setting.substr(0,delimiter);
        if (key!=L"TS3VR_STEREO_WORLD_REPLAY") continue;
        if (!defaults.set(L"TS3VR_PERF_RESOURCE_QUERY_HINTS",L"0")) return false;
        if (!defaults.set(L"TS3VR_FIX_PICK_SUBMISSION_RECEIPT",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_GOD_PICK_OBSERVATION",L"1")) return false;
        if (!defaults.set(L"TS3VR_INTERNAL_WORLD_MAX_PIXELS",L"0")) return false;
        if (!defaults.set(L"TS3VR_FIX_AUDIO_HMD_CAMERA",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_HAND_ATLAS_DIRTY",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_GOD_TRIGGER_RELEASE",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_UI_UPLOAD_VERTICES",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_SOURCE_CAMERA_TARGET_RESTORE",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_SELECTOR_READ_REGIONS",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_SELECTOR_PARALLEL",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_UI_UV_GATE",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_SELECTOR_QUERY_REUSE",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_GOD_RELEASE_RESERVATION",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_EYE_TREE_NEAR_FADE",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_PERSONAL_COPY_STATE",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_STEREO_REFERENCE_LIFETIME",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_HMD_NEARBY_LOD_METRIC",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_STOCK_FOCUS_CONTEXT",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_UI_TEXTURE_SCOPE",L"1")) return false;
        if (!defaults.set(L"TS3VR_UI_UPLOAD_MIRROR",L"1")) return false;
        if (!defaults.set(L"TS3VR_INTERNAL_WORLD_SCALE",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_EYE_FOV_SCALAR",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_INITIAL_GOD_ANCHOR",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_RESOURCE_READ_PHASE",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_EYE_NEAR_CLIP",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_EYE_NEAR_FADE",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_DETACHED_LOD_INTEREST",L"1")) return false;
        if (!defaults.set(L"TS3VR_GOD_NAVIGATION",L"1")) return false;
        if (!defaults.set(L"TS3VR_GOLDEN_WORLD_PROFILE",L"0")) return false;
        if (!defaults.set(L"TS3VR_HAND_UI_RAYS",L"0")) return false;
        if (!defaults.set(L"TS3VR_PERF_XR_BACKGROUND_DELAY",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_HMD_LOT_OBSTRUCTION_CAMERA",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_LOT_EYE_BOUNDS_RANK",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_LOT_RANK_STABILITY",L"0")) return false;
        if (!defaults.set(L"TS3VR_FIX_OFFVIEW_TRANSLATION_CONTINUITY",L"1")) return false;
        if (!defaults.set(L"TS3VR_PERF_EYE_FADE_CONTROLLER_SCOPE",L"0")) return false;
        if (!defaults.set(L"TS3VR_FIX_LOT_PHYSICAL_RANK",L"0")) return false;
        if (!defaults.set(L"TS3VR_PERF_OFFVIEW_READ_SCOPE",L"0")) return false;
        if (!defaults.set(L"TS3VR_FIX_VISIBLE_CAPACITY_RANK",L"0")) return false;
        if (!defaults.set(L"TS3VR_FIX_OFFVIEW_SPARE_REUSE",L"1")) return false;
        if (!defaults.set(L"TS3VR_FIX_LOT_FULL_EYE_PLANES",L"0")) return false;
        if (!defaults.set(L"TS3VR_VULKAN_WORLD_STUDY",L"1")) return false;
        if (!defaults.set(L"TS3VR_VULKAN_LATE_WAIT",L"1")) return false;
        if (!defaults.set(L"TS3VR_VULKAN_ORDERLY_QUIT",L"1")) return false;
        if (!defaults.set(L"TS3VR_FRAME_SAMPLES_COMPACT",L"0")) return false;
        if (!defaults.set(L"TS3VR_LOT_NEIGHBORHOOD",L"1")) return false;
        if (!defaults.set(L"TS3VR_VULKAN_OWNER_INPUTS",L"1")) return false;
        if (!defaults.set(L"TS3VR_VULKAN_UPLOAD_TRANSPORT",L"1")) return false;
        if (!defaults.set(L"TS3VR_VULKAN_EYE_PROFILE",L"HQ")) return false;
        if (!defaults.set(L"TS3VR_FRAME_ARCH_MODE",L"0")) return false;
        if (!defaults.set(L"TS3VR_LOT_ADAPTIVE",L"1")) return false;
        if (!defaults.set(L"TS3VR_WATER_PER_EYE",L"0")) return false;
        if (!defaults.set(L"TS3VR_LOCAL_SIM_RULES_PROFILE",L"compact")) return false;
        if (!defaults.set(L"TS3VR_INTERNAL_WORLD_NATIVE_EYES",L"1")) return false;
        if (!defaults.set(L"TS3VR_DETAIL_TRIAL",L"1")) return false;
        if (!defaults.set(L"TS3VR_EXTERIOR_SHADOW_RANGE",L"district")) return false;
        if (!defaults.set(L"TS3VR_LIGHT_SLICE_STUDY",L"1")) return false;
        if (!defaults.set(L"TS3VR_CONTROLLER_INPUT",L"1")) return false;
        if (!defaults.set(L"TS3VR_SPATIAL_PIE",L"1")) return false;
        if (!defaults.set(L"TS3VR_SPATIAL_PIE_STOCK_UI_SOURCE",L"1")) return false;
        if (!defaults.set(L"TS3VR_HAND_UI",L"1")) return false;
        if (!defaults.set(L"TS3VR_WORLD_INFO",L"1")) return false;
        if (!defaults.set(L"TS3VR_XR_COPY_BACKBUFFER",L"1")) return false;
        if (!defaults.set(L"TS3VR_STOCK_EYE_RENDER",L"1")) return false;
        if (!defaults.set(L"TS3VR_STOCK_EYE_PRESENTATION",L"1")) return false;
        if (!defaults.set(L"TS3VR_STOCK_SCENE_TRAVERSAL_EYE",L"1")) return false;
        if (!defaults.set(L"TS3VR_STOCK_HMD_LOD_AUTHORITY",L"1")) return false;
        if (!defaults.set(L"TS3VR_STOCK_HMD_CENTER_CUTAWAY",L"1")) return false;
        if (!defaults.set(L"TS3VR_STOCK_HMD_CAMERA_VISIBILITY",L"1")) return false;
        if (!defaults.set(L"TS3VR_STOCK_HMD_VIEW_ADMISSION",L"1")) return false;
        if (!defaults.set(key,setting.c_str()+delimiter+1)) return false;
        valid=true;
    }
    // A truncated preset with just an unrelated option is not a VR profile.
    wchar_t stereo[2]{};
    return valid && GetEnvironmentVariableW(L"TS3VR_STEREO_WORLD_REPLAY",stereo,2)==1 && stereo[0]==L'1';
}

inline const char* missing_component(const std::filesystem::path& folder) {
    for (const auto& entry : {std::pair{L"ts3vr_runtime.dll","missing-runtime"},
                              std::pair{L"d3d9_dxvk.dll","missing-dxvk"},
                              std::pair{L"openxr_loader.dll","missing-xr-loader"},
                              std::pair{L"wineopenxr.dll","missing-xr-relay"}}) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(folder / entry.first,ec)) return entry.second;
    }
    return nullptr;
}
} // namespace ts3vr::startup
