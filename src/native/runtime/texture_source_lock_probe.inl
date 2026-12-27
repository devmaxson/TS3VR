// Private bounded original source/destination map attribution. The source-only
// READONLY experiment is OFF by default; no queue/budget/readiness writes.
bool texture_source_lock_requested(bool experiment=false) {
    static const bool diag=[] {wchar_t v[4]{};return DWORD(0)&&v[0]==L'1';}();
    static const bool change=[] {wchar_t v[4]{};return (v[0]=L'0', v[1]=0, DWORD(1))&&v[0]==L'1';}();
    return window_support_active()&&(experiment?change:(diag||change));
}
thread_local void* texture_source_lock_task=nullptr;
struct TextureSourceLockEvent {uint64_t present=0,start=0,end=0;uintptr_t task=0,texture=0,com=0,mapped=0;unsigned kind=0,level=0,flags=0,effective=0,pitch=0;HRESULT description=E_FAIL;D3DSURFACE_DESC desc{};};
std::array<TextureSourceLockEvent,8192> texture_source_lock_events{};
std::array<std::atomic<bool>,8192> texture_source_lock_ready{};
std::atomic<unsigned> texture_source_lock_reserved{0};
unsigned texture_source_lock_installed=0;
bool texture_source_lock_description(void* self,unsigned level,uintptr_t& com,D3DSURFACE_DESC& desc,HRESULT& hr) noexcept {
    __try {
        const auto* bytes=static_cast<const unsigned char*>(self);
        if(!bytes||*reinterpret_cast<const unsigned*>(bytes+0x2C)!=0)return false;
        auto* texture=*reinterpret_cast<IDirect3DTexture9* const*>(bytes+0x30);if(!texture)return false;
        com=reinterpret_cast<uintptr_t>(texture);hr=texture->GetLevelDesc(level,&desc);return SUCCEEDED(hr);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void texture_source_lock_result(void* output,TextureSourceLockEvent& event) noexcept {
    __try {if(output){event.mapped=*static_cast<const uintptr_t*>(output);event.pitch=*(static_cast<const unsigned*>(output)+1);}}
    __except(EXCEPTION_EXECUTE_HANDLER){}
}
void* texture_source_lock_call(void* self,void* output,unsigned level,unsigned flags,unsigned kind) {
    const auto original=reinterpret_cast<void*(__thiscall*)(void*,void*,unsigned,unsigned)>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x218DF0);
    if(!texture_source_lock_requested())return original(self,output,level,flags);
    TextureSourceLockEvent event{};event.present=presents.load();event.kind=kind;event.level=level;event.flags=event.effective=flags;event.texture=reinterpret_cast<uintptr_t>(self);event.task=reinterpret_cast<uintptr_t>(texture_source_lock_task);
    // Descriptor query is observation-only and restores caller floating context.
    const auto incoming=StockDxtFloatingContext::capture();
    const bool described=incoming.valid&&texture_source_lock_description(self,level,event.com,event.desc,event.description);
    const bool floating_restored=incoming.apply();
    if(kind==0&&texture_source_lock_requested(true)&&described&&floating_restored&&level==0&&flags==0&&event.desc.Pool==D3DPOOL_SYSTEMMEM&&event.desc.Usage==0&&event.desc.Format==D3DFMT_A8R8G8B8)event.effective=2; // Original618DF0 bit2 maps to D3DLOCK_READONLY.
    LARGE_INTEGER start{},end{};QueryPerformanceCounter(&start);
    void* result=original(self,output,level,event.effective);
    QueryPerformanceCounter(&end);event.start=uint64_t(start.QuadPart);event.end=uint64_t(end.QuadPart);texture_source_lock_result(result,event);
    const bool observe=stereo_spatial_gameplay_latched||
        (world_request_flat_control()&&private_camera_lerp_control_requested()&&
         private_camera_lerp_observation_armed.load(std::memory_order_acquire));
    if(observe){const auto i=texture_source_lock_reserved.fetch_add(1,std::memory_order_relaxed);if(i<texture_source_lock_events.size()){texture_source_lock_events[i]=event;texture_source_lock_ready[i].store(true,std::memory_order_release);}}
    return result;
}
void* __fastcall texture_source_lock_source(void* self,void*,void* output,unsigned level,unsigned flags){return texture_source_lock_call(self,output,level,flags,0);}
void* __fastcall texture_source_lock_destination(void* self,void*,void* output,unsigned level,unsigned flags){return texture_source_lock_call(self,output,level,flags,1);}
void install_texture_source_lock_probe() {
    if(!texture_source_lock_requested())return;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    struct Site {uintptr_t rva;void* hook;};const Site sites[]{{0x1FDCB2,reinterpret_cast<void*>(&texture_source_lock_source)},{0x1FDCDA,reinterpret_cast<void*>(&texture_source_lock_destination)}};
    for(const auto& s:sites){auto* p=base+s.rva;if(p[0]!=0xE8||p+5+*reinterpret_cast<const int32_t*>(p+1)!=base+0x218DF0){Log::instance().write("texture-source-lock","exact original map call refused fail-open");return;}}
    for(const auto& s:sites){auto* p=base+s.rva;DWORD protection=0;if(!VirtualProtect(p,5,PAGE_EXECUTE_READWRITE,&protection))continue;*reinterpret_cast<int32_t*>(p+1)=int32_t(static_cast<unsigned char*>(s.hook)-(p+5));DWORD ignored=0;VirtualProtect(p,5,protection,&ignored);FlushInstructionCache(GetCurrentProcess(),p,5);++texture_source_lock_installed;}
    Log::instance().write("texture-source-lock","bounded8192 original source/destination map observers="+std::to_string(texture_source_lock_installed)+" experiment="+std::to_string(texture_source_lock_requested(true))+" destination_flags_unchanged=1");
}
void seal_texture_source_lock_probe() noexcept {
    if(!texture_source_lock_requested())return;static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
    try {wchar_t d[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;LARGE_INTEGER frequency{};QueryPerformanceFrequency(&frequency);
        std::ofstream out(std::filesystem::path(d)/L"texture-source-lock-events.csv");out<<"# bounded8192;installed="<<texture_source_lock_installed<<";reserved="<<texture_source_lock_reserved.load()<<";qpc_frequency="<<frequency.QuadPart<<";experiment="<<texture_source_lock_requested(true)<<"\n";
        out<<"present,task,kind,texture,com,level,flags,effective,description,pool,usage,format,width,height,mapped,pitch,start_qpc,end_qpc\n";
        for(unsigned i=0;i<texture_source_lock_events.size();++i)if(texture_source_lock_ready[i].load(std::memory_order_acquire)){const auto& e=texture_source_lock_events[i];out<<e.present<<','<<e.task<<','<<e.kind<<','<<e.texture<<','<<e.com<<','<<e.level<<','<<e.flags<<','<<e.effective<<','<<e.description<<','<<unsigned(e.desc.Pool)<<','<<e.desc.Usage<<','<<unsigned(e.desc.Format)<<','<<e.desc.Width<<','<<e.desc.Height<<','<<e.mapped<<','<<e.pitch<<','<<e.start<<','<<e.end<<'\n';}
    }catch(...){try{Log::instance().write("texture-source-lock","optional seal failed; original map preserved");}catch(...){}}
}
