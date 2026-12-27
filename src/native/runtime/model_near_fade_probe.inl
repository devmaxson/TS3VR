// Existing explicitly selected one-Present model witness only. Observe genuine
// Stock near-opacity inputs, never replace a position, opacity or LOD decision.
using ModelNearFadeFn=void(__thiscall*)(void*,float,const float*);
ModelNearFadeFn original_model_near_fade=nullptr;
thread_local const char* model_near_fade_phase="source-frame";
thread_local uintptr_t model_near_fade_watch=0;
thread_local uint64_t model_near_fade_watch_until=0;
thread_local unsigned model_near_fade_watch_budget=0;
void begin_model_near_fade_observation(uintptr_t model){
    if(!model)return;
    model_near_fade_watch=model;model_near_fade_watch_until=presents.load()+48;
    model_near_fade_watch_budget=128;
}
bool model_near_fade_selected(void* model){
    if(!model_near_fade_watch_budget||presents.load()>model_near_fade_watch_until||
       model_near_fade_watch!=reinterpret_cast<uintptr_t>(model))return false;
    --model_near_fade_watch_budget;return true;
}
void append_model_near_fade_stack(std::ostringstream& line){
    void* stack[16]{};const auto count=CaptureStackBackTrace(1,16,stack,nullptr);
    const auto game=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    HMODULE runtime=nullptr;GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&append_model_near_fade_stack),&runtime);
    const auto own=reinterpret_cast<uintptr_t>(runtime);
    line<<" stack="<<std::hex;
    for(USHORT i=0;i<count;++i){const auto value=reinterpret_cast<uintptr_t>(stack[i]);
        if(value>=game&&value<game+0x1000000)line<<"game+"<<(value-game);
        else if(own&&value>=own&&value<own+0x1000000)line<<"runtime+"<<(value-own);
        else line<<value;
        line<<',';
    }
    line<<std::dec;
}
void __fastcall observe_model_near_fade(void* model,void*,float distance,const float* point) {
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    const bool selected=model_near_fade_selected(model)&&
        stock_lot_representation_readable(model,0x2bc)&&stock_lot_representation_readable(point,16);
    const auto before_draws=draw_calls.load();
    float before=0;std::array<float,4> position{};
    if(selected){memcpy(&before,static_cast<const unsigned char*>(model)+0x1e4,4);memcpy(position.data(),point,16);}
    original_model_near_fade(model,distance,point);
    if(!selected)return;
    try {
        float after=0;memcpy(&after,static_cast<const unsigned char*>(model)+0x1e4,4);
        std::ostringstream line;line<<std::setprecision(9)<<"present="<<presents.load()
            <<" eye="<<(stock_eye_render_active?int(stock_eye_render_index):2)<<" model="<<model
            <<" caller_rva="<<std::hex<<(caller-reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)))<<std::dec
            <<" distance="<<distance<<" point="<<position[0]<<','<<position[1]<<','<<position[2]<<','<<position[3]
            <<" opacity="<<before<<"->"<<after<<" phase="<<model_near_fade_phase
            <<" draws="<<before_draws<<"->"<<draw_calls.load()<<" rendering_model="<<model_identity_current;
        append_model_near_fade_stack(line);
        Log::instance().write("model-near-fade",line.str());
    }catch(...) {} // Optional bounded observation cannot gate the Stock result.
}
using ModelOpacityFn=void(__thiscall*)(void*,float);
ModelOpacityFn original_model_opacity=nullptr;
void __fastcall observe_model_opacity(void* model,void*,float value){
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    const bool selected=model_near_fade_selected(model)&&
        stock_lot_representation_readable(model,0x2bc);
    const auto before_draws=draw_calls.load();
    float before=0;if(selected)memcpy(&before,static_cast<const unsigned char*>(model)+0x1e4,4);
    original_model_opacity(model,value);
    if(!selected)return;
    try{
        std::ostringstream line;line<<std::setprecision(9)<<"present="<<presents.load()
            <<" eye="<<(stock_eye_render_active?int(stock_eye_render_index):2)<<" model="<<model
            <<" caller_rva="<<std::hex<<(caller-reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)))<<std::dec
            <<" opacity="<<before<<"->"<<value<<" phase="<<model_near_fade_phase
            <<" draws="<<before_draws<<"->"<<draw_calls.load()<<" rendering_model="<<model_identity_current;
        append_model_near_fade_stack(line);
        Log::instance().write("model-opacity-writer",line.str());
    }catch(...){}
}
bool install_model_opacity_probe(){
    auto* target=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x2fd250;
    constexpr unsigned char expected[]{0x55,0x8b,0xec,0x83,0xe4,0xf0};
    if(memcmp(target,expected,sizeof(expected)))return false;
    auto* trampoline=static_cast<unsigned char*>(VirtualAlloc(nullptr,sizeof(expected)+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if(!trampoline)return false;
    memcpy(trampoline,target,sizeof(expected));trampoline[sizeof(expected)]=0xe9;
    *reinterpret_cast<int32_t*>(trampoline+sizeof(expected)+1)=int32_t(target-(trampoline+5));
    DWORD old=0;if(!VirtualProtect(target,sizeof(expected),PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    original_model_opacity=reinterpret_cast<ModelOpacityFn>(trampoline);
    target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=int32_t(reinterpret_cast<unsigned char*>(&observe_model_opacity)-(target+5));
    target[5]=0x90;FlushInstructionCache(GetCurrentProcess(),target,sizeof(expected));DWORD ignored=0;VirtualProtect(target,sizeof(expected),old,&ignored);
    return true;
}
bool install_model_near_fade_probe(){
    if(!model_identity_diagnostic())return true;
    auto* target=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x2f6f10;
    constexpr unsigned char expected[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x81,0xec,0xd4,0,0,0};
    if(memcmp(target,expected,sizeof(expected)))return false;
    auto* trampoline=static_cast<unsigned char*>(VirtualAlloc(nullptr,sizeof(expected)+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if(!trampoline)return false;
    memcpy(trampoline,target,sizeof(expected));trampoline[sizeof(expected)]=0xe9;
    *reinterpret_cast<int32_t*>(trampoline+sizeof(expected)+1)=int32_t(target-(trampoline+5));
    DWORD old=0;if(!VirtualProtect(target,sizeof(expected),PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    original_model_near_fade=reinterpret_cast<ModelNearFadeFn>(trampoline);
    target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=int32_t(reinterpret_cast<unsigned char*>(&observe_model_near_fade)-(target+5));
    std::fill(target+5,target+sizeof(expected),0x90);FlushInstructionCache(GetCurrentProcess(),target,sizeof(expected));DWORD ignored=0;VirtualProtect(target,sizeof(expected),old,&ignored);
    return install_model_opacity_probe();
}
