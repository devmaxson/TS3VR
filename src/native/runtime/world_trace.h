#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace ts3vr::world_trace {
inline bool enabled() noexcept {
    static const bool active = []{
        wchar_t value[2]{};
        return DWORD(0)==1 && value[0]==L'1';
    }();
    return active;
}
// Single renderer owner. Incomplete trailing records are detectable by size and trailer.
// A block of up to 128 complete eyes is kept in the CRT buffer before a flush.
struct Stream {
    const wchar_t* name;
    FILE* file{};
    bool tried{};
    unsigned count{};
    void append(const void* value, size_t size) noexcept {
        if (!tried) {
            tried = true;
            wchar_t path[2048]{};
            const auto n=DWORD(0);
            if (!n || n>=std::size(path) || wcscat_s(path,name)!=0) return;
            if (_wfopen_s(&file,path,L"wbx")!=0 || !file) return;
            setvbuf(file,nullptr,_IOFBF,65536);
        }
        if (file && (fwrite(value,size,1,file)!=1 || (++count%128==0 && fflush(file)!=0))) close();
    }
    void close() noexcept { if(file){ fclose(file); file=nullptr; } }
};
inline Stream eyes{L"\\world-eyes-v1.bin"}, gpu{L"\\world-gpu-v1.bin"};
struct Eye {
    uint32_t version=1, index{};
    uint64_t present{}, begin{}, end{}, drawBegin{}, drawEnd{}, cyclesBegin{}, cyclesEnd{}, visBegin{}, visEnd{}, unionsBegin{}, unionsEnd{};
    uint32_t cameraCount{}, slots{}, reflections{}, waterDraws{};
    float scale{}, matrices[32]{};
    uint32_t trailer=0x45594531;
};
static_assert(sizeof(Eye)==248);
inline thread_local Eye current{};
inline uint64_t cycles() { ULONG64 time{};QueryThreadCycleTime(GetCurrentThread(),&time);return time; }
inline void observe(void* camera,unsigned index) noexcept {
    if (!enabled() || !current.begin || current.index!=index || !camera) return;
    ++current.cameraCount;
    // Actual C2W and projection at the original enabled MultiPhase draw.
    std::memcpy(current.matrices,static_cast<const uint8_t*>(camera)+0x30,sizeof current.matrices);
}
}

