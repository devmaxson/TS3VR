#include "d3d9on12_bridge.h"

#include "log.h"
#include "frame_metrics.h"
#include "bridge_timeline.h"

#include <d3d11.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_2.h>

#include <atomic>
#include <algorithm>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <vector>

namespace ts3vr {
namespace {

ID3D12Device* device12 = nullptr;
ID3D12CommandQueue* queue12 = nullptr;
ID3D12InfoQueue* info_queue12 = nullptr;
ID3D11Device* device11 = nullptr;
ID3D11DeviceContext* context11 = nullptr;
std::atomic<bool> backbuffer_inspected{false};
IDirect3DSurface9* copy_surface9 = nullptr;
UINT copy_width = 0;
UINT copy_height = 0;
ID3D11On12Device2* device11on12 = nullptr;
ID3D12CommandAllocator* copy_allocator = nullptr;
ID3D12GraphicsCommandList* copy_commands = nullptr;
ID3D12Fence* copy_fence = nullptr;
HANDLE copy_fence_event = nullptr;
UINT64 next_copy_fence_value = 1;
UINT64 pending_copy_fence_value = 0;
std::atomic<uint64_t> copy_attempts{0};
std::atomic<bool> copy_disabled_after_failure{false};
bool frozen_backbuffer_copy_ready = false;
bool dred_enabled = false;

std::string hr(HRESULT value) {
    std::ostringstream stream;
    stream << "0x" << std::hex << std::setfill('0') << std::setw(8) << static_cast<unsigned long>(value);
    return stream.str();
}

bool wait_for_pending_copy(unsigned trace=BridgeTimeline::none) {
    FrameMetricScope metrics(FramePhase::BridgeFence);
    if (!pending_copy_fence_value || !copy_fence)return true;
    const auto get_begin=trace!=BridgeTimeline::none?BridgeTimeline::clock():0;
    UINT64 completed=0;
    {FrameMetricScope cost(FramePhase::BridgeGetCompleted);completed=copy_fence->GetCompletedValue();}
    BridgeTimeline::completed(trace,completed,get_begin,trace!=BridgeTimeline::none?BridgeTimeline::clock():0);
    if(completed>=pending_copy_fence_value)return true;
    if (!copy_fence_event) return false;
    const auto event_begin=trace!=BridgeTimeline::none?BridgeTimeline::clock():0;
    HRESULT result=E_FAIL;
    {FrameMetricScope cost(FramePhase::BridgeSetCompletion);result=copy_fence->SetEventOnCompletion(pending_copy_fence_value,copy_fence_event);}
    BridgeTimeline::event_set(trace,result,event_begin,trace!=BridgeTimeline::none?BridgeTimeline::clock():0);
    if(FAILED(result))return false;
    const auto wait_begin=trace!=BridgeTimeline::none?BridgeTimeline::clock():0;
    DWORD wait=WAIT_FAILED;
    {FrameMetricScope cost(FramePhase::BridgeEventWait);wait=WaitForSingleObject(copy_fence_event,2000);}
    BridgeTimeline::event_wait(trace,wait,wait_begin,trace!=BridgeTimeline::none?BridgeTimeline::clock():0);
    return wait==WAIT_OBJECT_0;
}

bool ensure_copy_pipeline() {
    if (device11on12 && copy_allocator && copy_commands && copy_fence && copy_fence_event) return true;
    if (!device11 || !device12 || !queue12) return false;
    HRESULT result = device11->QueryInterface(
        __uuidof(ID3D11On12Device2), reinterpret_cast<void**>(&device11on12));
    if (SUCCEEDED(result)) {
        result = device12->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator),
            reinterpret_cast<void**>(&copy_allocator));
    }
    if (SUCCEEDED(result)) {
        result = device12->CreateCommandList(
            0, D3D12_COMMAND_LIST_TYPE_DIRECT, copy_allocator, nullptr,
            __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void**>(&copy_commands));
    }
    if (SUCCEEDED(result)) result = copy_commands->Close();
    if (copy_allocator) copy_allocator->SetName(L"TS3VR OpenXR copy allocator");
    if (copy_commands) copy_commands->SetName(L"TS3VR OpenXR copy command list");
    if (SUCCEEDED(result)) {
        result = device12->CreateFence(
            0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), reinterpret_cast<void**>(&copy_fence));
    }
    if (SUCCEEDED(result)) {
        copy_fence_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!copy_fence_event) result = HRESULT_FROM_WIN32(GetLastError());
    }
    Log::instance().write("d3d9on12-copy", "pipeline=" + hr(result) +
        " device11on12=" + std::to_string(device11on12 != nullptr));
    return SUCCEEDED(result);
}

