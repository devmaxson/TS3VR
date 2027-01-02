#pragma once
#include <cstdint>

namespace ts3vr::xr_start {
    // XR_KHR_vulkan_enable defines maxApiVersionSupported as the highest
    // tested version. Only minApiVersionSupported is a requirement. DXVK
    // requests Vulkan 1.3. The extension and adapter checks stay mandatory.
    constexpr bool supports_dxvk(std::uint32_t api, std::uint64_t minimum) {
        constexpr std::uint32_t driver13=(1u<<22)|(3u<<12);
        constexpr std::uint64_t xr13=(1ull<<48)|(3ull<<32);
        return (api>>29)==0 && api>=driver13 && (minimum>>32)<=(xr13>>32);
    }
    // Only the owner of the validated D3D9 device may retry from Present.
    // Back off even when the runtime keeps reporting no headset.
    struct Retry {
        unsigned remaining{};
        std::uint64_t next{};
        void arm(std::uint64_t now) {remaining=3;next=now+5000;}
        bool take(std::uint64_t now) {
            if (!remaining || now<next) return false;
            --remaining;next=now+5000;return true;
        }
    };
}
