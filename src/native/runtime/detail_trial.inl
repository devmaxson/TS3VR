namespace detail_trial {
enum Mode : unsigned { Original, KeepLot, SampleEye, Both };
bool enabled() {
    static const bool result=[] {
        wchar_t value[4]{};
        return window_support_active() && GetEnvironmentVariableW(L"TS3VR_DETAIL_TRIAL",value,4)==1 && value[0]==L'1';
    }();
    return result;
}
unsigned active() { return enabled()?1u:0u; }
thread_local unsigned long long kept{},direct[2]{},copied[2]{},sampleFallbacks{};
}