bool ensure_copy_surface(IDirect3DDevice9* device, UINT width, UINT height, D3DFORMAT format) {
    if (copy_surface9 && copy_width == width && copy_height == height) return true;
    d3d9on12_release_copy_resources();
    const HRESULT result = device->CreateRenderTarget(
        width, height, format, D3DMULTISAMPLE_NONE, 0, FALSE, &copy_surface9, nullptr);
    if (SUCCEEDED(result)) {
        copy_width = width;
        copy_height = height;
        frozen_backbuffer_copy_ready = false;
    }
    Log::instance().write("d3d9on12-copy", "CreateRenderTarget=" + hr(result) + " size=" +
        std::to_string(width) + 'x' + std::to_string(height) + " format=" + std::to_string(format));
    return SUCCEEDED(result);
}

bool copy_formats_compatible(DXGI_FORMAT source, DXGI_FORMAT target) {
    if (source == target) return true;
    const auto in_group = [](DXGI_FORMAT value, std::initializer_list<DXGI_FORMAT> group) {
        return std::find(group.begin(), group.end(), value) != group.end();
    };
    const std::initializer_list<DXGI_FORMAT> rgba8_group = {
        DXGI_FORMAT_R8G8B8A8_TYPELESS, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
        DXGI_FORMAT_R8G8B8A8_UINT, DXGI_FORMAT_R8G8B8A8_SNORM, DXGI_FORMAT_R8G8B8A8_SINT};
    const std::initializer_list<DXGI_FORMAT> bgra8_group = {
        DXGI_FORMAT_B8G8R8A8_TYPELESS, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB};
    const std::initializer_list<DXGI_FORMAT> bgrx8_group = {
        DXGI_FORMAT_B8G8R8X8_TYPELESS, DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM_SRGB};
    return (in_group(source, rgba8_group) && in_group(target, rgba8_group)) ||
           (in_group(source, bgra8_group) && in_group(target, bgra8_group)) ||
           (in_group(source, bgrx8_group) && in_group(target, bgrx8_group));
}

void log_dred_allocations(
    const char* phase, const char* kind, const D3D12_DRED_ALLOCATION_NODE* node) {
    UINT count = 0;
    for (; node && count < 8; node = node->pNext, ++count) {
        Log::instance().write("d3d12-dred", std::string(phase) + " " + kind +
            " index=" + std::to_string(count) + " type=" +
            std::to_string(static_cast<unsigned>(node->AllocationType)) + " name=" +
            (node->ObjectNameA ? node->ObjectNameA : (node->ObjectNameW ? "(wide-name)" : "(unnamed)")));
    }
    if (node) {
        Log::instance().write("d3d12-dred", std::string(phase) + " " + kind + " truncated=1");
    }
}

