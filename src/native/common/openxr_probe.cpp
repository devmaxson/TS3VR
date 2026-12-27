#include "openxr_probe.h"

#include "win32_util.h"

#include <windows.h>

#include <openxr/openxr.h>

#include <algorithm>
#include <cstring>
#include <sstream>
#include <vector>

namespace ts3vr {
namespace {

std::string version_text(XrVersion version) {
    return std::to_string(XR_VERSION_MAJOR(version)) + "." + std::to_string(XR_VERSION_MINOR(version)) + "." +
           std::to_string(XR_VERSION_PATCH(version));
}

}  // namespace

OpenXrProbeResult probe_openxr(
    const std::filesystem::path& loader_path,
    const std::function<void(const std::string&)>& emit) {
    OpenXrProbeResult report;
    emit("loader_path=" + utf8(loader_path.wstring()));
    HMODULE loader = LoadLibraryExW(loader_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!loader) {
        report.final_result = static_cast<int>(GetLastError());
        emit("loader_load_failed=" + windows_error());
        return report;
    }
    report.loader_loaded = true;

    const auto enumerate_extensions = reinterpret_cast<PFN_xrEnumerateInstanceExtensionProperties>(
        GetProcAddress(loader, "xrEnumerateInstanceExtensionProperties"));
    const auto create_instance = reinterpret_cast<PFN_xrCreateInstance>(GetProcAddress(loader, "xrCreateInstance"));
    if (!enumerate_extensions || !create_instance) {
        report.final_result = static_cast<int>(ERROR_PROC_NOT_FOUND);
        emit("loader_exports_missing");
        FreeLibrary(loader);
        return report;
    }

    uint32_t extension_count = 0;
    XrResult result = enumerate_extensions(nullptr, 0, &extension_count, nullptr);
    if (XR_SUCCEEDED(result) && extension_count > 0) {
        std::vector<XrExtensionProperties> extensions(extension_count, {XR_TYPE_EXTENSION_PROPERTIES});
        result = enumerate_extensions(nullptr, extension_count, &extension_count, extensions.data());
        if (XR_SUCCEEDED(result)) {
            for (const auto& extension : extensions) {
                if (std::strcmp(extension.extensionName, "XR_KHR_D3D11_enable") == 0) {
                    report.d3d11_extension_available = true;
                }
                if (std::strcmp(extension.extensionName, "XR_KHR_vulkan_enable") == 0)
                    report.vulkan_extension_available = true;
            }
        }
    }
    emit("extension_count=" + std::to_string(extension_count) +
         " d3d11=" + (report.d3d11_extension_available ? "true" : "false") +
         " vulkan=" + (report.vulkan_extension_available ? "true" : "false"));

    XrInstanceCreateInfo create_info{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strncpy(create_info.applicationInfo.applicationName, "TS3VR", XR_MAX_APPLICATION_NAME_SIZE - 1);
    create_info.applicationInfo.applicationVersion = 1;
    std::strncpy(create_info.applicationInfo.engineName, "TS3VR", XR_MAX_ENGINE_NAME_SIZE - 1);
    create_info.applicationInfo.engineVersion = 1;
    create_info.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;

    XrInstance instance = XR_NULL_HANDLE;
    result = create_instance(&create_info, &instance);
    emit("xrCreateInstance(api=" + version_text(create_info.applicationInfo.apiVersion) + ")=" + std::to_string(result));
    if (result == XR_ERROR_API_VERSION_UNSUPPORTED) {
        create_info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
        result = create_instance(&create_info, &instance);
        emit("xrCreateInstance(api=" + version_text(create_info.applicationInfo.apiVersion) + ")=" + std::to_string(result));
    }
    report.final_result = static_cast<int>(result);
    if (XR_FAILED(result)) {
        FreeLibrary(loader);
        return report;
    }
    report.instance_created = true;

    const auto get_instance_properties = reinterpret_cast<PFN_xrGetInstanceProperties>(
        GetProcAddress(loader, "xrGetInstanceProperties"));
    const auto get_system = reinterpret_cast<PFN_xrGetSystem>(GetProcAddress(loader, "xrGetSystem"));
    const auto destroy_instance = reinterpret_cast<PFN_xrDestroyInstance>(GetProcAddress(loader, "xrDestroyInstance"));
    if (get_instance_properties) {
        XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};
        result = get_instance_properties(instance, &properties);
        if (XR_SUCCEEDED(result)) {
            emit(std::string("runtime=") + properties.runtimeName + " version=" + version_text(properties.runtimeVersion));
        }
    }
    if (get_system) {
        XrSystemGetInfo system_info{XR_TYPE_SYSTEM_GET_INFO};
        system_info.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId system_id = XR_NULL_SYSTEM_ID;
        result = get_system(instance, &system_info, &system_id);
        report.final_result = static_cast<int>(result);
        report.hmd_system_available = XR_SUCCEEDED(result);
        emit("xrGetSystem(HMD)=" + std::to_string(result) + " system_id=" + std::to_string(system_id));
    }
    if (destroy_instance) {
        destroy_instance(instance);
    }
    FreeLibrary(loader);
    return report;
}

}  // namespace ts3vr
