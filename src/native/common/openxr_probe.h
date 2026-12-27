#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace ts3vr {

struct OpenXrProbeResult {
    bool loader_loaded = false;
    bool instance_created = false;
    bool hmd_system_available = false;
    bool d3d11_extension_available = false;
    bool vulkan_extension_available = false;
    int final_result = 0;
};

OpenXrProbeResult probe_openxr(
    const std::filesystem::path& loader_path,
    const std::function<void(const std::string&)>& emit);

}  // namespace ts3vr