void log_dred(const char* phase) {
    if (!device12 || !dred_enabled) return;
    ID3D12DeviceRemovedExtendedData* dred = nullptr;
    const HRESULT query_result = device12->QueryInterface(
        __uuidof(ID3D12DeviceRemovedExtendedData), reinterpret_cast<void**>(&dred));
    Log::instance().write("d3d12-dred", std::string(phase) + " query=" + hr(query_result));
    if (FAILED(query_result) || !dred) return;

    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT breadcrumbs{};
    const HRESULT breadcrumb_result = dred->GetAutoBreadcrumbsOutput(&breadcrumbs);
    Log::instance().write("d3d12-dred", std::string(phase) +
        " breadcrumbs=" + hr(breadcrumb_result));
    const D3D12_AUTO_BREADCRUMB_NODE* node = breadcrumbs.pHeadAutoBreadcrumbNode;
    for (UINT node_index = 0; SUCCEEDED(breadcrumb_result) && node && node_index < 16;
         node = node->pNext, ++node_index) {
        const UINT completed = node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0;
        Log::instance().write("d3d12-dred", std::string(phase) +
            " node=" + std::to_string(node_index) + " command_list=" +
            (node->pCommandListDebugNameA ? node->pCommandListDebugNameA : "(unnamed)") +
            " queue=" + (node->pCommandQueueDebugNameA ? node->pCommandQueueDebugNameA : "(unnamed)") +
            " completed=" + std::to_string(completed) + '/' + std::to_string(node->BreadcrumbCount));
        if (!node->pCommandHistory) continue;
        const UINT begin = completed > 4 ? completed - 4 : 0;
        const UINT end = std::min(node->BreadcrumbCount, completed + 5);
        std::ostringstream operations;
        operations << phase << " node=" << node_index << " operations=";
        for (UINT index = begin; index < end; ++index) {
            if (index != begin) operations << ',';
            if (index == completed) operations << '[';
            operations << index << ':' << static_cast<unsigned>(node->pCommandHistory[index]);
            if (index == completed) operations << ']';
        }
        Log::instance().write("d3d12-dred", operations.str());
    }
    if (node) {
        Log::instance().write("d3d12-dred", std::string(phase) + " breadcrumb_nodes_truncated=1");
    }

    D3D12_DRED_PAGE_FAULT_OUTPUT page_fault{};
    const HRESULT page_fault_result = dred->GetPageFaultAllocationOutput(&page_fault);
    Log::instance().write("d3d12-dred", std::string(phase) + " page_fault=" +
        hr(page_fault_result) + " va=" + std::to_string(page_fault.PageFaultVA));
    if (SUCCEEDED(page_fault_result)) {
        log_dred_allocations(phase, "existing", page_fault.pHeadExistingAllocationNode);
        log_dred_allocations(phase, "recently-freed", page_fault.pHeadRecentFreedAllocationNode);
    }
    dred->Release();
}

}  // namespace

bool d3d9on12_prepare(D3D9ON12_ARGS& arguments) {
    if (device12 && queue12) {
        arguments = {};
        arguments.Enable9On12 = TRUE;
        arguments.pD3D12Device = device12;
        arguments.ppD3D12Queues[0] = queue12;
        arguments.NumQueues = 1;
        return true;
    }

    wchar_t dred_value[8]{};
    dred_enabled = DWORD(0) > 0 &&
        dred_value[0] == L'1';
    if (dred_enabled) {
        ID3D12DeviceRemovedExtendedDataSettings* settings = nullptr;
        const HRESULT settings_result = D3D12GetDebugInterface(
            __uuidof(ID3D12DeviceRemovedExtendedDataSettings), reinterpret_cast<void**>(&settings));
        if (SUCCEEDED(settings_result) && settings) {
            settings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            settings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            settings->SetWatsonDumpEnablement(D3D12_DRED_ENABLEMENT_FORCED_OFF);
        }
        Log::instance().write("d3d12-dred", "enable=" + hr(settings_result));
        if (settings) settings->Release();
    }

    wchar_t debug_value[8]{};
    const bool enable_debug = DWORD(0) > 0 &&
        debug_value[0] == L'1';
    if (enable_debug) {
        ID3D12Debug* debug = nullptr;
        const HRESULT debug_result = D3D12GetDebugInterface(
            __uuidof(ID3D12Debug), reinterpret_cast<void**>(&debug));
        if (SUCCEEDED(debug_result) && debug) debug->EnableDebugLayer();
        Log::instance().write("d3d12-debug", "enable=" + hr(debug_result));
        if (debug) debug->Release();
    }

    IDXGIFactory1* factory = nullptr;
    IDXGIAdapter1* adapter = nullptr;
    HRESULT result = CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory));
    if (SUCCEEDED(result)) {
        result = factory->EnumAdapters1(0, &adapter);
    }
    DXGI_ADAPTER_DESC1 adapter_description{};
    if (SUCCEEDED(result)) {
        adapter->GetDesc1(&adapter_description);
        result = D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), reinterpret_cast<void**>(&device12));
    }
    Log::instance().write("d3d9on12", "D3D12CreateDevice adapter0=" + hr(result) +
        " luid=" + std::to_string(adapter_description.AdapterLuid.HighPart) + ':' +
        std::to_string(adapter_description.AdapterLuid.LowPart));
    if (adapter) adapter->Release();
    if (factory) factory->Release();
    if (FAILED(result)) {
        return false;
    }
    if (enable_debug) {
        const HRESULT queue_result = device12->QueryInterface(
            __uuidof(ID3D12InfoQueue), reinterpret_cast<void**>(&info_queue12));
        Log::instance().write("d3d12-debug", "InfoQueue=" + hr(queue_result));
        if (info_queue12) info_queue12->ClearStoredMessages();
    }

    D3D12_COMMAND_QUEUE_DESC queue_description{};
    queue_description.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queue_description.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
    result = device12->CreateCommandQueue(
        &queue_description, __uuidof(ID3D12CommandQueue), reinterpret_cast<void**>(&queue12));
    if (queue12) queue12->SetName(L"TS3VR shared D3D9On12 OpenXR queue");
    Log::instance().write("d3d9on12", "CreateCommandQueue=" + hr(result));
    if (FAILED(result)) {
        return false;
    }

    arguments = {};
    arguments.Enable9On12 = TRUE;
    arguments.pD3D12Device = device12;
    arguments.ppD3D12Queues[0] = queue12;
    arguments.NumQueues = 1;
    arguments.NodeMask = 0;
    return true;
}

