// Opt-in forensic observer. Fixed-size file-backed ring; no Stock calls, locks,
// container repair, exception suppression, or per-frame text logging.
constexpr uint32_t ui_lifetime_capacity=32768;
uint32_t* ui_lifetime_ring=nullptr;
std::atomic<bool> ui_lifetime_frozen{false};
std::atomic<uint32_t> ui_lifetime_sequence{0};
uint32_t ui_lifetime_image=0,ui_lifetime_module=0;
thread_local uint32_t ui_lifetime_wrapper_depth=0;
std::atomic<void*> ui_lifetime_manager{nullptr};
uint32_t* ui_lifetime_first_bad=nullptr;
std::atomic<bool> ui_lifetime_bad_saved{false};
thread_local uint32_t ui_lifetime_write_sp=0;
thread_local uint32_t ui_lifetime_write_value=0;
std::atomic<unsigned> ui_lifetime_exception_count{0};
void ui_lifetime_trace(uint32_t phase,void* manager,void* window,uint32_t arg,void* caller) {
    if(!ui_lifetime_ring||ui_lifetime_frozen.load(std::memory_order_relaxed))return;
    if(manager)ui_lifetime_manager.store(manager,std::memory_order_relaxed);
    else manager=ui_lifetime_manager.load(std::memory_order_relaxed);
    uint32_t row[64]{};const uint32_t seq=++ui_lifetime_sequence;
    row[1]=phase;row[2]=GetCurrentThreadId();row[3]=native_ui_render_thread.load();
    row[4]=native_ui_event_owner.load();row[5]=native_ui_event_depth;row[6]=uint32_t(manager);
    row[7]=uint32_t(window);row[8]=arg;row[9]=uint32_t(caller);
    const auto* tib=reinterpret_cast<NT_TIB*>(NtCurrentTeb());
    row[10]=uint32_t(tib->StackLimit);row[11]=uint32_t(tib->StackBase);
    SIZE_T read=0;
    if(manager)ReadProcessMemory(GetCurrentProcess(),static_cast<unsigned char*>(manager)+0x6A8,row+12,8,&read);
    if(row[12])ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(row[12]),row+14,16,&read);
    row[18]=GetTickCount();row[19]=ui_lifetime_wrapper_depth;
    row[53]=ui_lifetime_write_sp;row[54]=ui_lifetime_write_value;
    if(row[54])ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(row[54]),row+55,16,&read);
    LARGE_INTEGER now{};QueryPerformanceCounter(&now);memcpy(row+20,&now,8);
    strncpy_s(reinterpret_cast<char*>(row+22),24,native_ui_query_scope,_TRUNCATE);
    // Raw code-looking stack words supplement FPO-limited unwinding. They are
    // candidate return addresses, not claimed symbolic stack frames.
    uint32_t stack[128]{};auto* sp=static_cast<uint32_t*>(_AddressOfReturnAddress());
    const size_t bytes=std::min<size_t>(sizeof(stack),row[11]>uint32_t(sp)?row[11]-uint32_t(sp):0);
    if(bytes&&ReadProcessMemory(GetCurrentProcess(),sp,stack,bytes,&read)){
        unsigned n=0;for(size_t i=0;i<read/4&&n<24;++i){const auto a=stack[i];
            if((a>=ui_lifetime_image&&a<ui_lifetime_image+0x1000000)||(a>=ui_lifetime_module&&a<ui_lifetime_module+0x400000))row[28+n++]=a;}
        row[52]=n;
    }
    auto* dst=ui_lifetime_ring+64+(seq%ui_lifetime_capacity)*64;
    InterlockedExchange(reinterpret_cast<volatile LONG*>(dst),0);
    memcpy(dst+1,row+1,63*4);
    InterlockedExchange(reinterpret_cast<volatile LONG*>(dst),LONG(seq));
    InterlockedExchange(reinterpret_cast<volatile LONG*>(ui_lifetime_ring+4),LONG(seq));
    // Preserve the first observed restoration of an already retired stack
    // address. Observation only: the original Stock store still executes.
    if(phase==20&&row[54]>=row[10]&&row[54]<row[53]&&ui_lifetime_first_bad&&!ui_lifetime_bad_saved.exchange(true)){
        memcpy(ui_lifetime_first_bad,ui_lifetime_ring,(ui_lifetime_capacity+1)*256);
        ui_lifetime_first_bad[5]=2;FlushViewOfFile(ui_lifetime_first_bad,0);
    }
}
LONG CALLBACK ui_lifetime_exception(EXCEPTION_POINTERS* p){
    if(!ui_lifetime_ring||p->ExceptionRecord->ExceptionCode!=EXCEPTION_ACCESS_VIOLATION)return EXCEPTION_CONTINUE_SEARCH;
    const uint32_t ip=p->ContextRecord->Eip;
    if(ip<ui_lifetime_image+0x10B000||ip>=ui_lifetime_image+0x10D000){
        if(ui_lifetime_exception_count.fetch_add(1)<64){
            ui_lifetime_trace(90,nullptr,nullptr,ip,nullptr);
            Log::instance().write("ui-lifetime-first-chance","ip="+hex64(ip)+" thread="+std::to_string(GetCurrentThreadId())+" scope="+native_ui_query_scope+" sp="+hex64(p->ContextRecord->Esp));
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    ui_lifetime_trace(99,reinterpret_cast<void*>(p->ContextRecord->Ebx),nullptr,ip,nullptr);
    ui_lifetime_frozen.store(true);ui_lifetime_ring[5]=1;ui_lifetime_ring[6]=GetCurrentThreadId();
    ui_lifetime_ring[7]=ip;ui_lifetime_ring[8]=p->ContextRecord->Eax;ui_lifetime_ring[9]=p->ContextRecord->Ebx;
    ui_lifetime_ring[10]=p->ContextRecord->Ecx;ui_lifetime_ring[11]=p->ContextRecord->Edx;
    ui_lifetime_ring[12]=p->ContextRecord->Esp;ui_lifetime_ring[13]=p->ContextRecord->Esi;
    ui_lifetime_ring[14]=p->ContextRecord->Edi;
    FlushViewOfFile(ui_lifetime_ring,0);
    return EXCEPTION_CONTINUE_SEARCH;
}
using UiMutationFn=void(__thiscall*)(void*,void*,void*);
using UiWrapperFn=bool(__thiscall*)(void*,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t);
using UiDestroyFn=void(__thiscall*)(void*,void*);
UiMutationFn ui_original_mutation=nullptr;UiWrapperFn ui_original_wrapper=nullptr;UiDestroyFn ui_original_destroy=nullptr;
void __fastcall ui_observe_mutation(void* manager,void*,void* window,void* callback){
    ui_lifetime_trace(3,manager,window,uint32_t(callback),_ReturnAddress());
    ui_original_mutation(manager,window,callback);
    ui_lifetime_trace(4,manager,window,uint32_t(callback),_ReturnAddress());
}
bool __fastcall ui_observe_wrapper(void* manager,void*,uintptr_t a,uintptr_t b,uintptr_t c,uintptr_t d,uintptr_t e){
    ++ui_lifetime_wrapper_depth;uint32_t event=0;SIZE_T read=0;
    if(c)ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(c+8),&event,4,&read);
    ui_lifetime_trace(5,manager,reinterpret_cast<void*>(b),event,_ReturnAddress());
    const bool result=ui_original_wrapper(manager,a,b,c,d,e);
    ui_lifetime_trace(6,manager,reinterpret_cast<void*>(b),event,_ReturnAddress());--ui_lifetime_wrapper_depth;return result;
}
void __fastcall ui_observe_destroy(void* manager,void*,void* window){
    ui_lifetime_trace(7,manager,window,0,_ReturnAddress());ui_original_destroy(manager,window);
    ui_lifetime_trace(8,manager,window,0,_ReturnAddress());
}
void* ui_lifetime_hook(uint32_t rva,const unsigned char* signature,unsigned size,void* replacement){
    auto* target=reinterpret_cast<unsigned char*>(ui_lifetime_image+rva);
    if(memcmp(target,signature,size))return nullptr;
    auto* trampoline=static_cast<unsigned char*>(VirtualAlloc(nullptr,32,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!trampoline)return nullptr;
    memcpy(trampoline,target,size);trampoline[size]=0xE9;*reinterpret_cast<int32_t*>(trampoline+size+1)=int32_t(target+size-(trampoline+size+5));
    DWORD old=0;if(!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return nullptr;}
    target[0]=0xE9;*reinterpret_cast<int32_t*>(target+1)=int32_t(static_cast<unsigned char*>(replacement)-(target+5));
    for(unsigned i=5;i<size;++i)target[i]=0x90;
    DWORD ignored=0;VirtualProtect(target,size,old,&ignored);FlushInstructionCache(GetCurrentProcess(),target,size);return trampoline;
}
// PUSHAD layout: edi,esi,ebp,esp-after-pushfd,ebx,edx,ecx,eax.
void __cdecl ui_observe_iterator_store(uint32_t* regs,uint32_t rva){
    const bool ebp_manager=rva==0x10BD49||rva==0x10BDBB||rva==0x10BDE4||rva==0x10BE57;
    const auto manager=regs[ebp_manager?2:4];
    unsigned value_reg=6;
    if(rva==0x10B5DD||rva==0x10BD49)value_reg=7;
    if(rva==0x10CACB||rva==0x10CAEB||rva==0x10CB4D)value_reg=5;
    ui_lifetime_write_sp=regs[3]+4;ui_lifetime_write_value=regs[value_reg];
    ui_lifetime_trace(20,reinterpret_cast<void*>(manager),nullptr,rva,reinterpret_cast<void*>(ui_lifetime_image+rva));
    ui_lifetime_write_sp=ui_lifetime_write_value=0;
}
bool ui_install_iterator_store(uint32_t rva,const unsigned char* signature){
    auto* target=reinterpret_cast<unsigned char*>(ui_lifetime_image+rva);
    if(memcmp(target,signature,6))return false;
    auto* stub=static_cast<unsigned char*>(VirtualAlloc(nullptr,128,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!stub)return false;
    unsigned n=0;auto byte=[&](unsigned char b){stub[n++]=b;};auto word=[&](uint32_t v){memcpy(stub+n,&v,4);n+=4;};
    byte(0x9C);byte(0x60);byte(0x89);byte(0xE5); // flags, all GPRs, frame
    byte(0x81);byte(0xEC);word(528);byte(0x83);byte(0xE4);byte(0xF0);
    byte(0x0F);byte(0xAE);byte(0x04);byte(0x24); // aligned FXSAVE
    byte(0x68);word(rva);byte(0x55);byte(0xE8);
    word(uint32_t(&ui_observe_iterator_store)-uint32_t(stub+n+4));
    byte(0x83);byte(0xC4);byte(8);
    byte(0x0F);byte(0xAE);byte(0x0C);byte(0x24); // FXRSTOR
    byte(0x89);byte(0xEC);byte(0x61);byte(0x9D);
    memcpy(stub+n,target,6);n+=6;byte(0xE9);word(uint32_t(target+6)-uint32_t(stub+n+4));
    DWORD old=0;if(!VirtualProtect(target,6,PAGE_EXECUTE_READWRITE,&old))return false;
    target[0]=0xE9;*reinterpret_cast<int32_t*>(target+1)=int32_t(stub-(target+5));target[5]=0x90;
    DWORD ignored=0;VirtualProtect(target,6,old,&ignored);FlushInstructionCache(GetCurrentProcess(),target,6);return true;
}
void install_ui_lifetime_probe(){
    wchar_t enabled[4]{};if(!DWORD(0)||enabled[0]!=L'1')return;
    ui_lifetime_image=uint32_t(GetModuleHandleW(nullptr));HMODULE module=nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&install_ui_lifetime_probe),&module);ui_lifetime_module=uint32_t(module);
    const auto path=Log::instance().path().parent_path()/L"native-ui-lifetime.bin";
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(file==INVALID_HANDLE_VALUE)return;
    HANDLE mapping=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,(ui_lifetime_capacity+1)*256,nullptr);
    if(mapping)ui_lifetime_ring=static_cast<uint32_t*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,0));
    if(!ui_lifetime_ring){if(mapping)CloseHandle(mapping);CloseHandle(file);return;}
    ui_lifetime_ring[0]=0x55494C46;ui_lifetime_ring[1]=1;ui_lifetime_ring[2]=256;ui_lifetime_ring[3]=ui_lifetime_capacity;
    LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);memcpy(ui_lifetime_ring+16,&frequency,8);
    ui_lifetime_ring[18]=ui_lifetime_image;ui_lifetime_ring[19]=ui_lifetime_module;
    const auto bad_path=Log::instance().path().parent_path()/L"native-ui-first-retired.bin";
    HANDLE bad_file=CreateFileW(bad_path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(bad_file!=INVALID_HANDLE_VALUE){HANDLE bad_map=CreateFileMappingW(bad_file,nullptr,PAGE_READWRITE,0,(ui_lifetime_capacity+1)*256,nullptr);if(bad_map)ui_lifetime_first_bad=static_cast<uint32_t*>(MapViewOfFile(bad_map,FILE_MAP_ALL_ACCESS,0,0,0));}
    const unsigned char mutation[]{0x8B,0x91,0xAC,0x06,0x00,0x00};
    const unsigned char wrapper[]{0x83,0xEC,0x20,0x53,0x8B,0x5C,0x24,0x2C};
    const unsigned char destroy[]{0x83,0xEC,0x1C,0x53,0x56};
    ui_original_mutation=reinterpret_cast<UiMutationFn>(ui_lifetime_hook(0x10B5F0,mutation,sizeof(mutation),reinterpret_cast<void*>(&ui_observe_mutation)));
    ui_original_wrapper=reinterpret_cast<UiWrapperFn>(ui_lifetime_hook(0x10BD30,wrapper,sizeof(wrapper),reinterpret_cast<void*>(&ui_observe_wrapper)));
    ui_original_destroy=reinterpret_cast<UiDestroyFn>(ui_lifetime_hook(0x10C7E0,destroy,sizeof(destroy),reinterpret_cast<void*>(&ui_observe_destroy)));
    struct Store {uint32_t rva;unsigned char bytes[6];};
    const Store stores[]{
        {0x10B51C,{0x89,0x8B,0xA8,6,0,0}},{0x10B5DD,{0x89,0x83,0xA8,6,0,0}},
        {0x10BD49,{0x89,0x85,0xA8,6,0,0}},{0x10BDBB,{0x89,0x8D,0xA8,6,0,0}},
        {0x10BDE4,{0x89,0x8D,0xA8,6,0,0}},{0x10BE57,{0x89,0x8D,0xA8,6,0,0}},
        {0x10CACB,{0x89,0x93,0xAC,6,0,0}},{0x10CAEB,{0x89,0x93,0xA8,6,0,0}},
        {0x10CB47,{0x89,0x8B,0xAC,6,0,0}},{0x10CB4D,{0x89,0x93,0xA8,6,0,0}}};
    unsigned installed=0;for(const auto& s:stores)installed+=ui_install_iterator_store(s.rva,s.bytes)?1:0;
    Log::instance().write("ui-lifetime","iterator store observers="+std::to_string(installed)+"/10");
    AddVectoredExceptionHandler(1,&ui_lifetime_exception);
    Log::instance().write("ui-lifetime","observer-only ring; mutation/wrapper/destroy="+std::to_string(ui_original_mutation!=nullptr)+"/"+std::to_string(ui_original_wrapper!=nullptr)+"/"+std::to_string(ui_original_destroy!=nullptr));
}
