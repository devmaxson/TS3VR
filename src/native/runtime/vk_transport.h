#pragma once
#include <windows.h>
#include <d3d9.h>
#include <wrl/client.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "interop_abi.h"
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <vector>

namespace vkstudy {
using Microsoft::WRL::ComPtr;
inline void require(bool ok,const char* label){if(!ok)throw std::runtime_error(label);}
inline void vkcheck(VkResult r,const char* label){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(label)+"="+std::to_string(r));}
inline void hrcheck(HRESULT r,const char* label){if(FAILED(r))throw std::runtime_error(std::string(label)+"="+std::to_string(r));}
struct Target {VkImage image{};uint32_t width{},height{};VkFormat format{};};
struct Transport {
    ComPtr<ID3D9VkInteropDevice> interop;
    VkInstance instance{};VkPhysicalDevice physical{};VkDevice device{};VkQueue queue{};uint32_t family{},index{};
    VkPhysicalDeviceIDProperties identity{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
    VkPhysicalDeviceProperties properties{};
    PFN_vkGetInstanceProcAddr gipa{};PFN_vkGetDeviceProcAddr gdpa{};
    #define VK_TRANSPORT_FUNCTIONS(F) F(CreateCommandPool) F(AllocateCommandBuffers) F(CreateFence) F(DestroyFence) F(DestroyCommandPool) F(WaitForFences) F(ResetFences) F(ResetCommandBuffer) F(BeginCommandBuffer) F(EndCommandBuffer) F(CmdPipelineBarrier) F(CmdCopyImage) F(CmdClearColorImage) F(QueueSubmit) F(CmdCopyImageToBuffer)
    #define DECLARE(n) PFN_vk##n n{};
    VK_TRANSPORT_FUNCTIONS(DECLARE)
    #undef DECLARE
    struct Slot {VkCommandBuffer commands{};VkFence fence{};bool pending{};std::array<ComPtr<ID3D9VkInteropTexture>,2> keep;};
    std::array<Slot,3> ring{}; size_t cursor{}; VkCommandPool pool{};
    #include "vk_timing.inl"
    void attach(IDirect3DDevice9* d){
        require(d && !interop && !pool,"attach requires detached transport");
        hrcheck(d->QueryInterface(IID_PPV_ARGS(&interop)),"ID3D9VkInteropDevice");
        interop->GetVulkanHandles(&instance,&physical,&device);interop->GetSubmissionQueue(&queue,&index,&family);
        require(instance&&physical&&device&&queue,"DXVK Vulkan handles");
        auto module=GetModuleHandleW(L"vulkan-1.dll");require(module!=nullptr,"system Vulkan loader");
        gipa=(PFN_vkGetInstanceProcAddr)GetProcAddress(module,"vkGetInstanceProcAddr");require(gipa!=nullptr,"vkGetInstanceProcAddr");
        gdpa=(PFN_vkGetDeviceProcAddr)gipa(instance,"vkGetDeviceProcAddr");require(gdpa!=nullptr,"vkGetDeviceProcAddr");
        auto props=(PFN_vkGetPhysicalDeviceProperties2)gipa(instance,"vkGetPhysicalDeviceProperties2");require(props!=nullptr,"vkGetPhysicalDeviceProperties2");
        VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};p.pNext=&identity;props(physical,&p);properties=p.properties;
        #define LOAD(n) n=(PFN_vk##n)gdpa(device,"vk"#n);require(n!=nullptr,"vk"#n);
        VK_TRANSPORT_FUNCTIONS(LOAD)
        #undef LOAD
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pc.queueFamilyIndex=family;pc.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        vkcheck(CreateCommandPool(device,&pc,nullptr,&pool),"create command pool");
        for(auto& s:ring){
            VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};a.commandPool=pool;a.commandBufferCount=1;a.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            vkcheck(AllocateCommandBuffers(device,&a,&s.commands),"allocate buffer");
            VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};vkcheck(CreateFence(device,&fc,nullptr,&s.fence),"create fence");
        }
        prepareTimes();
    }
    void wait(Slot& s){
        if(s.pending){vkcheck(WaitForFences(device,1,&s.fence,VK_TRUE,2'000'000'000ull),"slot fence");s.pending=false;if(measureEnabled)collectTime(&s-ring.data());}
        for(auto& hold:s.keep)hold.Reset();
    }
    void drain(){for(auto& s:ring)wait(s);}
    template<class F> auto queueCall(F action){
        struct Release{ID3D9VkInteropDevice* d;~Release(){d->ReleaseSubmissionQueue();}};
        interop->LockSubmissionQueue();Release guard{interop.Get()};return action();
    }
    void close() {
        // A timed-out fence retains both the device and all pending resource
        // references. The owning thread may retry; never free in-flight work.
        drain();
        for (auto& slot : ring) {
            if (slot.fence) DestroyFence(device,slot.fence,nullptr);
            slot = {};
        }
        if(queries)destroyQueries(device,queries,nullptr);
        queries={};measureEnabled=false;validBits=0;
        if (pool) DestroyCommandPool(device,pool,nullptr);
        pool = {}; cursor = 0; queue = {}; device = {}; physical = {}; instance = {};
        interop.Reset();
    }
    static VkImageMemoryBarrier barrier(VkImage image,VkImageLayout a,VkImageLayout b,VkAccessFlags src,VkAccessFlags dst){
        VkImageMemoryBarrier v{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};v.srcAccessMask=src;v.dstAccessMask=dst;
        v.oldLayout=a;v.newLayout=b;v.srcQueueFamilyIndex=v.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        v.image=image;v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};return v;
    }
    // XR has acquired and successfully waited both images. All operations share
    // the actual DXVK graphics queue. Restore both producers' layouts in-order.
    void copy(IDirect3DSurface9* const* surfaces,const Target* targets,unsigned n,VkBuffer witness={}){
        require(n&&n<=2,"view count");
        size_t at=cursor++%ring.size(); auto& slot=ring[at];
        const bool timed=measureEnabled && cursor%24==0;
        auto readClock=[&]{return timed?tick():int64_t(0);};
        auto start=readClock();wait(slot);
        Timing sample{};sample.fenceMs=(readClock()-start)*tickMs;
        if(timed){sample.pair=cursor;sample.timeMs=systemMs();sample.present=ts3vr::quest_timeline::present;sample.qpc=tick();}
        VkImage images[2]{};VkImageLayout layouts[2]{};VkImageCreateInfo info[2]{};
        start=readClock();interop->FlushRenderingCommands();sample.flushMs=(readClock()-start)*tickMs; // before external queue lock
        for(unsigned i=0;i<n;++i){
            require(surfaces[i]&&targets[i].image,"valid surfaces");
            hrcheck(surfaces[i]->QueryInterface(IID_PPV_ARGS(&slot.keep[i])),"ID3D9VkInteropTexture");
            info[i].sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
            hrcheck(slot.keep[i]->GetVulkanImageInfo(&images[i],&layouts[i],&info[i]),"GetVulkanImageInfo");
            require(info[i].samples==VK_SAMPLE_COUNT_1_BIT && info[i].arrayLayers==1 && info[i].mipLevels==1 &&
                (info[i].usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)&&(info[i].format==VK_FORMAT_B8G8R8A8_UNORM && targets[i].format==VK_FORMAT_B8G8R8A8_SRGB)&&
                layouts[i]!=VK_IMAGE_LAYOUT_UNDEFINED,"resolved format/samples/usage/layout");
        }
        vkcheck(ResetCommandBuffer(slot.commands,0),"reset command buffer");
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkcheck(BeginCommandBuffer(slot.commands,&bi),"begin"); auto cmd=slot.commands;
        if(timed&&queries) {resetQueries(cmd,queries,uint32_t(at)*2,2);writeStamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,uint32_t(at)*2);}
        for(unsigned i=0;i<n;++i){
            const auto& dst=targets[i];const auto& ext=info[i].extent;
            auto srcBarrier=barrier(images[i],layouts[i],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
            auto dstBarrier=barrier(dst.image,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
            VkImageMemoryBarrier begin[]{srcBarrier,dstBarrier};CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,begin);
            uint32_t w=(std::min)(dst.width,ext.width),h=(std::min)(dst.height,ext.height);
            if(w!=dst.width||h!=dst.height){
                VkClearColorValue black{};black.float32[3]=1;CmdClearColorImage(cmd,dst.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&black,1,&dstBarrier.subresourceRange);
                auto cleared=barrier(dst.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
                CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&cleared);
            }
            VkImageCopy region{};region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
            region.extent={w,h,1};region.srcOffset={int((ext.width-w)/2),int((ext.height-h)/2),0};region.dstOffset={int((dst.width-w)/2),int((dst.height-h)/2),0};
            CmdCopyImage(cmd,images[i],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,dst.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region);
            auto finalLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; VkAccessFlags finalAccess=VK_ACCESS_TRANSFER_WRITE_BIT;
            if(witness){
                auto b=barrier(dst.image,finalLayout,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,finalAccess,VK_ACCESS_TRANSFER_READ_BIT);
                CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
                VkBufferImageCopy c{};c.bufferOffset=VkDeviceSize(i)*dst.width*dst.height*4;c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};c.imageExtent={dst.width,dst.height,1};
                CmdCopyImageToBuffer(cmd,dst.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,witness,1,&c);
                finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;finalAccess=VK_ACCESS_TRANSFER_READ_BIT;
            }
            VkImageMemoryBarrier finish[]={barrier(images[i],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,layouts[i],VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT),
                barrier(dst.image,finalLayout,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,finalAccess,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT)};
            CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,2,finish);
        }
        if(timed&&queries)writeStamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,uint32_t(at)*2+1);
        vkcheck(EndCommandBuffer(cmd),"end");vkcheck(ResetFences(device,1,&slot.fence),"reset fence");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        start=readClock();interop->LockSubmissionQueue();sample.queueLockMs=(readClock()-start)*tickMs;
        start=readClock();VkResult result=QueueSubmit(queue,1,&submit,slot.fence);
        interop->ReleaseSubmissionQueue();
        sample.submitMs=(readClock()-start)*tickMs;
        vkcheck(result,"submit");slot.pending=true;
        if(timed){clockSlots[at].data=sample;clockSlots[at].valid=true;}
    }
};
}