bool d3d9on12_prepare_d3d11() {
    if (device11 && context11) {
        return true;
    }
    if (!device12 || !queue12) {
        Log::instance().write("d3d9on12", "D3D11On12 deferred creation unavailable: D3D12 bridge not ready");
        return false;
    }
    IUnknown* queues[] = {queue12};
    D3D_FEATURE_LEVEL created_level{};
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    const HRESULT result = D3D11On12CreateDevice(
        device12,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels,
        static_cast<UINT>(std::size(levels)),
        queues,
        1,
        0,
        &device11,
        &context11,
        &created_level);
    Log::instance().write("d3d9on12", "D3D11On12CreateDevice=" + hr(result) +
        " feature_level=" + hr(static_cast<HRESULT>(created_level)));
    if (FAILED(result)) {
        return false;
    }

    return true;
}

void d3d9on12_inspect_device(IDirect3DDevice9* device) {
    IDirect3DDevice9On12* on12 = nullptr;
    HRESULT result = device->QueryInterface(__uuidof(IDirect3DDevice9On12), reinterpret_cast<void**>(&on12));
    Log::instance().write("d3d9on12", "QueryInterface(IDirect3DDevice9On12)=" + hr(result));
    if (SUCCEEDED(result)) {
        ID3D12Device* reported = nullptr;
        result = on12->GetD3D12Device(__uuidof(ID3D12Device), reinterpret_cast<void**>(&reported));
        Log::instance().write("d3d9on12", "GetD3D12Device=" + hr(result) +
            " same_device=" + std::to_string(reported == device12));
        if (reported) reported->Release();
        on12->Release();
    }
}

void d3d9on12_inspect_backbuffer_once(IDirect3DDevice9* device) {
    if (backbuffer_inspected.exchange(true) || !queue12) {
        return;
    }
    IDirect3DDevice9On12* on12 = nullptr;
    IDirect3DSurface9* backbuffer = nullptr;
    ID3D12Resource* resource12 = nullptr;
    HRESULT result = device->QueryInterface(__uuidof(IDirect3DDevice9On12), reinterpret_cast<void**>(&on12));
    if (SUCCEEDED(result)) {
        result = device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backbuffer);
    }
    if (SUCCEEDED(result)) {
        result = on12->UnwrapUnderlyingResource(
            backbuffer,
            queue12,
            __uuidof(ID3D12Resource),
            reinterpret_cast<void**>(&resource12));
    }
    Log::instance().write("d3d9on12", "Unwrap backbuffer=" + hr(result));
    if (SUCCEEDED(result) && resource12) {
        const D3D12_RESOURCE_DESC description = resource12->GetDesc();
        Log::instance().write("d3d9on12", "backbuffer resource size=" + std::to_string(description.Width) + 'x' +
            std::to_string(description.Height) + " format=" + std::to_string(description.Format) +
            " flags=" + std::to_string(description.Flags));
        const HRESULT return_result = on12->ReturnUnderlyingResource(backbuffer, 0, nullptr, nullptr);
        Log::instance().write("d3d9on12", "Return backbuffer=" + hr(return_result));
    }
    if (resource12) resource12->Release();
    if (backbuffer) backbuffer->Release();
    if (on12) on12->Release();
}

