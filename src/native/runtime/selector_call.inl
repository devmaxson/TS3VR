namespace adaptive_lots {
void __cdecl sortWithLocalLimit(void* begin,void* middle,void* end,unsigned* callerLimit) {
    auto* const saved = limit;
    limit = callerLimit;
    hook_stock_lot_partial_sort(begin,middle,end);
    limit = saved;
}

// In the verified Stock call at C6C68D the three cdecl arguments and return
// address sit 16 bytes below the selector frame. Its local cap is at +0x1c.
__declspec(naked) void sortDispatch() {
    __asm {
        mov eax,esp
        lea ecx,[eax+2ch]
        push ecx
        push dword ptr [eax+0ch]
        push dword ptr [eax+08h]
        push dword ptr [eax+04h]
        call sortWithLocalLimit
        add esp,10h
        ret
    }
}

void install() {
    if (!requested() || !original_stock_lot_partial_sort) return;
    auto* const base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* const site = base+0x86c68d;
    constexpr unsigned char before[]{0xc1,0xe0,0x04,0x56,0x03,0xc1,0x50,0x51,
        0xe8,0xbe,0x79,0xff,0xff,0x83,0xc4,0x0c};
    constexpr unsigned char consumer[]{0x8b,0x44,0x24,0x1c,0x39,0x44,0x24,0x24,0x0f,0x83};
    if (std::memcmp(site-8,before,sizeof before) ||
        std::memcmp(base+0x86c6ec,consumer,sizeof consumer)) return;
    DWORD old{}, discarded{};
    if (!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old)) return;
    const auto jump = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&sortDispatch) -
                                           reinterpret_cast<uintptr_t>(site+5));
    std::memcpy(site+1,&jump,sizeof jump);
    FlushInstructionCache(GetCurrentProcess(),site,5);
    VirtualProtect(site,5,old,&discarded);
    Log::instance().write("lot-adaptive","original selector local cap attached");
}
}
