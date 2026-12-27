// Optional bounded witnesses of real Stock constructor/destructor lifetimes and
// original request callers. No selector, request, stage or original call changes.
struct WorldRequestLife { void* self=nullptr; uintptr_t lot=0; uint64_t generation=0; bool live=false; };
struct WorldRequestEvent {
    uint64_t sequence=0,present=0,generation=0;
    uint64_t begin_qpc=0,end_qpc=0,begin_present=0;
    uintptr_t self=0,lot=0,caller=0;
    uint32_t kind=0,tid=0,bits=0,before=0,after=0,stage=0;
    uint8_t enable=0,detail=0;
    uint64_t selector_generation=0,selector_present=0;
    uint32_t selector_tid=0,selected=0,ordinal=0,cap=0,cutoff=0,visible_tested=0,visible=0;
    int state=0,eye=-1;uint64_t reference_generation=0;float rank=0,distance_sq=0;
    uintptr_t message=0,lot_vtable=0,registration=0;uint64_t publication=0,parent_publication=0;unsigned publication_depth=0;
    uint64_t message_generation=0,lot_generation=0,delivery=0;bool publisher_active=false;
    uintptr_t source_lot=0;uint64_t source_lot_generation=0;
};
SRWLOCK world_request_lock=SRWLOCK_INIT;
std::array<WorldRequestLife,1024> world_request_lives{};
std::array<WorldRequestEvent,4096> world_request_events{};
uint64_t world_request_generation=0,world_request_sequence=0;
uint64_t world_request_dropped=0,world_request_unknown=0,world_request_table_full=0;
size_t world_request_reserved=0,world_request_flushed=0;
bool world_request_installed=false;
struct WorldPublication {uintptr_t message=0,lot=0;uint64_t id=0,parent=0;unsigned depth=0;bool active=false;};
thread_local WorldPublication world_publication{};
thread_local uint64_t world_delivery=0;
std::atomic<uint64_t> world_publication_id{0};
std::atomic<uint64_t> world_delivery_id{0};
using WorldMessageConsumer=bool(__thiscall*)(void*,unsigned,void*);
WorldMessageConsumer world_message_consumer_original=nullptr;
using WorldLifetimeFn=void*(__thiscall*)(void*);
WorldLifetimeFn world_request_ctor_original=nullptr,world_request_dtor_original=nullptr;
uint64_t world_request_clock(){LARGE_INTEGER q{};QueryPerformanceCounter(&q);return static_cast<uint64_t>(q.QuadPart);}