bool d3d9on12_copy_backbuffer_to_openxr(
    IDirect3DDevice9* device, ID3D11Texture2D* const* targets, UINT target_count,
    bool freeze_content) {
    if (copy_disabled_after_failure.load()) return false;
    const uint64_t attempt = ++copy_attempts;
    const char* stage = "preconditions";
    if (!device || !targets || target_count == 0 || !ensure_copy_pipeline() || !wait_for_pending_copy()) {
        return false;
    }

    IDirect3DSurface9* backbuffer = nullptr;
    D3DSURFACE_DESC backbuffer_description{};
    stage = "GetBackBuffer";
    HRESULT result = device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backbuffer);
    stage = "backbuffer GetDesc";
    if (SUCCEEDED(result)) result = backbuffer->GetDesc(&backbuffer_description);
    stage = "copy surface creation";
    if (SUCCEEDED(result) && !ensure_copy_surface(
            device, backbuffer_description.Width, backbuffer_description.Height, backbuffer_description.Format)) {
        result = E_FAIL;
    }
    stage = "StretchRect to copy surface";
    if (SUCCEEDED(result) && (!freeze_content || !frozen_backbuffer_copy_ready)) {
        result = device->StretchRect(backbuffer, nullptr, copy_surface9, nullptr, D3DTEXF_NONE);
        if (SUCCEEDED(result) && freeze_content) {
            frozen_backbuffer_copy_ready = true;
            Log::instance().write(
                "d3d9on12-copy", "static quad backbuffer snapshot captured attempt=" +
                std::to_string(attempt));
        }
    }

    IDirect3DDevice9On12* on9 = nullptr;
    ID3D12Resource* source12 = nullptr;
    stage = "QueryInterface IDirect3DDevice9On12";
    if (SUCCEEDED(result)) {
        result = device->QueryInterface(__uuidof(IDirect3DDevice9On12), reinterpret_cast<void**>(&on9));
    }
    stage = "9On12 Unwrap offscreen surface";
    if (SUCCEEDED(result)) {
        result = on9->UnwrapUnderlyingResource(
            copy_surface9, queue12, __uuidof(ID3D12Resource), reinterpret_cast<void**>(&source12));
    }

    std::vector<ID3D12Resource*> targets12(target_count, nullptr);
    UINT unwrapped_target_count = 0;
    for (; SUCCEEDED(result) && unwrapped_target_count < target_count;) {
        stage = "11On12 Unwrap XR texture";
        result = device11on12->UnwrapUnderlyingResource(
            targets[unwrapped_target_count], queue12, __uuidof(ID3D12Resource),
            reinterpret_cast<void**>(&targets12[unwrapped_target_count]));
        if (SUCCEEDED(result)) ++unwrapped_target_count;
    }

    stage = "command allocator Reset";
    if (SUCCEEDED(result)) result = copy_allocator->Reset();
    stage = "command list Reset";
    if (SUCCEEDED(result)) result = copy_commands->Reset(copy_allocator, nullptr);
    if (SUCCEEDED(result)) {
        const D3D12_RESOURCE_DESC source_description = source12->GetDesc();
        std::vector<D3D12_RESOURCE_BARRIER> barriers;
        barriers.reserve((target_count + 1) * 2);
        D3D12_RESOURCE_BARRIER source_barrier{};
        source_barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        source_barrier.Transition.pResource = source12;
        source_barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
        source_barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        source_barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barriers.push_back(source_barrier);
        for (ID3D12Resource* target12 : targets12) {
            D3D12_RESOURCE_BARRIER target_barrier{};
            target_barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            target_barrier.Transition.pResource = target12;
            target_barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
            target_barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            target_barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barriers.push_back(target_barrier);
        }
        copy_commands->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
        for (ID3D12Resource* target12 : targets12) {
            const D3D12_RESOURCE_DESC target_description = target12->GetDesc();
            if (!copy_formats_compatible(source_description.Format, target_description.Format)) {
                stage = "source/target format compatibility";
                Log::instance().write("d3d9on12-copy", "format mismatch source=" +
                    std::to_string(source_description.Format) + " target=" +
                    std::to_string(target_description.Format));
                result = DXGI_ERROR_UNSUPPORTED;
                break;
            }
            const UINT copy_width_pixels = static_cast<UINT>((std::min)(source_description.Width, target_description.Width));
            const UINT copy_height_pixels = (std::min)(source_description.Height, target_description.Height);
            const UINT source_x = static_cast<UINT>((source_description.Width - copy_width_pixels) / 2);
            const UINT source_y = (source_description.Height - copy_height_pixels) / 2;
            const UINT target_x = static_cast<UINT>((target_description.Width - copy_width_pixels) / 2);
            const UINT target_y = (target_description.Height - copy_height_pixels) / 2;
            D3D12_TEXTURE_COPY_LOCATION source_location{};
            source_location.pResource = source12;
            source_location.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            D3D12_TEXTURE_COPY_LOCATION target_location{};
            target_location.pResource = target12;
            target_location.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            D3D12_BOX source_box{source_x, source_y, 0, source_x + copy_width_pixels,
                                 source_y + copy_height_pixels, 1};
            copy_commands->CopyTextureRegion(&target_location, target_x, target_y, 0, &source_location, &source_box);
        }
        for (auto& barrier : barriers) {
            std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        }
        copy_commands->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
        const HRESULT close_result = copy_commands->Close();
        if (SUCCEEDED(result)) result = close_result;
    }

    UINT64 signal_value = 0;
    if (SUCCEEDED(result)) {
        ID3D12CommandList* command_lists[] = {copy_commands};
        queue12->ExecuteCommandLists(1, command_lists);
        signal_value = next_copy_fence_value++;
        result = queue12->Signal(copy_fence, signal_value);
        if (SUCCEEDED(result)) pending_copy_fence_value = signal_value;
    }

    for (UINT index = 0; index < unwrapped_target_count; ++index) {
        const HRESULT return_result = device11on12->ReturnUnderlyingResource(
            targets[index], signal_value ? 1u : 0u, signal_value ? &signal_value : nullptr,
            signal_value ? &copy_fence : nullptr);
        if (SUCCEEDED(result) && FAILED(return_result)) result = return_result;
    }
    if (source12 && on9) {
        const HRESULT return_result = on9->ReturnUnderlyingResource(
            copy_surface9, signal_value ? 1u : 0u, signal_value ? &signal_value : nullptr,
            signal_value ? &copy_fence : nullptr);
        if (SUCCEEDED(result) && FAILED(return_result)) result = return_result;
    }
    for (ID3D12Resource* target12 : targets12) {
        if (target12) target12->Release();
    }
    if (source12) source12->Release();
    if (on9) on9->Release();
    if (backbuffer) backbuffer->Release();

    if (FAILED(result)) {
        copy_disabled_after_failure = true;
        Log::instance().write("d3d9on12-copy", "disabled after failure stage=" + std::string(stage) +
            " result=" + hr(result));
    }
    if (attempt == 1 || attempt % 600 == 0) {
        Log::instance().write("d3d9on12-copy", "attempt=" + std::to_string(attempt) + " result=" + hr(result) +
            " targets=" + std::to_string(target_count));
    }
    return SUCCEEDED(result);
}

