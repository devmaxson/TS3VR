#pragma once
#include <intrin.h>
#include <smmintrin.h>
#include <atomic>
#include <cstring>
namespace ts3vr::upload_transport {
// Controls are published at a renderer-frame boundary. Only the current
// thread's own Lock span is read. No GPU mapping survives Unlock.
inline thread_local bool stream{};
inline bool requested(){
    static const bool yes=[] {wchar_t v[3]{};return GetEnvironmentVariableW(L"TS3VR_VULKAN_UPLOAD_TRANSPORT",v,3)==1&&v[0]==L'1';}();return yes;
}
inline bool supportsStream(){
    static const bool supported=[] { int regs[4]{};__cpuid(regs,1);return (regs[2]&(1<<19))!=0; }();
    return supported;
}
struct Hint {unsigned cycle{};bool writeCombined{};};
struct Activity {uint64_t copied{},bytes{},queries{},matches{},bad{};};
inline thread_local Activity activity{};
inline void copy(void* dst,void* src,size_t length,Hint& hint){
    if(!stream || length<64 || (reinterpret_cast<uintptr_t>(src)&15) || !supportsStream()){
        std::memcpy(dst,src,length);return;
    }
    // WC is a performance hint. MOVNTDQA also reads ordinary cached memory.
    // The hint never supplies an address, valid range, lifetime or permission.
    if((hint.cycle++&255)==0){
        MEMORY_BASIC_INFORMATION memory{};
        hint.writeCombined=VirtualQuery(src,&memory,sizeof(memory)) && (memory.Protect&PAGE_WRITECOMBINE);
        ++activity.queries;
    }
    if(!hint.writeCombined || activity.bad){
        std::memcpy(dst,src,length);return;
    }
    {
        auto* from=static_cast<unsigned char*>(src);auto* to=static_cast<unsigned char*>(dst);
        _mm_mfence();
        size_t i=0;
        for(;i+64<=length;i+=64){
            auto* p=reinterpret_cast<__m128i*>(from+i);
            auto* q=reinterpret_cast<__m128i*>(to+i);
            auto a=_mm_stream_load_si128(p),b=_mm_stream_load_si128(p+1);
            auto h=_mm_stream_load_si128(p+2),j=_mm_stream_load_si128(p+3);
            _mm_storeu_si128(q,a);_mm_storeu_si128(q+1,b);
            _mm_storeu_si128(q+2,h);_mm_storeu_si128(q+3,j);
        }
        _mm_mfence();
        if(i<length)std::memcpy(to+i,from+i,length-i);
        ++activity.copied;activity.bytes+=length;
        if(activity.matches<64){
            if(memcmp(dst,src,length)){++activity.bad;std::memcpy(dst,src,length);}
            else ++activity.matches;
        }
    }
}
}
