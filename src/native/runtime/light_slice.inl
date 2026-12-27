// Change only the time allowance of the existing progressive Stock light queue
// in this private test environment experiment. The Stock job, timer, progress counters
// and publication stay with the same renderer and thread.
namespace light_slice {
using Allowance=float (__thiscall*)(void*);
Allowance original=nullptr;
thread_local const unsigned char* renderer=nullptr;
thread_local double queue_start=0;
thread_local bool reduced=false;
bool installed=false;
class StockScope {
    const unsigned char* before=renderer;
    double prior_start=queue_start;
    bool prior_mode=reduced;
public:
    explicit StockScope(void* live){renderer=static_cast<const unsigned char*>(live);queue_start=0;}
    ~StockScope(){
        if(queue_start){
            const auto elapsed=frame_metric_clock()-queue_start;
            static thread_local double previous=0;
            static thread_local unsigned reports=0;
            if(elapsed>6 && queue_start-previous>1800 && reports<128){
                ++reports;previous=queue_start;
                Log::instance().write("light-slice-time","ready lot expensive active="+std::to_string(int(reduced))+" ms="+std::to_string(elapsed));
            }
        }
        renderer=before;queue_start=prior_start;reduced=prior_mode;
    }
};
bool requested(){
    static ULONGLONG next=0;
    static bool value=false;
    const auto now=GetTickCount64();
    if(now<next)return value;
    next=now+120;
    wchar_t folder[32768]{};
    auto n=DWORD(0);
    if(!n || n>=32768)return false;
    value=GetFileAttributesW((std::filesystem::path(folder)/"light-slice.request").c_str())!=INVALID_FILE_ATTRIBUTES;
    return value;
}
long long count(const unsigned char* m){
    auto address=[&](size_t o){return static_cast<long long>(*reinterpret_cast<const uintptr_t*>(m+o));};
    // Exact element-count expression at ADB91F..ADB949 (32-bit deque, 64 entries per block).
    return (address(0x40)-address(0x30))/4*64+(address(0x34)-address(0x38))/4+
           (address(0x2c)-address(0x24))/4-64;
}
float __fastcall budget(void* self,void*){
    const float stock=original(self);
    if(!renderer || !stereo_spatial_gameplay_latched || stock_eye_render_active ||
       *reinterpret_cast<void* const*>(renderer+0x23c)!=self || !renderer[0x1e] ||
       *reinterpret_cast<const unsigned*>(renderer+0x24)!=21 ||
       *reinterpret_cast<const unsigned*>(renderer+0x2c)!=1 || !(stock>=5.f && stock<=30.f))return stock;
    auto* manager=static_cast<const unsigned char*>(self);
    const auto depth=count(manager);
    if(depth<=0 || depth>8192)return stock;
    const bool active=requested();
    queue_start=frame_metric_clock();
    reduced=active;
    const auto frame=presents.load();
    // Spread seven out of eight original recovery windows over four grants.
    // The eighth retains the full original allowance on frame 128.
    float result=stock;
    if(active && frame%128!=0){
        result=(frame%128<=112 && frame%4==0)?3.f+(stock-3.f)*.25f:3.f;
    }
    static thread_local unsigned seen[2]{},logs=0;
    static thread_local int previous=-1;
    unsigned& counter=seen[active?1:0];
    ++counter;
    static thread_local unsigned edgeLogs=0;
    static thread_local unsigned samples[2]{};
    static thread_local bool limitedSeen=false;
    const bool edge=previous!=int(active) && edgeLogs<32;
    const bool firstLimited=active && result<stock && !limitedSeen;
    const bool sample=(counter==1 || counter%4096==0) && samples[active?1:0]<64;
    static thread_local bool seenGraded=false, seenFull=false;
    const bool graded=active && result>3.f && result<stock && !seenGraded;
    const bool full=active && result==stock && !seenFull;
    if(edge || firstLimited || sample || graded || full){
        seenGraded|=graded;
        seenFull|=full;
        if(edge)++edgeLogs;
        if(sample)++samples[active?1:0];
        if(firstLimited)limitedSeen=true;
        previous=int(active);
        ++logs;
        std::ostringstream line;
        line<<"active="<<active<<" present="<<frame<<" observed="<<counter<<" queue="<<depth
            <<" original="<<stock<<" granted="<<result<<" lot="<<*reinterpret_cast<const uintptr_t*>(renderer+0x18);
        Log::instance().write("light-slice",line.str());
    }
    return result;
}
void install(){
    wchar_t flag[4]{};
    if(installed || !window_support_active() || GetEnvironmentVariableW(L"TS3VR_LIGHT_SLICE_STUDY",flag,4)!=1 || flag[0]!=L'1')return;
    auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if(!image)return;
    auto* call=image+0x6db95d;
    if(call[0]!=0xe8 || call+5+*reinterpret_cast<const int32_t*>(call+1)!=image+0x6db120)return;
    constexpr unsigned char before[]{0x8b,0xce};
    constexpr unsigned char after[]{0xd9,0x54,0x24,0x0c,0x33,0xdb};
    if(std::memcmp(call-2,before,2) || std::memcmp(call+5,after,sizeof(after)))return;
    original=reinterpret_cast<Allowance>(image+0x6db120);
    DWORD old;
    if(!VirtualProtect(call+1,4,PAGE_EXECUTE_READWRITE,&old))return;
    const auto displacement=static_cast<int32_t>(reinterpret_cast<uintptr_t>(&budget)-reinterpret_cast<uintptr_t>(call+5));
    std::memcpy(call+1,&displacement,sizeof(displacement));
    FlushInstructionCache(GetCurrentProcess(),call,5);
    DWORD ignored;
    VirtualProtect(call+1,4,old,&ignored);
    installed=true;
    Log::instance().write("light-slice","private original queue allowance installed");
}
}
