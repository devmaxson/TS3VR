// Preserve the original reflection target contract on the Vulkan render owner.
namespace reflection_sampling {
struct Target {
    IDirect3DSurface9* surface{};
    IDirect3DBaseTexture9* texture{};
    D3DSURFACE_DESC desc{};
    uint64_t present{};
};
thread_local Target producer{};
thread_local Microsoft::WRL::ComPtr<IDirect3DSurface9> producer_surface;
thread_local Microsoft::WRL::ComPtr<IDirect3DBaseTexture9> producer_texture;
thread_local Microsoft::WRL::ComPtr<IDirect3DSurface9> stock_surface;
thread_local Microsoft::WRL::ComPtr<IDirect3DBaseTexture9> stock_texture;

void clear() {
    producer = {};
    producer_texture.Reset();
    producer_surface.Reset();
}

void read_target(IDirect3DDevice9* device) {
    clear();
    if (!device || FAILED(device->GetRenderTarget(0, producer_surface.GetAddressOf()))) return;
    if (!producer_surface || FAILED(producer_surface->GetDesc(&producer.desc))) return;
    constexpr GUID texture9{0x85c31227, 0x3de5, 0x4f00, {0x9b, 0x3a, 0xf1, 0x1a, 0xc3, 0x8c, 0x18, 0xb5}};
    if (FAILED(producer_surface->GetContainer(texture9, reinterpret_cast<void**>(producer_texture.GetAddressOf())))) return;
    producer.surface = producer_surface.Get();
    producer.texture = producer_texture.Get();
    producer.present = presents.load();
}
}
