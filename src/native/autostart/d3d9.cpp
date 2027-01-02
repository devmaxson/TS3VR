#include "win32_util.h"

#include <windows.h>
#include <d3d9.h>
#include <shlobj.h>

#include <filesystem>
#include "start_report.h"
#include "start_profile.h"
#include <iterator>
#include <string>

#pragma comment(linker, "/EXPORT:Direct3DCreate9=_Ts3vrDirect3DCreate9@4")
#pragma comment(linker, "/EXPORT:Direct3DCreate9Ex=_Ts3vrDirect3DCreate9Ex@8")

namespace {

using Create9 = IDirect3D9* (WINAPI*)(UINT);
using Create9Ex = HRESULT (WINAPI*)(UINT, IDirect3D9Ex**);
using StartVr = Create9 (WINAPI*)(const wchar_t*,ts3vr::StartSink,UINT,IDirect3D9**);

HMODULE proxy_module;

// Run once outside DllMain, after the supported game, all VR components
// and the first factory have been verified. No changes to the launcher,
// game files, Windows settings, or subsequent game sessions.
struct LaunchWindow {
    HMODULE module;
    DWORD_PTR saved,applied;
};
DWORD WINAPI end_launch_window(void* data) {
    const auto window=*static_cast<LaunchWindow*>(data);
    Sleep(8000);
    const bool restored=ts3vr::startup::restore_launch_mask(window.applied,window.saved);
    ts3vr::start_event(restored?"cpu-start=restored":"cpu-start=changed-or-unavailable");
    FreeLibraryAndExitThread(window.module,0);
}
void begin_launch_window() noexcept {
    using namespace ts3vr::startup;
    if(!intel_hybrid() || GetActiveProcessorGroupCount()!=1)return;
    const auto count=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    DWORD_PTR saved{}, system{};
    if(!GetProcessAffinityMask(GetCurrentProcess(),&saved,&system))return;
    const auto applied=launch_mask(true,count,saved);
    if(!applied)return;
    static LaunchWindow window{};
    window.saved=saved;
    window.applied=applied;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&window),&window.module))return;
    if(SetProcessAffinityMask(GetCurrentProcess(),applied)){
        if(const auto worker=CreateThread(nullptr,0,end_launch_window,&window,0,nullptr)){
            CloseHandle(worker);
            ts3vr::start_event("cpu-start=temporary");
            return;
        }
        restore_launch_mask(applied,saved);
    }
    FreeLibrary(window.module);
    ts3vr::start_event("cpu-start=unavailable");
}

template <class Function>
Function find_export(HMODULE module, const char* name) {
    return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
}

HMODULE system_d3d9() {
    static const HMODULE module = [] {
        wchar_t directory[MAX_PATH]{};
        UINT size = GetSystemWow64DirectoryW(directory, static_cast<UINT>(std::size(directory)));
        if (!size) size = GetSystemDirectoryW(directory, static_cast<UINT>(std::size(directory)));
        if (!size || size >= std::size(directory)) return HMODULE{};
        const auto path = std::filesystem::path(directory) / L"d3d9.dll";
        return LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }();
    return module;
}

Create9 flat(const char* reason) noexcept {
    ts3vr::start_event(reason);
    ts3vr::start_event("mode=windows-d3d9");
    return nullptr;
}

