// Read-only product mask from the guarded Steam 1.67 original selector.
std::uint32_t stock_startup_product_mask() {
    __try {
        const auto base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if(!dos||dos->e_magic!=IMAGE_DOS_SIGNATURE)return 0;
        const auto* pe=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
        constexpr unsigned char select[]={0x8B,0x41,0x04,0x8B,0xC8,0xC1,0xE9,0x14,0xF6,0xC1,0x01};
        if(pe->Signature!=IMAGE_NT_SIGNATURE||pe->FileHeader.TimeDateStamp!=0x52DEC247||
           pe->OptionalHeader.SizeOfImage!=0xE5A000||std::memcmp(base+0x194740,select,sizeof(select)))return 0;
        const auto mask=*reinterpret_cast<const volatile std::uint32_t*>(base+0xDCDDE4);
        return (mask&~0x1FFFFFu)==0?mask:0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}

std::atomic<ULONGLONG> stock_app_layout_tick{0};
using StockAppSuffix=const wchar_t*(__thiscall*)(void*);
StockAppSuffix stock_app_suffix=nullptr;

const wchar_t* __fastcall observe_stock_app_suffix(void* stock,void*) {
    const auto suffix=stock_app_suffix(stock);
    stock_app_layout_tick.store(GetTickCount64());
    Log::instance().write("frontend-theme","original AppLoadingScreen layout selection");
    return suffix;
}

void install_stock_app_layout_observer() {
    const auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if(!base)return;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* pe=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    constexpr unsigned char context[]={0xE8,0x60,0xBE,0x6C,0xFF,0x8B,0xD8,0x89,0x5C,0x24,0x10,0xB8};
    auto* const call=base+0xAC8A2B;
    if(pe->Signature!=IMAGE_NT_SIGNATURE||pe->FileHeader.TimeDateStamp!=0x52DEC247||
        pe->OptionalHeader.SizeOfImage!=0xE5A000||std::memcmp(call,context,sizeof(context)))return;
    DWORD protection=0,ignored=0;
    if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&protection))return;
    stock_app_suffix=reinterpret_cast<StockAppSuffix>(base+0x194890);
    const auto relative=static_cast<int32_t>(reinterpret_cast<uintptr_t>(&observe_stock_app_suffix)-
        reinterpret_cast<uintptr_t>(call+5));
    std::memcpy(call+1,&relative,sizeof(relative));
    FlushInstructionCache(GetCurrentProcess(),call,5);
    VirtualProtect(call,5,protection,&ignored);
}
