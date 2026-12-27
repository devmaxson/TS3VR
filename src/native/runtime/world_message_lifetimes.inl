// Independent exact original allocation/destruction and Lot construction/
// destruction witnesses. No address-only correlation across object lifetimes.
struct WorldObservedLife {uintptr_t address=0,lot=0;uint64_t generation=0,publication=0,source_lot_generation=0;bool live=false;};
std::array<WorldObservedLife,1024> world_message_lives{},world_lot_lives{};
uint64_t world_message_generation=0,world_lot_generation=0,world_message_life_errors=0,world_lot_life_errors=0,world_identity_table_full=0;
uint64_t world_unobserved_message_deaths=0,world_unobserved_lot_deaths=0;
bool world_message_lifetimes_installed=false,world_lot_lifetimes_installed=false;
template<size_t N> WorldObservedLife* world_observed_find(std::array<WorldObservedLife,N>& table,uintptr_t address,bool create=false) {
    if(!address)return nullptr;const auto first=(address>>4)%N;
    for(size_t i=0;i<N;++i){auto& row=table[(first+i)%N];if(row.address==address)return &row;
        if(!row.address){if(create)row.address=address;return create?&row:nullptr;}}
    ++world_identity_table_full;return nullptr;
}
uint64_t world_lot_generation_locked(uintptr_t lot) {
    if(!world_lot_lifetimes_installed)return 0;
    const auto* life=world_observed_find(world_lot_lives,lot);return life&&life->live?life->generation:0;
}
using WorldMessageDelete=void*(__thiscall*)(void*,unsigned);
using WorldLotConstruct=void*(__thiscall*)(void*,uintptr_t);
WorldMessageDelete world_message_delete_original=nullptr;
WorldLotConstruct world_lot_ctor_original=nullptr;
WorldLifetimeFn world_lot_dtor_original=nullptr;
void world_identity_event(unsigned kind,uintptr_t pointer,bool born,bool message) {
    if(!world_request_installed||!pointer)return;
    WorldRequestEvent event{};event.kind=kind;event.present=event.begin_present=presents.load();event.tid=GetCurrentThreadId();
    event.begin_qpc=event.end_qpc=world_request_clock();
    AcquireSRWLockExclusive(&world_request_lock);
    auto* life=message?world_observed_find(world_message_lives,pointer,born):world_observed_find(world_lot_lives,pointer,born);
    // The deleting destructor is compiler-shared with other message producers.
    // A later call at a retired address without our witnessed allocation is
    // UNKNOWN, never another death of the old generation or an old-message link.
    if(!born&&(!life||!life->live)){
        if(message)++world_unobserved_message_deaths;else ++world_unobserved_lot_deaths;
        ReleaseSRWLockExclusive(&world_request_lock);return;
    }
    if(life){
        auto& errors=message?world_message_life_errors:world_lot_life_errors;
        if(born){if(life->live)++errors;life->generation=message?++world_message_generation:++world_lot_generation;life->publication=0;life->lot=0;life->source_lot_generation=0;life->live=true;}
        if(message){event.message=pointer;event.message_generation=life->generation;event.publication=life->publication;event.lot=life->lot;event.lot_generation=world_lot_generation_locked(life->lot);event.source_lot=life->lot;event.source_lot_generation=life->source_lot_generation;}
        else {event.lot=pointer;event.lot_generation=life->generation;}
        if(!born)life->live=false;
        world_request_enqueue(event);
    }
    ReleaseSRWLockExclusive(&world_request_lock);
}
void* __cdecl world_message_allocate(unsigned size) {
    void* result=reinterpret_cast<void*(__cdecl*)(unsigned)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x6e00a0)(size);
    if(size==12)world_identity_event(10,reinterpret_cast<uintptr_t>(result),true,true);
    return result;
}
void* __fastcall world_message_delete(void* self,void*,unsigned flags) {
    world_identity_event(11,reinterpret_cast<uintptr_t>(self),false,true);
    return world_message_delete_original(self,flags);
}
void* __fastcall world_lot_ctor(void* self,void*,uintptr_t argument) {
    void* result=world_lot_ctor_original(self,argument);
    world_identity_event(12,reinterpret_cast<uintptr_t>(self),true,false);return result;
}
void* __fastcall world_lot_dtor(void* self,void*) {
    world_identity_event(13,reinterpret_cast<uintptr_t>(self),false,false);
    return world_lot_dtor_original(self);
}
bool world_identity_detour(unsigned char* target,const unsigned char* expected,size_t size,void* hook,void** original) {
    if(std::memcmp(target,expected,size))return false;
    auto* trampoline=reinterpret_cast<unsigned char*>(VirtualAlloc(nullptr,size+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if(!trampoline)return false;std::memcpy(trampoline,target,size);trampoline[size]=0xe9;
    *reinterpret_cast<int32_t*>(trampoline+size+1)=static_cast<int32_t>(target-(trampoline+5));
    DWORD protection=0;if(!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&protection)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    *original=trampoline;target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=static_cast<int32_t>(static_cast<unsigned char*>(hook)-(target+5));
    std::fill(target+5,target+size,0x90);DWORD ignored=0;VirtualProtect(target,size,protection,&ignored);FlushInstructionCache(GetCurrentProcess(),target,size);return true;
}
void install_world_identity_lifetimes() {
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* call=base+0x6c2136;
    const unsigned char message_delete[]{0xf6,0x44,0x24,0x04,0x01,0x56};
    const unsigned char lot_ctor[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x24};
    const unsigned char lot_dtor[]{0x51,0x56,0x8b,0xf1,0x57};
    if(call[0]==0xe8&&call+5+*reinterpret_cast<const int32_t*>(call+1)==base+0x6e00a0&&
        world_identity_detour(base+0x8d4fe0,message_delete,sizeof(message_delete),reinterpret_cast<void*>(&world_message_delete),reinterpret_cast<void**>(&world_message_delete_original))){
        DWORD protection=0;if(VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&protection)){
            *reinterpret_cast<int32_t*>(call+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&world_message_allocate)-(call+5));
            DWORD ignored=0;VirtualProtect(call,5,protection,&ignored);FlushInstructionCache(GetCurrentProcess(),call,5);world_message_lifetimes_installed=true;
        }
    }
    world_lot_lifetimes_installed=world_identity_detour(base+0x6c19f0,lot_ctor,sizeof(lot_ctor),reinterpret_cast<void*>(&world_lot_ctor),reinterpret_cast<void**>(&world_lot_ctor_original))&&
        world_identity_detour(base+0x6c1eb0,lot_dtor,sizeof(lot_dtor),reinterpret_cast<void*>(&world_lot_dtor),reinterpret_cast<void**>(&world_lot_dtor_original));
    Log::instance().write("stock-identity-lifetime","message_allocation_AC2136_delete_CD4FE0="+std::to_string(world_message_lifetimes_installed)+
        " lot_ctor_AC19F0_dtor_AC1EB0="+std::to_string(world_lot_lifetimes_installed)+"; exact original calls/args retained; generations0 unknown; bounded1024 each");
}