bool world_request_requested() {
    static const bool enabled=[](){wchar_t v[8]{};return DWORD(0)&&v[0]==L'1';}();
    return enabled;
}
bool world_request_flat_control() {
    static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)&&v[0]==L'1';}();
    return enabled&&window_support_active();
}
bool world_request_eligible(){return stereo_spatial_gameplay_latched||world_request_flat_control();}
WorldRequestLife* world_request_find(void* self,bool create) {
    const size_t first=(reinterpret_cast<uintptr_t>(self)>>4)%world_request_lives.size();
    for(size_t step=0;step<world_request_lives.size();++step) {
        auto& row=world_request_lives[(first+step)%world_request_lives.size()];
        if(row.self==self)return &row;
        if(!row.self){if(create){row.self=self;return &row;}return nullptr;}
    }
    ++world_request_table_full;return nullptr;
}
void world_request_enqueue(WorldRequestEvent event) {
    event.sequence=++world_request_sequence;
    if(world_request_reserved==world_request_events.size()){++world_request_dropped;return;}
    world_request_events[world_request_reserved++]=event;
}
void world_request_lifetime(void* self,bool born) {
    if(!world_request_installed)return;
    AcquireSRWLockExclusive(&world_request_lock);
    auto* life=world_request_find(self,born);
    WorldRequestEvent event{};event.kind=born?1:2;event.self=reinterpret_cast<uintptr_t>(self);
    event.present=presents.load();event.tid=GetCurrentThreadId();
    if(life) {
        if(born){life->generation=++world_request_generation;life->live=true;life->lot=0;}
        event.generation=life->live?life->generation:0;
        if(!born)life->live=false;
    }
    if(!event.generation)++world_request_unknown;
    world_request_enqueue(event);
    ReleaseSRWLockExclusive(&world_request_lock);
}
void* __fastcall world_request_ctor(void* self,void*) {
    void* result=world_request_ctor_original(self);
    world_request_lifetime(self,true);return result;
}
void* __fastcall world_request_dtor(void* self,void*) {
    world_request_lifetime(self,false);
    return world_request_dtor_original(self);
}
#include "world_message_lifetimes.inl"
void world_request_observe(void* renderer,uintptr_t caller,uint32_t bits,bool enable,uint32_t before,uint64_t begin_qpc,uint64_t begin_present) {
    if(!world_request_installed||!world_request_eligible()||
        before==*reinterpret_cast<const uint32_t*>(reinterpret_cast<const unsigned char*>(renderer)+0x2c))return;
    StockLotRepresentationStateSnapshot state{};
    if(!capture_stock_lot_representation_state(renderer,state)||before==state.request_mask)return;
    WorldRequestEvent event{};event.kind=3;event.present=presents.load();event.tid=GetCurrentThreadId();
    event.eye=stock_eye_render_active?static_cast<int>(stock_eye_render_index):-1;event.reference_generation=stereo_reference_space_generation;
    event.begin_qpc=begin_qpc;event.end_qpc=world_request_clock();event.begin_present=begin_present;
    event.self=state.renderer;event.lot=state.lot;event.bits=bits;event.enable=enable;
    event.before=before;event.after=state.request_mask;event.stage=state.stage;event.detail=state.detailed_view_requested;
    event.message=world_publication.message;event.publication=world_publication.id;
    event.parent_publication=world_publication.parent;event.publication_depth=world_publication.depth;
    event.publisher_active=world_publication.active;event.delivery=world_delivery;
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    event.caller=caller>=base?caller-base:caller;
    AcquireSRWLockExclusive(&world_request_lock);
    auto* life=world_request_find(renderer,false);
    if(life&&life->live){event.generation=life->generation;life->lot=state.lot;}else ++world_request_unknown;
    event.lot_generation=world_lot_generation_locked(event.lot);
    if(const auto* message=world_observed_find(world_message_lives,event.message);message&&message->live){event.message_generation=message->generation;event.source_lot=message->lot;event.source_lot_generation=message->source_lot_generation;}
    world_request_enqueue(event);
    ReleaseSRWLockExclusive(&world_request_lock);
}
void world_request_detail(void* lot,uintptr_t caller,bool requested,uint8_t before,bool suppressed,uint64_t begin_qpc,uint64_t begin_present) {
    if(!world_request_installed||!world_request_eligible()||!stock_lot_representation_readable(lot,0xc2))return;
    const uint8_t after=*(reinterpret_cast<const uint8_t*>(lot)+0xc1);
    if(before==after&&!suppressed)return;
    WorldRequestEvent event{};event.kind=suppressed?5:4;event.present=presents.load();event.tid=GetCurrentThreadId();
    event.eye=stock_eye_render_active?static_cast<int>(stock_eye_render_index):-1;event.reference_generation=stereo_reference_space_generation;
    event.begin_qpc=begin_qpc;event.end_qpc=world_request_clock();event.begin_present=begin_present;
    event.lot=reinterpret_cast<uintptr_t>(lot);event.enable=requested;event.before=before;event.after=after;event.detail=after;
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));event.caller=caller>=base?caller-base:caller;
    // A selector snapshot is accepted only from this very Present and thread.
    // Missing context is represented by generation0, never an invented decision.
    if(stock_exact_lot_admission_context.valid&&stock_exact_lot_admission_context.present==event.present&&
       stock_exact_lot_admission_context.thread_id==event.tid) {
        if(const auto* row=stock_exact_lot_admission_for_lot(lot)) {
            event.selector_generation=stock_exact_lot_admission_context.generation;
            event.selector_present=stock_exact_lot_admission_context.present;event.selector_tid=event.tid;
            event.cap=stock_exact_lot_admission_context.stock_cap;event.cutoff=stock_exact_lot_admission_context.partial_sort_cutoff;
            event.state=row->transient_state;event.rank=row->rank;event.distance_sq=row->raw_distance_sq;
            event.selected=row->selected;event.ordinal=row->selected_ordinal;
            event.visible_tested=row->hmd_visibility_tested;event.visible=row->hmd_visible;
        }
    }
    AcquireSRWLockExclusive(&world_request_lock);
    const WorldRequestLife* match=nullptr;bool ambiguous=false;
    event.lot_generation=world_lot_generation_locked(event.lot);
    // Bounded diagnostic registry of witnessed constructors, not a game scan.
    for(const auto& life:world_request_lives)if(life.live&&life.lot==event.lot){if(match){ambiguous=true;break;}match=&life;}
    if(match&&!ambiguous){event.self=reinterpret_cast<uintptr_t>(match->self);event.generation=match->generation;}
    else ++world_request_unknown;
    world_request_enqueue(event);
    ReleaseSRWLockExclusive(&world_request_lock);
}
void flush_world_request_events() {
    if(!world_request_installed)return;
    std::array<WorldRequestEvent,16> pending{};size_t count=0;
    AcquireSRWLockExclusive(&world_request_lock);
    while(count<pending.size()&&world_request_flushed<world_request_reserved)
        pending[count++]=world_request_events[world_request_flushed++];
    ReleaseSRWLockExclusive(&world_request_lock);
    for(size_t i=0;i<count;++i) {
        const auto& e=pending[i];std::ostringstream s;
        s<<"seq="<<e.sequence<<" kind="<<e.kind<<" present="<<e.present<<" tid="<<e.tid
         <<" renderer=0x"<<std::hex<<e.self<<" lot=0x"<<e.lot<<" caller_return_rva=0x"<<e.caller
         <<" bits=0x"<<e.bits<<" before=0x"<<e.before<<" after=0x"<<e.after<<std::dec
         <<" enable="<<unsigned(e.enable)<<" generation="<<e.generation<<" stage="<<e.stage
         <<" begin_qpc="<<e.begin_qpc<<" end_qpc="<<e.end_qpc<<" begin_present="<<e.begin_present
         <<" detail="<<unsigned(e.detail)<<" selector_generation="<<e.selector_generation
         <<" selector_present="<<e.selector_present<<" selector_tid="<<e.selector_tid
         <<" selected="<<e.selected<<" ordinal="<<e.ordinal<<" cap="<<e.cap<<" cutoff="<<e.cutoff
         <<" state="<<e.state<<" rank="<<e.rank<<" distance_sq="<<e.distance_sq
         <<" visibility_tested="<<e.visible_tested<<" visible="<<e.visible
         <<" eye="<<e.eye<<" reference_generation="<<e.reference_generation;
        s<<" message=0x"<<std::hex<<e.message<<std::dec<<" publication="<<e.publication
         <<" parent_publication="<<e.parent_publication<<" publication_depth="<<e.publication_depth
         <<" lot_vtable=0x"<<std::hex<<e.lot_vtable<<" registration=0x"<<e.registration<<std::dec<<" flat_control="<<world_request_flat_control();
        s<<" message_generation="<<e.message_generation<<" lot_generation="<<e.lot_generation
         <<" delivery="<<e.delivery<<" publisher_active="<<e.publisher_active
         <<" source_lot=0x"<<std::hex<<e.source_lot<<std::dec<<" source_lot_generation="<<e.source_lot_generation;
        Log::instance().write("stock-request-lifetime",s.str());
    }
    static uint64_t last_summary_present=0;static unsigned summaries=0;
    const uint64_t present=presents.load();
    if(summaries<16&&present-last_summary_present>=600) {
        last_summary_present=present;++summaries;
        AcquireSRWLockExclusive(&world_request_lock);
        const auto reserved=world_request_reserved,flushed=world_request_flushed;
        const auto dropped=world_request_dropped,unknown=world_request_unknown,full=world_request_table_full;
        const auto message_births=world_message_generation,lot_births=world_lot_generation,message_errors=world_message_life_errors,lot_errors=world_lot_life_errors,identity_full=world_identity_table_full;
        const auto unobserved_messages=world_unobserved_message_deaths,unobserved_lots=world_unobserved_lot_deaths;
        ReleaseSRWLockExclusive(&world_request_lock);
        Log::instance().write("stock-request-lifetime-summary","present="+std::to_string(present)+
            " reserved="+std::to_string(reserved)+" flushed="+std::to_string(flushed)+
            " dropped="+std::to_string(dropped)+" unknown="+std::to_string(unknown)+
            " table_full="+std::to_string(full)+" summary_limit=16");
        Log::instance().write("stock-identity-lifetime-summary","message_births="+std::to_string(message_births)+" lot_births="+std::to_string(lot_births)+
            " message_errors="+std::to_string(message_errors)+" lot_errors="+std::to_string(lot_errors)+" table_full="+std::to_string(identity_full)+
            " unobserved_message_destructors="+std::to_string(unobserved_messages)+" unobserved_lot_destructors="+std::to_string(unobserved_lots));
    }
}
void world_message_witness(unsigned kind,void* renderer,void* message) {
    if(!world_request_installed||!world_request_eligible())return;
    WorldRequestEvent e{};e.kind=kind;e.present=presents.load();e.begin_present=e.present;
    e.begin_qpc=e.end_qpc=world_request_clock();e.tid=GetCurrentThreadId();
    e.eye=stock_eye_render_active?static_cast<int>(stock_eye_render_index):-1;
    e.message=reinterpret_cast<uintptr_t>(message);
    e.delivery=world_delivery;e.publisher_active=world_publication.active;
    // The current publisher stack or a separately witnessed live allocation
    // may supply identity. Later reuse after final destruction never matches.
    if(world_publication.id&&world_publication.message==e.message){
        e.publication=world_publication.id;e.parent_publication=world_publication.parent;
        e.publication_depth=world_publication.depth;e.lot=world_publication.lot;
    }
    if(renderer){StockLotRepresentationStateSnapshot state{};if(capture_stock_lot_representation_state(renderer,state)){e.lot=state.lot;e.stage=state.stage;}}
    if(e.lot&&stock_lot_representation_readable(reinterpret_cast<void*>(e.lot),0x368)){
        e.lot_vtable=*reinterpret_cast<const uintptr_t*>(e.lot);e.registration=*reinterpret_cast<const uintptr_t*>(e.lot+0x364);}
    if(message&&stock_lot_representation_readable(message,9))e.enable=*(static_cast<const uint8_t*>(message)+8);
    AcquireSRWLockExclusive(&world_request_lock);
    if(const auto* life=world_observed_find(world_message_lives,e.message);life&&life->live){
        e.message_generation=life->generation;e.source_lot=life->lot;e.source_lot_generation=life->source_lot_generation;
        if(life->publication){e.publication=life->publication;if(!e.lot)e.lot=life->lot;}
    }
    e.lot_generation=world_lot_generation_locked(e.lot);
    if(renderer){e.self=reinterpret_cast<uintptr_t>(renderer);const auto* life=world_request_find(renderer,false);
        if(life&&life->live){e.generation=life->generation;if(!e.lot)e.lot=life->lot;}}
    world_request_enqueue(e);ReleaseSRWLockExclusive(&world_request_lock);
}
void __fastcall world_message_publish(void* lot,void*,unsigned type,void* message) {
    const auto saved=world_publication;
    if(type==0x0421fefd&&world_request_installed&&world_request_eligible())
        world_publication={reinterpret_cast<uintptr_t>(message),reinterpret_cast<uintptr_t>(lot),++world_publication_id,saved.id,saved.depth+1,true};
    AcquireSRWLockExclusive(&world_request_lock);
    if(auto* life=world_observed_find(world_message_lives,reinterpret_cast<uintptr_t>(message));life&&life->live){life->publication=world_publication.id;life->lot=reinterpret_cast<uintptr_t>(lot);life->source_lot_generation=world_lot_generation_locked(life->lot);}
    ReleaseSRWLockExclusive(&world_request_lock);
    world_message_witness(6,nullptr,message);
    reinterpret_cast<void(__thiscall*)(void*,unsigned,void*)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x6b4bc0)(lot,type,message);
    world_message_witness(7,nullptr,message);world_publication=saved;
}
bool __fastcall world_message_consumer(void* renderer,void*,unsigned type,void* message) {
    if(type!=0x0421fefd)return world_message_consumer_original(renderer,type,message);
    const auto saved=world_publication;const auto saved_delivery=world_delivery;world_delivery=++world_delivery_id;
    if(world_publication.message!=reinterpret_cast<uintptr_t>(message)){
        world_publication={};world_publication.message=reinterpret_cast<uintptr_t>(message);
        AcquireSRWLockExclusive(&world_request_lock);
        if(const auto* life=world_observed_find(world_message_lives,world_publication.message);life&&life->live){world_publication.id=life->publication;world_publication.lot=life->lot;}
        ReleaseSRWLockExclusive(&world_request_lock);
    }
    world_message_witness(8,renderer,message);
    const bool result=world_message_consumer_original(renderer,type,message);
    world_message_witness(9,renderer,message);world_publication=saved;world_delivery=saved_delivery;return result;
}
bool install_world_message_witnesses() {
    if(!world_request_installed)return true;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* call=base+0x6c216b;auto* target=base+0x6e97c0;
    const unsigned char prologue[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x64};
    if(call[0]!=0xe8||call+5+*reinterpret_cast<const int32_t*>(call+1)!=base+0x6b4bc0||std::memcmp(target,prologue,sizeof(prologue)))return false;
    auto* trampoline=reinterpret_cast<unsigned char*>(VirtualAlloc(nullptr,sizeof(prologue)+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if(!trampoline)return false;std::memcpy(trampoline,target,sizeof(prologue));trampoline[sizeof(prologue)]=0xe9;
    *reinterpret_cast<int32_t*>(trampoline+sizeof(prologue)+1)=static_cast<int32_t>(target-(trampoline+5));
    DWORD previous=0;
    if(!VirtualProtect(target,sizeof(prologue),PAGE_EXECUTE_READWRITE,&previous)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    world_message_consumer_original=reinterpret_cast<WorldMessageConsumer>(trampoline);
    target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&world_message_consumer)-(target+5));
    std::fill(target+5,target+sizeof(prologue),0x90);DWORD ignored=0;VirtualProtect(target,sizeof(prologue),previous,&ignored);FlushInstructionCache(GetCurrentProcess(),target,sizeof(prologue));
    if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&previous))return false;
    *reinterpret_cast<int32_t*>(call+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&world_message_publish)-(call+5));
    VirtualProtect(call,5,previous,&ignored);FlushInstructionCache(GetCurrentProcess(),call,5);
    Log::instance().write("stock-message-witness","original AC216B/AB4BC0 publication and AE97C0 consumer; original calls/arguments/return values unchanged; unmatched asynchronous delivery remains publication0");return true;
}
bool install_world_request_lifetimes() {
    if(!world_request_requested())return true;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* ctor=base+0x6e6c20;auto* dtor=base+0x6e7280;
    const unsigned char ctor_bytes[]{0x55,0x8b,0xec,0x83,0xe4,0xf0};
    unsigned char dtor_bytes[]{0x53,0x56,0x8b,0xf1,0xc7,0x06,0,0,0,0};
    const auto vtable=reinterpret_cast<uintptr_t>(base+0xc68f04);
    std::memcpy(dtor_bytes+6,&vtable,4);
    if(std::memcmp(ctor,ctor_bytes,sizeof(ctor_bytes))||std::memcmp(dtor,dtor_bytes,sizeof(dtor_bytes))) {
        Log::instance().write("stock-request-lifetime","refused exact constructor/destructor mismatch; original runtime continues");return false;
    }
    const auto patch=[](unsigned char* target,size_t size,void* hook,WorldLifetimeFn& original) {
        auto* trampoline=reinterpret_cast<unsigned char*>(VirtualAlloc(nullptr,size+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
        if(!trampoline)return false;
        std::memcpy(trampoline,target,size);trampoline[size]=0xe9;
        *reinterpret_cast<int32_t*>(trampoline+size+1)=static_cast<int32_t>(target-(trampoline+5));
        DWORD old=0;if(!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
        original=reinterpret_cast<WorldLifetimeFn>(trampoline);
        target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(hook)-(target+5));
        std::fill(target+5,target+size,0x90);FlushInstructionCache(GetCurrentProcess(),target,size);
        DWORD ignored=0;VirtualProtect(target,size,old,&ignored);return true;
    };
    world_request_installed=patch(ctor,sizeof(ctor_bytes),reinterpret_cast<void*>(&world_request_ctor),world_request_ctor_original)&&
        patch(dtor,sizeof(dtor_bytes),reinterpret_cast<void*>(&world_request_dtor),world_request_dtor_original);
    Log::instance().write("stock-request-lifetime",world_request_installed?
        "exact original ctor AE6C20 / dtor AE7280 installed; real birth serials; generation0 is unknown; bounded4096 records; no behavior change":
        "lifetime installation incomplete; observation disabled; original runtime continues");
    LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);
    Log::instance().write("stock-request-lifetime","qpc_frequency="+std::to_string(frequency.QuadPart)+
        " domain=actual-CPU-QPC; caller is original return RVA; begin/end span original hook call plus optional observation");
    if(world_request_installed&&!install_world_message_witnesses())
        Log::instance().write("stock-message-witness","exact publication/consumer observer unavailable; original runtime continues; no message identity qualification");
    if(world_request_installed)install_world_identity_lifetimes();
    return world_request_installed;
}
