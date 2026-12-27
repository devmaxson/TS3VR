
inline world_trace::Stream worldServices{L"\\world-services-v1.bin"};
struct ServiceScope {
    struct Row {uint64_t present,begin,end,cycles; uint32_t tag,thread;};
    static_assert(sizeof(Row)==40);
    Row row{};
    uint64_t startCycles{};
    ServiceScope(unsigned tag,bool sample=true) noexcept {
        if(!sample || !world_trace::enabled() || !quest_timeline::owned())return;
        row.present=presents.load();row.tag=tag;row.thread=GetCurrentThreadId();
        row.begin=quest_timeline::stamp();startCycles=world_trace::cycles();
    }
    ~ServiceScope(){
        if(!row.begin)return;
        row.end=quest_timeline::stamp();
        const auto ticks=world_trace::cycles();
        row.cycles=ticks>=startCycles?ticks-startCycles:0;
        worldServices.append(&row,sizeof(row));
    }
};

namespace quest_services {
using Callback = void(__thiscall*)(void*,float,float);
uintptr_t image{};
unsigned imageSize{};
thread_local bool nested{};
void __fastcall measure(void* self, Callback callback,float dt,float simDt) {
    const auto target=reinterpret_cast<uintptr_t>(callback)-image;
    if(nested || !quest_timeline::owned() || target>=imageSize){
        callback(self,dt,simDt);return;
    }
    struct Nest { Nest(){nested=true;} ~Nest(){nested=false;} } nest;
    // Always observe the known Sim owner. Rotate the other original services every eighth present.
    const auto present=presents.load();
    ServiceScope timing(static_cast<unsigned>(target),target==0x1f0e50 || target==0x87e3c0 || (present%8)==0);
    callback(self,dt,simDt);
}
__declspec(naked) void dispatch() {
    __asm {
        fstp dword ptr [esp+4]
        mov edx,eax
        jmp measure
    }
}

void install() {
    if (!world_trace::enabled()) return;
    image=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    imageSize = nt->OptionalHeader.SizeOfImage;
    auto* site=reinterpret_cast<unsigned char*>(image+0x19ed54);
    constexpr unsigned char original[]{0xd9,0x1c,0x24,0xff,0xd0,0x8b,0x36,0x3b,0xf7};
    if (std::memcmp(site,original,sizeof original)) return;
    DWORD old{}, discard{};
    if (!VirtualProtect(site,5,PAGE_EXECUTE_READWRITE,&old)) return;
    const auto displacement=static_cast<int32_t>(reinterpret_cast<uintptr_t>(&dispatch)-
                                                reinterpret_cast<uintptr_t>(site+5));
    std::memcpy(site+1,&displacement,sizeof displacement);
    site[0]=0xe8;
    FlushInstructionCache(GetCurrentProcess(),site,5);
    VirtualProtect(site,5,old,&discard);
    Log::instance().write("lot-frame","original main-thread service call instrumentation attached");

}
}