bool d3d9on12_copy_surfaces_to_openxr(
    IDirect3DDevice9* device,
    IDirect3DSurface9* const* sources,
    ID3D11Texture2D* const* targets,
    UINT target_count) {
    FrameMetricScope metrics(FramePhase::BridgeTotal);
    if (copy_disabled_after_failure.load()) return false;
    const uint64_t attempt = ++copy_attempts;
    const char* stage = "preconditions";
    if (!device || !sources || !targets || target_count == 0 || !ensure_copy_pipeline())return false;
    const unsigned trace=BridgeTimeline::begin(device12,queue12,copy_fence,pending_copy_fence_value,sources[0],targets[0]);
    const auto wait_cpu=trace!=BridgeTimeline::none?frame_metric_thread_ticks():0;
    const bool waited=wait_for_pending_copy(trace);
    BridgeTimeline::waited(trace,trace!=BridgeTimeline::none?(frame_metric_thread_ticks()-wait_cpu)/10000.0:0);
    if(!waited)return false;

    IDirect3DDevice9On12* on9 = nullptr;
    HRESULT result = device->QueryInterface(
        __uuidof(IDirect3DDevice9On12), reinterpret_cast<void**>(&on9));
    stage = "QueryInterface IDirect3DDevice9On12";
    std::vector<ID3D12Resource*> sources12(target_count, nullptr);
    std::vector<ID3D12Resource*> targets12(target_count, nullptr);
    UINT unwrapped_source_count = 0;
    UINT unwrapped_target_count = 0;
    for (; SUCCEEDED(result) && unwrapped_source_count < target_count;) {
        FrameMetricScope cost(FramePhase::BridgeUnwrap9);
        stage = "9On12 Unwrap stereo surface";
        result = on9->UnwrapUnderlyingResource(
            sources[unwrapped_source_count], queue12, __uuidof(ID3D12Resource),
            reinterpret_cast<void**>(&sources12[unwrapped_source_count]));
        if (SUCCEEDED(result)) ++unwrapped_source_count;
    }
    for (; SUCCEEDED(result) && unwrapped_target_count < target_count;) {
        FrameMetricScope cost(FramePhase::BridgeUnwrap11);
        stage = "11On12 Unwrap XR texture";
        result = device11on12->UnwrapUnderlyingResource(
            targets[unwrapped_target_count], queue12, __uuidof(ID3D12Resource),
            reinterpret_cast<void**>(&targets12[unwrapped_target_count]));
        if (SUCCEEDED(result)) ++unwrapped_target_count;
    }

    stage = "command allocator Reset";
    if (SUCCEEDED(result)) result = copy_allocator->Reset();
    stage = "command list Reset";
    if (SUCCEEDED(result)) result = copy_commands->Reset(copy_allocator, nullptr);
    if (SUCCEEDED(result)) {
        BridgeTimeline::mark_begin(copy_commands,trace);
        std::vector<D3D12_RESOURCE_BARRIER> barriers;
        FrameMetricScope cost(FramePhase::BridgeCommands);
        barriers.reserve(static_cast<size_t>(target_count) * 2);
        for (UINT index = 0; index < target_count; ++index) {
            D3D12_RESOURCE_BARRIER source_barrier{};
            source_barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            source_barrier.Transition.pResource = sources12[index];
            source_barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
            source_barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
            source_barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barriers.push_back(source_barrier);

            D3D12_RESOURCE_BARRIER target_barrier{};
            target_barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            target_barrier.Transition.pResource = targets12[index];
            target_barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
            target_barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            target_barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barriers.push_back(target_barrier);
        }
        copy_commands->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
        for (UINT index = 0; index < target_count; ++index) {
            const D3D12_RESOURCE_DESC source_description = sources12[index]->GetDesc();
            const D3D12_RESOURCE_DESC target_description = targets12[index]->GetDesc();
            if (!copy_formats_compatible(source_description.Format, target_description.Format)) {
                stage = "source/target format compatibility";
                result = DXGI_ERROR_UNSUPPORTED;
                break;
            }
            const UINT copy_width_pixels = static_cast<UINT>((std::min)(
                source_description.Width, target_description.Width));
            const UINT copy_height_pixels = (std::min)(
                source_description.Height, target_description.Height);
            const UINT source_x = static_cast<UINT>(
                (source_description.Width - copy_width_pixels) / 2);
            const UINT source_y = (source_description.Height - copy_height_pixels) / 2;
            const UINT target_x = static_cast<UINT>(
                (target_description.Width - copy_width_pixels) / 2);
            const UINT target_y = (target_description.Height - copy_height_pixels) / 2;
            D3D12_TEXTURE_COPY_LOCATION source_location{};
            source_location.pResource = sources12[index];
            source_location.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            D3D12_TEXTURE_COPY_LOCATION target_location{};
            target_location.pResource = targets12[index];
            target_location.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            const D3D12_BOX source_box{
                source_x, source_y, 0, source_x + copy_width_pixels,
                source_y + copy_height_pixels, 1};
            copy_commands->CopyTextureRegion(
                &target_location, target_x, target_y, 0, &source_location, &source_box);
        }
        for (auto& barrier : barriers) {
            std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        }
        copy_commands->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
        BridgeTimeline::mark_end(copy_commands,trace);
        const HRESULT close_result = copy_commands->Close();
        if (SUCCEEDED(result)) result = close_result;
    }

    UINT64 signal_value = 0;
    if (SUCCEEDED(result)) {
        ID3D12CommandList* command_lists[] = {copy_commands};
        BridgeTimeline::submitted(trace);
        queue12->ExecuteCommandLists(1, command_lists);
        signal_value = next_copy_fence_value++;
        result = queue12->Signal(copy_fence, signal_value);
        if (SUCCEEDED(result)) pending_copy_fence_value = signal_value;
        BridgeTimeline::signaled(trace,SUCCEEDED(result)?signal_value:0);
    }

    for (UINT index = 0; index < unwrapped_target_count; ++index) {
        FrameMetricScope cost(FramePhase::BridgeReturn);
        const HRESULT return_result = device11on12->ReturnUnderlyingResource(
            targets[index], signal_value ? 1u : 0u, signal_value ? &signal_value : nullptr,
            signal_value ? &copy_fence : nullptr);
        if (SUCCEEDED(result) && FAILED(return_result)) result = return_result;
    }
    for (UINT index = 0; index < unwrapped_source_count; ++index) {
        FrameMetricScope cost(FramePhase::BridgeReturn);
        const HRESULT return_result = on9->ReturnUnderlyingResource(
            sources[index], signal_value ? 1u : 0u, signal_value ? &signal_value : nullptr,
            signal_value ? &copy_fence : nullptr);
        if (SUCCEEDED(result) && FAILED(return_result)) result = return_result;
    }
    BridgeTimeline::returned(trace);
    for (ID3D12Resource* target : targets12) if (target) target->Release();
    for (ID3D12Resource* source : sources12) if (source) source->Release();
    if (on9) on9->Release();

    if (FAILED(result)) {
        copy_disabled_after_failure = true;
        Log::instance().write("d3d9on12-stereo-copy", "disabled after failure stage=" +
            std::string(stage) + " result=" + hr(result));
    }
    if (attempt == 1 || attempt % 600 == 0) {
        Log::instance().write("d3d9on12-stereo-copy", "attempt=" +
            std::to_string(attempt) + " result=" + hr(result) +
            " pairs=" + std::to_string(target_count));
    }
    return SUCCEEDED(result);
}

