// Numeric time on the single renderer owner. Each elapsed tick has exactly one label.
namespace live_path {
enum Phase { Between, AfterPresent, AfterUpdate, AfterWindow, SceneWindow, Frame, Stock,
    Left, Right, EyeSetup, World, LotSelection, UpdateC6D570, UpdateC7CEA0, LotBody,
    LotBuild, PreSceneA, PreSceneB, PreSceneC, Present, Input, HandsDepth, HandsUI, Xr, Driver, Count };
struct Row {
    int64_t begin{},end{};
    unsigned window{};
    std::array<float,9> anchor{};
    std::array<int64_t,Count> cost{};
    std::array<unsigned,Count> entries{};
};
constexpr unsigned Limit=20000;
std::unique_ptr<Row[]> rows;Row current{};
unsigned size{},overflow{},window{};
DWORD owner{};
thread_local Phase phase=Between;
thread_local unsigned depth{};
int64_t last{};
bool closed{};
inline int64_t tick(){LARGE_INTEGER n{};QueryPerformanceCounter(&n);return n.QuadPart;}
void charge(int64_t time){if(last)current.cost[phase]+=time-last;last=time;}
void mark(unsigned w,const float* anchorPosition){
    if(closed||!w)return;
    if(!rows){rows.reset(new(std::nothrow) Row[Limit]);if(!rows){closed=true;return;}}
    if(!owner)owner=GetCurrentThreadId();
    if(owner!=GetCurrentThreadId())return;
    const auto now=tick();charge(now);
    if(current.begin && window){
        current.end=now;current.window=window;
        if(size<Limit)rows[size++]=current;else ++overflow;
    }
    current={};current.begin=now;window=w;
    current.anchor={god_navigation_anchor_valid?1.f:0.f,anchorPosition[0],
        anchorPosition[1],anchorPosition[2],god_navigation.offset.x,
        god_navigation.offset.y,god_navigation.offset.z,god_navigation.yaw,god_navigation.scale};
}
void seal(const std::filesystem::path& dir){
    if(closed||!size||GetCurrentThreadId()!=owner)return;
    closed=true;
    LARGE_INTEGER hz{};QueryPerformanceFrequency(&hz);
    FILETIME f{};const auto before=tick();GetSystemTimePreciseAsFileTime(&f);const auto end=tick();
    ULARGE_INTEGER utc{};utc.LowPart=f.dwLowDateTime;utc.HighPart=f.dwHighDateTime;
    std::ofstream out(dir/"live-path.tsv");
    out<<hz.QuadPart<<'\t'<<(before+(end-before)/2)<<'\t'<<utc.QuadPart-116444736000000000ULL<<'\t'<<overflow<<'\n';
    for(unsigned i=0;i<size;++i){const auto& r=rows[i];out<<r.begin<<'\t'<<r.end<<'\t'<<r.window;
        for(auto t:r.cost)out<<'\t'<<t;
        for(auto c:r.entries)out<<'\t'<<c;
        for(auto v:r.anchor)out<<'\t'<<std::setprecision(9)<<v;
        out<<'\n';
    }
}
}

