// Experimental Stock planar reflection for each eye, using separate private D3D9 targets.
namespace water_stereo {
using StockPass = void(__fastcall*)(void*, void*);
using Prepare = void(__thiscall*)(void*);
Prepare prepare = nullptr;
struct EyeTarget {
    IDirect3DTexture9* texture = nullptr;
    IDirect3DSurface9* surface = nullptr;
    D3DSURFACE_DESC desc{};
    uint64_t present = ~uint64_t{0};
};
EyeTarget eyes[2];
IDirect3DDevice9* owner = nullptr;
IDirect3DPixelShader9* water_shader = nullptr;
thread_local void* stock_renderer = nullptr;
thread_local reflection_sampling::Target stock_target{};
thread_local int reflected_eye = -1;
thread_local bool mapped = false, rendered = false;
unsigned attempts[2]{}, completed[2]{}, bound[2]{}, restoration_errors = 0;
double total_ms[2]{};

bool enabled() {
    static const bool flag=[] {
        wchar_t value[4]{};
        return GetEnvironmentVariableW(L"TS3VR_WATER_PER_EYE", value, 4) && value[0] == L'1';
    }();
    return flag;
}

void install(const unsigned char* base) {
    constexpr unsigned char code[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,
        0xd8,0x07,0,0,0x56,0x8b,0xf1,0x8b,0x46,0x24,0x8b,0x4e,0x30};
    if (enabled() && !memcmp(base + 0x2edc70, code, sizeof(code)))
        prepare = reinterpret_cast<Prepare>(base + 0x2edc70);
}

void reset(IDirect3DDevice9* device) {
    if (device != owner) return;
    if (water_shader) water_shader->Release();
    water_shader = nullptr;
    for (auto& eye : eyes) {
        if (eye.surface) eye.surface->Release();
        if (eye.texture) eye.texture->Release();
        eye = {};
    }
    owner = nullptr;
    stock_target = {};
}

bool verified_water_shader(IDirect3DDevice9* device) {
    IDirect3DPixelShader9* active = nullptr;
    if (FAILED(device->GetPixelShader(&active)) || !active) return false;
    if (active == water_shader) {
        active->Release();
        return true;
    }
    std::array<unsigned char, 1408> tokens{};
    UINT size = 0;
    if (SUCCEEDED(active->GetFunction(nullptr,&size)) && size == tokens.size() &&
        SUCCEEDED(active->GetFunction(tokens.data(),&size))) {
        uint64_t hash = 0xcbf29ce484222325ull;
        for (unsigned char b : tokens) hash = (hash ^ b) * 0x100000001b3ull;
        if (hash == 0xf74b4657dbfd60bcull) {
            if (water_shader) water_shader->Release();
            water_shader = active;
            return true;
        }
    }
    active->Release();
    return false;
}

bool ensure(IDirect3DDevice9* device, EyeTarget& eye) {
    if (owner != device) {
        if (owner) reset(owner);
        owner = device;
    }
    const auto& want = stock_target.desc;
    if (eye.texture && eye.desc.Width == want.Width && eye.desc.Height == want.Height &&
        eye.desc.Format == want.Format) return true;
    if (eye.surface) eye.surface->Release();
    if (eye.texture) eye.texture->Release();
    eye = {};
    if (FAILED(device->CreateTexture(want.Width, want.Height, 1, D3DUSAGE_RENDERTARGET, want.Format,
                                     D3DPOOL_DEFAULT, &eye.texture, nullptr))) return false;
    if (FAILED(eye.texture->GetSurfaceLevel(0, &eye.surface))) {
        eye.texture->Release();
        eye = {};
        return false;
    }
    eye.desc = want;
    return true;
}

IDirect3DSurface9* substitute_target(DWORD index, IDirect3DSurface9* surface) {
    if (reflected_eye >= 0 && index == 0 && surface && surface == stock_target.surface)
        return eyes[reflected_eye].surface;
    return surface;
}

void observe_original(void* renderer) {
    if (reflected_eye < 0) {
        stock_renderer = renderer;
        stock_target = reflection_sampling::producer;
        return;
    }
    rendered = reflection_sampling::producer.surface == eyes[reflected_eye].surface;
}

void render(StockPass pass, void* renderer, void* camera, IDirect3DDevice9* device, unsigned eye) {
    if (!prepare || eye >= 2 || !pass || !device || !camera || renderer != stock_renderer ||
        stock_target.present != presents.load() || !stock_target.surface || !stock_target.texture ||
        stock_target.desc.MultiSampleType != D3DMULTISAMPLE_NONE) return;
    auto* state = static_cast<unsigned char*>(renderer);
    if (*reinterpret_cast<void**>(state + 0x24) != camera || !state[0x29d]) return;
    auto* mirror = *reinterpret_cast<unsigned char**>(state + 0x30);
    auto* water = *reinterpret_cast<unsigned char**>(state + 0x4f4);
    if (!mirror || mirror == camera || (reinterpret_cast<uintptr_t>(mirror) % 16) || !water) return;
    ++attempts[eye];
    const double start = frame_metric_clock();
    if (!ensure(device, eyes[eye])) return;
    alignas(16) std::array<unsigned char, stock_camera_object_size> saved_mirror{};
    // Stock preparation writes the view, the selected plane, and four slots
    // in the water owner. Retain the original context for later Stock draws.
    std::array<unsigned char, 0x14> saved_water{};
    std::memcpy(saved_mirror.data(), mirror, saved_mirror.size());
    std::memcpy(saved_water.data(), water + 0x28, saved_water.size());
    const auto plane = *reinterpret_cast<float*>(state + 0x2b0);
    IDirect3DSurface9* prior_color = nullptr;
    IDirect3DSurface9* prior_depth = nullptr;
    D3DVIEWPORT9 prior_viewport{};
    if (FAILED(device->GetRenderTarget(0, &prior_color)) || !prior_color) return;
    device->GetDepthStencilSurface(&prior_depth);
    device->GetViewport(&prior_viewport);
    const bool prior_active = stock_eye_render_active;
    const bool prior_valid = stock_eye_requested_camera_valid;
    reflected_eye = int(eye);
    rendered = mapped = false;
    stock_eye_render_active = false;
    stock_eye_requested_camera_valid = false;
    prepare(renderer);
    pass(renderer, nullptr);
    stock_eye_requested_camera_valid = prior_valid;
    stock_eye_render_active = prior_active;
    reflected_eye = -1;
    *reinterpret_cast<float*>(state + 0x2b0) = plane;
    std::memcpy(water + 0x28, saved_water.data(), saved_water.size());
    std::memcpy(mirror, saved_mirror.data(), saved_mirror.size());

    IDirect3DSurface9* actual_color = nullptr;
    IDirect3DSurface9* actual_depth = nullptr;
    D3DVIEWPORT9 actual_viewport{};
    device->GetRenderTarget(0, &actual_color);
    device->GetDepthStencilSurface(&actual_depth);
    device->GetViewport(&actual_viewport);
    const bool restored = prior_color == actual_color && prior_depth == actual_depth &&
        !memcmp(&prior_viewport, &actual_viewport, sizeof(prior_viewport));
    if (!restored) {
        ++restoration_errors;
        device->SetRenderTarget(0, prior_color);
        device->SetDepthStencilSurface(prior_depth);
        device->SetViewport(&prior_viewport);
    }
    if (actual_color) actual_color->Release();
    if (actual_depth) actual_depth->Release();
    prior_color->Release();
    if (prior_depth) prior_depth->Release();
    if (mapped && rendered && restored) {
        eyes[eye].present = presents.load();
        ++completed[eye];
    }
    total_ms[eye] += frame_metric_clock() - start;
}

struct BindForWater {
    IDirect3DDevice9* device = nullptr;
    IDirect3DBaseTexture9* original = nullptr;
    BindForWater(IDirect3DDevice9* d, uintptr_t caller) {
        if (!prepare || d != owner || !stock_eye_render_active || stock_eye_render_index >= 2 ||
            caller != reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + 0x20f179) return;
        const unsigned eye = stock_eye_render_index;
        if (eyes[eye].present != presents.load() ||
            !verified_water_shader(d) ||
            FAILED(d->GetTexture(6, &original)) || !original) return;
        if (stock_target.texture == original && SUCCEEDED(d->SetTexture(6, eyes[eye].texture))) {
            device = d;
            ++bound[eye];
        } else {
            original->Release();
            original = nullptr;
        }
    }
    ~BindForWater() {
        if (!device) return;
        if (FAILED(device->SetTexture(6, original))) ++restoration_errors;
        original->Release();
    }
};

void seal(const std::filesystem::path& dir) {
    std::ofstream file(dir / "water-stereo.csv");
    file << "# enabled=" << enabled() << ",preparation=" << bool(prepare)
         << ",restoration_errors=" << restoration_errors << "\neye,attempted,rendered,water_bound,total_ms\n";
    for (unsigned i = 0; i < 2; ++i)
        file << i << ',' << attempts[i] << ',' << completed[i] << ',' << bound[i] << ',' << total_ms[i] << '\n';
}
}
