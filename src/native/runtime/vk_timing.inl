// Included in Transport. Optional sparse samples use the existing submission
// fence for availability. No performance query ever waits for the device.
struct Timing {
    double timeMs{},fenceMs{},flushMs{},queueLockMs{},submitMs{},gpuMs{-1};
    uint64_t pair{}, present{}, qpc{};
};
inline static ts3vr::world_trace::Stream copyTrace{L"\\world-copy-v1.bin"};
struct ClockSlot {Timing data{};bool valid{};};
std::array<ClockSlot,3> clockSlots{};
std::array<Timing,4096> measurements{};
unsigned measured{},missed{},validBits{};
bool measureEnabled{};
VkQueryPool queries{};
PFN_vkDestroyQueryPool destroyQueries{};
PFN_vkGetQueryPoolResults queryResults{};
PFN_vkCmdResetQueryPool resetQueries{};
PFN_vkCmdWriteTimestamp writeStamp{};
double tickMs{};
static int64_t tick() {LARGE_INTEGER t{};QueryPerformanceCounter(&t);return t.QuadPart;}
static double systemMs() {
    FILETIME ft{};GetSystemTimePreciseAsFileTime(&ft);
    ULARGE_INTEGER n{};n.LowPart=ft.dwLowDateTime;n.HighPart=ft.dwHighDateTime;
    return (n.QuadPart-116444736000000000ull)*0.0001;
}
void prepareTimes() {
    wchar_t flag[2]{};
    if(DWORD(0)!=1 || flag[0]!=L'1')return;
    LARGE_INTEGER hz{};if(!QueryPerformanceFrequency(&hz))return;
    tickMs=1000.0/hz.QuadPart;measureEnabled=true;
    auto families=(PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(instance,"vkGetPhysicalDeviceQueueFamilyProperties");
    auto create=(PFN_vkCreateQueryPool)gdpa(device,"vkCreateQueryPool");
    destroyQueries=(PFN_vkDestroyQueryPool)gdpa(device,"vkDestroyQueryPool");
    resetQueries=(PFN_vkCmdResetQueryPool)gdpa(device,"vkCmdResetQueryPool");
    writeStamp=(PFN_vkCmdWriteTimestamp)gdpa(device,"vkCmdWriteTimestamp");
    queryResults=(PFN_vkGetQueryPoolResults)gdpa(device,"vkGetQueryPoolResults");
    if(!families||!create||!destroyQueries||!resetQueries||!writeStamp||!queryResults)return;
    uint32_t count=0;families(physical,&count,nullptr);
    if(count<=family||count>64)return;
    VkQueueFamilyProperties list[64]{};families(physical,&count,list);validBits=list[family].timestampValidBits;
    if(!validBits)return;
    VkQueryPoolCreateInfo ci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    ci.queryType=VK_QUERY_TYPE_TIMESTAMP;ci.queryCount=6;
    VkQueryPool tmp{};if(create(device,&ci,nullptr,&tmp)==VK_SUCCESS)queries=tmp;
}
void collectTime(size_t i) {
    auto& c=clockSlots[i];if(!c.valid)return;c.valid=false;
    if(queries) {
        uint64_t stamps[2]{};
        if(queryResults(device,queries,uint32_t(i)*2,2,sizeof(stamps),stamps,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)==VK_SUCCESS) {
            auto mask=validBits>=64?UINT64_MAX:(uint64_t(1)<<validBits)-1;
            c.data.gpuMs=((stamps[1]-stamps[0])&mask)*double(properties.limits.timestampPeriod)*1e-6;
        }
    }
    if(ts3vr::world_trace::enabled()){
        struct Copy { uint64_t present,pair,qpc;double fence,flush,lock,submit,gpu; };
        const auto& s=c.data;
        const Copy row{s.present,s.pair,s.qpc,s.fenceMs,s.flushMs,s.queueLockMs,s.submitMs,s.gpuMs};
        static_assert(sizeof(Copy)==64);
        copyTrace.append(&row,sizeof(row));return;
    }
    if(measured<measurements.size())measurements[measured++]=c.data;else ++missed;
}
void sealTimes() {
    if(!measureEnabled || !measured)return;
    wchar_t dir[2048]{};auto len=DWORD(0);
    if(!len||len>=2048)return;
    std::ofstream f(std::filesystem::path(dir)/"vk-copy-times.csv");
    f<<"# validBits="<<validBits<<" tickNs="<<properties.limits.timestampPeriod<<" dropped="<<missed<<"\n";
    f<<"pair,unixMs,fenceMs,flushMs,queueLockMs,submitMs,gpuMs\n"<<std::fixed<<std::setprecision(6);
    for(unsigned i=0;i<measured;++i){auto& c=measurements[i];f<<c.pair<<','<<c.timeMs<<','<<c.fenceMs<<','<<c.flushMs<<','<<c.queueLockMs<<','<<c.submitMs<<','<<c.gpuMs<<'\n';}
}
