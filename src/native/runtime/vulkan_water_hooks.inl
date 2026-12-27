namespace vulkan_water {
using Pass = void(__fastcall*)(void*, void*);
using Draw = void(__fastcall*)(void*, void*, void*, void*, unsigned);
Pass original_pass{};
Draw original_draw{};
bool ready{};
thread_local bool observing{};

struct Frame {
    ~Frame() {
        if (!ready) return;
        water_stereo::stock_target = {};
        water_stereo::stock_renderer = nullptr;
        reflection_sampling::clear();
        reflection_sampling::stock_texture.Reset();
        reflection_sampling::stock_surface.Reset();
    }
};

void __fastcall draw(void* self, void* edx, void* camera, void* render_set, unsigned flags) {
    if (observing) {
        reflection_sampling::read_target(active_d3d9_device);
        if (water_stereo::reflected_eye < 0) {
            reflection_sampling::stock_texture = reflection_sampling::producer_texture;
            reflection_sampling::stock_surface = reflection_sampling::producer_surface;
        }
        water_stereo::observe_original(self);
    }
    original_draw(self, edx, camera, render_set, flags);
}

void __fastcall pass(void* self, void* edx) {
    const bool prior = observing;
    observing = ready && openxr_vulkan_world_thread(active_d3d9_device);
    original_pass(self, edx);
    observing = prior;
}

void install() {
    static bool attempted{};
    if (attempted || !water_stereo::enabled()) return;
    attempted = true;
    auto* base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    constexpr unsigned char pass_sig[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,0x34,0x01,0,0,0x53,0x56,0x8b,0xf1};
    constexpr unsigned char draw_sig[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,0x34,0x04,0,0,0x53,0x8b,0x5d,0x0c};
    if (!base || std::memcmp(base+0x2f1390, pass_sig, sizeof(pass_sig)) ||
        std::memcmp(base+0x2f0db0, draw_sig, sizeof(draw_sig))) return;
    original_pass = reinterpret_cast<Pass>(base+0x2f1390);
    original_draw = reinterpret_cast<Draw>(base+0x2f0db0);
    water_stereo::install(base);
    if (!water_stereo::prepare) return;
    const struct Site { uintptr_t call, target; void* hook; } sites[]{
        {0x2f4043,0x2f1390,reinterpret_cast<void*>(&pass)},
        {0x2f166f,0x2f0db0,reinterpret_cast<void*>(&draw)}};
    for (const auto& site : sites) {
        const auto* at = base + site.call;
        int32_t offset{};
        std::memcpy(&offset, at+1, sizeof(offset));
        if (at[0] != 0xe8 || at+5+offset != base+site.target) return;
    }
    unsigned count{};
    for (const auto& site : sites) {
        auto* at = base + site.call;
        DWORD previous{};
        if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &previous)) break;
        const int32_t offset = int32_t(reinterpret_cast<unsigned char*>(site.hook) - (at+5));
        std::memcpy(at+1, &offset, sizeof(offset));
        DWORD ignored{};
        VirtualProtect(at, 5, previous, &ignored);
        FlushInstructionCache(GetCurrentProcess(), at, 5);
        ++count;
    }
    ready = count == std::size(sites);
    Log::instance().write("vulkan-water", "verified original call sites="+std::to_string(count));
}

void seal() noexcept {
    static bool sealed{};
    if (!ready || sealed) return;
    sealed = true;
    try {
        wchar_t directory[2048]{};
        const auto len = DWORD(0);
        if (len && len < std::size(directory)) water_stereo::seal(std::filesystem::path(directory));
    } catch (...) {}
}
}
