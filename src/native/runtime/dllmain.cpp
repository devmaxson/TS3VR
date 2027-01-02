#include "d3d9_hooks.h"
#include "game_build.h"
#include "openxr_session.h"
#include <d3d9.h>
#include "window_support.h"
#include "log.h"
#include "openxr_probe.h"
#include <openxr/openxr.h>
#include "win32_util.h"

#include <windows.h>

#include <atomic>
#include <filesystem>
#include <iterator>

#pragma comment(linker, "/EXPORT:TS3VRStartApplicationLocalV2=_Ts3vrStartApplicationLocalV2@16")

namespace {

HMODULE runtime_module = nullptr;
std::atomic<bool> initialization_started{false};

}  // namespace

extern "C" ts3vr::Direct3DFactory WINAPI Ts3vrStartApplicationLocalV2(
        const wchar_t* dxvk_path, ts3vr::StartSink sink, UINT sdk, IDirect3D9** first) {
    using namespace ts3vr;
    if (!dxvk_path || !first || initialization_started.exchange(true)) return nullptr;
    *first=nullptr;
    attach_start_sink(sink);
    start_event("runtime-v2");
    // A newer proxy can know a game build that an older runtime cannot handle.
    if (!current_game_supported()) { start_event("runtime-profile-mismatch"); return nullptr; }
    Log::instance().quiet();
    const auto probe=probe_openxr(module_directory(runtime_module)/L"openxr_loader.dll",
        [](const std::string& line) { Log::instance().write("openxr",line); });
    start_result("xr-result",probe.final_result);
    if (!probe.loader_loaded) { start_event("xr-loader-unavailable"); return nullptr; }
    // The short-lived probe and the real Vulkan instance are separate.
    // If a waking runtime failed the probe, give the real instance one
    // chance. Never skip its own instance, system or graphics checks.
    const bool retry_runtime = probe.final_result==XR_ERROR_RUNTIME_FAILURE && probe.vulkan_extension_available;
    if (!probe.instance_created && !retry_runtime) { start_event("xr-instance-unavailable"); return nullptr; }
    if (!probe.hmd_system_available && !retry_runtime) { start_event("no-headset"); return nullptr; }
    if (!probe.vulkan_extension_available) { start_event("xr-vulkan-unavailable"); return nullptr; }
    // The XR action set is decided at instance creation, before game observers.
    openxr_session_set_controller_input_enabled(controller_input_requested());
    if (!openxr_study_negotiate()) { start_event("vulkan-negotiation-failed"); return nullptr; }
    const auto dxvk=LoadLibraryExW(dxvk_path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dxvk) { start_result("dxvk-load-error",int(GetLastError())); return nullptr; }
    const auto backend=reinterpret_cast<Direct3DFactory>(GetProcAddress(dxvk,"Direct3DCreate9"));
    IDirect3D9* api=backend ? backend(sdk) : nullptr;
    if (!api) { start_event("dxvk-factory-unavailable"); return nullptr; }
    const auto create=install_application_local_d3d9(backend,api);
    if (!create) { api->Release(); start_event("d3d9-attach-failed"); return nullptr; }
    *first=api;
    Log::instance().write("runtime","application-local startup selected the existing Vulkan renderer");
    return create;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        runtime_module = instance;
        DisableThreadLibraryCalls(instance);

    }
    return TRUE;
}
