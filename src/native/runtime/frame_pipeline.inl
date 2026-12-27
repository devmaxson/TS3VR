// One OpenXR wait ticket. The graphics owner continues preparing the current
// full stereo frame. All other OpenXR calls remain on their original thread.
namespace frame_pipeline {
struct Ticket {
    XrFrameState state{XR_TYPE_FRAME_STATE}; XrResult result{XR_ERROR_RUNTIME_FAILURE};
    double elapsed{};DWORD thread{};
    int64_t qpc_begin{}, qpc_end{};
};
struct Worker {
    std::mutex mutex;std::condition_variable changed;std::thread thread;
    bool quit{},outstanding{},ready{};XrSession owner{};Ticket result{};
};
Worker* worker{};
bool enabled{},mode{},sealed{},record{};
std::atomic<bool> pending{false};std::atomic<DWORD> renderOwner{0};uint64_t lastPresent{};
PFN_xrConvertWin32PerformanceCounterToTimeKHR convert{};
std::filesystem::path folder;
struct Sample {uint64_t ordinal{};int mode{};DWORD waiter{},consumer{};double utc{},wait{},join{};XrTime raw{},target{},located{},submitted{},period{};unsigned advance{};bool stereo{};};
std::array<Sample,32768> samples{};
size_t count{};uint64_t ordinal{},totalTickets{},totalTaken{},abandoned{},fallbacks{},overflow{};
Sample current{};XrTime lastTarget{};double joinMs{};bool currentRecorded{};
static double ms(){LARGE_INTEGER f{},q{};QueryPerformanceFrequency(&f);QueryPerformanceCounter(&q);return q.QuadPart*(1000.0/f.QuadPart);}
static XrTime nowXR(){
    LARGE_INTEGER q{};QueryPerformanceCounter(&q);XrTime t{};
    return convert && convert(instance,&q,&t)==XR_SUCCESS?t:0;
}
static double unixMs(){
    FILETIME f{};GetSystemTimePreciseAsFileTime(&f);ULARGE_INTEGER t{};t.LowPart=f.dwLowDateTime;t.HighPart=f.dwHighDateTime;
    return (t.QuadPart-116444736000000000ull)*0.0001;
}
void startWorker(){
    if(worker||!enabled)return;
    auto p=std::make_unique<Worker>();auto w=p.get();
    w->thread=std::thread([w]{
        std::unique_lock<std::mutex> lk(w->mutex);
        for(;;){
            w->changed.wait(lk,[&]{return w->quit||(w->outstanding&&!w->ready);});
            if(w->quit)return;
            XrSession active=w->owner;lk.unlock();
            Ticket r{};r.thread=GetCurrentThreadId();XrFrameWaitInfo info{XR_TYPE_FRAME_WAIT_INFO};
            const double begin=record?ms():0;
            r.qpc_begin=quest_timeline::stamp();
            r.result=p_wait_frame(active,&info,&r.state);
            r.qpc_end=quest_timeline::stamp();
            if(record)r.elapsed=ms()-begin;
            lk.lock();w->result=r;w->ready=true;w->changed.notify_all();
        }
    });
    worker=p.release();
}
void join(){
    if(!worker)return;
    std::unique_lock<std::mutex> lk(worker->mutex);
    if(!worker->outstanding||worker->ready)return;
    const double begin=record?ms():0;
    const auto wait_begin=quest_timeline::stamp();
    worker->changed.wait(lk,[]{return worker->ready;});
    if(wait_begin){quest_timeline::join_begin=wait_begin;quest_timeline::join_end=quest_timeline::stamp();}
    if(record)joinMs+=ms()-begin;
}
void closeSession(){
    pending.store(false);
    if(worker){
        join();{std::lock_guard<std::mutex> lk(worker->mutex);if(worker->outstanding)++abandoned;worker->quit=true;}
        worker->changed.notify_one();worker->thread.join();delete worker;worker=nullptr;
    }
    lastTarget=0;currentRecorded=false;quest_timeline::join_begin=quest_timeline::join_end=0;
}
void schedule(uint64_t present){
    if(sealed||!enabled||active_frame||!session_running||session_stop_pending||!session)return;
    if(!mode)return;
    try{startWorker();}catch(const std::exception&){++fallbacks;mode=false;return;}
    if(!worker)return;
    std::lock_guard<std::mutex> lk(worker->mutex);
    if(worker->outstanding)return;
    worker->owner=session;worker->outstanding=true;worker->ready=false;++totalTickets;worker->changed.notify_one();
}
XrResult take(XrSession active,const XrFrameWaitInfo* info,XrFrameState* frame){
    bool ticket=false;Ticket t{};
    if(worker){
        join();std::lock_guard<std::mutex> lk(worker->mutex);
        if(worker->outstanding){t=worker->result;ticket=true;worker->outstanding=false;worker->ready=false;++totalTaken;}
    }
    if(!ticket){
        t.thread=GetCurrentThreadId();const double a=record?ms():0;
        t.qpc_begin=quest_timeline::stamp();
        t.result=p_wait_frame(active,info,&t.state);
        t.qpc_end=quest_timeline::stamp();
        if(record)t.elapsed=ms()-a;
    }
    if (quest_timeline::enabled()) {
        auto& sample=quest_timeline::current;
        sample={};
        sample.wait_begin=t.qpc_begin;
        sample.wait_end=t.qpc_end;
        sample.waiter=t.thread;
        sample.wait_result=t.result;
        sample.join_begin=quest_timeline::join_begin;
        sample.join_end=quest_timeline::join_end;
        quest_timeline::join_begin=quest_timeline::join_end=0;
        if(ticket)sample.flags|=quest_timeline::async_wait;
    }
    *frame=t.state;
    if(!record)return t.result;
    auto raw=frame->predictedDisplayTime;auto period=frame->predictedDisplayPeriod;auto located=nowXR();unsigned advance=0;
    // Consume the exact display time returned by the runtime.
    lastTarget=frame->predictedDisplayTime;
    current={++ordinal,int(ticket),t.thread,GetCurrentThreadId(),unixMs(),t.elapsed,joinMs,raw,lastTarget,located,0,period,advance,false};
    currentRecorded=XR_SUCCEEDED(t.result);joinMs=0;
    return t.result;
}
void submitted(XrTime predicted,bool stereo){
    if(!record||!currentRecorded)return;
    if(current.target!=predicted){++fallbacks;return;}
    current.submitted=nowXR();current.stereo=stereo;
    if(count<samples.size())samples[count++]=current;else ++overflow;
    currentRecorded=false;
}
void seal(){
    if(sealed||!enabled)return;
    closeSession();sealed=true;
    quest_timeline::seal();
    Log::instance().write("vk-frame-wait","worker tickets="+std::to_string(totalTickets)+
        " consumed="+std::to_string(totalTaken)+" retired="+std::to_string(abandoned)+
        " fallbacks="+std::to_string(fallbacks));
    if(!record)return;
    std::ofstream f(folder/"xr-frame-pipeline.tsv");
    f<<"# tickets="<<totalTickets<<" consumed="<<totalTaken<<" abandoned="<<abandoned<<" fallbacks="<<fallbacks<<" overflow="<<overflow<<"\n";
    f<<"ordinal\tasync\twaiter\tconsumer\tutc\twaitMs\tjoinMs\traw\ttarget\tlocated\tsubmitted\tperiod\tadvance\tstereo\n";
    f<<std::fixed<<std::setprecision(5);
    for(size_t i=0;i<count;++i){auto& s=samples[i];f<<s.ordinal<<'\t'<<s.mode<<'\t'<<s.waiter<<'\t'<<s.consumer<<'\t'<<s.utc<<'\t'<<s.wait<<'\t'<<s.join<<'\t'<<s.raw<<'\t'<<s.target<<'\t'<<s.located<<'\t'<<s.submitted<<'\t'<<s.period<<'\t'<<s.advance<<'\t'<<s.stereo<<'\n';}
}
}