void d3d9on12_seal_diagnostics() noexcept {BridgeTimeline::seal(queue12,copy_fence);}

void d3d9on12_release_copy_resources() {
    wait_for_pending_copy();
    if (copy_surface9) copy_surface9->Release();
    copy_surface9 = nullptr;
    copy_width = 0;
    copy_height = 0;
    frozen_backbuffer_copy_ready = false;
}

void d3d9on12_log_device_diagnostics(const char* phase) {
    if (!device12) return;
    const HRESULT device_status = device12->GetDeviceRemovedReason();
    Log::instance().write("d3d12-debug", std::string(phase) + " device_status=" + hr(device_status));
    if (FAILED(device_status)) log_dred(phase);
    if (!info_queue12) return;
    const UINT64 stored = info_queue12->GetNumStoredMessagesAllowedByRetrievalFilter();
    const UINT64 first = stored > 64 ? stored - 64 : 0;
    for (UINT64 index = first; index < stored; ++index) {
        SIZE_T size = 0;
        if (FAILED(info_queue12->GetMessage(index, nullptr, &size)) || size == 0) continue;
        std::vector<unsigned char> bytes(size);
        auto* message = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
        if (SUCCEEDED(info_queue12->GetMessage(index, message, &size))) {
            Log::instance().write("d3d12-debug", std::string(phase) + " severity=" +
                std::to_string(message->Severity) + " id=" + std::to_string(message->ID) + " text=" +
                (message->pDescription ? message->pDescription : ""));
        }
    }
    Log::instance().write("d3d12-debug", std::string(phase) + " messages=" + std::to_string(stored));
    info_queue12->ClearStoredMessages();
}

ID3D11Device* d3d9on12_d3d11_device() {
    return device11;
}

ID3D11DeviceContext* d3d9on12_d3d11_context() {
    return context11;
}

}  // namespace ts3vr
