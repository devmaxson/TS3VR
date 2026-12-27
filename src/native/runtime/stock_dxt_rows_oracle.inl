// Private bounded real-byte oracle: Stock output uses the original serial
// compressor and shadow work writes only a separate copy. The distinct opt-in
// actual-output path below uses joined rows with original serial fallback.
bool stock_dxt_oracle_requested(){static const bool enabled=[] {wchar_t v[16]{};return DWORD(0)>0&&std::wstring(v)==L"verify";}();return enabled&&window_support_active();}
bool stock_dxt_parallel_requested(){static const bool enabled=[] {wchar_t v[4]{};return (v[0]=L'0', v[1]=0, DWORD(1))>0&&v[0]==L'1';}();return enabled&&!stock_dxt_oracle_requested();}
std::atomic<uint64_t> stock_dxt_parallel_outputs{0},stock_dxt_parallel_fallbacks{0};
struct StockDxtOracleEvent {unsigned codec=0,width=0,height=0,source_pitch=0,destination_pitch=0,format=0;uint64_t present=0;size_t compared=0,mismatches=0;double serial_ms=0,parallel_ms=0;bool scheduled=false,completed=false;};
std::array<StockDxtOracleEvent,64> stock_dxt_oracle_events{};
std::array<std::atomic<bool>,64> stock_dxt_oracle_ready{};
std::atomic<unsigned> stock_dxt_oracle_reserved{0};std::atomic_flag stock_dxt_oracle_busy=ATOMIC_FLAG_INIT;
std::atomic<bool> stock_dxt_oracle_rejected{false};unsigned stock_dxt_oracle_installed=0;
void stock_dxt_observe(unsigned codec,const StockDxtImage* dst,const StockDxtImage* src) {
 const auto original=reinterpret_cast<StockDxtCompressor>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+(codec==1?0x2152F0:0x2154B0));
 StockDxtRowPlan plan;
 if(stock_dxt_parallel_requested()){
  const bool qualified_shape=stereo_spatial_gameplay_latched&&dst&&src&&src->width==256&&src->height==256&&src->pitch==1024&&(dst->pitch==512||dst->pitch==1024||dst->pitch==2048)&&stock_dxt_row_plan(*dst,*src,plan);
  if(!qualified_shape||stock_dxt_oracle_busy.test_and_set()){original(dst,src);return;}
  struct Busy {~Busy(){stock_dxt_oracle_busy.clear();}} busy;
  if(stock_dxt_joined_rows(original,*dst,*src))++stock_dxt_parallel_outputs;
  else {++stock_dxt_parallel_fallbacks;original(dst,src);}
  return;
 }
 if(!stereo_spatial_gameplay_latched||stock_dxt_oracle_rejected.load()||stock_dxt_oracle_reserved.load()>=stock_dxt_oracle_events.size()||!dst||!src||!stock_dxt_row_plan(*dst,*src,plan)||stock_dxt_oracle_busy.test_and_set()){original(dst,src);return;}
 struct Busy {~Busy(){stock_dxt_oracle_busy.clear();}} busy;
 const auto index=stock_dxt_oracle_reserved.fetch_add(1);StockDxtOracleEvent e{};e.codec=codec;e.width=src->width;e.height=src->height;e.source_pitch=src->pitch;e.destination_pitch=dst->pitch;e.format=dst->format;e.present=presents.load();
 const auto start=frame_metric_clock();original(dst,src);e.serial_ms=frame_metric_clock()-start;
 const auto floating=StockDxtFloatingContext::capture();
 try {
  std::vector<unsigned char> shadow(dst->pixels,dst->pixels+plan.destination_span);auto copy=*dst;copy.pixels=shadow.data();
  const auto parallel_start=frame_metric_clock();e.scheduled=stock_dxt_joined_rows(original,copy,*src);e.parallel_ms=frame_metric_clock()-parallel_start;
  if(e.scheduled){e.compared=plan.destination_span;for(size_t i=0;i<plan.destination_span;++i)e.mismatches+=shadow[i]!=dst->pixels[i];e.completed=true;if(e.mismatches)stock_dxt_oracle_rejected.store(true);}
 }catch(...){/* Allocation/optional oracle failure leaves genuine serial output. */}
 floating.apply();
 if(index<stock_dxt_oracle_events.size()){stock_dxt_oracle_events[index]=e;stock_dxt_oracle_ready[index].store(true,std::memory_order_release);}
}
void __cdecl stock_dxt_bc1_oracle(const StockDxtImage* dst,const StockDxtImage* src){stock_dxt_observe(1,dst,src);}
void __cdecl stock_dxt_bc3_oracle(const StockDxtImage* dst,const StockDxtImage* src){stock_dxt_observe(3,dst,src);}
void install_stock_dxt_rows_oracle(){
 if(!stock_dxt_oracle_requested()&&!stock_dxt_parallel_requested())return;
 if(!stereo_world_replay||!stock_eye_render_candidate||(stock_dxt_oracle_requested()&&!frame_metrics_enabled())){Log::instance().write("stock-dxt-rows","private oracle refused without full Stock VR/metrics; original untouched");return;}
 auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));struct Site {uintptr_t call,target;void* hook;};
 const Site sites[]{{0x1FBC2D,0x2154B0,reinterpret_cast<void*>(&stock_dxt_bc3_oracle)},{0x1FBC42,0x2152F0,reinterpret_cast<void*>(&stock_dxt_bc1_oracle)}};
 const unsigned char prologue[]{0x55,0x8b,0xec,0x83,0xe4,0xf0};
 for(const auto& s:sites){auto* p=base+s.call;if(p[0]!=0xe8||p+5+*reinterpret_cast<const int32_t*>(p+1)!=base+s.target||std::memcmp(base+s.target,prologue,sizeof(prologue))){Log::instance().write("stock-dxt-rows","private oracle refused exact original call/prologue mismatch; untouched");return;}}
 for(const auto& s:sites){auto* p=base+s.call;DWORD old=0;if(!VirtualProtect(p,5,PAGE_EXECUTE_READWRITE,&old))continue;*reinterpret_cast<int32_t*>(p+1)=int32_t(static_cast<unsigned char*>(s.hook)-(p+5));DWORD ignored=0;VirtualProtect(p,5,old,&ignored);FlushInstructionCache(GetCurrentProcess(),p,5);++stock_dxt_oracle_installed;}
 Log::instance().write("stock-dxt-rows","private oracle installed="+std::to_string(stock_dxt_oracle_installed)+"/2 oracle="+std::to_string(stock_dxt_oracle_requested())+" actual_parallel="+std::to_string(stock_dxt_parallel_requested())+" bounded64_oracle shape256_only_actual one_joined_cpu_worker no_resource_queue_readiness_budget_write");
}
void seal_stock_dxt_rows_oracle()noexcept {
 if(!stock_dxt_oracle_requested()&&!stock_dxt_parallel_requested())return;static std::atomic<bool> sealed{false};if(sealed.exchange(true))return;
 try{Log::instance().write("stock-dxt-rows","actual_parallel_outputs="+std::to_string(stock_dxt_parallel_outputs.load())+" serial_fallbacks="+std::to_string(stock_dxt_parallel_fallbacks.load())+" original_resource_queue_budget_unchanged=1");wchar_t d[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;std::ofstream f(std::filesystem::path(d)/L"stock-dxt-row-oracle.csv");f<<"# bounded64;installed="<<stock_dxt_oracle_installed<<";reserved="<<stock_dxt_oracle_reserved.load()<<";rejected="<<stock_dxt_oracle_rejected.load()<<";actual_output_mode="<<(stock_dxt_parallel_requested()?"parallel_opt_in_with_original_serial_fallback":"original_serial")<<";actual_parallel_outputs="<<stock_dxt_parallel_outputs.load()<<";serial_fallbacks="<<stock_dxt_parallel_fallbacks.load()<<"\ncodec,width,height,source_pitch,destination_pitch,format,present,compared_bytes,mismatched_bytes,serial_ms,parallel_ms,scheduled,completed\n"<<std::fixed<<std::setprecision(6);
 for(unsigned i=0;i<stock_dxt_oracle_events.size();++i)if(stock_dxt_oracle_ready[i].load(std::memory_order_acquire)){const auto& e=stock_dxt_oracle_events[i];f<<e.codec<<','<<e.width<<','<<e.height<<','<<e.source_pitch<<','<<e.destination_pitch<<','<<e.format<<','<<e.present<<','<<e.compared<<','<<e.mismatches<<','<<e.serial_ms<<','<<e.parallel_ms<<','<<e.scheduled<<','<<e.completed<<'\n';}
 }catch(...){try{Log::instance().write("stock-dxt-rows","optional oracle seal failed; original output preserved");}catch(...){}}
}
