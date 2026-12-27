// Evaluate the original resource manager's ordinary eviction floor on its own
// locked call. Its forced path branches around this comparison before arrival.
#include "texture_working_set.h"
namespace idle_textures {
bool componentStudy(){
    static const bool selected=[]{
        wchar_t value[3]{};
        return frame_study::configured() && DWORD(0)==1 && value[0]==L'1';
    }();
    return selected;
}

DWORD rendererThread{};
std::filesystem::path receipts;
unsigned budget{},peakBudget{},peakDemand{};
uint64_t freeVA{},freePhysical{},contextChanges{},pressureSamples{};
bool hadWorld{};

struct State {
    bool observe{},enable{};uint64_t requested{},loadTicks{},failures{},forcedOriginal{},maxRetained{},typed{},managerLinked{};
    uint64_t published{},accounted{},tested{},matched{},kept{},foreign{},cap{},idle{},active{},floor{};
    uint64_t vaLow=~0ull,physLow=~0ull;
    unsigned last=~0u;ULONGLONG nextMemory{};bool headroom{};
};
thread_local State state;
uintptr_t image{},resume{};
std::atomic<bool> installed{}, retired{};
void record(unsigned window){  
}
void clearWorld(){
    // No resource callbacks or allocations. The original manager owns eviction.

    budget=0;state.nextMemory=0;hadWorld=false;++contextChanges;
}
void stop(){
    if(!installed)return;
    if(GetCurrentThreadId()!=rendererThread){retired.store(true);return;}
    record(state.last);state.observe=false;state.enable=false;clearWorld();
}
void tick(bool own,unsigned window){
    if(!installed || retired.load() || GetCurrentThreadId()!=rendererThread)return;
    auto& s=state;const bool study=frame_study::configured();
    if(s.last!=window){record(s.last);s.last=window;}
    if(!own){
        if(hadWorld)clearWorld();
        s.observe=false;s.enable=false;return;
    }
    hadWorld=true;
    const auto now=GetTickCount64();
    if(now>=s.nextMemory){
        MEMORYSTATUSEX m{sizeof(m)};
        const bool ok=GlobalMemoryStatusEx(&m)!=FALSE;
        freeVA=ok?m.ullAvailVirtual:0;freePhysical=ok?m.ullAvailPhys:0;
        s.vaLow=std::min(s.vaLow,freeVA);s.physLow=std::min(s.physLow,freePhysical);
        const auto demand=48u*texture_working_set::MiB;
        budget=texture_working_set::allowance(demand,freeVA,freePhysical);
        if(budget<demand)++pressureSamples;
        peakDemand=std::max(peakDemand,demand);peakBudget=std::max(peakBudget,budget);
        s.nextMemory=now+125;
    }
    s.observe=true;s.enable=!study || componentStudy() || (window && frame_study::mode==2);
}
using Loader=bool(__thiscall*)(void*,const uint32_t*,uint32_t*);
Loader originalLoad{};
bool __fastcall load(void* factory,void*,const uint32_t* input,uint32_t* holder){
    auto& s=state;
    if(!s.observe || retired.load())return originalLoad(factory,input,holder);
    LARGE_INTEGER a{},b{};QueryPerformanceCounter(&a);
    const bool ok=originalLoad(factory,input,holder);
    QueryPerformanceCounter(&b);++s.requested;s.loadTicks+=uint64_t(b.QuadPart-a.QuadPart);
    if(ok && holder && holder[0]==image+0xbfccfc){++s.published;s.accounted+=holder[0x20/4];}
    if(!ok)++s.failures;
    return ok;
}
unsigned __cdecl ordinaryFloor(const uint32_t* manager,unsigned idle,const uint32_t* oldest){
    const unsigned original=manager[0x90/4];
    auto& s=state;
    if(!s.observe || retired.load())return original;
    ++s.tested;
    if(!oldest || oldest[0]!=image+0xbfccfc){++s.foreign;return original;}
    ++s.typed;
    if(oldest[0x24/4]!=uintptr_t(manager))return original;
    ++s.managerLinked;
    if(oldest[0x10/4]!=0x00b2d882 || oldest[0x60/4]!=1 || !oldest[0x58/4] || oldest[0x54/4]!=0)return original;
    ++s.matched;s.cap=manager[0x8c/4];s.active=manager[0x94/4];s.idle=idle;s.floor=original;
    if(!s.enable || s.cap!=(200u<<20) || original!=(10u<<20))return original;
    const unsigned extra=budget;
    if(idle>=original && idle<original+extra){
        ++s.kept;s.maxRetained=std::max(s.maxRetained,uint64_t(idle-original));
    }
    return original+extra;
}
__declspec(naked) void compareOrdinary(){
    __asm {
        cmp dword ptr [esp+25ch],0
        jne originalCompare
        cmp dword ptr [esp+260h],0
        jne originalCompare
        push eax
        push ecx
        push edx
        push ebp
        push ebx
        push edi
        call ordinaryFloor
        add esp,12
        cmp ebx,eax
        pop edx
        pop ecx
        pop eax
        jmp dword ptr [resume]
    originalCompare:
        cmp ebx,dword ptr [edi+90h]
        jmp dword ptr [resume]
    }
}

void install(){
    if(installed){
        if(GetCurrentThreadId()!=rendererThread)retired.store(true);
        else stop();
        return;
    }
    if(!window_support_active())return;
    wchar_t path[2048]{};const auto len=DWORD(0);
    if(!len || len>=2048)return;
    receipts=path;rendererThread=GetCurrentThreadId();
    image=uintptr_t(GetModuleHandleW(nullptr));
    auto* table=reinterpret_cast<void**>(image+0xbfcc1c);
    originalLoad=reinterpret_cast<Loader>(image+0x322e00);
    auto* c=reinterpret_cast<unsigned char*>(image+0x332f55);
    const unsigned char pattern[]={0x80,0xbc,0x24,0x64,0x02,0,0,0,0x75,0x0c,0x3b,0x9f,0x90,0,0,0,0x0f,0x82,0x56,0x01,0,0};
    if(table[0]!=reinterpret_cast<void*>(originalLoad) || memcmp(c-10,pattern,sizeof(pattern)))return;
    DWORD protection{},ignored{};
    if(!VirtualProtect(c,6,PAGE_EXECUTE_READWRITE,&protection))return;
    if(!patch_vtable_slot(&table,0,reinterpret_cast<void*>(&load),nullptr)){
        VirtualProtect(c,6,protection,&ignored);return;
    }
    resume=uintptr_t(c+6);
    c[0]=0xe9;*reinterpret_cast<int32_t*>(c+1)=int32_t(uintptr_t(&compareOrdinary)-uintptr_t(c+5));c[5]=0x90;
    VirtualProtect(c,6,protection,&ignored);FlushInstructionCache(GetCurrentProcess(),c,6);installed=true;
}
}
