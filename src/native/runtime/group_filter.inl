// The original compressed-index enumerator builds each key from a row's
// instance and its block's type/group. Its exact type predicate is pure.
namespace group_filter {
using Enumerate=uint32_t(__thiscall*)(const uint32_t*,uint32_t*,const uint32_t*);
Enumerate original{};
uintptr_t image{},resume{},next{};
thread_local bool allowed{},inside{};
thread_local unsigned last=~0u;
struct Counts {uint64_t calls{},ticks{},groups{},rows{},skips{},audited{},bad{},outputs{},outputRows{},rowsSkipped{},nonemptyAudits{};};
thread_local Counts counts;
thread_local unsigned auditsPerMode[2]{},checkedNonempty{};
bool installed{};
thread_local bool accelerate{};
void record(unsigned window){  
}
void stop(){
    if(!installed || GetCurrentThreadId()!=idle_textures::rendererThread)return;
    record(last);allowed=accelerate=false;
}
void transition(bool owner,unsigned window){
    if(!installed || GetCurrentThreadId()!=idle_textures::rendererThread)return;
    if(last!=window){record(last);last=window;}
    const bool study=frame_study::configured();
    allowed=owner && (!study || (window && window<32));
    accelerate=allowed && (!study || frame_study::mode==2);
}
bool __cdecl reject(const uint32_t* pred,const uint32_t* segment,uintptr_t start,uintptr_t end){
    if(!inside || !pred || pred[0]!=image+0xbd8248 || pred[1]==segment[0])return false;
    if(end<start || ((end-start)&15))return false;
    ++counts.groups;counts.rows+=(end-start)/16;
    if(!accelerate || counts.bad)return false;
    ++counts.skips;counts.rowsSkipped+=(end-start)/16;return true;
}
__declspec(naked) void groupStart(){
    __asm {
        mov ecx,dword ptr [esp+5ch]
        push ebx
        push esi
        push ebp
        push ecx
        call reject
        add esp,16
        test al,al
        jnz rejected
        mov ecx,dword ptr [esp+5ch]
        xor edx,edx
        jmp dword ptr [resume]
    rejected:
        jmp dword ptr [next]
    }
}
// Validate the new appended range and the original count, including order and
// both words of the instance. The native enumerator always owns allocation.
bool validate(const uint32_t* index,const uint32_t* out,const uint32_t* pred,unsigned prior,unsigned count){
    const auto* records=reinterpret_cast<const uint32_t*>(index[2]);
    const auto* block=reinterpret_cast<const uint32_t*>(index[0x38/4]);
    unsigned matched=0;
    if(out && (out[1]<out[0] || (out[1]-out[0])/16!=prior+count))return false;
    for(unsigned g=0;g<index[0x50/4];++g,block+=4){
        if(block[0]!=pred[1])continue;
        for(unsigned i=block[2];i<block[6];++i){
            if(matched>=count)return false;
            if(out){
                const auto* value=reinterpret_cast<const uint32_t*>(out[0])+4*(prior+matched);
                if(value[0]!=records[4*i] || value[1]!=records[4*i+1] || value[2]!=block[0] || value[3]!=block[1])return false;
            }
            ++matched;
        }
    }
    return matched==count;
}
uint32_t __fastcall enumerate(const uint32_t* index,void*,uint32_t* out,const uint32_t* pred){
    if(!allowed || inside || idle_textures::retired.load() || !pred || pred[0]!=image+0xbd8248)return original(index,out,pred);
    const unsigned prior=out?(out[1]-out[0])/16:0;
    inside=true;LARGE_INTEGER a{},b{};QueryPerformanceCounter(&a);
    auto result=original(index,out,pred);
    QueryPerformanceCounter(&b);inside=false;
    counts.ticks+=uint64_t(b.QuadPart-a.QuadPart);++counts.calls;
    if(out){++counts.outputs;counts.outputRows+=result;}
    const unsigned mode=accelerate?1u:0u;
    if(auditsPerMode[mode]<24 || (out && result && checkedNonempty<32) || ((counts.calls&1023)==0 && counts.audited<160)){
        ++auditsPerMode[mode];
        if(out && result){++checkedNonempty;++counts.nonemptyAudits;}
        if(!validate(index,out,pred,prior,result))++counts.bad;
        ++counts.audited;
    }
    return result;
}
void install(){
    if(installed || !window_support_active() || !idle_textures::installed)return;
    image=uintptr_t(GetModuleHandleW(nullptr));
    auto* slot=reinterpret_cast<void**>(image+0xbb285c);
    original=reinterpret_cast<Enumerate>(image+0xac9c0);
    auto* site=reinterpret_cast<unsigned char*>(image+0xaca68);
    const unsigned char start[]={0x8b,0x4c,0x24,0x5c,0x33,0xd2,0x3b,0xca};
    const unsigned char predicate[]={0x8b,0x44,0x24,0x04,0x8b,0x50,0x08,0x33,0xc0,0x3b,0x51,0x04,0x0f,0x94,0xc0,0xc2,0x04,0x00};
    if(slot[0]!=reinterpret_cast<void*>(original) || memcmp(site,start,sizeof(start))
        || *reinterpret_cast<const uintptr_t*>(image+0xbd824c)!=image+0x1949f0
        || memcmp(reinterpret_cast<void*>(image+0x1949f0),predicate,sizeof(predicate)))return;
    DWORD old{},unused{};
    if(!VirtualProtect(site,6,PAGE_EXECUTE_READWRITE,&old))return;
    if(!patch_vtable_slot(&slot,0,reinterpret_cast<void*>(&enumerate),nullptr)){
        VirtualProtect(site,6,old,&unused);return;
    }
    resume=image+0xaca6e;next=image+0xacb05;
    site[0]=0xe9;*reinterpret_cast<int32_t*>(site+1)=int32_t(uintptr_t(&groupStart)-uintptr_t(site+5));site[5]=0x90;
    FlushInstructionCache(GetCurrentProcess(),site,6);VirtualProtect(site,6,old,&unused);installed=true;
}
}

