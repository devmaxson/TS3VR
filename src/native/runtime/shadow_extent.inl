// The original exterior light-camera sizing curve reads this float once per
// update. Its quantization, directional branch, origin and both eyes stay Stock.
namespace shadow_extent {
enum class Profile { Original, Street, District, Study };
Profile profile() {
    wchar_t value[24]{};
    const auto n=GetEnvironmentVariableW(L"TS3VR_EXTERIOR_SHADOW_RANGE",value,24);
    if (!n || n>=24) return Profile::Original;
    if (!wcscmp(value,L"street")) return Profile::Street;
    if (!wcscmp(value,L"district")) return Profile::District;
    if (!wcscmp(value,L"study") && window_support_active()) return Profile::Study;
    return Profile::Original;
}

float* stock_bias() {
    auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic!=IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* pe=reinterpret_cast<const IMAGE_NT_HEADERS32*>(image+dos->e_lfanew);
    if (pe->Signature!=IMAGE_NT_SIGNATURE || pe->FileHeader.TimeDateStamp!=0x52dec247 ||
        pe->OptionalHeader.SizeOfImage!=0xe5a000) return nullptr;
    auto* field=reinterpret_cast<float*>(image+0xd5b8c8);
    const unsigned char readBias[]={0xf3,0x0f,0x10,0x05};
    const unsigned char addDistance[]={0xf3,0x0f,0x58,0x44,0x24,0x10};
    const auto* op=image+0x3237c3;
    if (std::memcmp(op,readBias,sizeof readBias) ||
        *reinterpret_cast<float* const*>(op+4)!=field ||
        std::memcmp(image+0x3237d1,addDistance,sizeof addDistance)) return nullptr;
    MEMORY_BASIC_INFORMATION memory{};
    if (!VirtualQuery(field,&memory,sizeof memory) || memory.AllocationBase!=image ||
        (memory.Protect!=PAGE_READWRITE && memory.Protect!=PAGE_WRITECOPY) ||
        *field!=2.f) return nullptr;
    return field;
}

void update() noexcept {
    static const Profile selected=profile();
    if (selected==Profile::Original) return;
    static float* const field=stock_bias();
    if (!field) return;
    constexpr float bias[]={2.f,18.f,42.f};
    static float owned=2.f;
    static bool installed=false;
    if (selected!=Profile::Study) {
        if (!installed && *field==owned) {
            owned=bias[selected==Profile::Street ? 1 : 2];
            *field=owned;
            installed=true;
        }
        return;
    }

}
}
