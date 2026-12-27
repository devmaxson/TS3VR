// Exact original request seam: finite Stock focus handoff and optional witness.
using GodContextTraceFn = void(__thiscall*)(void*,const SimsVector4*,const SimsVector4*,float,bool,bool,bool,bool);
GodContextTraceFn god_context_trace_original=nullptr;
bool god_context_trace_witness_enabled=false;
bool god_context_trace_read(const SimsVector4* p,const SimsVector4* t,float* values) {
    __try {if(!p||!t)return false;std::memcpy(values,p,12);std::memcpy(values+3,t,12);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void __fastcall god_context_trace_hook(void* self,void*,const SimsVector4* position,
    const SimsVector4* target,float duration,bool a,bool b,bool c,bool d) {
    static std::atomic<unsigned> remaining{0};
    if(god_context_trace_witness_enabled&&remaining.fetch_add(1,std::memory_order_relaxed)<64){
        alignas(16) unsigned char fp[512];_fxsave(fp);
        try {
            float v[6]{};void* stack[8]{};
            const bool valid=god_context_trace_read(position,target,v);
            const USHORT n=CaptureStackBackTrace(0,8,stack,nullptr);
            const uintptr_t base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
            std::ostringstream text;text<<"self="<<self<<" caller_rva="<<std::hex
                <<(reinterpret_cast<uintptr_t>(_ReturnAddress())-base)<<std::dec
                <<" readable="<<valid<<" position="<<v[0]<<','<<v[1]<<','<<v[2]
                <<" target="<<v[3]<<','<<v[4]<<','<<v[5]<<" duration="<<duration
                <<" flags="<<a<<b<<c<<d<<" tid="<<GetCurrentThreadId()<<" stack=";
            for(USHORT i=0;i<n;++i)text<<std::hex<<(reinterpret_cast<uintptr_t>(stack[i])-base)<<',';
            Log::instance().write("god-context-original-call",text.str());
        } catch(...) {}
        _fxrstor(fp);
    }
    begin_stock_focus_context(self);
    god_context_trace_original(self,position,target,duration,a,b,c,d);
}
bool install_god_context_call_trace() {
    wchar_t enabled[4]{};const bool trace=DWORD(0)&&enabled[0]==L'1';
    if(!trace&&!stock_focus_context_enabled())return true;
    god_context_trace_witness_enabled=trace;
    if(god_context_trace_original)return true;
    auto* p=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x5759F0;
    constexpr unsigned char expected[]{0x55,0x8B,0xEC,0x83,0xE4,0xF0};
    if(std::memcmp(p,expected,6))return false;
    auto* t=static_cast<unsigned char*>(VirtualAlloc(nullptr,32,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!t)return false;
    std::memcpy(t,p,6);t[6]=0xE9;*reinterpret_cast<int32_t*>(t+7)=int32_t((p+6)-(t+11));
    DWORD old=0;if(!VirtualProtect(p,6,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(t,0,MEM_RELEASE);return false;}
    god_context_trace_original=reinterpret_cast<GodContextTraceFn>(t);
    p[0]=0xE9;*reinterpret_cast<int32_t*>(p+1)=int32_t(reinterpret_cast<unsigned char*>(&god_context_trace_hook)-(p+5));p[5]=0x90;
    DWORD ignored=0;VirtualProtect(p,6,old,&ignored);FlushInstructionCache(GetCurrentProcess(),p,6);
    Log::instance().write("god-context-original-call","installed exact5759F0; originalarguments/returnpath unchanged; finite Stock focus handoff; optional witness="+std::to_string(trace));return true;
}