Create9 start_vr(UINT sdk, IDirect3D9*& first) {
    using ts3vr::start_event;
    using namespace ts3vr::startup;
    wchar_t executable[32768]{};
    const DWORD length=GetModuleFileNameW(nullptr,executable,DWORD(std::size(executable)));
    if (!length || length>=std::size(executable)) return nullptr;
    const std::filesystem::path path(executable);
    const auto name=path.filename();
    const bool ts3w=_wcsicmp(name.c_str(),L"TS3W.exe")==0;
    if (!ts3w && _wcsicmp(name.c_str(),L"TS3.exe")!=0) return nullptr;

    wchar_t logsPath[MAX_PATH]{};
    bool blocked=false;
    if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,logsPath))) {
        std::error_code ec;
        blocked=std::filesystem::exists(std::filesystem::path(logsPath)/L"TS3VR"/L"NoLocalLogs",ec);
    }
    const bool reports=!blocked && GetPrivateProfileIntW(L"VR",L"LocalLogs",1,
        (ts3vr::module_directory(proxy_module)/L"TS3VR"/L"Start.ini").c_str())!=0;
    if(reports) {
        ts3vr::begin_start_report();
        start_event("setup=0.9.1");
        SYSTEM_INFO cpu{}; GetNativeSystemInfo(&cpu);
        ts3vr::start_result("logical-processors",int(cpu.dwNumberOfProcessors));
        MEMORYSTATUSEX m{}; m.dwLength=sizeof(m);
        if(GlobalMemoryStatusEx(&m)) ts3vr::start_result("ram-gib",int((m.ullTotalPhys+(1ULL<<29))>>30));
    }
    start_event(ts3w?"game=TS3W.exe":"game=TS3.exe");
    const auto folder=ts3vr::module_directory(proxy_module)/L"TS3VR";
    const auto config=folder/L"Start.ini";
    wchar_t mode[12]{};
    GetPrivateProfileStringW(L"VR",L"Mode",L"Off",mode,DWORD(std::size(mode)),config.c_str());
    if (_wcsicmp(mode,L"Auto")!=0) return flat("vr-off-or-no-config");

    const auto build=ts3vr::inspect_game_build(path);
    if (*build.sha256) start_event((std::string("exe-sha256=")+build.sha256).c_str());
    if (!build.profile) return flat(build.reason);
    start_event(build.profile);
    for (const auto nameHint: {"dxgi.dll","dinput8.dll","winmm.dll","version.dll","ddraw.dll","TS3Patch.asi"}) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(path.parent_path()/nameHint,ec))
            start_event((std::string("present=")+nameHint).c_str());
    }
    const auto dll=folder/L"ts3vr_runtime.dll";
    const auto dxvk=folder/L"d3d9_dxvk.dll";
    if (const auto missing=missing_component(folder)) return flat(missing);
    // Keep the existing UI fallbacks usable on an incomplete local bundle.
    std::error_code ec;
    if (!std::filesystem::is_regular_file(folder/L"ts3vr-symbols"/L"time-controls.png",ec))
        start_event("missing-control-atlas");
    if (!std::filesystem::is_regular_file(folder/L"ts3vr-stock-hands.bin",ec))
        start_event("missing-hand-mesh");

    Defaults defaults;
    if (!apply_profile(config,defaults)) return flat("invalid-profile");
    wchar_t chosen[32768]{};
    if (!GetEnvironmentVariableW(L"XR_RUNTIME_JSON",nullptr,0) &&
        GetPrivateProfileStringW(L"OpenXR",L"RuntimeJson",L"",chosen,DWORD(std::size(chosen)),config.c_str())) {
        auto manifest=std::filesystem::path(chosen);
        if (manifest.is_relative()) manifest=folder/manifest;
        if (!std::filesystem::is_regular_file(manifest) || !defaults.set(L"XR_RUNTIME_JSON",manifest.c_str()))
            return flat("runtime-manifest-unavailable");
    }
    defaults.set(L"DXVK_LOG_LEVEL",L"none");
    wchar_t local[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local))) {
        const auto fallback=std::filesystem::path(local)/L"TS3VR"/L"hand-ui-calibration.local.txt";
        GetPrivateProfileStringW(L"VR",L"HandCalibration",L"",chosen,DWORD(std::size(chosen)),config.c_str());
        const auto file=*chosen?std::filesystem::path(chosen):fallback;
        defaults.set(L"TS3VR_HAND_UI_CALIBRATION_FILE",(file.is_relative()?folder/file:file).c_str());
    }
    // Only this particular LoadLibrary gets the synchronous initialization flag.
    HMODULE runtime=nullptr;
    {
        Defaults signal;
        SetLastError(ERROR_SUCCESS);
        if (GetEnvironmentVariableW(L"TS3VR_APPLICATION_LOCAL_INITIALIZE",nullptr,0) ||
            GetLastError()!=ERROR_ENVVAR_NOT_FOUND ||
            !signal.set(L"TS3VR_APPLICATION_LOCAL_INITIALIZE",L"1")) return flat("runtime-init-busy");
        runtime=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!runtime) ts3vr::start_result("load-error",int(GetLastError()));
    }
    const auto initialize=find_export<StartVr>(runtime,"TS3VRStartApplicationLocalV2");
    if (!initialize) return flat("runtime-not-loaded-or-incompatible");
    auto create=initialize(dxvk.c_str(),reports?ts3vr::report_event:nullptr,sdk,&first);
    if (!create || !first) return flat("vr-init-failed");
    defaults.keep=true;
    start_event("mode=vr-factory");
    if(ts3w)begin_launch_window();
    return create;
}

} // namespace

extern "C" IDirect3D9* WINAPI Ts3vrDirect3DCreate9(UINT sdk_version) {
    IDirect3D9* first=nullptr;
    // The local static serializes startup. A failed first attempt stays flat
    // for the process, including subsequent Direct3DCreate9 calls.
    static const Create9 factory=[&]() -> Create9 {
        try { return start_vr(sdk_version,first); }
        catch (...) { return flat("startup-exception"); }
    }();
    if (factory) return first ? first : factory(sdk_version);
    const auto fallback=find_export<Create9>(system_d3d9(),"Direct3DCreate9");
    return fallback ? fallback(sdk_version) : nullptr;
}

extern "C" HRESULT WINAPI Ts3vrDirect3DCreate9Ex(UINT sdk_version, IDirect3D9Ex** factory) {
    const auto create = find_export<Create9Ex>(system_d3d9(), "Direct3DCreate9Ex");
    if (create) return create(sdk_version, factory);
    if (factory) *factory = nullptr;
    return D3DERR_NOTAVAILABLE;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        proxy_module = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}
