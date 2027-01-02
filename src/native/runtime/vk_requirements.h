#pragma once
#define XR_USE_GRAPHICS_API_VULKAN
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <filesystem>
#include <sstream>
#include "xr_start_policy.h"
#include <set>
namespace vkstudy {
struct Requirements {
    PFN_xrGetInstanceProcAddr proc{}; XrInstance xr{}; XrSystemId system{};
    std::string instanceExt,deviceExt;
    XrGraphicsRequirementsVulkanKHR versions{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR};
    template<class T> T fn(const char* name){
        PFN_xrVoidFunction f{};auto r=proc(xr,name,&f);require(XR_SUCCEEDED(r)&&f,name);return reinterpret_cast<T>(f);
    }
    static void xrcheck(XrResult r,const char* name){if(XR_FAILED(r))throw std::runtime_error(std::string(name)+"="+std::to_string(r));}
    std::string names(const char* func){
        // Both extension enumeration functions have the same signature.
        auto get=fn<PFN_xrGetVulkanInstanceExtensionsKHR>(func);uint32_t n=0;
        xrcheck(get(xr,system,0,&n,nullptr),func);require(n>0&&n<=65536,"extension list size");
        std::vector<char> buf(n);xrcheck(get(xr,system,n,&n,buf.data()),func);
        require(buf.back()==0,"extension list terminator");return buf.data();
    }
    void query(PFN_xrGetInstanceProcAddr p,XrInstance x,XrSystemId s){
        proc=p;xr=x;system=s;
        xrcheck(fn<PFN_xrGetVulkanGraphicsRequirementsKHR>("xrGetVulkanGraphicsRequirementsKHR")(xr,system,&versions),"Vulkan requirements");
        instanceExt=names("xrGetVulkanInstanceExtensionsKHR");deviceExt=names("xrGetVulkanDeviceExtensionsKHR");
    }
    HMODULE relay(const std::filesystem::path& dir){
        auto lib=LoadLibraryExW((dir/L"wineopenxr.dll").c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
        require(lib!=nullptr,"extension relay library");
        auto configure=reinterpret_cast<BOOL(WINAPI*)(const char*,const char*)>(GetProcAddress(lib,"ConfigureStudyExtensions"));
        require(configure && configure(instanceExt.c_str(),deviceExt.c_str()),"configure private XR extension relay");
        return lib;
    }
    // Stable numeric reasons only. Do not copy diagnostic strings, driver
    // names or extension lists into the support file.
    int stage=0;
    void validate(Transport& t, IDirect3D9* api){
        stage=3;
        auto relayModule=GetModuleHandleW(L"wineopenxr.dll");
        auto delivered=relayModule?reinterpret_cast<LONG(WINAPI*)()>(GetProcAddress(relayModule,"StudyDelivered")):nullptr;
        require(delivered && delivered()==3,"both XR extension lists delivered to DXVK");
        stage=4;
        VkPhysicalDevice selected{};
        xrcheck(fn<PFN_xrGetVulkanGraphicsDeviceKHR>("xrGetVulkanGraphicsDeviceKHR")(xr,system,t.instance,&selected),"XR Vulkan adapter");
        stage=5;
        require(selected==t.physical,"XR and DXVK physical device identity");
        stage=6;
        require(t.identity.deviceLUIDValid,"Win32 Vulkan adapter LUID");
        stage=7;
        ComPtr<ID3D9VkInteropInterface1> iface;hrcheck(api->QueryInterface(IID_PPV_ARGS(&iface)),"DXVK instance extensions");
        UINT count=0;hrcheck(iface->GetInstanceExtensions(&count,nullptr),"extension count");
        std::vector<const char*> enabled(count);hrcheck(iface->GetInstanceExtensions(&count,enabled.data()),"enabled instance extensions");
        std::set<std::string> actual(enabled.begin(),enabled.begin()+count);
        std::istringstream wanted(instanceExt);for(std::string e;wanted>>e;)require(actual.count(e)!=0,e.c_str());
        // Pinned upstream dxvk_instance.h defines DxvkVulkanApiVersion; driver support alone is insufficient.
        stage=8;
        require(ts3vr::xr_start::supports_dxvk(t.properties.apiVersion,versions.minApiVersionSupported),"XR Vulkan minimum API");
    }
    XrSession session(Transport& t){
        XrGraphicsBindingVulkanKHR bind{XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR};bind.instance=t.instance;bind.physicalDevice=t.physical;bind.device=t.device;bind.queueFamilyIndex=t.family;bind.queueIndex=t.index;
        XrSessionCreateInfo ci{XR_TYPE_SESSION_CREATE_INFO};ci.systemId=system;ci.next=&bind;XrSession session{};
        xrcheck(fn<PFN_xrCreateSession>("xrCreateSession")(xr,&ci,&session),"XR Vulkan session");return session;
    }
};
}
