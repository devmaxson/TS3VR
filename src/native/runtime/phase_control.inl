// Requested only by the private performance harness. Switch at Stock frame entry.
namespace frame_study {
unsigned mode=0, window=0;
std::filesystem::path directory;
bool configured() {
    static const bool enabled=[] {
        wchar_t flag[2]{}, path[2048]{};
        if(!window_support_active() || GetEnvironmentVariableW(L"TS3VR_FRAME_ARCH_MODE",flag,2)!=1 || flag[0]!=L'1')return false;
        const auto n=DWORD(0);
        if(!n || n>=2048)return false;
        directory=path;
        return true;
    }();
    return enabled;
}
void update(uint64_t present) {  
}
}

